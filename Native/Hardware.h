#ifndef KAZE_HARDWARE_H
#define KAZE_HARDWARE_H
#include "SMC.h"
#include <IOKit/IOKitLib.h>
typedef struct {
    io_connect_t port;
    KzSMC smc;
} KzHardware;
bool kz_connect(KzHardware *device);
void kz_close(KzHardware *device);
KzBus kz_bus(KzHardware *device);
uint64_t kz_millis(void);
bool kz_translated(void);
#endif
