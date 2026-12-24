#include "Fake.h"

// Writes acknowledge synchronously but are visible only on a later controller tick.
typedef struct {
    Fake hw;
    struct { int at; uint32_t key; KzValue value; } queue[48];
    int next, last, delay, cancelAt, targetWrites;
    uint32_t denyReset;
    bool loseAck;
} Delayed;

static bool schedule(void *ctx,uint32_t key,const KzValue *value) {
    Delayed *d=ctx;
    CHECK(d->last<48);
    if ((key&65535)==('T'<<8|'g')) d->targetWrites++;
    d->queue[d->last].at=d->hw.delayTotal+d->delay;
    d->queue[d->last].key=key;
    d->queue[d->last].value=*value;
    d->last++;
    return true;
}
static bool tick(void *ctx,unsigned ms,bool restoring) {
    Delayed *d=ctx;
    d->hw.delayTotal+=(int)ms;
    while (d->next<d->last && d->queue[d->next].at<=d->hw.delayTotal) {
        int i=d->next++;
        CHECK(write_fake(&d->hw,d->queue[i].key,&d->queue[i].value));
    }
    return restoring || !d->cancelAt || d->hw.delayTotal<d->cancelAt;
}
static KzControl mini(Delayed *d,int delay) {
    *d=(Delayed){.delay=delay};
    KzControl c=fake_open(&d->hw,true,1);
    d->hw.missing=KZ_TEST;
    d->hw.mirror=true;
    for (int i=0;i<d->hw.count;i++) {
        if (d->hw.keys[i].key==kz_fan_key(0,'m','d')) d->hw.keys[i].key=kz_fan_key(0,'M','d');
    }
    put(&d->hw,kz_fan_key(0,'M','n'),real(1000));
    put(&d->hw,kz_fan_key(0,'M','x'),real(4900));
    c.bus.ctx=d;
    c.bus.write=schedule;
    c.bus.delay=tick;
    return c;
}
// The first release can be refused, or applied without an ACK. With a
// 2.1-second firmware queue all early readings falsely appear automatic.
static bool queue_unreliable(void *ctx,uint32_t key,const KzValue *v) {
    Delayed *d=ctx;
    if (d->denyReset==KZ_TEST && (key&255)=='d' && v->bytes[0]) return false;
    if (key==d->denyReset && !v->bytes[0] && !v->bytes[1]) {
        if (d->loseAck) schedule(ctx,key,v);
        return false;
    }
    return schedule(ctx,key,v);
}

static void stale_auto(bool apple,int fans,bool shared,bool lost) {
    Delayed d={.delay=2100,.cancelAt=50,.loseAck=lost};
    KzControl c=fake_open(&d.hw,apple,fans);
    c.bus.ctx=&d;
    c.bus.write=queue_unreliable;
    c.bus.delay=tick;
    d.denyReset=shared ? (apple?KZ_TEST:KZ_MASK) : kz_fan_key(fans-1,apple?'m':'M','d');
    int rpm[2]={2500,2900};
    if (fans==2) {
        // Let the first fan appear ready, so both modes can be pending.
        put(&d.hw,kz_fan_key(0,'T','g'),apple?real(2500):fixed(2500));
    }
    CHECK(kz_set(&c,rpm,fans)==KZ_RESTORE);
    CHECK(kz_claimed(&c) && !c.active && d.next<d.last);
    CHECK(kz_set(&c,rpm,fans)==KZ_RESTORE);
    CHECK(tick(&d,3000,true) && d.next==d.last);
    KzValue *late=look(&d.hw,d.denyReset);
    CHECK(late && (!!late->bytes[0] || !!late->bytes[1])==!lost);
    d.denyReset=0;
    d.delay=100;
    CHECK(kz_restore(&c) && !kz_claimed(&c) && d.next==d.last);
    CHECK(!late->bytes[0] && !late->bytes[1]);
    for (int i=0;i<fans;i++)
        CHECK(!look(&d.hw,kz_fan_key(i,apple?'m':'M','d'))->bytes[0]);
}

int main(void) {
    for (int apple=0;apple<2;apple++) for (int fans=1;fans<=2;fans++)
        for (int shared=0;shared<2;shared++) for (int lost=0;lost<2;lost++)
            stale_auto(apple,fans,shared,lost);
    puts("PASS delayed release: 16 stale auto readings with refused or unacknowledged mode, mask and Ftst resets");
    Delayed d;
    int goal=2500;
    for (int ms=50;ms<=1500;ms+=50) {
        KzControl c=mini(&d,ms);
        CHECK(kz_set(&c,&goal,1)==KZ_OK);
        CHECK(kz_check(&c,true)==KZ_OK && d.targetWrites==1);
        CHECK(kz_restore(&c));
        CHECK(!look(&d.hw,kz_fan_key(0,'M','d'))->bytes[0]);
        CHECK(d.next==d.last);
        c=mini(&d,ms);
        d.cancelAt=50;
        CHECK(kz_set(&c,&goal,1)==KZ_CANCELLED);
        CHECK(d.next==d.last && !kz_claimed(&c));
        CHECK(!look(&d.hw,kz_fan_key(0,'M','d'))->bytes[0]);

        // If fan 1 is already at its chosen speed, no target delay forces
        // the controller to publish the first mask before fan 2 is enabled.
        d=(Delayed){.delay=ms};
        c=fake_open(&d.hw,false,2);
        put(&d.hw,KZ_MASK,word(0x8000));
        d.hw.mirror=true;
        c.bus.ctx=&d;
        c.bus.write=schedule;
        c.bus.delay=tick;
        CHECK(kz_set(&c,(int[]){1400,2500},2)==KZ_OK);
        CHECK(kz_check(&c,true)==KZ_OK);
        CHECK(look(&d.hw,KZ_MASK)->bytes[1]==3);
        CHECK(kz_restore(&c));
        CHECK(!look(&d.hw,KZ_MASK)->bytes[1] && look(&d.hw,KZ_MASK)->bytes[0]==128);
        CHECK(d.next==d.last);
    }
    // A matching target does not guarantee the manual mode has propagated.
    // Wait for mode readback without resending the acknowledged target.
    KzControl c=mini(&d,700);
    put(&d.hw,kz_fan_key(0,'T','g'),real((float)goal));
    CHECK(kz_set(&c,&goal,1)==KZ_OK && d.hw.delayTotal>=700);
    CHECK(kz_check(&c,true)==KZ_OK && d.targetWrites==1);
    CHECK(kz_restore(&c) && d.next==d.last);

    c=mini(&d,1600);
    CHECK(kz_set(&c,&goal,1)==KZ_VERIFY);
    CHECK(!look(&d.hw,kz_fan_key(0,'M','d'))->bytes[0]);
    CHECK(d.targetWrites==1 && d.next==d.last);
    puts("PASS delayed SMC: 92 delayed write, two-fan mask, cancellation and timeout scenarios");
}
