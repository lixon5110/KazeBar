#include "Fake.h"
#include "Features.h"
#include "Policy.h"

static void gate(void) {
    KzLoadGate g={0};
    for (int i=0;i<10;i++) CHECK(!kz_load_step(&g,70,-1,i*1000));
    CHECK(!kz_load_step(&g,69,0,10000)); // A brief spike is not sustained.
    for (int i=11;i<21;i++) CHECK(!kz_load_step(&g,15,90,i*1000));
    CHECK(kz_load_step(&g,12,70,21000));
    for (int i=22;i<=51;i++) CHECK(kz_load_step(&g,5,10,i*1000));
    CHECK(kz_load_step(&g,40,-1,52000));
    for (int i=53;i<83;i++) CHECK(kz_load_step(&g,39,-1,i*1000));
    CHECK(!kz_load_step(&g,39,-1,83000));
    for (int i=84;i<=94;i++) kz_load_step(&g,84,99,i*1000);
    CHECK(g.high && !kz_load_step(&g,-1,-1,95000));
    for (int i=84;i<=94;i++) kz_load_step(&g,99,-1,i*1000);
    CHECK(g.high && !kz_load_step(&g,90,90,98000));
    for (int i=0;i<1440;i++) {
        CHECK(kz_night(i,1320,420)==(i>=1320 || i<420));
        CHECK(kz_night(i,60,90)==(i>=60 && i<90));
        CHECK(!kz_night(i,60,60));
    }
    CHECK(!kz_load_step(&g,101,35,99000) && !g.ready);
    CHECK(!kz_load_step(&g,90,0,100000) && !kz_load_step(&g,90,0,95000));
    CHECK(g.since==95000 && !g.high);
    CHECK(!kz_night(0,-1,30) && !kz_night(1200,600,-1) && !kz_night(0,720,1440));
    CHECK(!kz_night(-1,1200,30) && !kz_night(1440,1200,30) && !kz_night(20,1500,30));
    KzPolicy p={0};
    KzPlan plan={.profile=KZ_BALANCED,.curve=kz_default_curve()};
    KzSignals s={.power=KZ_PERFORMANCE,.night=1};
    KzDecision d=kz_policy_step(&p,&plan,s,55,0);
    CHECK(d.profile==KZ_ECO && d.trigger==KZ_NIGHT && d.percent==0);
    CHECK(kz_policy_step(&p,&plan,s,80,1000).percent==100);
    s.app=KZ_MAXIMUM;
    CHECK(kz_policy_step(&p,&plan,s,30,2000).trigger==KZ_APPLICATION);
    s.night=2;
    CHECK(!kz_signals_valid(s));
}

static void acoustics(void) {
    Fake m;
    KzControl c=fake_open(&m,true,2);
    c.intent=KZ_SMART_CONTROL;
    c.bands[0]=(KzBand){2800,3100};
    c.bands[1]=(KzBand){4900,5200};
    int rpm[]={2900,3010};
    CHECK(kz_set(&c,rpm,2)==KZ_OK);
    CHECK(c.goals[0]==3150 && c.goals[1]==3010);
    CHECK(kz_set(&c,(int[]){2300,5050},2)==KZ_OK);
    CHECK(c.goals[0]==2300 && c.goals[1]==5250);
    CHECK(kz_restore(&c));
    c.intent=KZ_MANUAL_CONTROL;
    CHECK(kz_set(&c,rpm,2)==KZ_OK && c.goals[0]==2900);
    CHECK(kz_restore(&c));
    KzFan f={.minimum=1200,.maximum=6000};
    for (int goal=1200;goal<=6000;goal++) {
        int result=kz_avoid(&f,goal,c.bands[0]);
        CHECK(result>=goal && result<=6000 && (result<2800 || result>3100));
        CHECK(kz_avoid(&f,goal,(KzBand){2700,7000})==goal);
    }
    CHECK(kz_avoid(&f,5990,(KzBand){5600,5999})==6000);
    KzPlan plan={.profile=KZ_BALANCED,.curve=kz_default_curve()};
    plan.bands[0]=(KzBand){-1,0}; CHECK(!kz_plan_valid(&plan));
    plan.bands[0]=(KzBand){100,100}; CHECK(!kz_plan_valid(&plan));
    plan.bands[0]=(KzBand){100,INT32_MAX}; CHECK(!kz_plan_valid(&plan));
    plan.bands[0]=(KzBand){100,400}; CHECK(kz_plan_valid(&plan));
}

