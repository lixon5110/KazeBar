#include "Policy.h"

int kz_policy_step(KzPolicy *p, bool curve, bool boost, int temp, uint64_t now) {
    if (temp <= 0 || temp >= KZ_LIMIT_C) {
        *p=(KzPolicy){0};
        return 0;
    }
    p->warm=curve && (temp>=55 || (p->warm && temp>51));
    // Start at 30% of each fan's range. Linearly rise to maximum at 78 °C.
    int desired=0;
    if (p->warm) {
        desired=temp>=78 ? 100 : (temp<=55 ? 30 : 30+(temp-55)*70/23);
    }
    if (boost) desired=100;
    if (!desired || desired>p->percent) {
        p->percent=desired;
        p->loweredAt=now;
    } else if (p->percent-desired>=8 && now-p->loweredAt>=5000) {
        p->percent-=p->percent-desired>12 ? 12 : p->percent-desired;
        p->loweredAt=now;
    }
    return p->percent;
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
