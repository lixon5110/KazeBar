#include "Fake.h"
#include "Session.h"
#include "Policy.h"
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <unistd.h>

static _Atomic uint64_t now;
static _Atomic int sensor, secondary, stuckFan, pressure;
// Inject one hot read during a manual edit, then return to the base temperature.
static _Atomic int heatAt, hotSample;
static int read_pressure(void *ctx) {
    (void)ctx;
    return atomic_load(&pressure);
}
// Simulate a blocked controller call returning after the heartbeat deadline
// or immediately after the user has cancelled in the GUI.
static _Atomic int delayedCount, lateTargets;
// Published to the worker by the atomic store to delayedCount.
static struct {
    int fd;
    size_t bytes;
    KzRequest commands[32];
} delayed;
static _Atomic int reported[2];
static _Atomic bool blockRelease, nearMax;
static bool write_control(void *ctx,uint32_t key,const KzValue *value) {
    if (atomic_load(&delayedCount)==-1 && (key&65535)==('T'<<8|'g'))
        atomic_fetch_add(&lateTargets,1);
    if (atomic_load(&blockRelease) && (key==KZ_MASK || (key & 255)=='d')) return false;
    return write_fake(ctx,key,value);
}
static uint64_t clock_millis(void) { return atomic_load(&now); }
static KzIO read_temperature(void *ctx,uint32_t key,KzValue *value) {
    if (key==KZ_FNUM && atomic_load(&delayedCount)>0 && atomic_fetch_sub(&delayedCount,1)==1) {
        if (delayed.fd<0) atomic_fetch_add(&now,KZ_DEADMAN_MS);
        else if (!delayed.bytes) CHECK(!shutdown(delayed.fd,SHUT_WR));
        else CHECK(kz_send(delayed.fd,delayed.commands,delayed.bytes));
        atomic_store(&delayedCount,-1);
    }
    for (int fan=0;fan<2;fan++) {
        if (key==kz_fan_key(fan,'A','c') && atomic_load(&reported[fan])>=0) {
            *value=real((float)atomic_load(&reported[fan]));return KZ_FOUND;
        }
    }
    if (atomic_load(&nearMax) && key==kz_fan_key(0,'A','c')) {
        *value=real(5900); return KZ_FOUND;
    }
    if (key==kz_fan_key(atomic_load(&stuckFan),'A','c')) {
        *value=real(1400); return KZ_FOUND;
    }
    if (key==KZ_KEY('T','C','0','D')) {
        int cooler=atomic_load(&secondary);
        if (!cooler) return KZ_ABSENT;
        *value=real((float)cooler);
        return KZ_FOUND;
    }
    if (key!=TEMP_KEY) return read_fake(ctx,key,value);
    int temp=atomic_load(&sensor);
    if (atomic_load(&heatAt)>0 && atomic_fetch_sub(&heatAt,1)==1) temp=atomic_load(&hotSample);
    if (!temp) return KZ_ABSENT;
    *value=real((float)temp);
    return KZ_FOUND;
}
typedef struct {
    int client, worker;
    volatile sig_atomic_t stop;
    pthread_t thread;
    Fake fake;
    KzService service;
    KzError result;
} Harness;

static void *serve(void *arg) {
    Harness *h=arg;
    h->result = kz_serve(h->service);
    close(h->worker);
    return NULL;
}

static void start_bus(Harness *h, bool arm, int n, bool mirror, bool writable) {
    *h=(Harness){0};
    int sockets[2];
    CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,sockets));
    h->client=sockets[0];
    h->worker=sockets[1];
    KzControl c=fake_open(&h->fake,arm,n);
    h->fake.mirror=mirror;
    h->service=(KzService){h->worker,c.bus,clock_millis,&h->stop};
    atomic_store(&now,10000);
    atomic_store(&delayedCount,0); atomic_store(&lateTargets,0); delayed.fd=-1;delayed.bytes=0;
    atomic_store(&sensor,48); atomic_store(&secondary,0);
    atomic_store(&heatAt,0);
    atomic_store(&stuckFan,-1);
    atomic_store(&reported[0],-1); atomic_store(&reported[1],-1);
    atomic_store(&nearMax,false); atomic_store(&blockRelease,false);
    atomic_store(&pressure,0);
    h->service.hardware.thermal=read_pressure;
    h->service.hardware.read=read_temperature;
    h->service.hardware.write=writable?write_control:NULL;
    CHECK(!pthread_create(&h->thread,NULL,serve,h));
}

static void start(Harness *h,bool arm,int n,bool mirror) {
    start_bus(h,arm,n,mirror,true);
}

static void finished(Harness *h,KzError why) {
    CHECK(!pthread_join(h->thread,NULL));
    if (h->client>=0) close(h->client);
    CHECK(h->result==why);
    for (int i=0;i<h->fake.count;i++) {
        Entry entry=h->fake.keys[i];
        if ((entry.key & 255)=='d' || entry.key==KZ_TEST)
            CHECK(!entry.value.bytes[0]);
        if (entry.key==KZ_MASK) CHECK(!entry.value.bytes[0] && !entry.value.bytes[1]);
    }
}

static KzReply expect(Harness *h,KzState state) {
    KzReply r={0};
    size_t have=0;
    for (;;) {
        struct pollfd fd={.fd=h->client,.events=POLLIN};
        CHECK(poll(&fd,1,2500)>0);
        int rc=kz_receive(h->client,&r,sizeof(r),&have);
        CHECK(rc>=0);
        if (rc==1) break;
    }
    if (r.state!=(uint32_t)state)
        fprintf(stderr,"expected state %u, received %u (serial=%u, reason=%u)\n",
                (unsigned)state,r.state,r.serial,r.reason);
    CHECK(r.protocol==KZ_PROTOCOL && r.state==(uint32_t)state);
    return r;
}

static KzRequest make_request(int n) {
    return (KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_APPLY,.count=(uint32_t)n,
                       .seconds=300,.rpm={2500,4100}};
}

static void apply(Harness *h,int n) {
    KzRequest req=make_request(n);
    // A stream may split the command in the middle of a field.
    CHECK(kz_send(h->client,&req,3));
    CHECK(kz_send(h->client,(char*)&req+3,sizeof(req)-3));
    expect(h,KZ_STARTING);
    CHECK(expect(h,KZ_ACTIVE).secondsLeft==300);
}

static void action(Harness *h,KzAction a) {
    KzRequest req={.protocol=KZ_PROTOCOL,.action=a};
    CHECK(kz_send(h->client,&req,sizeof(req)));
}

