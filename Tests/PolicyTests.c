#include "Fake.h"
#include "Policy.h"
#include <limits.h>

static KzPlan make_plan(void) {
    return (KzPlan){.flags=KZ_CURVE,.profile=KZ_BALANCED,.curve=kz_default_curve()};
}

static void boundaries(void) {
    KzPlan plan=make_plan();
    CHECK(!kz_plan_valid(NULL) && !kz_curve_valid(NULL));
    plan.cooldown=120;CHECK(kz_plan_valid(&plan));
    plan.bands[0]=(KzBand){0,500};CHECK(!kz_plan_valid(&plan));
    plan=make_plan();
    CHECK(kz_plan_valid(&plan));
    plan.curve=(KzCurve){{40,43,46,49},{20,20,20,100}};
    CHECK(kz_plan_valid(&plan));
    plan.curve=(KzCurve){{65,68,71,80},{90,100,100,100}};
    CHECK(kz_plan_valid(&plan));
    int extremes[]={INT32_MIN,-1,0,101,INT32_MAX};
    for (size_t i=0;i<sizeof(extremes)/sizeof(*extremes);i++) for (int j=0;j<KZ_NODES;j++) {
        plan=make_plan(); plan.curve.temperature[j]=extremes[i]; CHECK(!kz_plan_valid(&plan));
        plan=make_plan(); plan.curve.percent[j]=extremes[i]; CHECK(!kz_plan_valid(&plan));
    }
    plan=make_plan(); plan.curve.temperature[1]=57; CHECK(!kz_plan_valid(&plan));
    plan=make_plan(); plan.curve.percent[1]=25; CHECK(!kz_plan_valid(&plan));
    plan=make_plan(); plan.curve.percent[3]=99; CHECK(!kz_plan_valid(&plan));
    plan=make_plan(); plan.curve.temperature[0]=66; CHECK(!kz_plan_valid(&plan));
    plan=make_plan(); plan.profile=KZ_MAXIMUM; CHECK(!kz_plan_valid(&plan));
    plan=make_plan(); plan.cooldown=UINT32_MAX; CHECK(!kz_plan_valid(&plan));
    plan=make_plan(); plan.flags=8; CHECK(!kz_plan_valid(&plan));
    CHECK(!kz_signals_valid((KzSignals){.app=KZ_ECO}));
    CHECK(!kz_signals_valid((KzSignals){.app=UINT32_MAX}));
    CHECK(!kz_signals_valid((KzSignals){.power=KZ_MAXIMUM}));
    CHECK(!kz_signals_valid((KzSignals){.cpu=101}));
    CHECK(!kz_signals_valid((KzSignals){.gpu=UINT32_MAX}));
}

static void profiles(void) {
    KzPolicy p={0};
    KzPlan plan=make_plan();
    KzSignals s={.power=KZ_ECO};
    KzDecision d=kz_policy_step(&p,&plan,s,55,0);
    CHECK(!d.percent && d.trigger==KZ_POWER && d.profile==KZ_ECO);
    s.power=KZ_PERFORMANCE;
    d=kz_policy_step(&p,&plan,s,55,1000);
    CHECK(d.percent==51 && d.trigger==KZ_POWER && d.profile==KZ_PERFORMANCE);
    s.app=KZ_SYSTEM;
    d=kz_policy_step(&p,&plan,s,81,2000);
    CHECK(!d.percent && d.trigger==KZ_APPLICATION && d.profile==KZ_SYSTEM);
    s.app=KZ_BALANCED;
    d=kz_policy_step(&p,&plan,s,55,3000);
    CHECK(d.percent==30 && d.profile==KZ_BALANCED);
    s.app=KZ_MAXIMUM;
    d=kz_policy_step(&p,&plan,s,25,4000);
    CHECK(d.percent==100 && d.trigger==KZ_APPLICATION);
    s.app=KZ_NONE;
    d=kz_policy_step(&p,&plan,s,25,5000);
    CHECK(!d.percent && d.profile==KZ_PERFORMANCE);
    plan.flags=0;
    CHECK(!kz_policy_step(&p,&plan,(KzSignals){0},70,6000).percent);
    CHECK(kz_policy_step(&p,&plan,(KzSignals){.app=KZ_PERFORMANCE},71,7000).percent==100);
    plan=make_plan();
    plan.curve=(KzCurve){{40,50,60,70},{20,40,50,100}};
    p=(KzPolicy){0};
    CHECK(kz_policy_step(&p,&plan,(KzSignals){0},55,1000).percent==45);
    CHECK(kz_policy_step(&p,&plan,(KzSignals){0},65,2000).percent==75);
    CHECK(kz_policy_step(&p,&plan,(KzSignals){0},70,3000).percent==100);
    CHECK(kz_policy_step(&p,&plan,(KzSignals){0},36,4000).percent==0);
}

