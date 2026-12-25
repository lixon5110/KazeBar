// Sweep every I/O boundary on the normal path, including recovery.
// A write that fails may either have had no effect or have lost its ACK.
#include "Fake.h"

typedef enum { MASK, LEGACY, MODES, DIRECT, GLOBAL, NO_GLOBAL } Device;
typedef enum { READ, WRITE, THERMAL, WAIT, KINDS } Operation;
typedef struct {
    Fake hw;
    Device device;
    int fans, at, fired, steps, temp;
    bool loseAck;
    Operation *trace;
} Trial;
enum { CAPACITY=4096 };

static bool inject(Trial *t,Operation kind) {
    CHECK(t->steps<CAPACITY);
    if (t->trace) t->trace[t->steps]=kind;
    if (++t->steps!=t->at) return false;
    t->fired++;
    return true;
}
static KzIO read_step(void *ctx,uint32_t key,KzValue *v) {
    Trial *t=ctx;
    if (inject(t,READ)) return KZ_IO_ERROR;
    if ((t->device==LEGACY && (key&255)=='d') ||
        (t->device==MODES && key==KZ_MASK) ||
        (t->device==NO_GLOBAL && key==KZ_TEST)) return KZ_ABSENT;
    return read_fake(&t->hw,key,v);
}
static bool write_step(void *ctx,uint32_t key,const KzValue *v) {
    Trial *t=ctx;
    bool fault=inject(t,WRITE);
    if (key==KZ_MASK) {
        CHECK(t->device==MASK || t->device==LEGACY);
        // Two unrelated flags must survive every write, including rollback.
        CHECK(v->bytes[0]==0xa0 && v->bytes[1]<(1<<t->fans));
    } else if (key==KZ_TEST) {
        CHECK(t->device==GLOBAL || t->device==DIRECT);
        CHECK(v->bytes[0]<=1);
    } else {
        int fan=(int)((key>>16)&0xff)-'0';
        CHECK(fan>=0 && fan<t->fans);
        if ((key&255)=='d') CHECK(t->device!=LEGACY && v->bytes[0]<=1);
        else {
            int goal=kz_decode_rpm(v);
            int max=kz_decode_rpm(look(&t->hw,kz_fan_key(fan,'M','x')));
            CHECK(goal>=1200 && goal<=max);
            if (t->temp>=KZ_FULL_C) CHECK(goal==max);
            else if (t->temp>=KZ_RAISE_C) {
                int rpm=kz_decode_rpm(look(&t->hw,kz_fan_key(fan,'A','c')));
                int target=kz_decode_rpm(look(&t->hw,key));
                CHECK(goal>=rpm && goal>=target);
            }
        }
    }
    if (fault && !t->loseAck) return false;
    bool ok=write_fake(&t->hw,key,v);
    return ok && !fault;
}
static int thermal_step(void *ctx) {
    return inject(ctx,THERMAL) ? 3 : 0;
}
static bool wait_step(void *ctx,unsigned ms,bool restoring) {
    Trial *t=ctx;
    if (inject(t,WAIT)) return false;
    return pause_fake(&t->hw,ms,restoring);
}

static int cycle(Device device,int fans,int scenario,int at,bool loseAck,Operation *trace) {
    bool probe=scenario==1;
    bool apple=device>=DIRECT;
    Trial t={.device=device,.fans=fans,.at=at,.loseAck=loseAck,.trace=trace};
    KzControl c=fake_open(&t.hw,apple,fans);
    c.bus=(KzBus){&t,read_step,write_step,thermal_step,wait_step,apple};
    t.hw.mirror=true;
    if (scenario>=2) {
        t.temp=scenario==2?91:95;
        put(&t.hw,TEMP_KEY,real(t.temp));
        put(&t.hw,kz_fan_key(0,'A','c'),apple?real(3650):fixed(3650));
        put(&t.hw,kz_fan_key(0,'T','g'),apple?real(3550):fixed(3550));
    }
    t.hw.requireTest=device==GLOBAL;
    if (!apple) put(&t.hw,KZ_MASK,word(0xa000));
    KzError err=probe ? kz_start_probe(&c) : kz_set(&c,(int[]){2800,3500},fans);
    if (!err) err=kz_check(&c,true);
    if (!err && !probe) {
        err=kz_set(&c,(int[]){4200,2600},fans);
        if (!err) err=kz_check(&c,true);
    }
    if (!at) CHECK(err==KZ_OK && c.active);
    // A transient recovery fault must not be mistaken for confirmed success
    // or discard the record of which mode bits the guard still needs to undo.
    if (!kz_restore(&c)) {
        CHECK(kz_claimed(&c) && !c.active && t.fired);
        CHECK(kz_restore(&c));
    }
    CHECK(!c.active && !kz_claimed(&c) && !c.watchedSensors && !c.restoring);
    CHECK(t.fired==(at!=0));
    if (apple) CHECK(!look(&t.hw,KZ_TEST)->bytes[0]);
    else {
        KzValue *mask=look(&t.hw,KZ_MASK);
        CHECK(mask->bytes[0]==0xa0 && !mask->bytes[1]);
    }
    for (int i=0;i<fans;i++)
        CHECK(!look(&t.hw,kz_fan_key(i,apple?'m':'M','d'))->bytes[0]);
    int steps=t.steps;
    CHECK(kz_restore(&c) && t.steps==steps);
    return steps;
}

int main(void) {
    int total[KINDS]={0},lost=0;
    Operation trace[CAPACITY];
    for (Device d=MASK;d<=NO_GLOBAL;d++) for (int n=1;n<=2;n++) for (int p=0;p<4;p++) {
        int length=cycle(d,n,p,0,false,trace);
        for (int i=0;i<length;i++) {
            cycle(d,n,p,i+1,false,NULL);
            ++total[trace[i]];
            if (trace[i]==WRITE) {
                cycle(d,n,p,i+1,true,NULL);
                lost++;
            }
        }
    }
    printf("PASS I/O fault sweep: 48 paths, %d reads, %d writes, %d lost ACKs, %d thermal events, %d waits\n",
           total[READ],total[WRITE],lost,total[THERMAL],total[WAIT]);
}
