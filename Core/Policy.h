#ifndef KAZE_POLICY_H
#define KAZE_POLICY_H
#include "Fan.h"

#define KZ_NODES 4
#define KZ_CURVE 1u
#define KZ_PREDICT 2u
#define KZ_LOAD_UNKNOWN 255u
#define KZ_LOAD_GAP_MS 3500u

// Profile order also resolves competing application rules.
typedef enum {
    KZ_NONE, KZ_SYSTEM, KZ_ECO, KZ_BALANCED, KZ_PERFORMANCE, KZ_MAXIMUM
} KzProfile;
typedef enum {
    KZ_BASE, KZ_APPLICATION, KZ_POWER, KZ_LOAD, KZ_RISE, KZ_COOLDOWN, KZ_NIGHT
} KzTrigger;
typedef struct { int32_t temperature[KZ_NODES], percent[KZ_NODES]; } KzCurve;
typedef struct {
    uint32_t flags, profile, cooldown;
    KzCurve curve;
    KzBand bands[KZ_MAX_FANS];
} KzPlan;
typedef struct {
    uint32_t app, power, cpu, gpu, night;
    uint64_t sampledAt; // Monotonic load sample time, zero when no reading is available.
} KzSignals;
typedef struct { uint32_t profile, trigger, percent, delayLeft; } KzDecision;

typedef struct { uint64_t since; int peak; } KzDrop;
typedef struct {
    bool warm;
    uint32_t previousApp, previousCPU, previousGPU, index, lastBoost;
    int percent, delayPercent;
    KzDrop lower, deep;
    uint64_t delayEnd, boostEnd, loadAt;
    struct { uint64_t time; int temp; } recent[11];
} KzPolicy;

KzCurve kz_default_curve(void);
bool kz_curve_valid(const KzCurve *curve);
bool kz_plan_valid(const KzPlan *plan);
bool kz_signals_valid(KzSignals signals);
int kz_curve_value(const KzCurve *curve, int temp);
// Called once per controller sample. A zero percent leaves control to macOS.
KzDecision kz_policy_thermal(KzPolicy *policy, const KzPlan *plan, KzSignals signals,
                             int temp, bool serious, uint64_t now);
// History and curve previews have temperatures only.
static inline KzDecision kz_policy_step(KzPolicy *policy, const KzPlan *plan, KzSignals signals,
                                        int temp, uint64_t now) {
    return kz_policy_thermal(policy,plan,signals,temp,false,now);
}
void kz_policy_goals(const KzSnapshot *system, int percent, int *rpm);
#endif
