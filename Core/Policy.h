#ifndef KAZE_POLICY_H
#define KAZE_POLICY_H
#include "Fan.h"

typedef struct {
    bool warm;
    int percent;
    uint64_t loweredAt;
} KzPolicy;

// Called once per controller sample. Zero means macOS owns the fan.
int kz_policy_step(KzPolicy *policy, bool curve, bool boost, int temp, uint64_t now);
void kz_policy_goals(const KzSnapshot *system, int percent, int *rpm);
#endif
