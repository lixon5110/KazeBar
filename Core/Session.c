#include "Session.h"
#include "Policy.h"
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>

_Static_assert(sizeof(KzRequest) == 224 && sizeof(KzReply) == 252, "unexpected local protocol ABI");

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

bool kz_announce(int fd, KzError reason) {
    KzReply first={.protocol=KZ_PROTOCOL,.state=reason==KZ_OK?KZ_READY:KZ_ENDED,.reason=reason};
    return kz_send(fd,&first,sizeof(first));
}

typedef struct {
    KzService svc;
    uint64_t lastHeartbeat, expires, boostEnd;
    KzRequest command, queued, base;
    KzControl *control;
    uint32_t serial;
    bool pending;
    size_t received;
    KzError reason;
    bool stopping, armed, probing, hotManual;
    KzPlan plan;
    KzSignals signals;
    KzDecision decision;
    KzProbe probe;
    uint32_t previousGood;
} Link;

static bool reply(Link *l, KzState state, KzError reason, uint32_t seconds) {
    KzReply rep = {.protocol=KZ_PROTOCOL,.state=state,.reason=reason,.secondsLeft=seconds,
                   .decision=l->decision,.probe=l->probe};
    rep.serial=l->serial;
    if (l->control->active) memcpy(rep.goals,l->control->goals,sizeof(rep.goals));
    uint64_t now=l->svc.clockMillis();
    if (l->boostEnd>now) rep.boostLeft=(uint32_t)((l->boostEnd-now+999)/1000);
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

static int receive(Link *l,bool *consumed) {
    int n = kz_receive(l->svc.fd,&l->command,sizeof(l->command),&l->received);
    if (consumed) *consumed=n==1;
    if (n<0) halt(l,KZ_DISCONNECTED);
    if (n!=1) return 0;
    if (l->command.protocol != KZ_PROTOCOL) return halt(l,KZ_INVALID);
    if (l->command.action == KZ_STOP) return halt(l,l->probing?KZ_CANCELLED:KZ_OK);
    l->lastHeartbeat = l->svc.clockMillis();
    switch (l->command.action) {
        case KZ_PING:
            if (!kz_signals_valid(l->command.signals)) return halt(l,KZ_INVALID);
            // A ping following a queued switch already describes the new
            // mode. Do not discard it or apply it to the previous plan.
            if (l->pending) l->queued.signals=l->command.signals;
            else if (l->armed) l->signals=l->command.signals;
            return 0;
        case KZ_ARM:
            if (l->probing || !kz_duration_ok(l->command.seconds) ||
                !kz_plan_valid(&l->command.plan) || !kz_signals_valid(l->command.signals))
                return halt(l,KZ_INVALID);
            return 1;
        case KZ_TURBO:
            if (l->probing || l->base.action==KZ_TURBO || l->boostEnd ||
                !kz_signals_valid(l->command.signals) || !kz_turbo_duration_ok(l->command.seconds)) return halt(l,KZ_INVALID);
            return 1;
        case KZ_RESUME:
            // Allow a button press that crosses the automatic end of a boost.
            if (l->probing || !l->expires || l->base.action==KZ_TURBO || l->command.seconds ||
                !kz_signals_valid(l->command.signals))
                return halt(l,KZ_INVALID);
            return 1;
        case KZ_PROBE:
            if (l->expires || l->command.seconds || l->command.count) return halt(l,KZ_INVALID);
            return 1;
        case KZ_APPLY:
            if (l->probing || l->command.hotEdit>1 || !kz_duration_ok(l->command.seconds) ||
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


static int temperature(void *ctx) {
    KzBus *b=&((Link*)ctx)->svc.hardware;
    return b->thermal(b->ctx);
}

static bool pause_control(void *ctx,unsigned ms,bool restoring) {
    Link *l=ctx;
    KzBus *b=&l->svc.hardware;
    if (!b->delay(b->ctx,ms,restoring)) return false;
    if (restoring) return true;
    // Stop can be behind several heartbeats when firmware returns late.
    // Drain buffered packets before writing and keep one pending mode switch.
    // Never let a partial frame or an endless sender stall recovery.
    for (int i=0;i<32;i++) {
        if (!alive(l)) return false;
        bool consumed;
        if (receive(l,&consumed)) {
            if (l->pending) return halt(l,KZ_INVALID);
            l->queued=l->command;
            l->pending=true;
        }
        if (l->stopping) return false;
        if (consumed) continue;
        if (!l->received) return alive(l);
        struct pollfd frame={.fd=l->svc.fd,.events=POLLIN};
        int ready=poll(&frame,1,50);
        if (ready==0 || (ready<0 && errno!=EINTR)) return halt(l,KZ_DISCONNECTED);
    }
    return halt(l,KZ_INVALID);
}

static bool write_bus(void *ctx,uint32_t key,const KzValue *value) {
    Link *l=ctx;
    KzBus *b=&l->svc.hardware;
    // Even a read can block across a stop or the hard deadline. Check at
    // the very last boundary. A revoked session must still undo its writes.
    if (!l->control->restoring && !pause_control(l,0,false)) return false;
    return b->write(b->ctx,key,value);
}

static KzError sample_policy(Link *link, KzControl *control, KzPolicy *policy, uint64_t *settle) {
    KzSnapshot sample;
    KzError previous=control->active ? kz_check_sample(control,true,&sample) : kz_preflight(control);
    uint64_t now=link->svc.clockMillis();
    if (previous && (previous!=KZ_STALLED || now>=*settle)) return previous;
    if (!control->active) sample=control->initial;
    // A temporary override changes only the output. Keep tracking the
    // underlying load, app exits and cooldown on the original timeline.
    KzDecision base=link->armed ?
        kz_policy_thermal(policy,&link->plan,link->signals,sample.hottest,sample.thermal==2,now) :
        (KzDecision){0};
    link->decision=link->boostEnd ? (KzDecision){.profile=KZ_MAXIMUM,.percent=100} : base;
    int percent=(int)link->decision.percent;
    if (!percent) {
        if (!control->active) return KZ_OK;
        if (!reply(link,KZ_STARTING,KZ_OK,0)) return KZ_DISCONNECTED;
        // The rule remains armed. Keep watching the same hardware even
        // after returning the fans to macOS between two app launches.
        uint64_t watched=control->watchedSensors;
        if (!kz_restore(control)) return KZ_RESTORE;
        control->watchedSensors=watched;
        return KZ_OK;
    }
    const KzSnapshot *system=&control->initial;
    int rpm[KZ_MAX_FANS]={0};
    kz_policy_goals(system,percent,rpm);
    for (int i=0;i<system->count;i++) {
        rpm[i]=kz_avoid(&system->fans[i],rpm[i],control->bands[i]);
        // A rising heat load cannot wait for the old speed to settle.
        // While behind, permit increases only, keeping the original deadline.
        if (previous==KZ_STALLED && rpm[i]<control->goals[i]) rpm[i]=control->goals[i];
    }
    if (control->active && memcmp(rpm,control->goals,(size_t)system->count*sizeof(*rpm))==0) return KZ_OK;
    if (!reply(link,KZ_STARTING,KZ_OK,0)) return KZ_DISCONNECTED;
    KzError result=kz_set(control,rpm,system->count);
    if (!result && control->cooling!=KZ_NORMAL) link->decision.percent=100;
    if (!result && !previous) *settle=link->svc.clockMillis()+KZ_SETTLE_MS;
    return result;
}

// Test only a modest upward step. Firmware target readback is checked by
// kz_set/kz_check. A pass additionally requires two actual tachometer samples.
static KzError begin_probe(Link *l, KzControl *c) {
    KzError status=kz_start_probe(c);
    if (status) return status;
    l->probe.count=(uint32_t)c->initial.count;
    for (int i=0;i<c->initial.count;i++) {
        l->probe.goal[i]=c->goals[i];
        l->probe.before[i]=c->initial.fans[i].rpm;
        l->probe.previous[i]=-1;
        l->probe.measured[i]=-1;
    }
    l->expires=l->svc.clockMillis()+KZ_PROBE_SECONDS*1000u;
    return KZ_OK;
}

static KzError sample_probe(Link *l, KzControl *c) {
    KzSnapshot sample;
    KzError status=kz_check_sample(c,false,&sample);
    if (status) return status;
    KzProbe *p=&l->probe;
    uint32_t good=0;
    for (int i=0;i<sample.count;i++) {
        int actual=sample.fans[i].rpm;
        p->previous[i]=p->measured[i];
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

// The helper owns both deadlines. A new command can change the targets or
// mode, never extend the original grant. A nested boost keeps the original
// command so that it can be resumed even while the panel is closed.
static void select_mode(Link *l,KzRequest req,KzPolicy *policy,uint64_t now) {
    l->serial=req.serial;
    if (req.action==KZ_RESUME) {
        if (l->armed) l->signals=req.signals;
        l->boostEnd=0;
    } else if (req.action==KZ_TURBO && l->expires) {
        if (l->armed) l->signals=req.signals;
        uint64_t end=now+(uint64_t)req.seconds*1000;
        l->boostEnd=end<l->expires?end:l->expires;
    } else {
        if (!l->expires) l->expires=now+(uint64_t)req.seconds*1000;
        l->base=req;
        l->boostEnd=0;
        l->armed=req.action!=KZ_APPLY;
        l->plan=req.action==KZ_ARM ? req.plan : (KzPlan){.profile=KZ_MAXIMUM};
        l->signals=req.action==KZ_ARM ? req.signals : (KzSignals){0};
        memcpy(l->control->bands,l->plan.bands,sizeof(l->control->bands));
        *policy=(KzPolicy){0};
    }
    l->decision=(KzDecision){0};
}

static KzError apply_manual(Link *l,KzControl *c,uint64_t *settle,uint64_t *lastApply) {
    uint64_t now=l->svc.clockMillis();
    bool rearm=!c->active;
    KzCooling observed=KZ_NORMAL;
    bool allowHotEdit=l->base.hotEdit;
    if (c->active) {
        if (*lastApply && now-*lastApply<300 &&
            !pause_control(l,(unsigned)(300-(now-*lastApply)),false)) return KZ_CANCELLED;
        KzSnapshot sample;
        KzError previous=kz_check_sample(c,true,&sample);
        rearm=previous==KZ_OK;
        if (previous && (previous!=KZ_STALLED || l->svc.clockMillis()>=*settle)) return previous;
        observed=kz_cooling(sample.hottest,sample.thermal);
        allowHotEdit=allowHotEdit && l->hotManual && observed!=KZ_NORMAL;
    }
    KzError reason=kz_set_manual(c,l->base.rpm,(int)l->base.count,observed,allowHotEdit);
    if (!reason) {
        l->hotManual=c->cooling!=KZ_NORMAL;
        memcpy(l->base.rpm,c->goals,sizeof(l->base.rpm));
        *lastApply=l->svc.clockMillis();
        if (rearm) *settle=*lastApply+KZ_SETTLE_MS;
    }
    return reason;
}

// Preserve an explicit upward target chosen while hot. A low target chosen
// while cool must never keep a heating machine at that speed. Escalating
// neither extends the session nor resets a pending stall deadline.
static KzError sample_manual(Link *l,KzControl *c,uint64_t *settle) {
    KzSnapshot sample;
    KzError previous=kz_check_sample(c,true,&sample);
    if (previous && (previous!=KZ_STALLED || l->svc.clockMillis()>=*settle)) return previous;
    KzCooling cooling=kz_cooling(sample.hottest,sample.thermal);
    bool full=cooling==KZ_FULL_ONLY || (cooling==KZ_RAISE_ONLY && !l->hotManual);
    l->hotManual=cooling!=KZ_NORMAL;
    if (!full) return KZ_OK;
    int goals[KZ_MAX_FANS]={0};
    bool change=false;
    for (int i=0;i<sample.count;i++) {
        goals[i]=sample.fans[i].maximum;
        if (goals[i]!=c->goals[i]) change=true;
    }
    if (!change) return KZ_OK;
    if (!reply(l,KZ_STARTING,KZ_OK,0)) return KZ_DISCONNECTED;
    KzError err=kz_set(c,goals,sample.count);
    if (!err) {
        memcpy(l->base.rpm,c->goals,sizeof(l->base.rpm));
        if (!previous) *settle=l->svc.clockMillis()+KZ_SETTLE_MS;
    }
    return err;
}

KzError kz_serve(KzService service) {
    Link link = {.svc=service,.lastHeartbeat=service.clockMillis()};
    KzControl c = {.bus={&link,read_bus,write_bus,temperature,pause_control,service.hardware.appleSilicon}};
    if (!service.hardware.write) c.bus.write=NULL;
    link.control=&c;
    uint64_t nextCheck=0, settle=0, lastApply=0;
    KzPolicy policy={0};
    while (alive(&link)) {
        struct pollfd poller={.fd=service.fd,.events=POLLIN};
        int ready=link.pending ? 0 : poll(&poller,1,200);
        if (ready<0 && errno==EINTR) continue;
        if (ready<0) { halt(&link,KZ_DISCONNECTED); break; }
        if (!alive(&link)) break;
        bool commandReady=link.pending || (ready && receive(&link,NULL));
        if (link.stopping) break;
        KzRequest req=link.pending ? link.queued : link.command;
        link.pending=false;
        uint64_t now=service.clockMillis();
        bool resume=link.boostEnd && now>=link.boostEnd;
        if (commandReady && req.action==KZ_PROBE) {
            link.probing=true;
            link.serial=req.serial;
            if (!reply(&link,KZ_STARTING,KZ_OK,0)) { halt(&link,KZ_DISCONNECTED); break; }
            KzError reason=begin_probe(&link,&c);
            if (link.stopping) break;
            if (reason) { halt(&link,reason); break; }
            nextCheck=service.clockMillis()+1000;
            if (!reply(&link,KZ_ACTIVE,KZ_OK,KZ_PROBE_SECONDS)) { halt(&link,KZ_DISCONNECTED); break; }
        } else if (commandReady || resume) {
            if (!commandReady) req=(KzRequest){.serial=link.serial,.action=KZ_RESUME,.signals=link.signals};
            select_mode(&link,req,&policy,now);
            c.intent=(link.armed || link.boostEnd) ? KZ_SMART_CONTROL : KZ_MANUAL_CONTROL;
            if (!reply(&link,KZ_STARTING,KZ_OK,0)) { halt(&link,KZ_DISCONNECTED); break; }
            if (c.intent==KZ_MANUAL_CONTROL) {
                KzError reason=apply_manual(&link,&c,&settle,&lastApply);
                if (link.stopping) break;
                if (reason) { halt(&link,reason); break; }
            } else link.hotManual=false;
            nextCheck=0;
        }
        if (!alive(&link)) break;
        now=service.clockMillis();
        if ((link.armed || c.active) && now>=nextCheck) {
            KzError reason=link.probing ? sample_probe(&link,&c) :
                (link.armed || link.boostEnd) ? sample_policy(&link,&c,&policy,&settle) : sample_manual(&link,&c,&settle);
            if (!alive(&link)) break;
            if (reason) { halt(&link,reason); break; }
            if (link.probing && link.probe.passed==((1u<<link.probe.count)-1u)) {
                halt(&link,KZ_OK); break;
            }
            now=service.clockMillis();
            if (now>=link.expires) { halt(&link,link.probing?KZ_STALLED:KZ_EXPIRED); break; }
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
