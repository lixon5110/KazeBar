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

int main(void) {
    night_ranges();
    mixed_workloads();
    return 0;
}