static void bad_telemetry(void) {
    KzMonitor m={0};
    KzSnapshot s={.count=1,.hottest=65,.fans={{.minimum=1200,.maximum=6000,.target=3100,.rpm=0}}};
    s.status=KZ_IN_USE;
    for (int i=0;i<20;i++) CHECK(!kz_monitor(&m,&s,false,i*1000).symptom);
    for (int i=0;i<=8;i++) kz_monitor(&m,&s,true,i*1000);
    CHECK(kz_monitor(&m,&s,true,9000).symptom==KZ_STOPPED);
    CHECK(!kz_monitor(&m,&s,true,1000).symptom); // clock moved backwards
    s.status=KZ_READ_ONLY;
    CHECK(!kz_monitor(&m,&s,true,1200).symptom);
    s.status=KZ_OK;
    CHECK(!kz_monitor(&m,&s,true,2000).symptom);
    CHECK(!kz_monitor(&m,&s,false,3000).symptom && m.since==3000);
    CHECK(!kz_monitor(&m,&s,false,12100).symptom && m.since==12100);
    KzFan invalid[]={
        {.minimum=1200,.maximum=6000,.target=3100,.rpm=-1},
        {.minimum=0,.maximum=6000,.target=3100},
        {.minimum=1200,.maximum=1200,.target=1200},
        {.minimum=1200,.maximum=6000,.target=6100},
        {.minimum=1200,.maximum=INT32_MAX,.target=3100}
    };
    for (size_t j=0;j<sizeof(invalid)/sizeof(*invalid);j++) {
        s.fans[0]=invalid[j];
        for (int i=0;i<15;i++) CHECK(!kz_monitor(&m,&s,true,i*1000).symptom);
    }
    s.fans[0]=(KzFan){.minimum=1200,.maximum=6000,.target=1200,.rpm=0};
    for (int i=0;i<=20;i++) CHECK(!kz_monitor(&m,&s,false,i*1000).symptom);
    s.count=0;CHECK(!kz_monitor(&m,&s,true,0).symptom);
    s.count=KZ_MAX_FANS+1;CHECK(!kz_monitor(&m,&s,true,0).symptom);
    int32_t goals[KZ_MAX_FANS]={0};
    CHECK(!kz_nudge(&s,goals,-1,1,true));
}

