#include "Policy.h"

KzCurve kz_default_curve(void) {
    return (KzCurve){{55,63,71,78},{30,54,79,100}};
}

bool kz_curve_valid(const KzCurve *c) {
    if (!c || c->temperature[0]>65 || c->percent[KZ_NODES-1]!=100) return false;
    for (int i=0;i<KZ_NODES;i++) {
        if (c->temperature[i]<40 || c->temperature[i]>80 ||
            c->percent[i]<20 || c->percent[i]>100) return false;
        if (i && (c->temperature[i]-c->temperature[i-1]<3 ||
                  c->percent[i]<c->percent[i-1])) return false;
    }
    return true;
}

bool kz_plan_valid(const KzPlan *p) {
    if (!p) return false;
    for (unsigned i=0;i<KZ_MAX_FANS;i++) {
        KzBand b=p->bands[i];
        if (!b.low && !b.high) continue;
        if (b.low<1 || b.high<=b.low || b.high>=KZ_MAX_RPM) return false;
    }
    return !(p->flags & ~(KZ_CURVE|KZ_PREDICT)) &&
        (p->profile==KZ_BALANCED || p->profile==KZ_PERFORMANCE) &&
        (p->cooldown==0 || p->cooldown==30 || p->cooldown==60 || p->cooldown==120) &&
        kz_curve_valid(&p->curve);
}

bool kz_signals_valid(KzSignals s) {
    return s.app<=KZ_MAXIMUM && s.app!=KZ_ECO &&
        (!s.power || s.power==KZ_ECO || s.power==KZ_PERFORMANCE) &&
        s.cpu<=100 && s.gpu<=100 && s.night<=1;
}

int kz_curve_value(const KzCurve *c, int temp) {
    if (temp<=c->temperature[0]) return c->percent[0];
    for (int i=1;i<KZ_NODES;i++) {
        if (temp>c->temperature[i]) continue;
        int range=c->temperature[i]-c->temperature[i-1];
        return c->percent[i-1]+(temp-c->temperature[i-1])*
            (c->percent[i]-c->percent[i-1])/range;
    }
    return 100;
}

static bool high(uint32_t current, uint32_t previous) {
    return (current>=65 && current>=previous+30) || (current>=80 && previous>=80);
}

static void trend(KzPolicy *p, KzSignals s, int temp, uint64_t now) {
    bool rise=false;
    for (unsigned i=0;i<11;i++) {
        if (p->recent[i].temp>0 && now-p->recent[i].time<=10000 &&
            temp-p->recent[i].temp>=10) rise=true;
    }
    if (rise || high(s.cpu,p->previousCPU) || high(s.gpu,p->previousGPU)) {
        p->boostEnd=now+12000;
        p->lastBoost=rise?KZ_RISE:KZ_LOAD;
    }
    p->previousCPU=s.cpu;
    p->previousGPU=s.gpu;
    p->recent[p->index].time=now;
    p->recent[p->index].temp=temp;
    p->index=(p->index+1)%11;
}

KzDecision kz_policy_step(KzPolicy *p, const KzPlan *plan, KzSignals s,
                          int temp, uint64_t now) {
    KzDecision out={0};
    if (temp<=0 || temp>KZ_MAX_TEMP_C) {
        *p=(KzPolicy){0};
        return out;
    }
    if (plan->profile==KZ_MAXIMUM) {
        return (KzDecision){.profile=KZ_MAXIMUM,.percent=100};
    }
    out.profile=s.app?s.app:s.night?KZ_ECO:s.power?s.power:plan->profile;
    out.trigger=s.app?KZ_APPLICATION:s.night?KZ_NIGHT:s.power?KZ_POWER:KZ_BASE;
    if (out.profile==KZ_SYSTEM) {
        *p=(KzPolicy){0};
        return out;
    }
    if (s.app || temp<=45) {
        p->delayEnd=0;
    } else if (p->previousApp && plan->cooldown && p->percent>0) {
        p->delayEnd=now+(uint64_t)plan->cooldown*1000;
        p->delayPercent=p->percent;
    }
    p->previousApp=s.app;
    int desired=0;
    bool curve=(plan->flags & KZ_CURVE) || s.app || s.night || s.power;
    const KzCurve *c=&plan->curve;
    int effective=temp+(out.profile==KZ_PERFORMANCE ? 7 : out.profile==KZ_ECO ? -4 : 0);
    p->warm=curve && (effective>=c->temperature[0] || (p->warm && effective>c->temperature[0]-4));
    if (p->warm) desired=temp>=80 ? 100 : kz_curve_value(c,effective);
    if (plan->flags & KZ_PREDICT) {
        trend(p,s,temp,now);
        int ahead=out.profile==KZ_PERFORMANCE ? 70 : out.profile==KZ_ECO ? 40 : 55;
        int projected=kz_curve_value(c,effective+(out.profile==KZ_ECO ? 2 : 5));
        if (projected>ahead) ahead=projected;
        if (curve && temp>=40 && now<p->boostEnd && desired<ahead) {
            desired=ahead;
            out.trigger=p->lastBoost;
        }
    }
    if (out.profile==KZ_MAXIMUM) {
        desired=100;
        out.trigger=KZ_APPLICATION;
    }
    if (now<p->delayEnd && plan->cooldown) {
        // Taper the previous demand to half while retaining any hotter curve.
        out.delayLeft=(uint32_t)((p->delayEnd-now+999)/1000);
        int tail=p->delayPercent*(int)(plan->cooldown+out.delayLeft)/(2*(int)plan->cooldown);
        if (tail>desired) {
            desired=tail;
            out.trigger=KZ_COOLDOWN;
        }
    }
    if (desired && temp>=KZ_RAISE_C) desired=100;
    if (!desired || desired>p->percent) {
        p->percent=desired;
        p->loweredAt=now;
    } else if (p->percent-desired>=8 && now-p->loweredAt>=5000) {
        p->percent-=p->percent-desired>12 ? 12 : p->percent-desired;
        p->loweredAt=now;
    }
    out.percent=(uint32_t)p->percent;
    return out;
}

void kz_policy_goals(const KzSnapshot *system,int percent,int *rpm) {
    for (int i=0;i<system->count;i++) {
        const KzFan *fan=&system->fans[i];
        int goal=fan->minimum+(fan->maximum-fan->minimum)*percent/100;
        // Preserve the pre-boost demand observed while macOS was in control.
        if (goal<fan->target) goal=fan->target;
        if (goal<fan->rpm) goal=fan->rpm;
        rpm[i]=goal>fan->maximum ? fan->maximum : goal;
    }
}
