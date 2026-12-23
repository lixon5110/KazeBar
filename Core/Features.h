#ifndef KAZE_FEATURES_H
#define KAZE_FEATURES_H
#include "Fan.h"

typedef struct {
    uint64_t last, since;
    bool ready, high, changing;
} KzLoadGate;

// Supply fresh system-wide samples only. -1 means the driver gave no value.
bool kz_load_step(KzLoadGate *gate, int cpu, int gpu, uint64_t now);
bool kz_night(int minute, int start, int end);

typedef enum { KZ_HEALTHY, KZ_STOPPED, KZ_DEVIATION, KZ_IMBALANCE } KzSymptom;
typedef struct { KzSymptom symptom; int fan; } KzAlert;
typedef struct {
    KzAlert pending;
    uint64_t since, last;
    bool managed;
} KzMonitor;

// Independent, read-only early warning. Does not replace the guard's watchdog.
KzAlert kz_monitor(KzMonitor *state, const KzSnapshot *snapshot, bool managed, uint64_t now);
bool kz_nudge(const KzSnapshot *snapshot, int32_t goals[KZ_MAX_FANS],
              int index, int step, bool linked);
#endif
