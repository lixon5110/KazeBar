#include "Policy.h"
#include "Features.h"
#include "Fake.h"

// Deterministic draws keep a failing policy sequence reproducible across builds.
static uint32_t state=0x2b4c6033;
static uint32_t draw(uint32_t n) {
    state^=state<<13;
    state^=state>>17;
    state^=state<<5;
    return state % n;
}

static void night_ranges(void) {
    for(int start=0;start<1440;start++) {
        for(int width=0;width<1440;width++) {
            int end=(start+width)%1440;
            CHECK(kz_night(start,start,end)==(width!=0));
            CHECK(!kz_night(end,start,end));
            int minute=(int)draw(1440);
            CHECK(kz_night(minute,start,end)==((minute-start+1440)%1440<width));
        }
    }
    puts("PASS 2,073,600 start/end night ranges, exact boundaries and random minutes");
}

static void mixed_workloads(void) {
    uint64_t count=0;
    for(int scene=0;scene<1024;scene++) {
        KzSnapshot sys={.count=1+scene%2};
        KzPlan plan={.flags=KZ_CURVE|(scene%3==0?KZ_PREDICT:0),
                     .profile=scene%4==0?KZ_PERFORMANCE:KZ_BALANCED,
                     .curve=kz_default_curve(),.cooldown=scene%5?60:0};
        plan.curve.temperature[0]=40+draw(26);
        for (int k=1;k<4;k++) {
            int low=plan.curve.temperature[k-1]+3, high=80-(3-k)*3;
            plan.curve.temperature[k]=low+draw(high-low+1);
        }
        int pc=20;
        for(int k=0;k<3;k++) {
            pc+=draw(101-pc);
            plan.curve.percent[k]=pc;
        }
        int32_t targets[KZ_MAX_FANS]={0};
        for(int i=0;i<sys.count;i++) {
            KzFan *f=sys.fans+i;
            f->minimum=500+draw(1500);
            f->maximum=f->minimum+2000+draw(9000);
            int span=f->maximum-f->minimum;
            f->rpm=f->minimum+draw(span);
            f->target=f->minimum+draw(span);
            targets[i]=f->target;
            plan.bands[i]=(KzBand){f->minimum+draw(span/2),f->maximum-1-draw(span/2)};
        }
        CHECK(kz_plan_valid(&plan));
        KzPolicy policy={0};
        int temp=42; uint64_t now=10000000;
        for (int j=0;j<3600;j++) {
            now+=500+draw(1500);
            temp+=(int)draw(9)-4;
            if (temp>106 || temp<30) temp=31+draw(75);
            KzSignals s={.sampledAt=now,.cpu=draw(101),.gpu=draw(101),.app=0,.power=0,.night=draw(2)};
            if (draw(2)) s.power=draw(2)?KZ_PERFORMANCE:KZ_ECO;
            if (draw(4)==0) s.app=draw(5)?(KZ_BALANCED+draw(3)):KZ_SYSTEM;
            CHECK(kz_signals_valid(s));
            KzDecision d=kz_policy_step(&policy,&plan,s,temp,now);
            CHECK(d.percent<=100 && d.delayLeft<=plan.cooldown);
            if(s.app==KZ_SYSTEM) CHECK(d.percent==0);
            else {
                CHECK(d.profile==(s.app?s.app:s.night?KZ_ECO:s.power?s.power:plan.profile));
                if(s.app==KZ_MAXIMUM || temp>=80) CHECK(d.percent==100);
                if(d.percent) {
                    int goals[KZ_MAX_FANS]={0};
                    kz_policy_goals(&sys,d.percent,goals);
                    for (int i=0;i<sys.count;i++) {
                        KzFan *f=sys.fans+i;
                        KzBand b=plan.bands[i];
                        int target=kz_avoid(f,goals[i],b);
                        CHECK(target>=f->minimum && target>=f->rpm && target>=f->target);
                        CHECK(target>=(int)goals[i] && target<=f->maximum);
                        CHECK(target<b.low || target>b.high);
                    }
                }
            }
            int index=draw(sys.count); bool linked=draw(2);
            int prior[2]={targets[0],targets[1]};
            int step=draw(2)?1:-1;
            sys.hottest=temp;
            sys.thermal=j%97==0?2:0;
            KzCooling heat=kz_cooling(temp,sys.thermal);
            bool changed=kz_nudge(&sys,targets,index,step,linked);
            if (heat==KZ_FULL_ONLY || (heat==KZ_RAISE_ONLY && step<0)) CHECK(!changed);
            bool moved=false;
            int scale=sys.fans[index].maximum-sys.fans[index].minimum;
            for(int i=0;i<sys.count;i++) {
                CHECK(targets[i]>=sys.fans[i].minimum && targets[i]<=sys.fans[i].maximum);
                if (!changed || (i!=index && !linked)) CHECK(prior[i]==targets[i]);
                int delta=(targets[i]-prior[i])*step;
                CHECK(delta>=0);
                moved|=delta!=0;
                const KzFan *f=&sys.fans[i];
                if (heat==KZ_NORMAL)
                    CHECK(delta<=(50*(f->maximum-f->minimum)+scale-1)/scale);
                if (delta && heat==KZ_RAISE_ONLY) CHECK(targets[i]>=f->target && targets[i]>=f->rpm);
            }
            CHECK(changed==moved);
            count++;
        }
    }
    printf("PASS %llu randomized policy + nudge steps on 1,024 synthetic one- and two-fan systems\n",(unsigned long long)count);
}

