#ifndef KAZE_METRICS_H
#define KAZE_METRICS_H
#include <mach/mach.h>
#include <stdbool.h>

typedef enum { KzNoBattery, KzOnBattery, KzOnAC } KzSource;
typedef struct {
    host_cpu_load_info_data_t last;
    bool ready;
} KzMeter;
typedef struct {
    int cpu, gpu;  // -1 means not reported
    KzSource power;
} KzMetrics;

// Ordinary process only. Called from the serial sensor queue.
KzMetrics kz_metrics(KzMeter *meter);
#endif