static void monitoring(void) {
    KzSnapshot s={.count=2,.hottest=40,.fans={
        {.minimum=1200,.maximum=6200,.target=2700,.rpm=0},
        {.minimum=1400,.maximum=6400,.target=5200,.rpm=0}}};
    KzMonitor m={0};
    for (int i=0;i<60;i++) CHECK(!kz_monitor(&m,&s,false,i*1000).symptom);
    s.fans[1].rpm=5200;
    for (int i=0;i<8;i++) CHECK(!kz_monitor(&m,&s,true,i*1000).symptom);
    CHECK(kz_monitor(&m,&s,true,8000).symptom==KZ_STOPPED);
    s.fans[0].rpm=2700;
    for (int i=9;i<45;i++) CHECK(!kz_monitor(&m,&s,true,i*1000).symptom);
    s.fans[1].rpm=3900;
    for (int i=45;i<54;i++) kz_monitor(&m,&s,true,i*1000);
    KzAlert alert=kz_monitor(&m,&s,true,54000);
    CHECK(alert.symptom==KZ_IMBALANCE && alert.fan==1);
    s.fans[1].rpm=4200;
    CHECK(!kz_monitor(&m,&s,true,55000).symptom);
    for (int i=56;i<64;i++) kz_monitor(&m,&s,true,i*1000);
    CHECK(kz_monitor(&m,&s,true,64000).symptom==KZ_DEVIATION);
    CHECK(!kz_monitor(&m,&s,true,74000).symptom);
    s.hottest=60; s.fans[1].rpm=0;
    for (int i=0;i<3;i++) CHECK(!kz_monitor(&m,&s,false,i*5000).symptom);
    CHECK(kz_monitor(&m,&s,false,15000).symptom==KZ_STOPPED);
    s.fans[1].target=0;
    CHECK(!kz_monitor(&m,&s,false,16000).symptom);
    int32_t goals[KZ_MAX_FANS]={2700,5200};
    CHECK(kz_nudge(&s,goals,1,1,false) && goals[0]==2700 && goals[1]==5250);
    CHECK(kz_nudge(&s,goals,0,-1,true) && goals[0]==2650 && goals[1]==5200);
    s.hottest=91;
    goals[1]=5600;
    CHECK(!kz_nudge(&s,goals,1,-1,false) && goals[1]==5600);
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[0]==2700 && goals[1]==5650);
    s.thermal=2;
    CHECK(!kz_nudge(&s,goals,0,1,true));
    s.thermal=0;s.hottest=95;
    CHECK(!kz_nudge(&s,goals,1,1,false));
    s.hottest=60;goals[0]=2650;
    s.fans[1].maximum=7400;
    goals[1]=3140;
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[1]==3200);
    goals[0]=6190;
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[0]==6200 && goals[1]==3260);
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[0]==6200 && goals[1]==3320);
    goals[1]=7380;
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[0]==6200 && goals[1]==7400);
    CHECK(!kz_nudge(&s,goals,0,1,true) && !kz_nudge(&s,goals,2,-1,false));
    CHECK(!kz_nudge(&s,goals,0,0,true));
    goals[1]=0;
    CHECK(!kz_nudge(&s,goals,0,-1,true));
    goals[1]=3100;
    s.fans[1].maximum=INT32_MAX;
    CHECK(!kz_nudge(&s,goals,0,-1,true) && goals[0]==6200 && goals[1]==3100);
    s.fans[1].maximum=7400;
    s.fans[0].minimum=INT32_MIN;
    CHECK(!kz_nudge(&s,goals,0,-1,true));
    s.fans[0].minimum=6200;
    CHECK(kz_validate(&s,goals,2)==KZ_INVALID);
    s.count=1;
    s.fans[0]=(KzFan){.minimum=1200,.maximum=6000,.target=3000,.rpm=INT32_MAX};
    for (int i=0;i<20;i++) CHECK(!kz_monitor(&m,&s,true,i*1000).symptom);
}

static void wheel_direction(void) {
    KzSnapshot s={.count=2,.hottest=60,.fans={
        {.minimum=1200,.maximum=6200,.target=2700,.rpm=2700},
        {.minimum=1400,.maximum=6400,.target=5200,.rpm=5200}}};
    int32_t goals[KZ_MAX_FANS]={2700,5200};
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[0]==2750 && goals[1]==5250);
    CHECK(kz_nudge(&s,goals,1,-1,true) && goals[0]==2700 && goals[1]==5200);
    // Near the first fan's minimum, the two mapped endpoints straddle
    // zero at +4.5 and -40.5. A detent is exactly 45 RPM, never 46.
    s.fans[1].maximum=5900;
    goals[0]=1205;goals[1]=5200;
    CHECK(kz_nudge(&s,goals,0,-1,true) && goals[0]==1200 && goals[1]==5155);
    s.fans[1].maximum=6400;
    goals[0]=2700;goals[1]=5200;
    s.hottest=91;
    s.fans[1].rpm=5540;
    CHECK(kz_nudge(&s,goals,0,1,true) && goals[0]==2750 && goals[1]==5540);
    CHECK(!kz_nudge(&s,goals,1,-1,true) && goals[0]==2750 && goals[1]==5540);
    s.hottest=-1;
    CHECK(!kz_nudge(&s,goals,1,1,true));
    s.hottest=63;s.thermal=-1;
    CHECK(!kz_nudge(&s,goals,1,1,true));
    s.thermal=0;
    s.fans[1].maximum=6731;
    goals[0]=1200;goals[1]=1400;
    for (int i=1;i<=100;i++) {
        CHECK(kz_nudge(&s,goals,0,1,true));
        CHECK(goals[0]==1200+50*i && goals[1]==1400+(i*5331+50)/100);
    }
    for (int i=99;i>=0;i--) {
        CHECK(kz_nudge(&s,goals,0,-1,true));
        CHECK(goals[0]==1200+50*i && goals[1]==1400+(i*5331+50)/100);
    }
}

int main(void) {
    gate(); acoustics(); monitoring(); bad_telemetry(); wheel_direction();
    puts("PASS features: sustained load, night, separate safe bands, idle stop, unequal targets, linked wheel");
}