static void prediction(void) {
    KzPlan plan=make_plan();
    plan.flags|=KZ_PREDICT;
    for (int gpu=0;gpu<2;gpu++) {
        KzPolicy p={0};
        KzSignals s={.sampledAt=1000,.cpu=10,.gpu=10};
        CHECK(!kz_policy_step(&p,&plan,s,45,1000).percent);
        s.sampledAt=2000;
        if (gpu) s.gpu=72; else s.cpu=75;
        KzDecision d=kz_policy_step(&p,&plan,s,46,2000);
        CHECK(d.percent==55 && d.trigger==KZ_LOAD);
        CHECK(kz_policy_step(&p,&plan,s,46,13000).percent==55);
        CHECK(!kz_policy_step(&p,&plan,s,46,14000).percent);
        s.cpu=s.gpu=95;
        for (int i=0;i<40;i++) {
            s.sampledAt=15000+i*1000;
            CHECK(kz_policy_step(&p,&plan,s,48,s.sampledAt).percent==(i?55u:0u));
        }
        CHECK(!kz_policy_step(&p,&plan,s,39,56000).percent);
    }
    KzPolicy p={0};
    KzSignals s={0};
    for (int i=0;i<10;i++) CHECK(!kz_policy_step(&p,&plan,s,42+i,1000*i).percent);
    KzDecision d=kz_policy_step(&p,&plan,s,52,10000);
    CHECK(d.percent==55 && d.trigger==KZ_RISE);
    CHECK(!kz_policy_step(&p,&plan,s,52,23000).percent);
    CHECK(!kz_policy_step(&p,&plan,s,41,24000).percent);
    CHECK(!kz_policy_step(&p,&plan,s,54,34001).percent);
    CHECK(!kz_policy_step(&p,&plan,(KzSignals){.cpu=100,.app=KZ_SYSTEM},70,35000).percent);
    CHECK(kz_policy_step(&p,&plan,(KzSignals){.gpu=100},85,36000).percent==100);
    CHECK(kz_policy_step(&p,&plan,(KzSignals){.night=1},91,37000).percent==100);
    CHECK(!kz_policy_step(&p,&plan,(KzSignals){.app=KZ_SYSTEM},91,38000).percent);
    CHECK(!kz_policy_step(&p,&plan,(KzSignals){.app=KZ_MAXIMUM},128,39000).percent);
    p=(KzPolicy){0};
    CHECK(kz_policy_step(&p,&plan,s,55,1000).percent==30);
    d=kz_policy_step(&p,&plan,s,70,11000);
    CHECK(d.trigger==KZ_RISE && (int)d.percent>kz_curve_value(&plan.curve,70));
    plan.flags=0;
    CHECK(!kz_policy_step(&p,&plan,(KzSignals){.gpu=100},60,37000).percent);
}

