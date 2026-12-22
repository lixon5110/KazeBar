#ifndef KAZE_SMC_H
#define KAZE_SMC_H
#include "Fan.h"

// AppleSMC user-client method 2. Both supported 64-bit ABIs use this layout.
// The bytes between the key and the metadata are unused for these commands.
typedef struct {
    uint32_t key;
    uint8_t reserved[24];
    uint32_t size, type;
    uint8_t attributes;
    uint8_t padding[3];
    uint8_t result, status, command, pad;
    uint32_t index;
    uint8_t bytes[32];
} KzFrame;
typedef KzIO (*KzTransport)(void *, const KzFrame *, KzFrame *, size_t *);
typedef struct {
    uint32_t key, size, type;
    bool absent;
} KzMetadata;
typedef struct {
    void *context;
    KzTransport call;
    KzMetadata metadata[128];
    size_t count;
} KzSMC;

KzIO kz_smc_read(KzSMC *smc, uint32_t key, KzValue *value);
bool kz_smc_write(KzSMC *smc, uint32_t key, const KzValue *value);
#endif
