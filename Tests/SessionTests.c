#include "Fake.h"
#include "Session.h"
#include "Policy.h"
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <unistd.h>

static _Atomic uint64_t now;
static _Atomic int sensor;
static uint64_t clock_millis(void) { return atomic_load(&now); }
static KzIO read_temperature(void *ctx,uint32_t key,KzValue *value) {
    if (key!=TEMP_KEY) return read_fake(ctx,key,value);
    int temp=atomic_load(&sensor);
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

static void start(Harness *h, bool arm, int n, bool mirror) {
    *h=(Harness){0};
    int sockets[2];
    CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,sockets));
    h->client=sockets[0];
    h->worker=sockets[1];
    KzControl c=fake_open(&h->fake,arm,n);
    h->fake.mirror=mirror;
    h->service=(KzService){h->worker,c.bus,clock_millis,&h->stop};
    atomic_store(&now,10000);
    atomic_store(&sensor,48);
    h->service.hardware.read=read_temperature;
    CHECK(!pthread_create(&h->thread,NULL,serve,h));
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

static void end(Harness *h,KzError why) {
    expect(h,KZ_ENDING);
    CHECK(expect(h,KZ_ENDED).reason==(uint32_t)why);
    finished(h,why);
}

static void policy_ping(Harness *h, int degrees, bool boost) {
    atomic_store(&sensor,degrees);
    atomic_fetch_add(&now,1200);
    KzRequest request={.protocol=KZ_PROTOCOL,.action=KZ_PING,.policyFlags=boost?KZ_BOOST:0};
    CHECK(kz_send(h->client,&request,sizeof(request)));
}

static void run_policy(Harness *h,bool arm,int n,bool curve) {
    start(h,arm,n,true);
    KzRequest request={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.policyFlags=curve?KZ_CURVE:0};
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
    end(h,KZ_HOT);
    for (int i=0;i<n;i++) {
        int peak=arm?6100+i:6000+i;
        CHECK(kz_decode_rpm(look(&h->fake,kz_fan_key(i,'A','c')))==peak);
    }
}

static void test_curve(void) {
    KzPolicy p={0};
    CHECK(kz_policy_step(&p,true,false,54,100)==0);
    CHECK(kz_policy_step(&p,true,false,55,200)==30);
    CHECK(kz_policy_step(&p,true,false,52,300)==30);
    CHECK(kz_policy_step(&p,true,false,78,400)==100);
    CHECK(kz_policy_step(&p,true,false,55,5300)==100);
    CHECK(kz_policy_step(&p,true,false,55,5400)==88);
    CHECK(kz_policy_step(&p,true,false,55,10400)==76);
    CHECK(kz_policy_step(&p,true,false,51,11000)==0);
    CHECK(kz_policy_step(&p,true,false,52,11100)==0);
    CHECK(kz_policy_step(&p,false,true,40,11200)==100);
    CHECK(kz_policy_step(&p,false,true,-1,11300)==0);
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

int main(void) {
    signal(SIGPIPE,SIG_IGN);
    test_curve();
    Harness h;
    for (int arm=0;arm<2;arm++) for (int n=1;n<=2;n++) {
        start(&h,arm,n,true); apply(&h,n);
        atomic_fetch_add(&now,500);
        KzRequest update=make_request(n); update.rpm[0]=3000; update.seconds=900;
        CHECK(kz_send(h.client,&update,sizeof(update)));
        expect(&h,KZ_STARTING); CHECK(expect(&h,KZ_ACTIVE).secondsLeft==900);
        action(&h,KZ_STOP); end(&h,KZ_OK);

        start(&h,arm,n,true); apply(&h,n);
        // Confirmed commands may be followed by rapid edits. Delay the write
        // instead of ending a perfectly healthy session.
        for (int i=0;i<6;i++) {
            atomic_fetch_add(&now,100);
            update.rpm[0]+=50;
            CHECK(kz_send(h.client,&update,sizeof(update)));
            expect(&h,KZ_STARTING);
            CHECK(expect(&h,KZ_ACTIVE).secondsLeft==900);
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
        atomic_fetch_add(&now,4000); action(&h,KZ_PING); end(&h,KZ_EXPIRED);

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
        run_policy(&h,arm,n,false);
        run_policy(&h,arm,n,true);

        start(&h,arm,n,true);
        KzRequest armed={.protocol=KZ_PROTOCOL,.action=KZ_ARM,.seconds=300,.policyFlags=KZ_CURVE};
        CHECK(kz_send(h.client,&armed,sizeof(armed)));
        expect(&h,KZ_STARTING); expect(&h,KZ_ARMED);
        policy_ping(&h,0,true);
        end(&h,KZ_SENSOR);
        CHECK(!h.fake.writes);
    }
    puts("PASS IPC: 44 one/two-fan sessions, rapid edits, stop, timeout, disconnect, stall, expiry, malformed input");
    puts("PASS smart cooling: 12 one/two-fan sessions, max override, cooldown, re-arm, heat and sensor loss");
}