static void fresh_load(void) {
    KzPlan plan=make_plan();
    plan.flags|=KZ_PREDICT;
    for (int gpu=0;gpu<=1;gpu++) {
        KzPolicy p={0};
        KzSignals s={.sampledAt=1000};
        uint32_t *v=gpu?&s.gpu:&s.cpu;
        *v=70;
        CHECK(!kz_policy_step(&p,&plan,s,45,1000).percent);
        *v=90;s.sampledAt=2000;
        CHECK(!kz_policy_step(&p,&plan,s,45,2000).percent);
        CHECK(!kz_policy_step(&p,&plan,s,45,3000).percent); // duplicate
        s.sampledAt=5501;
        CHECK(!kz_policy_step(&p,&plan,s,45,5501).percent); // gap
        *v=KZ_LOAD_UNKNOWN;s.sampledAt=6000;
        CHECK(kz_signals_valid(s) && !kz_policy_step(&p,&plan,s,45,6000).percent);
        *v=95;s.sampledAt=7000;
        CHECK(!kz_policy_step(&p,&plan,s,45,7000).percent);
        s.sampledAt=11000;
        CHECK(!kz_policy_step(&p,&plan,s,45,8000).percent); // future
        s.sampledAt=8000;
        CHECK(!kz_policy_step(&p,&plan,s,45,12000).percent); // stale
        *v=0;s.sampledAt=13000;
        CHECK(!kz_policy_step(&p,&plan,s,45,13000).percent);
        *v=65;s.sampledAt=16500;
        CHECK(kz_policy_step(&p,&plan,s,45,16500).percent==55);
        CHECK(!kz_policy_step(&p,&plan,s,45,28500).percent);
        *v=88;s.sampledAt=30000;
        CHECK(!kz_policy_step(&p,&plan,s,45,30000).percent);
        s.sampledAt=31000;
        CHECK(kz_policy_step(&p,&plan,s,45,31000).percent==55);
        CHECK(kz_policy_step(&p,&plan,s,45,33000).percent==55);
        CHECK(!kz_policy_step(&p,&plan,s,45,43000).percent);
    }
    puts("PASS CPU/GPU pre-cooling: distinct samples, missing, real zero, stale, repeated, future and expiry");
}

static void cooldown(void) {
    KzPlan plan=make_plan();
    plan.flags=0;
    for (unsigned delay=30;delay<=120;delay*=2) {
        plan.cooldown=delay;
        KzSignals app={.app=KZ_MAXIMUM},empty={0};
        KzPolicy p={0};
        CHECK(kz_policy_step(&p,&plan,app,50,0).percent==100);
        for (unsigned i=0;i<delay;i++) {
            KzDecision d=kz_policy_step(&p,&plan,empty,50,1000+i*1000);
            CHECK(d.percent>=50 && d.delayLeft==delay-i && d.trigger==KZ_COOLDOWN);
        }
        CHECK(!kz_policy_step(&p,&plan,empty,50,1000+delay*1000).percent);
        uint64_t at=200000;
        CHECK(kz_policy_step(&p,&plan,app,50,at).percent==100);
        CHECK(kz_policy_step(&p,&plan,empty,49,at+1000).percent==100);
        CHECK(!kz_policy_step(&p,&plan,empty,45,at+2000).percent);
        CHECK(!kz_policy_step(&p,&plan,empty,50,at+3000).percent);
        CHECK(kz_policy_step(&p,&plan,app,51,at+4000).percent==100);
        CHECK(!kz_policy_step(&p,&plan,(KzSignals){.app=KZ_SYSTEM},51,at+5000).percent);
    }
}

static int demand(KzPolicy *p,const KzPlan *plan,int temp,uint64_t now) {
    return (int)kz_policy_step(p,plan,(KzSignals){0},temp,now).percent;
}

