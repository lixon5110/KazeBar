// Test the production socket service without accelerating its clock. Only
// Fake.h handles device I/O. Each case runs in a separate ordinary process.
#define _POSIX_C_SOURCE 200809L
#include "Fake.h"
#include "Session.h"
#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum Scenario { GRANT, HEARTBEAT_LOST, TURBO, PROBE_OK, PROBE_STUCK, HOT_RISE, RULE_TAIL, COUNT };
static const char *const labels[COUNT]={"grant","disconnect","turbo","probe","stuck","hot-rise","app-tail"};
static KzService service;
static KzError result;

static uint64_t millis(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000+(uint64_t)t.tv_nsec/1000000;
}

static uint64_t heatStart;
static KzIO rising(void *ctx,uint32_t key,KzValue *v) {
    if (key!=TEMP_KEY) return read_fake(ctx,key,v);
    uint64_t elapsed=millis()-heatStart;
    *v=real(elapsed<4000?50:elapsed<40000?91:elapsed<80000?95:72);
    return KZ_FOUND;
}

static bool delay(void *ctx,unsigned ms,bool restoring) {
    struct timespec remaining={ms/1000,(long)(ms%1000)*1000000L};
    while (ms && nanosleep(&remaining,&remaining)<0) CHECK(errno==EINTR);
    return pause_fake(ctx,ms,restoring);
}

static void *guard(void *arg) {
    (void)arg;
    result=kz_serve(service);
    close(service.fd);
    return NULL;
}

