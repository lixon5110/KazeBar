#include "Session.h"
#include "Policy.h"
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>

_Static_assert(sizeof(KzRequest) == 116 && sizeof(KzReply) == 164, "unexpected local protocol ABI");

bool kz_turbo_duration_ok(uint32_t sec) { return sec==60 || sec==180 || sec==300; }
bool kz_duration_ok(uint32_t sec) { return sec == 300 || sec == 900 || sec == 1800; }

int kz_receive(int fd, void *packet, size_t size, size_t *have) {
    if (*have >= size) return -1;
    ssize_t n = recv(fd,(char *)packet + *have,size - *have,MSG_DONTWAIT);
    if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
    if (!n) return -1;
    *have += (size_t)n;
    if (*have != size) return 0;
    *have = 0;
    return 1;
}

bool kz_send(int fd, const void *packet, size_t size) {
    int flags = MSG_DONTWAIT;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    return send(fd,packet,size,flags) == (ssize_t)size;
}

typedef struct {
    KzService svc;
    uint64_t lastHeartbeat, expires;
    KzRequest command;
    size_t received;
    KzError reason;
    bool stopping, armed, probing;
    KzPlan plan;
    KzSignals signals;
    KzDecision decision;
    KzProbe probe;
    uint32_t previousGood;
} Link;

static bool reply(Link *l, KzState state, KzError reason, uint32_t seconds) {
    KzReply rep = {.protocol=KZ_PROTOCOL,.state=state,.reason=reason,.secondsLeft=seconds,
                   .decision=l->decision,.probe=l->probe};
    return kz_send(l->svc.fd,&rep,sizeof(rep));
}

static bool halt(Link *l, KzError why) {
    l->stopping = true;
    l->reason = why;
    return false;
}

static bool alive(Link *l) {
    uint64_t now = l->svc.clockMillis();
    if (*l->svc.interrupted) return halt(l,KZ_CANCELLED);
    if (now-l->lastHeartbeat >= KZ_DEADMAN_MS) return halt(l,KZ_DISCONNECTED);
    if (l->expires && now >= l->expires) return halt(l,l->probing?KZ_STALLED:KZ_EXPIRED);
    return !l->stopping;
}

static int receive(Link *l) {
    int n = kz_receive(l->svc.fd,&l->command,sizeof(l->command),&l->received);
    if (n<0) halt(l,KZ_DISCONNECTED);
    if (n!=1) return 0;
    if (l->command.protocol != KZ_PROTOCOL) return halt(l,KZ_INVALID);
    if (l->command.action == KZ_STOP) return halt(l,l->probing?KZ_CANCELLED:KZ_OK);
    l->lastHeartbeat = l->svc.clockMillis();
    switch (l->command.action) {
        case KZ_PING:
            if (!kz_signals_valid(l->command.signals)) return halt(l,KZ_INVALID);
            if (l->armed) l->signals=l->command.signals;
            return 0;
        case KZ_ARM:
            if (l->expires || !kz_duration_ok(l->command.seconds) ||
                !kz_plan_valid(&l->command.plan) || !kz_signals_valid(l->command.signals))
                return halt(l,KZ_INVALID);
            return 1;
        case KZ_TURBO:
            if (l->expires || !kz_turbo_duration_ok(l->command.seconds)) return halt(l,KZ_INVALID);
            return 1;
        case KZ_PROBE:
            if (l->expires || l->command.seconds || l->command.count) return halt(l,KZ_INVALID);
            return 1;
        case KZ_APPLY:
            if (l->armed || l->probing || !kz_duration_ok(l->command.seconds) ||
                !l->command.count || l->command.count>KZ_MAX_FANS) return halt(l,KZ_INVALID);
            return 1;
        default:
            return halt(l,KZ_INVALID);
    }
}

static KzIO read_bus(void *ctx, uint32_t key, KzValue *value) {
    KzBus *b=&((Link*)ctx)->svc.hardware;
    return b->read(b->ctx,key,value);
}

static bool write_bus(void *ctx,uint32_t key,const KzValue *value) {
    KzBus *b=&((Link*)ctx)->svc.hardware;
    return b->write(b->ctx,key,value);
}

static int temperature(void *ctx) {
    KzBus *b=&((Link*)ctx)->svc.hardware;
    return b->thermal(b->ctx);
}