static void load_pairs(void) {
    int cases=0;
    unsigned gaps[]={0,1,950,3500,3501,7200};
    for (int gpu=0;gpu<2;gpu++)
    for (unsigned x=0;x<=101;x++) for (unsigned y=0;y<=101;y++)
    for (unsigned j=0;j<sizeof(gaps)/sizeof(*gaps);j++) {
        KzPolicy p={0};
        KzPlan plan={.flags=KZ_CURVE|KZ_PREDICT,.profile=KZ_BALANCED,.curve=kz_default_curve()};
        KzSignals s={.sampledAt=10000};
        uint32_t *v=gpu?&s.gpu:&s.cpu;
        *v=x==101?KZ_LOAD_UNKNOWN:x;
        CHECK(kz_signals_valid(s)&&!kz_policy_step(&p,&plan,s,45,10000).percent);
        *v=y==101?KZ_LOAD_UNKNOWN:y;
        s.sampledAt=10000+gaps[j];
        CHECK(kz_signals_valid(s));
        KzDecision r=kz_policy_step(&p,&plan,s,45,s.sampledAt+100);
        bool fire=gaps[j]>0&&gaps[j]<=3500&&x!=101&&y!=101&&((y>=65&&y>=x+30)||(y>=80&&x>=80));
        CHECK(r.percent==(fire?55u:0u)&&r.trigger==(fire?KZ_LOAD:KZ_BASE));
        cases++;
    }
    printf("PASS %d load pairs including duplicates, gaps, exact thresholds, missing channels and actual zero\n",cases);
}

// Include tiny and highly asymmetric spans to exercise clipping and signed rounding.
static void wheel_edges(void) {
    int ranges[]={1,7,32,49,50,51,70,1750,5000,5331,5509,10001,16382};
    int temperatures[]={44,84,85,91,94,95,127};
    int cases=0;
    const size_t spans=sizeof(ranges)/sizeof(*ranges);
    for (size_t a=0;a<spans;a++) for (size_t b=0;b<spans;b++)
    for (int pos=0;pos<17;pos++) for (int peer=0;peer<17;peer++)
    for (size_t k=0;k<sizeof(temperatures)/sizeof(*temperatures);k++)
    for (int dir=-1;dir<=1;dir+=2) for (int link=0;link<=1;link++)
    for (int j=0;j<=1;j++) {
        int range[]={ranges[a],ranges[b]};
        KzSnapshot s={.hottest=temperatures[k],.count=2,.status=KZ_IN_USE};
        int32_t before[]={1+range[0]*pos/16,1+range[1]*peer/16},goals[KZ_MAX_FANS]={before[0],before[1]};
        for(int i=0;i<2;i++)s.fans[i]=(KzFan){.minimum=1,.maximum=1+range[i],.rpm=before[i],.target=before[i]};
        bool changed=kz_nudge(&s,goals,j,dir,link), moved=false;
        for(int i=0;i<2;i++) {
            int delta=(goals[i]-before[i])*dir;
            CHECK(goals[i]>=1&&goals[i]<=1+range[i]);
            CHECK(delta>=0&&delta<=(50*range[i]+range[j]-1)/range[j]);
            bool allowed=(i==j || link) && s.hottest<95 && (dir>0 || s.hottest<85);
            bool space=dir>0 ? before[i]<1+range[i] : before[i]>1;
            CHECK((delta!=0)==(allowed && space));
            moved|=delta!=0;
        }
        CHECK(changed==moved);
        cases++;
    }
    printf("PASS %d paired wheel events, 13 RPM spans from 1 to 16382, 17x17 positions, both fans, directions and link states at 7 temperatures\n",cases);
}

int main(void) {
    night_ranges();
    load_pairs();
    wheel_edges();
    mixed_workloads();
    return 0;
}