static void step_down(void) {
    KzPlan plan=make_plan();
    KzPolicy p={0};
    for (int i=0;i<90;i++) CHECK(demand(&p,&plan,78,i*1000)==100);
    CHECK(demand(&p,&plan,74,90000)==100);
    CHECK(demand(&p,&plan,78,91000)==100);
    for (int i=92;i<104;i++) CHECK(demand(&p,&plan,77,i*1000)==100);
    CHECK(demand(&p,&plan,77,104000)==97);
    CHECK(demand(&p,&plan,78,104100)==100);
    CHECK(demand(&p,&plan,55,105000)==100);
    CHECK(demand(&p,&plan,55,109999)==100);
    CHECK(demand(&p,&plan,55,110000)==88);
    CHECK(demand(&p,&plan,55,114999)==88);
    CHECK(demand(&p,&plan,55,115000)==76);
    CHECK(demand(&p,&plan,75,115001)==91);
    CHECK(demand(&p,&plan,51,115002)==0);

    // A last-second dip cannot deepen an already pending small drop.
    CHECK(demand(&p,&plan,78,116000)==100);
    for (int i=117;i<129;i++) CHECK(demand(&p,&plan,77,i*1000)==100);
    CHECK(demand(&p,&plan,55,129000)==97);
    CHECK(demand(&p,&plan,77,130000)==97);
    CHECK(demand(&p,&plan,78,131000)==100);
    // A sustained larger decline still gets the shorter delay.
    CHECK(demand(&p,&plan,77,132000)==100);
    CHECK(demand(&p,&plan,75,133000)==100);
    CHECK(demand(&p,&plan,57,138000)==91);
    CHECK(demand(&p,&plan,78,139000)==100);

    // Never strand any 1..7 point difference behind a permanent dead band.
    for (int d=1;d<=12;d++) {
        plan.curve.percent[2]=100-d;
        p=(KzPolicy){0};
        CHECK(demand(&p,&plan,78,0)==100);
        for (int i=1;i<=(d<8?12:5);i++) CHECK(demand(&p,&plan,71,i*1000)==100);
        CHECK(demand(&p,&plan,71,d<8?13000:6000)==100-d);
    }
    puts("PASS step down: transient dips, rebound, 1-12 point gaps, sustained declines and immediate demand");
}

static void hot_cooldown(void) {
    KzPlan plan=make_plan();
    plan.flags=0;
    for (unsigned delay=30;delay<=120;delay*=2) {
        plan.cooldown=delay;
        KzPolicy p={0};
        CHECK(!demand(&p,&plan,91,0));
        CHECK(kz_policy_step(&p,&plan,(KzSignals){.app=KZ_MAXIMUM},60,1000).percent==100);
        for (unsigned i=0;i<delay;i++) {
            int temp=i<delay/3?58:i<delay/2?72:82;
            KzDecision d=kz_policy_step(&p,&plan,(KzSignals){0},temp,2000+i*1000);
            CHECK(d.trigger==KZ_COOLDOWN && d.delayLeft==delay-i);
            CHECK((int)d.percent>=kz_curve_value(&plan.curve,temp));
        }
        CHECK(!demand(&p,&plan,82,2000+delay*1000));
    }
    puts("PASS application-only cooling: retained curve floor until exact 30/60/120-second expiry");
}

// Many possible valid edits. Check each segment at every integer temperature.
static void sweep(void) {
    unsigned n=0;
    for (int a=40;a<=65;a+=2) for (int b=a+3;b<=74;b+=3)
    for (int c=b+3;c<=77;c+=3) for (int d=c+3;d<=80;d+=3) {
        KzCurve curve={{a,b,c,d},{20,35,60,100}};
        CHECK(kz_curve_valid(&curve));
        int last=0;
        for (int temp=0;temp<=85;temp++) {
            int v=kz_curve_value(&curve,temp);
            CHECK(v>=last && v>=20 && v<=100);
            if (temp>=d) CHECK(v==100);
            last=v;
        }
        n++;
    }
    printf("PASS policy: %u custom curves, profiles, power, CPU/GPU, 10-second rise and cooldown\n",n);
}

int main(void) {
    boundaries(); profiles(); prediction(); fresh_load(); cooldown(); step_down(); hot_cooldown(); sweep();
}
