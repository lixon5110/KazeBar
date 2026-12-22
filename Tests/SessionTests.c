#include "Fake.h"
#include "Session.h"
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <unistd.h>

static _Atomic uint64_t now;
static uint64_t clock_millis(void) { return atomic_load(&now); }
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

int main(void) {
    signal(SIGPIPE,SIG_IGN);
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
    }
    puts("PASS IPC: 44 one/two-fan sessions, rapid edits, stop, timeout, disconnect, stall, expiry, malformed input");
}