int main(int argc,char **argv) {
    CHECK(argc==4);
    int arm=atoi(argv[1]),n=atoi(argv[2]),mode=atoi(argv[3]);
    CHECK((arm==0 || arm==1) && n>=1 && n<=2 && mode>=0 && mode<COUNT);
    signal(SIGPIPE,SIG_IGN);
    int sock[2];
    CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,sock));
    volatile sig_atomic_t cancel=0;
    Fake hw;
    KzControl c=fake_open(&hw,arm,n);
    hw.mirror=mode!=PROBE_STUCK;
    c.bus.delay=delay;
    if (mode==RULE_TAIL) put(&hw,TEMP_KEY,real(82));
    if (mode==HOT_RISE) {
        c.bus.read=rising;
        heatStart=millis();
    }
    service=(KzService){sock[1],c.bus,millis,&cancel};
    pthread_t worker;
    CHECK(!pthread_create(&worker,NULL,guard,NULL));

    KzRequest begin={.protocol=KZ_PROTOCOL,.action=KZ_APPLY,.serial=1,
                     .count=(uint32_t)n,.rpm={2300,2700},.seconds=300};
    KzError reason=KZ_EXPIRED;
    uint64_t due=300000;
    if (mode==RULE_TAIL) {
        begin=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_ARM,.serial=1,.seconds=300,
            .signals.app=KZ_MAXIMUM,.plan={.profile=KZ_BALANCED,.cooldown=30,.curve=kz_default_curve()}};
    } else if (mode==HEARTBEAT_LOST) {
        reason=KZ_DISCONNECTED;
        due=KZ_DEADMAN_MS;
    } else if (mode==TURBO) {
        begin=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.serial=1,.seconds=60};
        due=60000;
    } else if (mode==PROBE_OK || mode==PROBE_STUCK) {
        begin=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_PROBE,.serial=1};
        due=mode==PROBE_OK ? 2000 : KZ_PROBE_SECONDS*1000;
        reason=mode==PROBE_OK ? KZ_OK : KZ_STALLED;
    }
    uint64_t start=millis(),last=start,ending=0,finished=0,boost=0,resumed=0;
    CHECK(kz_send(sock[0],&begin,sizeof(begin)));
    KzReply r;
    size_t got=0;
    int packets=0,pings=0,maximum=0,manual=0;
    bool updated=false;
    uint64_t tail=0,released=0;
    bool relaunched=false,system=false,finalRun=false;
    while (!finished) {
        uint64_t t=millis();
        CHECK(t-start<due+8000);
        if (!ending && mode==GRANT && t>=start+2000 && !boost) {
            KzRequest req={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.serial=2,.seconds=60};
            CHECK(kz_send(sock[0],&req,sizeof(req)));
            boost=t;
        }
        // Switching to a longer duration must not extend an existing grant.
        if (!ending && (mode==GRANT || mode==HOT_RISE) && begin.serial==1 && t>start+95000) {
            begin.serial=3;
            begin.seconds=1800;
            begin.rpm[0]=3000;
            CHECK(kz_send(sock[0],&begin,sizeof(begin)));
        }
        if (!ending && mode!=HEARTBEAT_LOST && t-last>=900) {
            KzRequest ping={.protocol=KZ_PROTOCOL,.action=KZ_PING};
            if (mode==RULE_TAIL) {
                // Exit at 82 C, relaunch, then choose an explicit system
                // rule before relaunching for the end of the grant.
                uint64_t age=t-start;
                ping.signals.app=age<5000?KZ_MAXIMUM:age<50000?KZ_NONE:
                    age<60000?KZ_MAXIMUM:age<90000?KZ_SYSTEM:KZ_MAXIMUM;
            }
            CHECK(kz_send(sock[0],&ping,sizeof(ping)));
            last=t;
            pings++;
        }
        struct pollfd fd={.fd=sock[0],.events=POLLIN};
        int ready=poll(&fd,1,40);
        if (ready<0 && errno==EINTR) continue;
        CHECK(ready>=0);
        if (!ready) continue;
        int rc=kz_receive(sock[0],&r,sizeof(r),&got);
        CHECK(rc>=0);
        if (!rc) continue;
        CHECK(r.protocol==KZ_PROTOCOL);
        packets++;
        t=millis();
        if (r.state==KZ_ACTIVE) {
            CHECK(!ending);
            if (mode==RULE_TAIL) {
                CHECK(r.decision.percent==100 && r.goals[0]==(arm?6100:6000));
                if (n==2) CHECK(r.goals[1]==(arm?6101:6001));
                if (r.decision.delayLeft) {
                    CHECK(!released && r.decision.trigger==KZ_COOLDOWN && r.decision.delayLeft<=30);
                    if (!tail) { CHECK(r.decision.delayLeft==30); tail=t; }
                } else {
                    CHECK(r.decision.trigger==KZ_APPLICATION);
                    if (released && !system) relaunched=true;
                    if (system) finalRun=true;
                }
                continue;
            }
            if (mode!=GRANT && mode!=TURBO && mode!=HOT_RISE) continue;
            if (mode==HOT_RISE && t>start+6000 && r.serial==1)
                CHECK(r.goals[0]==(arm?6100:6000));
            if (r.boostLeft || mode==TURBO || (mode==HOT_RISE && r.goals[0]>3000)) {
                CHECK(r.goals[0]==(arm?6100:6000));
                if (n==2) CHECK(r.goals[1]==(arm?6101:6001));
                maximum++;
            } else {
                CHECK(r.goals[0]==(r.serial==3?3000:2300));
                if (n==2) CHECK(r.goals[1]==2700);
                if (r.serial==2 && !resumed) resumed=t;
                if (r.serial==3) {
                    CHECK(r.secondsLeft<=206);
                    updated=true;
                }
                manual++;
            }
        } else if (r.state==KZ_ARMED && mode==RULE_TAIL) {
            CHECK(!r.goals[0] && !r.goals[1] && !r.decision.percent && !r.decision.delayLeft);
            if (!released) {
                CHECK(tail && t>=tail+31700 && t<tail+35000);
                released=t;
            }
            if (r.decision.profile==KZ_SYSTEM) {
                CHECK(relaunched);
                if (!system) CHECK(t>=start+60000 && t<start+66000);
                system=true;
            }
        } else if (r.state==KZ_ENDING) {
            CHECK(!ending && r.reason==(uint32_t)reason);
            ending=t;
        } else if (r.state==KZ_ENDED) {
            CHECK(ending && r.reason==(uint32_t)reason);
            if (mode==PROBE_OK || mode==PROBE_STUCK) {
                CHECK(r.probe.restored==1);
                CHECK(r.probe.passed==(mode==PROBE_OK ? (1u<<n)-1u : 0));
            }
            finished=t;
        } else CHECK(r.state==KZ_STARTING);
    }
    CHECK(!pthread_join(worker,NULL));
    close(sock[0]);
    CHECK(result==reason);
    CHECK(ending-start+2>=due && ending-start<due+3000);
    CHECK(finished-ending>=1750 && finished-ending<=4000);
    if (mode==GRANT)
        CHECK(updated && maximum>45 && manual>150 && resumed>=boost+59900 && resumed<boost+62000);
    if (mode==TURBO) CHECK(maximum>45);
    if (mode==RULE_TAIL) {
        CHECK(tail && released && relaunched && system && finalRun);
        printf("PASS app-only %s %d fan(s): 82 C full speed, 30 s tail + verified release=%" PRIu64
               "ms, relaunch and explicit system rule\n",arm?"Apple":"Intel",n,released-tail);
    }
    if (mode==HOT_RISE) CHECK(updated && maximum>70 && manual>150);
    if (arm) CHECK(!look(&hw,KZ_TEST)->bytes[0]);
    else CHECK(!look(&hw,KZ_MASK)->bytes[1]);
    for (int i=0;i<n;i++) CHECK(!look(&hw,kz_fan_key(i,arm?'m':'M','d'))->bytes[0]);
    printf("PASS real time %s %d fan(s) %s end=%s stop=%" PRIu64 "ms verified=%" PRIu64
           "ms nested=%" PRIu64 "ms replies=%d pings=%d\n",
           arm?"Apple":"Intel",n,labels[mode],kz_error_key(result),ending-start,
           finished-ending,resumed?resumed-boost:0,packets,pings);
    return 0;
}