static bool pause_control(void *ctx,unsigned ms,bool restoring) {
    Link *l=ctx;
    KzBus *b=&l->svc.hardware;
    if (!b->delay(b->ctx,ms,restoring)) return false;
    if (restoring) return true;
    if (!alive(l)) return false;
    // Honour stop and heartbeat even while waiting for firmware.
    if (receive(l)) return halt(l,KZ_INVALID);
    return !l->stopping;
}

static KzError sample_policy(Link *link, KzControl *control, KzPolicy *policy, uint64_t *settle) {
    KzSnapshot sample;
    uint64_t now=link->svc.clockMillis();
    KzError status=kz_scan(&control->bus,&sample);
    if (status && !(control->active && status==KZ_IN_USE)) return status;
    if (sample.hottest<=0) return KZ_SENSOR;
    if (sample.hottest>=KZ_LIMIT_C || sample.thermal>=2) return KZ_HOT;
    KzError previous=control->active ? kz_check(control,true) : KZ_OK;
    if (previous && (previous!=KZ_STALLED || now>=*settle)) return previous;
    link->decision=kz_policy_step(policy,&link->plan,link->signals,sample.hottest,now);
    int percent=(int)link->decision.percent;
    if (!percent) {
        if (!control->active) return KZ_OK;
        if (!reply(link,KZ_STARTING,KZ_OK,0)) return KZ_DISCONNECTED;
        return kz_restore(control) ? KZ_OK : KZ_RESTORE;
    }
    // Let moving fans settle before another change, except for a request for
    // maximum cooling. A request for maximum never resets the stall deadline.
    if (previous==KZ_STALLED && percent<100) return KZ_OK;
    const KzSnapshot *system=control->active ? &control->initial : &sample;
    int rpm[KZ_MAX_FANS]={0};
    kz_policy_goals(system,percent,rpm);
    if (control->active && memcmp(rpm,control->goals,(size_t)system->count*sizeof(*rpm))==0) return KZ_OK;
    if (!reply(link,KZ_STARTING,KZ_OK,0)) return KZ_DISCONNECTED;
    KzError result=kz_set(control,rpm,system->count);
    if (!result && !previous) *settle=link->svc.clockMillis()+KZ_SETTLE_MS;
    return result;
}

// Test only a modest upward step. Firmware target readback is checked by
// kz_set/kz_check. A pass additionally requires two actual tachometer samples.
static KzError begin_probe(Link *l, KzControl *c) {
    KzSnapshot s;
    KzError status=kz_scan(&c->bus,&s);
    if (status) return status;
    if (s.hottest<=0) return KZ_SENSOR;
    if (s.hottest>=KZ_PROBE_LIMIT_C || s.thermal!=0) return KZ_HOT;
    KzProbe probe={0};
    for (int i=0;i<s.count;i++) {
        const KzFan *f=&s.fans[i];
        int floor=f->rpm>f->target ? f->rpm : f->target;
        if (floor<f->minimum) floor=f->minimum;
        if (f->maximum-floor<500) return KZ_HEADROOM;
        probe.goal[i]=floor+700>f->maximum ? f->maximum : floor+700;
        probe.before[i]=f->rpm;
        probe.measured[i]=-1;
    }
    status=kz_set(c,probe.goal,s.count);
    if (status) return status;
    probe.count=(uint32_t)s.count;
    l->probe=probe;
    l->expires=l->svc.clockMillis()+KZ_PROBE_SECONDS*1000u;
    return KZ_OK;
}

static KzError sample_probe(Link *l, KzControl *c) {
    KzError status=kz_check(c,false);
    if (status) return status;
    KzSnapshot sample;
    status=kz_scan(&c->bus,&sample);
    if (status!=KZ_IN_USE) return status ? status : KZ_VERIFY;
    if (sample.hottest<=0 || sample.count!=c->initial.count) return KZ_SENSOR;
    if (sample.hottest>=KZ_PROBE_LIMIT_C || sample.thermal!=0) return KZ_HOT;
    KzProbe *p=&l->probe;
    uint32_t good=0;
    for (int i=0;i<sample.count;i++) {
        int actual=sample.fans[i].rpm;
        p->measured[i]=actual;
        int margin=p->goal[i]/20;
        if (margin<120) margin=120;
        if (actual>=p->before[i]+250 && actual>=p->goal[i]-margin &&
            actual<=p->goal[i]+margin) good|=1u<<i;
    }
    p->passed=l->previousGood & good;
    l->previousGood=good;
    return KZ_OK;
}