static void reach_deadline(Harness *h,unsigned millis,bool late) {
    atomic_fetch_add(&now,millis);
    if (late) {
        // Guarantee the guard has acted on the deadline before the GUI
        // attempts to send. Keep the final replies buffered for end().
        struct pollfd response={.fd=h->client,.events=POLLIN};
        CHECK(poll(&response,1,2500)>0);
        CHECK(!shutdown(h->client,SHUT_WR) || errno==ENOTCONN);
    }
    // The guard owns this timer and may already have closed before we wake
    // poll(). In both orders, callers still require ENDING, ENDED and the
    // exact reason, verified automatic mode and a successful thread join.
    KzRequest ping={.protocol=KZ_PROTOCOL,.action=KZ_PING};
    bool delivered=kz_send(h->client,&ping,sizeof(ping));
    if (!delivered) CHECK(errno==EPIPE || errno==ENOTCONN || errno==ECONNRESET);
    if (late) CHECK(!delivered);
}

static void end(Harness *h,KzError why) {
    expect(h,KZ_ENDING);
    CHECK(expect(h,KZ_ENDED).reason==(uint32_t)why);
    finished(h,why);
}

static void policy_ping(Harness *h, int degrees, bool boost) {
    atomic_store(&sensor,degrees);
    atomic_fetch_add(&now,1200);
    KzRequest request={.protocol=KZ_PROTOCOL,.action=KZ_PING,.signals.app=boost?KZ_MAXIMUM:KZ_NONE};
    CHECK(kz_send(h->client,&request,sizeof(request)));
}

