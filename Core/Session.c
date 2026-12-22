#include "Session.h"
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>

_Static_assert(sizeof(KzRequest) == 56 && sizeof(KzReply) == 16, "unexpected local protocol ABI");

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
    bool stopping;
} Link;

static bool reply(Link *l, KzState state, KzError reason, uint32_t seconds) {
    KzReply rep = {KZ_PROTOCOL,state,reason,seconds};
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
    if (l->expires && now >= l->expires) return halt(l,KZ_EXPIRED);
    return !l->stopping;
}

static int receive(Link *l) {
    int n = kz_receive(l->svc.fd,&l->command,sizeof(l->command),&l->received);
    if (n<0) halt(l,KZ_DISCONNECTED);
    if (n!=1) return 0;
    if (l->command.protocol != KZ_PROTOCOL) return halt(l,KZ_INVALID);
    if (l->command.action == KZ_STOP) return halt(l,KZ_OK);
    l->lastHeartbeat = l->svc.clockMillis();
    if (l->command.action == KZ_PING) return 0;
    if (l->command.action != KZ_APPLY || !kz_duration_ok(l->command.seconds) ||
        !l->command.count || l->command.count>KZ_MAX_FANS) return halt(l,KZ_INVALID);
    return 1;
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

KzError kz_serve(KzService service) {
    Link link = {.svc=service,.lastHeartbeat=service.clockMillis()};
    KzControl c = {.bus={&link,read_bus,write_bus,temperature,pause_control,service.hardware.appleSilicon}};
    uint64_t nextCheck=0, settle=0, lastApply=0;
    while (alive(&link)) {
        struct pollfd poller={.fd=service.fd,.events=POLLIN};
        int ready=poll(&poller,1,200);
        if (ready<0 && errno==EINTR) continue;
        if (ready<0) { halt(&link,KZ_DISCONNECTED); break; }
        if (!alive(&link)) break;
        if (ready && receive(&link)) {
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
        if (c.active && now>=nextCheck) {
            KzError reason=kz_check(&c,now>=settle);
            if (reason) { halt(&link,reason); break; }
            nextCheck=now+1000;
            if (!reply(&link,KZ_ACTIVE,KZ_OK,(uint32_t)((link.expires-now+999)/1000))) {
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
    reply(&link,KZ_ENDED,link.reason,0);
    return link.reason;
}
