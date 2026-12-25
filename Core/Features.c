#include "Features.h"
#include "Policy.h"
#include <stdlib.h>

bool kz_load_step(KzLoadGate *g, int cpu, int gpu, uint64_t now) {
    int load=cpu>gpu?cpu:gpu;
    if (load<0 || load>100 || (g->ready && (now<g->last || now-g->last>KZ_LOAD_GAP_MS))) {
        *g=(KzLoadGate){0};
        if (load<0 || load>100) return false;
    }
    g->last=now;
    g->ready=true;
    bool crossing=g->high ? load<40 : load>=70;
    if (!crossing) g->changing=false;
    else if (!g->changing) {
        g->since=now;
        g->changing=true;
    } else if (now-g->since>=(g->high?30000u:10000u)) {
        g->high=!g->high;
        g->changing=false;
    }
    return g->high;
}

bool kz_night(int minute,int start,int end) {
    if (minute<0 || minute>=1440 || start<0 || start>=1440 || end<0 || end>=1440) return false;
    return start>end ? minute>=start || minute<end : minute>=start && minute<end;
}

static KzAlert detect(const KzSnapshot *s,bool managed) {
    int relative[KZ_MAX_FANS]={0};
    bool valid[KZ_MAX_FANS]={false};
    if (s->count<=0 || s->count>KZ_MAX_FANS ||
        (s->status!=KZ_OK && !(managed && s->status==KZ_IN_USE))) return (KzAlert){0};
    KzAlert out={0};
    for (int i=0;i<s->count;i++) {
        const KzFan *f=&s->fans[i];
        if (f->rpm<0 || f->rpm>KZ_MAX_RPM || f->minimum<1 || f->maximum<=f->minimum ||
            f->target<f->minimum || f->target>f->maximum || f->maximum>KZ_MAX_RPM) continue;
        // Stopping at idle and dissimilar left/right hardware are normal.
        // In automatic mode require a warm sensor AND substantial demand.
        if (!managed && (s->hottest<55 || f->target<f->minimum+(f->maximum-f->minimum)/5)) continue;
        if (f->rpm==0) return (KzAlert){KZ_STOPPED,i};
        int difference=f->rpm-f->target;
        valid[i]=true;
        relative[i]=difference*100/f->target;
        if (abs(difference)>250 && abs(difference)>f->target/7 && !out.symptom)
            out=(KzAlert){KZ_DEVIATION,i};
    }
    // Compare errors relative to each fan's own target, never raw RPM.
    if (s->count==2 && valid[0] && valid[1] && abs(relative[0]-relative[1])>=25)
        return (KzAlert){KZ_IMBALANCE,abs(relative[0])>abs(relative[1])?0:1};
    return out;
}

KzAlert kz_monitor(KzMonitor *m,const KzSnapshot *s,bool managed,uint64_t now) {
    KzAlert current=detect(s,managed);
    if (!current.symptom || current.symptom!=m->pending.symptom || current.fan!=m->pending.fan ||
        managed!=m->managed || now<m->last || now-m->last>(managed?3500u:8500u)) {
        m->pending=current;
        m->since=now;
    }
    m->managed=managed;
    m->last=now;
    return now-m->since>=(managed?8000u:15000u) ? current : (KzAlert){0};
}

static int scaled(int offset,int span,int range) {
    // Match Math.round on both sides of the minimum. C division truncates
    // toward zero, so a negative non-integral result needs a floor correction.
    int shifted=offset*span+range/2;
    return shifted/range-(shifted%range<0);
}

bool kz_nudge(const KzSnapshot *s,int32_t goals[KZ_MAX_FANS],int index,int step,bool linked) {
    if (!s || index<0 || index>=s->count || (step!=-1 && step!=1) ||
        s->hottest<=0 || s->hottest>KZ_MAX_TEMP_C || s->thermal<0 ||
        kz_validate(s,goals,s->count)!=KZ_OK) return false;
    KzCooling cooling=kz_cooling(s->hottest,s->thermal);
    if (cooling==KZ_FULL_ONLY || (cooling==KZ_RAISE_ONLY && step<0)) return false;
    const KzFan *f=&s->fans[index];
    int range=f->maximum-f->minimum;
    const int origin=goals[index]-f->minimum;
    bool changed=false;
    for (int i=0;i<s->count;i++) {
        if (!linked && i!=index) continue;
        const KzFan *other=&s->fans[i];
        int span=other->maximum-other->minimum;
        // Scale the movement, not the absolute goal. Fans can start at
        // different ratios. Subtract rounded endpoints to avoid drift.
        int delta=scaled(origin+step*50,span,range)-scaled(origin,span,range);
        int rpm=goals[i]+(delta?delta:step);
        if (rpm<other->minimum) rpm=other->minimum;
        if (rpm>other->maximum) rpm=other->maximum;
        if (cooling==KZ_RAISE_ONLY) {
            if (rpm<other->target) rpm=other->target;
            if (rpm<other->rpm) rpm=other->rpm;
            if (rpm>other->maximum) rpm=other->maximum;
        }
        if (rpm!=goals[i]) changed=true;
        goals[i]=rpm;
    }
    return changed;
}