static void run_policy(Harness *h,bool arm,int n,bool curve) {
    start(h,arm,n,true);
    KzRequest request={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.plan={.flags=curve?KZ_CURVE:0,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    CHECK(kz_send(h->client,&request,sizeof(request)));
    expect(h,KZ_STARTING);
    CHECK(expect(h,KZ_ARMED).secondsLeft==300);
    policy_ping(h,56,!curve);
    expect(h,KZ_STARTING);
    CHECK(expect(h,KZ_ACTIVE).secondsLeft<300);
    if (curve) {
        policy_ping(h,53,false); // Below the start threshold, still above the return threshold.
        expect(h,KZ_ACTIVE);
        policy_ping(h,53,true);
        expect(h,KZ_STARTING);
        expect(h,KZ_ACTIVE);
    }
    policy_ping(h,50,false);
    expect(h,KZ_STARTING);
    expect(h,KZ_ARMED);
    policy_ping(h,50,true);
    expect(h,KZ_STARTING);
    expect(h,KZ_ACTIVE);
    policy_ping(h,85,true);
    CHECK(expect(h,KZ_ACTIVE).decision.percent==100);
    action(h,KZ_STOP);end(h,KZ_OK);
    for (int i=0;i<n;i++) {
        int peak=arm?6100+i:6000+i;
        CHECK(kz_decode_rpm(look(&h->fake,kz_fan_key(i,'A','c')))==peak);
    }
}

static int step(KzPolicy *p, bool curve, bool boost, int temp, uint64_t at) {
    KzPlan plan={.flags=curve?KZ_CURVE:0,.profile=KZ_BALANCED,.curve=kz_default_curve()};
    KzSignals signals={.app=boost?KZ_MAXIMUM:KZ_NONE};
    return (int)kz_policy_step(p,&plan,signals,temp,at).percent;
}
static void test_curve(void) {
    KzPolicy p={0};
    CHECK(step(&p,true,false,54,100)==0);
    CHECK(step(&p,true,false,55,200)==30);
    CHECK(step(&p,true,false,52,300)==30);
    CHECK(step(&p,true,false,78,400)==100);
    CHECK(step(&p,true,false,55,5300)==100);
    CHECK(step(&p,true,false,55,5400)==100);
    CHECK(step(&p,true,false,55,10300)==88);
    CHECK(step(&p,true,false,55,15300)==76);
    CHECK(step(&p,true,false,51,16000)==0);
    CHECK(step(&p,true,false,52,16100)==0);
    CHECK(step(&p,false,true,40,16200)==100);
    CHECK(step(&p,false,true,-1,16300)==0);
    KzSnapshot system={.count=2,.fans={
        {.rpm=3600,.minimum=1200,.maximum=6000,.target=3500},
        {.rpm=3000,.minimum=1300,.maximum=6450,.target=4050}
    }};
    int rpm[KZ_MAX_FANS];
    kz_policy_goals(&system,30,rpm);
    CHECK(rpm[0]==3600 && rpm[1]==4050);
    kz_policy_goals(&system,100,rpm);
    CHECK(rpm[0]==6000 && rpm[1]==6450);
}

static void advance(Harness *h) {
    atomic_fetch_add(&now,1100);
    action(h,KZ_PING);
}

static void start_probe(Harness *h) {
    action(h,KZ_PROBE);
    expect(h,KZ_STARTING);
}

static void probes(Harness *h, bool arm, int n) {
    start(h,arm,n,true);
    start_probe(h);
    KzReply rep=expect(h,KZ_ACTIVE);
    CHECK(rep.secondsLeft==15 && rep.probe.count==(unsigned)n && !rep.probe.restored);
    for (int i=0;i<n;i++) {
        CHECK(rep.probe.before[i]==(arm?0:1400));
        CHECK(rep.probe.goal[i]==(arm?1900:2100));
        CHECK(rep.probe.measured[i]==-1 && rep.probe.previous[i]==-1);
    }
    advance(h);
    rep=expect(h,KZ_ACTIVE);
    CHECK(!rep.probe.passed);
    advance(h);
    rep=expect(h,KZ_ENDING);
    CHECK(!rep.probe.restored);
    rep=expect(h,KZ_ENDED);
    CHECK(rep.reason==KZ_OK && rep.probe.passed==((1u<<n)-1) && rep.probe.restored);
    for (int i=0;i<n;i++) CHECK(rep.probe.measured[i]==rep.probe.goal[i] && rep.probe.previous[i]==rep.probe.goal[i]);
    finished(h,KZ_OK);

    start(h,arm,n,true);
    atomic_store(&stuckFan,n-1);
    start_probe(h);
    expect(h,KZ_ACTIVE);
    for (int i=1;i<=13;i++) {
        advance(h);
        rep=expect(h,KZ_ACTIVE);
        if (i>=2) CHECK(rep.probe.passed==(n==2?1u:0u));
    }
    reach_deadline(h,1100,false);
    expect(h,KZ_ENDING);
    rep=expect(h,KZ_ENDED);
    CHECK(rep.reason==KZ_STALLED && rep.probe.restored && rep.probe.passed==(n==2?1u:0u));
    CHECK(rep.probe.measured[n-1]==1400);
    finished(h,KZ_STALLED);

    start(h,arm,n,true);
    atomic_store(&nearMax,true);
    start_probe(h);
    end(h,KZ_HEADROOM); CHECK(!h->fake.writes);

    start(h,arm,n,true);
    atomic_store(&sensor,65);
    start_probe(h);
    end(h,KZ_HOT); CHECK(!h->fake.writes);

    start(h,arm,n,true);
    start_probe(h); expect(h,KZ_ACTIVE);
    atomic_store(&sensor,66); advance(h);
    end(h,KZ_HOT);

    start(h,arm,n,true);
    start_probe(h); expect(h,KZ_ACTIVE);
    atomic_store(&sensor,0); advance(h);
    end(h,KZ_SENSOR);

    start(h,arm,n,true);
    start_probe(h); expect(h,KZ_ACTIVE); action(h,KZ_STOP);
    end(h,KZ_CANCELLED);

    start(h,arm,n,true);
    start_probe(h); expect(h,KZ_ACTIVE); close(h->client); h->client=-1;
    finished(h,KZ_DISCONNECTED);

    start(h,arm,n,true);
    start_probe(h); expect(h,KZ_ACTIVE);
    action(h,KZ_PROBE); end(h,KZ_INVALID);

    start(h,arm,n,true);
    start_probe(h); expect(h,KZ_ACTIVE);
    atomic_store(&blockRelease,true);
    advance(h); expect(h,KZ_ACTIVE); advance(h);
    expect(h,KZ_ENDING); rep=expect(h,KZ_ENDED);
    CHECK(rep.reason==KZ_RESTORE && !rep.probe.restored);
    CHECK(!pthread_join(h->thread,NULL));
    close(h->client);
    CHECK(h->result==KZ_RESTORE && h->fake.delayTotal>=9000);
}

static void modes(Harness *h, bool arm, int n) {
    const unsigned seconds[]={60,180,300};
    for (unsigned k=0;k<3;++k) {
        start(h,arm,n,true);
        KzRequest turbo={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=seconds[k]};
        CHECK(kz_send(h->client,&turbo,sizeof(turbo)));
        expect(h,KZ_STARTING); expect(h,KZ_STARTING);
        KzReply r=expect(h,KZ_ACTIVE);
        CHECK(r.secondsLeft==seconds[k] && r.decision.percent==100);
        for (unsigned i=0;i<seconds[k]/4-1;i++) {
            atomic_fetch_add(&now,4000);
            action(h,KZ_PING);
            CHECK(expect(h,KZ_ACTIVE).secondsLeft==seconds[k]-4*(i+1));
        }
        reach_deadline(h,4000,k==0);
        end(h,KZ_EXPIRED);
        for (int i=0;i<n;i++)
            CHECK(kz_decode_rpm(look(&h->fake,kz_fan_key(i,'A','c')))==(arm?6100:6000)+i);
    }
    start(h,arm,n,true);
    KzRequest cmd={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=900};
    CHECK(kz_send(h->client,&cmd,sizeof(cmd))); end(h,KZ_INVALID); CHECK(!h->fake.writes);
    start(h,arm,n,true);
    cmd=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=900,
                    .plan={.flags=KZ_CURVE,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    cmd.plan.curve.temperature[1]=cmd.plan.curve.temperature[0];
    CHECK(kz_send(h->client,&cmd,sizeof(cmd))); end(h,KZ_INVALID); CHECK(!h->fake.writes);
    start(h,arm,n,true);
    cmd.plan.curve=kz_default_curve();
    cmd.plan.flags|=KZ_PREDICT;
    cmd.signals.gpu=92;
    cmd.signals.sampledAt=clock_millis();
    CHECK(kz_send(h->client,&cmd,sizeof(cmd)));
    expect(h,KZ_STARTING);expect(h,KZ_ARMED);
    cmd.action=KZ_PING;
    atomic_fetch_add(&now,1200);
    CHECK(kz_send(h->client,&cmd,sizeof(cmd)));
    CHECK(!expect(h,KZ_ARMED).decision.percent);
    atomic_fetch_add(&now,1200);
    cmd.signals.sampledAt=clock_millis();
    CHECK(kz_send(h->client,&cmd,sizeof(cmd)));
    expect(h,KZ_STARTING);
    CHECK(expect(h,KZ_ACTIVE).decision.trigger==KZ_LOAD);
    cmd=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_PING,.signals.app=KZ_SYSTEM};
    atomic_fetch_add(&now,1200);
    CHECK(kz_send(h->client,&cmd,sizeof(cmd)));
    expect(h,KZ_STARTING);
    CHECK(expect(h,KZ_ARMED).decision.profile==KZ_SYSTEM);
    cmd.signals=(KzSignals){.power=KZ_PERFORMANCE};
    atomic_fetch_add(&now,1200);
    CHECK(kz_send(h->client,&cmd,sizeof(cmd)));
    expect(h,KZ_STARTING);
    CHECK(expect(h,KZ_ACTIVE).decision.trigger==KZ_POWER);
    cmd.signals.cpu=101;
    CHECK(kz_send(h->client,&cmd,sizeof(cmd)));
    end(h,KZ_INVALID);
}

// Vary tachometer response latency and make a one-sample spike match
// the target. The guard must not pass until both actual fans settle.
static void ramp(Harness *h, bool arm, int n, int a, int b, int spike) {
    start(h,arm,n,false);
    int baseline=arm?0:1400,goal=arm?1900:2100;
    for (int j=0;j<n;j++) atomic_store(&reported[j],baseline);
    start_probe(h);
    KzReply r=expect(h,KZ_ACTIVE);
    CHECK(r.probe.count==(uint32_t)n);
    int step[2]={a,b};
    int firstPass=0;
    for (int f=0;f<n;f++) {
        int arrival=step[f];
        // With these 700/1900 RPM steps the 120 RPM tolerance applies.
        while (arrival>1 && baseline+(goal-baseline)*(arrival-1)/step[f]>=goal-120) --arrival;
        if (firstPass<arrival+1) firstPass=arrival+1;
    }
    for (int i=1;i<=13;i++) {
        for (int f=0;f<n;f++) {
            int seconds=step[f],t=(i<seconds?i:seconds);
            int actual=baseline+(goal-baseline)*t/seconds;
            if (i==spike && i+1<seconds && baseline+(goal-baseline)*(i+1)/seconds<goal-120) actual=goal;
            if (i>seconds) actual+=(i%2 ? 17 : -19);
            atomic_store(&reported[f],actual);
        }
        advance(h);
        if (i==firstPass) {
            expect(h,KZ_ENDING);
            r=expect(h,KZ_ENDED);
            CHECK(r.reason==KZ_OK && r.probe.restored && r.probe.passed==((1u<<n)-1));
            for (int f=0;f<n;f++) {
                CHECK(abs(r.probe.measured[f]-goal)<=120);
                CHECK(abs(r.probe.previous[f]-goal)<=120);
            }
            finished(h,KZ_OK);
            return;
        }
        r=expect(h,KZ_ACTIVE);
        CHECK(r.probe.passed!=((1u<<n)-1));
    }
    CHECK(false);
}

static KzReply change(Harness *h,KzRequest req,KzState expected) {
    CHECK(kz_send(h->client,&req,sizeof(req)));
    KzReply r=expect(h,KZ_STARTING);
    CHECK(r.serial==req.serial);
    do {
        size_t have=0;
        for (;;) {
            struct pollfd fd={.fd=h->client,.events=POLLIN};
            CHECK(poll(&fd,1,2500)>0);
            int rc=kz_receive(h->client,&r,sizeof(r),&have);
            CHECK(rc>=0);
            if (rc==1) break;
        }
        CHECK(r.serial==req.serial);
    } while (r.state==KZ_STARTING);
    CHECK(r.state==(uint32_t)expected);
    return r;
}

// Keep a cooler valid channel throughout. An app launch or switch to
// manual control must never use it as proof the hotter channel cooled down.
static void armed_loss(Harness *h,bool arm,int n,bool rearm,bool manual) {
    start(h,arm,n,true);
    atomic_store(&sensor,78);
    atomic_store(&secondary,44);
    KzRequest rule={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.serial=1,
        .plan={.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    change(h,rule,KZ_ARMED);
    if (rearm) {
        policy_ping(h,78,true);
        expect(h,KZ_STARTING);expect(h,KZ_ACTIVE);
        policy_ping(h,78,false);
        expect(h,KZ_STARTING);expect(h,KZ_ARMED);
    }
    atomic_store(&delayedCount,-1);
    atomic_store(&sensor,0);
    if (manual) {
        KzRequest req=make_request(n);
        CHECK(kz_send(h->client,&req,sizeof(req)));
        expect(h,KZ_STARTING);
    } else policy_ping(h,0,true);
    end(h,KZ_SENSOR);
    CHECK(!atomic_load(&lateTargets));
    if (!rearm) CHECK(!h->fake.writes);
}

static void live_signals(Harness *h,bool arm,int n) {
    KzRequest smart={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.serial=1,
        .signals.app=KZ_MAXIMUM,.plan={.cooldown=30,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    KzRequest boost={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=60,.serial=2,.signals.app=KZ_MAXIMUM};
    KzRequest resume={.protocol=KZ_PROTOCOL,.action=KZ_RESUME,.serial=3,.signals.app=KZ_SYSTEM};
    start(h,arm,n,true);
    CHECK(change(h,smart,KZ_ACTIVE).decision.trigger==KZ_APPLICATION);
    CHECK(change(h,boost,KZ_ACTIVE).boostLeft==60);
    // The app exits early in a long boost. Its tail must expire during
    // the override, not start again when the user returns to smart mode.
    for (int i=1;i<15;i++) {
        atomic_fetch_add(&now,4000);
        action(h,KZ_PING);
        KzReply reply=expect(h,KZ_ACTIVE);
        CHECK(reply.boostLeft==60u-(uint32_t)i*4 && reply.decision.percent==100);
    }
    atomic_fetch_add(&now,4000);
    action(h,KZ_PING);
    expect(h,KZ_STARTING); expect(h,KZ_STARTING);
    KzReply result=expect(h,KZ_ARMED);
    CHECK(!result.decision.percent && !result.decision.delayLeft && result.secondsLeft==240);
    action(h,KZ_STOP); end(h,KZ_OK);

    start(h,arm,n,true);
    change(h,smart,KZ_ACTIVE);
    change(h,boost,KZ_ACTIVE);
    // The application changed between heartbeats. The button carries the
    // new signal, so a stale "maximum" must not survive the resume.
    result=change(h,resume,KZ_ARMED);
    CHECK(result.decision.profile==KZ_SYSTEM && !result.decision.percent);
    resume.signals.cpu=101;
    CHECK(kz_send(h->client,&resume,sizeof(resume)));
    end(h,KZ_INVALID);
}

// The latest signal can arrive after a mode request but before a slow
// firmware write lets the guard process that request.
static void pending_signals(Harness *h,bool arm,int n) {
    for (int launch=0;launch<2;launch++) {
        start(h,arm,n,true);
        delayed.fd=h->client;
        delayed.commands[0]=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.serial=2,
            .signals.app=launch?KZ_SYSTEM:KZ_MAXIMUM,
            .plan={.profile=KZ_BALANCED,.curve=kz_default_curve()}};
        delayed.commands[1]=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_PING,
            .signals.app=launch?KZ_MAXIMUM:KZ_SYSTEM};
        delayed.bytes=2*sizeof(KzRequest);
        atomic_store(&delayedCount,2);
        apply(h,n);
        CHECK(expect(h,KZ_STARTING).serial==2);
        CHECK(expect(h,KZ_STARTING).serial==2);
        KzReply r=expect(h,launch?KZ_ACTIVE:KZ_ARMED);
        CHECK(r.serial==2 && r.decision.profile==(launch?KZ_MAXIMUM:KZ_SYSTEM));
        CHECK(r.goals[0]==(launch?(arm?6100:6000):0));
        action(h,KZ_STOP);end(h,KZ_OK);
    }
}

static void pressure_without_rise(Harness *h,bool arm,int n) {
    start(h,arm,n,true);
    KzRequest smart={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.serial=1,
        .plan={.flags=KZ_CURVE|KZ_PREDICT,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    CHECK(!change(h,smart,KZ_ARMED).decision.percent);
    atomic_store(&pressure,2);
    policy_ping(h,48,false);
    expect(h,KZ_STARTING);
    KzReply r=expect(h,KZ_ACTIVE);
    CHECK(r.decision.percent==100 && r.goals[0]==(arm?6100:6000));
    CHECK(r.decision.trigger!=KZ_RISE);
    atomic_store(&pressure,0);
    policy_ping(h,48,false);
    expect(h,KZ_STARTING);
    CHECK(!expect(h,KZ_ARMED).decision.percent);
    action(h,KZ_STOP);end(h,KZ_OK);
}

static void switches(Harness *h,bool arm,int n) {
    KzRequest smart={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=1800,.serial=11,
        .plan={.flags=KZ_CURVE,.profile=KZ_PERFORMANCE,.curve=kz_default_curve()}};
    KzRequest boost={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=60,.serial=12};
    KzRequest resume={.protocol=KZ_PROTOCOL,.action=KZ_RESUME,.serial=13};
    start(h,arm,n,true); apply(h,n);
    atomic_fetch_add(&now,2300);
    KzReply r=change(h,smart,KZ_ACTIVE);
    CHECK(r.decision.profile==KZ_PERFORMANCE && r.secondsLeft==298 && !r.boostLeft);
    smart.plan.profile=KZ_BALANCED;
    smart.serial++;
    r=change(h,smart,KZ_ARMED);
    CHECK(!r.goals[0] && r.secondsLeft==298);
    r=change(h,boost,KZ_ACTIVE);
    CHECK(r.boostLeft==60 && r.decision.percent==100 && r.goals[0]==(arm?6100:6000));
    r=change(h,resume,KZ_ARMED);
    CHECK(!r.boostLeft && !r.goals[0]);
    KzRequest manual=make_request(n); manual.serial=14; manual.seconds=1800;
    r=change(h,manual,KZ_ACTIVE);
    CHECK(r.secondsLeft==298 && r.goals[0]==2500);
    r=change(h,boost,KZ_ACTIVE);
    CHECK(r.boostLeft==60);
    for (int i=1;i<=14;i++) {
        atomic_fetch_add(&now,4000);
        action(h,KZ_PING);
        r=expect(h,KZ_ACTIVE);
        CHECK(r.boostLeft==(uint32_t)(60-i*4));
    }
    atomic_fetch_add(&now,4000); action(h,KZ_PING);
    expect(h,KZ_STARTING);
    r=expect(h,KZ_ACTIVE);
    CHECK(r.secondsLeft==238 && !r.boostLeft && r.goals[0]==2500);
    if (n==2) CHECK(r.goals[1]==4100);
    // Now change the live plan, then change the app signal during a boost.
    // The original session deadline also caps this longer override.
    smart.plan.bands[0]=(KzBand){2550,2900};
    atomic_store(&sensor,55);
    r=change(h,smart,KZ_ACTIVE);
    CHECK(r.goals[0]>=2950 && r.secondsLeft==238);
    boost.seconds=300;
    r=change(h,boost,KZ_ACTIVE);
    CHECK(r.boostLeft==238);
    r=change(h,resume,KZ_ACTIVE);
    CHECK(r.decision.profile==KZ_BALANCED && r.goals[0]>=2950);
    boost.seconds=60;
    change(h,boost,KZ_ACTIVE);
    for (int i=1;i<=14;i++) {
        atomic_fetch_add(&now,4000);
        KzRequest signal={.protocol=KZ_PROTOCOL,.action=KZ_PING,.signals.app=KZ_SYSTEM};
        CHECK(kz_send(h->client,&signal,sizeof(signal)));
        expect(h,KZ_ACTIVE);
    }
    policy_ping(h,55,false);
    expect(h,KZ_ACTIVE);
    atomic_fetch_add(&now,3000);
    KzRequest match={.protocol=KZ_PROTOCOL,.action=KZ_PING,.signals.app=KZ_SYSTEM};
    CHECK(kz_send(h->client,&match,sizeof(match)));
    expect(h,KZ_STARTING); expect(h,KZ_STARTING);
    r=expect(h,KZ_ARMED);
    CHECK(r.decision.profile==KZ_SYSTEM && !r.boostLeft);
    action(h,KZ_STOP); end(h,KZ_OK);

    start(h,arm,n,true); apply(h,n);
    boost.seconds=300;
    change(h,boost,KZ_ACTIVE);
    for (int i=1;i<75;i++) {
        atomic_fetch_add(&now,4000);action(h,KZ_PING);expect(h,KZ_ACTIVE);
    }
    reach_deadline(h,4000,false);end(h,KZ_EXPIRED);

    start(h,arm,n,true); apply(h,n);
    change(h,boost,KZ_ACTIVE);
    policy_ping(h,85,false);
    CHECK(expect(h,KZ_ACTIVE).decision.percent==100);
    r=change(h,resume,KZ_ACTIVE);
    CHECK(!r.boostLeft && r.goals[0]==(arm?6100:6000));
    action(h,KZ_STOP);end(h,KZ_OK);

    start(h,arm,n,true);
    start_probe(h);expect(h,KZ_ACTIVE);
    CHECK(kz_send(h->client,&smart,sizeof(smart)));end(h,KZ_INVALID);

    start(h,arm,n,true); apply(h,n);
    smart.plan.bands[0].low=-5;
    CHECK(kz_send(h->client,&smart,sizeof(smart)));end(h,KZ_INVALID);

    start(h,arm,n,false);apply(h,n);
    for (int i=1;i<=3;i++) {
        atomic_fetch_add(&now,4000);
        KzRequest req=make_request(n);
        req.rpm[0]+=i*250;
        change(h,req,KZ_ACTIVE);
    }
    atomic_fetch_add(&now,4000);
    CHECK(kz_send(h->client,&boost,sizeof(boost)));expect(h,KZ_STARTING);
    end(h,KZ_STALLED);

    start(h,arm,n,true);
    boost.seconds=60;change(h,boost,KZ_ACTIVE);
    atomic_fetch_add(&now,1100);
    r=change(h,manual,KZ_ACTIVE); CHECK(r.secondsLeft==59);
    action(h,KZ_STOP);end(h,KZ_OK);
}

// A wheel step or manual command can arrive between the heat transition
// and the next scheduled check. It cannot reclassify an old low target as
// one deliberately selected while hot, even if just one scan sees the rise.
static void heat_during_edit(Harness *h,bool arm,int n) {
    int peak=arm?6100:6000;
    KzRequest edit=make_request(n);
    edit.serial=2;
    edit.rpm[0]+=50;
    for (int sample=0;sample<=3;sample++) {
        start(h,arm,n,true);
        apply(h,n);
        atomic_fetch_add(&now,500);
        if (!sample) atomic_store(&sensor,91);
        else {
            atomic_store(&hotSample,85);
            atomic_store(&heatAt,sample);
        }
        KzReply r=change(h,edit,KZ_ACTIVE);
        CHECK(r.secondsLeft==300 && r.goals[0]==peak && (n==1 || r.goals[1]==peak+1));
        policy_ping(h,91,false);
        r=expect(h,KZ_ACTIVE);
        CHECK(r.secondsLeft==299 && r.goals[0]==peak && (n==1 || r.goals[1]==peak+1));
        action(h,KZ_STOP);end(h,KZ_OK);
    }
    // The machine heated up during authorization for a low, cool draft.
    start(h,arm,n,true);
    atomic_store(&sensor,91);
    KzReply delayedEdit=change(h,edit,KZ_ACTIVE);
    CHECK(delayedEdit.goals[0]==peak && (n==1 || delayedEdit.goals[1]==peak+1));
    action(h,KZ_STOP);end(h,KZ_OK);

    // Already hot: an upward edit is still available, but a brief reading
    // in the full-only band during its preflight takes priority.
    start(h,arm,n,true);
    atomic_store(&sensor,91);
    edit.hotEdit=1;
    KzReply r=change(h,edit,KZ_ACTIVE);
    CHECK(r.goals[0]==2550);
    edit.rpm[0]+=50;
    r=change(h,edit,KZ_ACTIVE);
    CHECK(r.goals[0]==2600 && (n==1 || r.goals[1]==4100));
    atomic_store(&hotSample,95);atomic_store(&heatAt,1);
    edit.rpm[0]+=50;
    r=change(h,edit,KZ_ACTIVE);
    CHECK(r.goals[0]==peak && (n==1 || r.goals[1]==peak+1));
    action(h,KZ_STOP);end(h,KZ_OK);

    start(h,arm,n,false);
    apply(h,n);
    for (int i=0;i<3;i++) {
        atomic_fetch_add(&now,4000);action(h,KZ_PING);expect(h,KZ_ACTIVE);
    }
    atomic_store(&sensor,91);
    r=change(h,edit,KZ_ACTIVE);
    CHECK(r.goals[0]==peak && (n==1 || r.goals[1]==peak+1));
    atomic_fetch_add(&now,3100);action(h,KZ_PING);end(h,KZ_STALLED);
}

static void hot_sessions(Harness *h,bool arm,int n) {
    int peak=arm?6100:6000;
    KzRequest manual=make_request(n);
    manual.serial=1;
    KzRequest turbo={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=60,.serial=2};
    KzRequest smart={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.serial=3,
        .plan={.flags=KZ_CURVE,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    // High from the start: keep explicit upward edits and reject decreases.
    start(h,arm,n,true);
    atomic_store(&sensor,91);
    manual.hotEdit=1;
    manual.rpm[0]=5200;
    manual.rpm[1]=5500;
    KzReply r=change(h,manual,KZ_ACTIVE);
    CHECK(r.goals[0]==5200 && (n==1 || r.goals[1]==5500));
    policy_ping(h,94,false);
    r=expect(h,KZ_ACTIVE);
    CHECK(r.goals[0]==5200 && (n==1 || r.goals[1]==5500));
    KzRequest decrease=make_request(n);
    decrease.hotEdit=1;
    r=change(h,decrease,KZ_ACTIVE);
    CHECK(r.goals[0]==5200 && (n==1 || r.goals[1]==5500));
    policy_ping(h,95,false);
    expect(h,KZ_STARTING);
    r=expect(h,KZ_ACTIVE);
    CHECK(r.goals[0]==peak && (n==1 || r.goals[1]==peak+1) && r.secondsLeft==298);
    atomic_store(&pressure,3);
    policy_ping(h,95,false);
    end(h,KZ_HOT);

    // Entering the high band with a low fixed target forces maximum.
    start(h,arm,n,true);
    apply(h,n);
    policy_ping(h,84,false);
    CHECK(expect(h,KZ_ACTIVE).goals[0]==2500);
    policy_ping(h,85,false);
    expect(h,KZ_STARTING);
    r=expect(h,KZ_ACTIVE);
    CHECK(r.goals[0]==peak && (n==1 || r.goals[1]==peak+1));
    policy_ping(h,60,false);
    CHECK(expect(h,KZ_ACTIVE).goals[0]==peak);
    r=change(h,make_request(n),KZ_ACTIVE);
    CHECK(r.goals[0]==2500 && r.secondsLeft<300);
    action(h,KZ_STOP);end(h,KZ_OK);

    // Pressure can be high even with an apparently cool CPU.
    start(h,arm,n,true);
    atomic_store(&pressure,2);
    r=change(h,smart,KZ_ACTIVE);
    CHECK(r.decision.percent==100 && r.goals[0]==peak);
    r=change(h,manual,KZ_ACTIVE);
    CHECK(r.goals[0]==peak);
    atomic_store(&pressure,3);
    policy_ping(h,60,false);
    end(h,KZ_HOT);

    // Standby and explicit macOS rules stay passive. A matching app,
    // a selected preset and a standalone turbo all work at 91 C.
    start(h,arm,n,true);
    atomic_store(&sensor,91);
    smart.plan.flags=0;
    r=change(h,smart,KZ_ARMED);
    CHECK(!r.goals[0] && !r.decision.percent);
    smart.signals.app=KZ_SYSTEM;
    r=change(h,smart,KZ_ARMED);
    CHECK(!r.goals[0] && !r.decision.percent);
    policy_ping(h,91,true);
    expect(h,KZ_STARTING);
    r=expect(h,KZ_ACTIVE);
    CHECK(r.goals[0]==peak && r.decision.percent==100);
    smart.signals.app=KZ_NONE;smart.plan.flags=KZ_CURVE;
    r=change(h,smart,KZ_ACTIVE);
    CHECK(r.goals[0]==peak && r.decision.percent==100);
    policy_ping(h,0,false);end(h,KZ_SENSOR);

    start(h,arm,n,true);
    atomic_store(&sensor,91);
    r=change(h,turbo,KZ_ACTIVE);
    CHECK(r.secondsLeft==60 && r.goals[0]==peak && r.decision.percent==100);
    action(h,KZ_STOP);end(h,KZ_OK);

    // Increasing the goal for heat must not hide an already stalled fan.
    start(h,arm,n,false);
    apply(h,n);
    for (int i=0;i<3;i++) {
        atomic_fetch_add(&now,4000);action(h,KZ_PING);expect(h,KZ_ACTIVE);
    }
    policy_ping(h,91,false);expect(h,KZ_STARTING);expect(h,KZ_ACTIVE);
    atomic_fetch_add(&now,1800);action(h,KZ_PING);end(h,KZ_STALLED);
}

static void rising_while_settling(Harness *h,bool arm,int n) {
    start(h,arm,n,false);
    KzRequest req={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,
        .plan={.flags=KZ_CURVE,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
    change(h,req,KZ_ARMED);
    policy_ping(h,55,false);
    expect(h,KZ_STARTING);
    KzReply first=expect(h,KZ_ACTIVE);
    CHECK(first.decision.percent==30);
    policy_ping(h,71,false);
    expect(h,KZ_STARTING);
    KzReply higher=expect(h,KZ_ACTIVE);
    CHECK(higher.decision.percent==79);
    for (int i=0;i<n;i++) {
        CHECK(higher.goals[i]==1200+((arm?6100:6000)+i-1200)*79/100);
        CHECK(higher.goals[i]>first.goals[i]);
    }
    // Lower demand must wait and repeated higher requests cannot extend
    // the original deadline for actual fan response.
    for (int i=0;i<3;i++) {
        atomic_fetch_add(&now,4000);
        atomic_store(&sensor,57);
        action(h,KZ_PING);
        KzReply lower=expect(h,KZ_ACTIVE);
        CHECK(lower.goals[0]==higher.goals[0]);
    }
    atomic_fetch_add(&now,1800);
    action(h,KZ_PING); end(h,KZ_STALLED);
}

static void late_write(Harness *h,bool arm,int n,int cancel) {
    start(h,arm,n,true);
    if (cancel) {
        delayed.fd=h->client;
        int index=cancel==2 ? 3 : 0;
        for (int i=0;i<index;i++) delayed.commands[i]=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_PING};
        delayed.commands[index]=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_STOP};
        delayed.bytes=cancel==3 ? 3 : (size_t)(index+1)*sizeof(KzRequest);
    }
    // First FNum is the scan. The next occurs between claiming the mode
    // and sending the target, as the last step of the range check.
    atomic_store(&delayedCount,2);
    KzRequest request=make_request(n);
    CHECK(kz_send(h->client,&request,sizeof(request)));
    expect(h,KZ_STARTING);
    end(h,cancel==1 || cancel==2 ? KZ_OK : KZ_DISCONNECTED);
    CHECK(atomic_load(&delayedCount)==-1 && atomic_load(&lateTargets)==0);
}

static void queued_control(Harness *h,bool arm,int n) {
    KzRequest request=make_request(n);
    request.serial=1;
    for (int count=1;count<=2;count++) {
        start(h,arm,n,true);
        delayed.fd=h->client;
        delayed.commands[0]=request;
        delayed.commands[0].serial=2;
        delayed.commands[0].rpm[0]=3300;
        delayed.commands[1]=request;
        delayed.bytes=(size_t)count*sizeof(KzRequest);
        atomic_store(&delayedCount,2);
        CHECK(kz_send(h->client,&request,sizeof(request)));
        expect(h,KZ_STARTING);
        if (count==1) {
            CHECK(expect(h,KZ_ACTIVE).serial==1);
            CHECK(expect(h,KZ_STARTING).serial==2);
            KzReply result=expect(h,KZ_ACTIVE);
            CHECK(result.serial==2 && result.goals[0]==3300);
            action(h,KZ_STOP);end(h,KZ_OK);
        } else {
            end(h,KZ_INVALID);
            CHECK(!atomic_load(&lateTargets));
        }
    }
    start(h,arm,n,true);
    delayed.fd=h->client;
    for (int i=0;i<32;i++) delayed.commands[i]=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_PING};
    delayed.bytes=sizeof(delayed.commands);
    int capacity=65536;
    CHECK(!setsockopt(h->client,SOL_SOCKET,SO_SNDBUF,&capacity,sizeof(capacity)));
    CHECK(!setsockopt(h->worker,SOL_SOCKET,SO_RCVBUF,&capacity,sizeof(capacity)));
    atomic_store(&delayedCount,2);
    CHECK(kz_send(h->client,&request,sizeof(request)));
    expect(h,KZ_STARTING);end(h,KZ_INVALID);
    CHECK(!atomic_load(&lateTargets));

    start(h,arm,n,true);
    // Drop the outgoing response only, during the first verification scan.
    delayed.fd=h->worker;
    atomic_store(&delayedCount,n+3);
    CHECK(kz_send(h->client,&request,sizeof(request)));
    expect(h,KZ_STARTING);
    finished(h,KZ_DISCONNECTED);

    start(h,arm,n,true);
    action(h,(KzAction)999);
    end(h,KZ_INVALID);
    CHECK(!h->fake.writes);
}

static void rejected_packets(void) {
    Harness h;
    const KzRequest rejected[]={
        {.protocol=KZ_PROTOCOL-1,.action=KZ_APPLY,.seconds=300,.count=1,.rpm={2700}},
        {.protocol=KZ_PROTOCOL,.action=KZ_PING,.signals.night=2},
        {.protocol=KZ_PROTOCOL,.action=KZ_APPLY,.seconds=300,.count=0},
        {.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=60},
        {.protocol=KZ_PROTOCOL,.action=KZ_APPLY,.hotEdit=2,.count=1,.rpm={2500},.seconds=300},
        {.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=60,.signals.gpu=101},
        {.protocol=KZ_PROTOCOL,.action=KZ_PROBE,.seconds=5},
        {.protocol=KZ_PROTOCOL,.action=KZ_PROBE,.count=1},
        {.protocol=KZ_PROTOCOL,.action=KZ_RESUME}
    };
    for (size_t i=0;i<sizeof(rejected)/sizeof(*rejected);i++) {
        start(&h,true,1,true);
        CHECK(kz_send(h.client,&rejected[i],sizeof(KzRequest)));
        end(&h,KZ_INVALID);CHECK(!h.fake.writes);
    }
    KzRequest frame;
    size_t received=sizeof(frame);
    CHECK(kz_receive(-1,&frame,sizeof(frame),&received)<0);
    received=0;
    CHECK(kz_receive(-1,&frame,sizeof(frame),&received)<0 && !received);
    // The signal may arrive after connect but before the first command.
    volatile sig_atomic_t interrupted=1;
    int pair[2];
    CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
    h.client=pair[0];
    KzControl c=fake_open(&h.fake,false,1);
    CHECK(kz_serve((KzService){pair[1],c.bus,clock_millis,&interrupted})==KZ_CANCELLED);
    expect(&h,KZ_ENDING);CHECK(expect(&h,KZ_ENDED).reason==KZ_CANCELLED);
    close(pair[0]);close(pair[1]);
    CHECK(!h.fake.writes);
    puts("PASS invalid packets: protocol version, malformed actions, incomplete buffers and pre-start interrupt");
}

static void announce(void) {
    const KzError reasons[]={KZ_OK,KZ_IN_USE,KZ_READ_ONLY,KZ_OFFLINE};
    for (size_t i=0;i<sizeof(reasons)/sizeof(*reasons);i++) {
        int pair[2];
        CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
        CHECK(kz_announce(pair[0],reasons[i]));
        close(pair[0]);
        KzReply reply;
        size_t received=0;
        CHECK(kz_receive(pair[1],&reply,sizeof(reply),&received)==1);
        CHECK(reply.protocol==KZ_PROTOCOL && !reply.serial && reply.reason==reasons[i]);
        CHECK(reply.state==(uint32_t)(reasons[i]==KZ_OK?KZ_READY:KZ_ENDED));
        close(pair[1]);
    }
    puts("PASS startup: ready, busy, read-only and offline announcements");
}

int main(void) {
    signal(SIGPIPE,SIG_IGN);
    announce();
    Harness waiting;
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++)
        for (int rearm=0;rearm<2;rearm++) for (int manual=0;manual<2;manual++)
            armed_loss(&waiting,arm,n,rearm,manual);
    puts("PASS armed safety: 16 sessions, sensor loss before activation, reactivation and manual switching");
    rejected_packets();
    test_curve();
    Harness h;
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) {
        start_bus(&h,arm,n,true,false);
        KzRequest readOnly=make_request(n);
        CHECK(kz_send(h.client,&readOnly,sizeof(readOnly)));
        expect(&h,KZ_STARTING);end(&h,KZ_READ_ONLY);
        CHECK(!h.fake.writes);
    }
    puts("PASS read-only bus: 4 sessions, no writable callback and zero hardware writes");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) queued_control(&h,arm,n);
    puts("PASS in-flight messages: 20 sessions, queued change, excess requests, broken reply and unknown action");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) for (int stop=0;stop<4;stop++)
        late_write(&h,arm,n,stop);
    puts("PASS delayed preflight: 16 sessions, cancellation, queued heartbeats, partial messages and timeout before target writes");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) {
        start(&h,arm,n,true); apply(&h,n);
        atomic_fetch_add(&now,500);
        KzRequest update=make_request(n); update.rpm[0]=3000; update.seconds=900;
        CHECK(kz_send(h.client,&update,sizeof(update)));
        expect(&h,KZ_STARTING); CHECK(expect(&h,KZ_ACTIVE).secondsLeft==300);
        action(&h,KZ_STOP); end(&h,KZ_OK);

        start(&h,arm,n,true); apply(&h,n);
        // Confirmed commands may be followed by rapid edits. Delay the write
        // instead of ending a perfectly healthy session.
        for (int i=0;i<6;i++) {
            atomic_fetch_add(&now,100);
            update.rpm[0]+=50;
            CHECK(kz_send(h.client,&update,sizeof(update)));
            expect(&h,KZ_STARTING);
            CHECK(expect(&h,KZ_ACTIVE).secondsLeft==300);
        }
        action(&h,KZ_STOP); end(&h,KZ_OK);
        CHECK(h.fake.delayTotal==6*200+1800);

        start(&h,arm,n,false); apply(&h,n);
        // A stalled fan cannot be hidden by continually moving its target.
        for (int i=0;i<30;i++) {
            atomic_fetch_add(&now,500);
            update.rpm[0]+=10;
            CHECK(kz_send(h.client,&update,sizeof(update)));
            expect(&h,KZ_STARTING);
            if (i<29) expect(&h,KZ_ACTIVE);
        }
        end(&h,KZ_STALLED);

        // A failed GUI write must leave the read direction available for
        // the guard to report a completed restoration.
        start(&h,arm,n,true); apply(&h,n);
        CHECK(!shutdown(h.client,SHUT_WR));end(&h,KZ_DISCONNECTED);
        start(&h,arm,n,true); apply(&h,n); close(h.client); h.client=-1;
        finished(&h,KZ_DISCONNECTED);

        start(&h,arm,n,true); apply(&h,n);
        atomic_fetch_add(&now,6100); end(&h,KZ_DISCONNECTED);

        start(&h,arm,n,false); apply(&h,n);
        for (int i=0;i<3;i++) {
            atomic_fetch_add(&now,4000); action(&h,KZ_PING);
            CHECK(expect(&h,KZ_ACTIVE).secondsLeft==(uint32_t)(296-i*4));
        }
        atomic_fetch_add(&now,4000); action(&h,KZ_PING); end(&h,KZ_STALLED);

        start(&h,arm,n,true); apply(&h,n);
        for (int i=1;i<75;i++) {
            atomic_fetch_add(&now,4000); action(&h,KZ_PING);
            CHECK(expect(&h,KZ_ACTIVE).secondsLeft==(uint32_t)(300-i*4));
        }
        reach_deadline(&h,4000,false); end(&h,KZ_EXPIRED);

        start(&h,arm,n,true);
        KzRequest bad=make_request(n); bad.seconds=UINT32_MAX;
        CHECK(kz_send(h.client,&bad,sizeof(bad))); end(&h,KZ_INVALID);
        CHECK(!h.fake.writes);
        start(&h,arm,n,true);
        bad=make_request(n); bad.count=UINT32_MAX;
        CHECK(kz_send(h.client,&bad,sizeof(bad))); end(&h,KZ_INVALID);
        CHECK(!h.fake.writes);
        start(&h,arm,n,true);
        bad=make_request(n); bad.rpm[0]=0;
        CHECK(kz_send(h.client,&bad,sizeof(bad))); expect(&h,KZ_STARTING); end(&h,KZ_INVALID);
        CHECK(!h.fake.writes);
        start(&h,arm,n,true); action(&h,KZ_STOP); end(&h,KZ_OK); CHECK(!h.fake.writes);
        probes(&h,arm,n);
        modes(&h,arm,n);
        run_policy(&h,arm,n,false);
        run_policy(&h,arm,n,true);

        start(&h,arm,n,true);
        KzRequest armed={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.plan={.flags=KZ_CURVE,.profile=KZ_BALANCED,.curve=kz_default_curve()}};
        CHECK(kz_send(h.client,&armed,sizeof(armed)));
        expect(&h,KZ_STARTING); expect(&h,KZ_ARMED);
        policy_ping(&h,0,true);
        end(&h,KZ_SENSOR);
        CHECK(!h.fake.writes);
    }
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) rising_while_settling(&h,arm,n);
    puts("PASS rising demand during initial spin-up: 4 sessions with a fixed stall deadline");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) live_signals(&h,arm,n);
    puts("PASS live signals: 8 sessions with app changes, cooldown and invalid resume during turbo");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) heat_during_edit(&h,arm,n);
    puts("PASS hot edits: 28 sessions, crossing 85/95 during a command, independent goals and fixed stall deadlines");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) pending_signals(&h,arm,n);
    puts("PASS queued rules: 8 sessions, app launches and exits while the previous write is pending");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) pressure_without_rise(&h,arm,n);
    puts("PASS pressure: 4 sessions, full cooling at serious pressure, no fabricated temperature rise");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) hot_sessions(&h,arm,n);
    puts("PASS hot sessions: 24 cases, manual, rising temperature, turbo, pressure, passive rules, stalls and recovery");
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) switches(&h,arm,n);
    puts("PASS transitions: 28 sessions, hard deadlines, live plans, nested turbo, resume and fault recovery");
    int cases=0;
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++)
        for (int a=3;a<=12;a++) for (int b=3;b<=(n==1?3:12);b++) for (int i=0;i<3;i++) {
            ramp(&h,arm,n,a,b,i);
            cases++;
        }
    printf("PASS gradual response: %d sessions with different spin-up times and transient readings\n",cases);
    puts("PASS self-test: 40 sessions, one/two fans, partial response, heat, headroom and failed restore");
    puts("PASS presets: 24 sessions, fixed turbo limits, power, app override, GPU and malformed plans");
    puts("PASS IPC: 48 one/two-fan sessions, rapid edits, stop, timeout, disconnect, stall, expiry, malformed input");
    puts("PASS smart cooling: 12 one/two-fan sessions, max override, cooldown, re-arm, heat and sensor loss");
}