KzError kz_serve(KzService service) {
    Link link = {.svc=service,.lastHeartbeat=service.clockMillis()};
    KzControl c = {.bus={&link,read_bus,write_bus,temperature,pause_control,service.hardware.appleSilicon}};
    uint64_t nextCheck=0, settle=0, lastApply=0;
    KzPolicy policy={0};
    while (alive(&link)) {
        struct pollfd poller={.fd=service.fd,.events=POLLIN};
        int ready=poll(&poller,1,200);
        if (ready<0 && errno==EINTR) continue;
        if (ready<0) { halt(&link,KZ_DISCONNECTED); break; }
        if (!alive(&link)) break;
        bool commandReady=ready && receive(&link);
        if (commandReady && link.command.action==KZ_PROBE) {
            link.probing=true;
            if (!reply(&link,KZ_STARTING,KZ_OK,0)) { halt(&link,KZ_DISCONNECTED); break; }
            KzError reason=begin_probe(&link,&c);
            if (link.stopping) break;
            if (reason) { halt(&link,reason); break; }
            nextCheck=service.clockMillis()+1000;
            if (!reply(&link,KZ_ACTIVE,KZ_OK,KZ_PROBE_SECONDS)) { halt(&link,KZ_DISCONNECTED); break; }
        } else if (commandReady && (link.command.action==KZ_ARM || link.command.action==KZ_TURBO)) {
            if (!reply(&link,KZ_STARTING,KZ_OK,0)) { halt(&link,KZ_DISCONNECTED); break; }
            link.armed=true;
            if (link.command.action==KZ_TURBO) link.plan.profile=KZ_MAXIMUM;
            else {
                link.plan=link.command.plan;
                link.signals=link.command.signals;
            }
            link.expires=service.clockMillis()+(uint64_t)link.command.seconds*1000;
        } else if (commandReady) {
            KzRequest req=link.command;
            uint64_t now=service.clockMillis();
            if (!reply(&link,KZ_STARTING,KZ_OK,0)) { halt(&link,KZ_DISCONNECTED); break; }
            bool rearm=!c.active;
            if (c.active) {
                // A second click can legitimately arrive just after confirmation.
                // Pace the write, still honouring cancellation and the deadline.
                if (now-lastApply<300 &&
                    !pause_control(&link,(unsigned)(300-(now-lastApply)),false)) break;
                KzError previous=kz_check(&c,true);
                rearm=previous==KZ_OK;
                // Changing the goal repeatedly must not hide a stopped fan.
                if (previous && (previous!=KZ_STALLED || service.clockMillis()>=settle)) {
                    halt(&link,previous); break;
                }
            }
            KzError reason=kz_set(&c,req.rpm,(int)req.count);
            if (link.stopping) break;
            if (reason) { halt(&link,reason); break; }
            lastApply=service.clockMillis();
            link.expires=lastApply+(uint64_t)req.seconds*1000;
            if (rearm) settle=lastApply+KZ_SETTLE_MS;
            nextCheck=lastApply+1000;
            if (!reply(&link,KZ_ACTIVE,KZ_OK,req.seconds)) { halt(&link,KZ_DISCONNECTED); break; }
        }
        if (!alive(&link)) break;
        uint64_t now=service.clockMillis();
        if ((link.armed || c.active) && now>=nextCheck) {
            KzError reason=link.probing ? sample_probe(&link,&c) :
                link.armed ? sample_policy(&link,&c,&policy,&settle) : kz_check(&c,now>=settle);
            if (!alive(&link)) break;
            if (reason) { halt(&link,reason); break; }
            if (link.probing && link.probe.passed==((1u<<link.probe.count)-1u)) {
                halt(&link,KZ_OK); break;
            }
            now=service.clockMillis();
            nextCheck=now+1000;
            if (!reply(&link,c.active?KZ_ACTIVE:KZ_ARMED,KZ_OK,(uint32_t)((link.expires-now+999)/1000))) {
                halt(&link,KZ_DISCONNECTED); break;
            }
        }
    }

    reply(&link,KZ_ENDING,link.reason,0);
    for (unsigned tries=0; kz_claimed(&c) && tries<5; ++tries) {
        if (kz_restore(&c)) break;
        pause_control(&link,200,true);
    }
    if (kz_claimed(&c)) link.reason=KZ_RESTORE;
    else if (link.reason==KZ_RESTORE) link.reason=KZ_WRITE;
    if (link.probe.count && !kz_claimed(&c)) link.probe.restored=1;
    reply(&link,KZ_ENDED,link.reason,0);
    return link.reason;
}
