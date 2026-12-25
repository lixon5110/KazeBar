#ifndef KAZE_FAN_H
#define KAZE_FAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KZ_MAX_FANS 10
#define KZ_RAISE_C 85
#define KZ_FULL_C 95
#define KZ_MAX_TEMP_C 127
#define KZ_PROBE_LIMIT_C 65
#define KZ_MAX_RPM 16383
#define KZ_KEY(a,b,c,d) ((uint32_t)(a)<<24 | (uint32_t)(b)<<16 | (uint32_t)(c)<<8 | (uint32_t)(d))
#define KZ_FNUM KZ_KEY('F','N','u','m')
#define KZ_TEST KZ_KEY('F','t','s','t')
#define KZ_MASK KZ_KEY('F','S','!',' ')
#define KZ_U8   KZ_KEY('u','i','8',' ')
#define KZ_U16  KZ_KEY('u','i','1','6')
#define KZ_FLAG KZ_KEY('f','l','a','g')
#define KZ_FLT  KZ_KEY('f','l','t',' ')
#define KZ_FPE2 KZ_KEY('f','p','e','2')
#define KZ_SP78 KZ_KEY('s','p','7','8')

typedef enum {
    KZ_OK, KZ_OFFLINE, KZ_FANLESS, KZ_READ_ONLY, KZ_IN_USE, KZ_INVALID,
    KZ_HOT, KZ_WRITE, KZ_VERIFY, KZ_RESTORE, KZ_STALLED, KZ_EXPIRED,
    KZ_DISCONNECTED, KZ_CANCELLED, KZ_SLEEP, KZ_UNAUTHORIZED, KZ_SENSOR,
    KZ_PREPARING, KZ_UNCONFIRMED, KZ_INTEGRITY, KZ_HEADROOM, KZ_ERROR_COUNT
} KzError;

typedef enum { KZ_FOUND, KZ_ABSENT, KZ_IO_ERROR } KzIO;
typedef struct {
    uint32_t type, size;
    uint8_t bytes[32];
} KzValue;

typedef struct {
    void *ctx;
    KzIO (*read)(void *ctx, uint32_t key, KzValue *out);
    bool (*write)(void *ctx, uint32_t key, const KzValue *in);
    // 0 nominal, 1 fair, 2 serious, 3 critical. Unknown values fail closed.
    int (*thermal)(void *ctx);
    // Interruptible on the way in. Cleanup delays must run even after disconnect.
    bool (*delay)(void *ctx, unsigned millis, bool restoring);
    bool appleSilicon;
} KzBus;

typedef struct {
    int rpm, minimum, maximum, target;  // -1 for unknown
    uint32_t modeKey;
    int mode;
    KzValue targetValue, modeValue;
} KzFan;

typedef struct {
    int count, hottest, thermal;
    uint64_t sensors;
    uint16_t mask;
    KzFan fans[KZ_MAX_FANS];
    bool useMask, hasTestKey;
    KzValue testValue;
    KzError status;
} KzSnapshot;

// A zero pair disables avoidance for this fan. Bounds are inclusive.
typedef struct { int32_t low, high; } KzBand;
int kz_avoid(const KzFan *fan, int rpm, KzBand band);

// For a validated sample only. Critical or invalid readings stop control.
typedef enum { KZ_NORMAL, KZ_RAISE_ONLY, KZ_FULL_ONLY } KzCooling;
KzCooling kz_cooling(int temp, int thermal);

typedef enum { KZ_MANUAL_CONTROL, KZ_SMART_CONTROL, KZ_PROBE_CONTROL } KzIntent;
typedef struct {
    KzBus bus;
    KzIntent intent;
    KzCooling cooling;  // Strictest constraint observed during this write.
    KzBand bands[KZ_MAX_FANS];
    KzSnapshot initial;
    uint64_t watchedSensors;
    uint16_t touched, maskBits;
    bool touchedTest, active, restoring;
    int goals[KZ_MAX_FANS];
} KzControl;

uint32_t kz_fan_key(int fan, char a, char b);
int kz_decode_rpm(const KzValue *value);
bool kz_encode_rpm(KzValue *value, int rpm);
int kz_temperature(const KzValue *value);
KzError kz_scan(const KzBus *bus, KzSnapshot *snapshot);
// Refresh the idle baseline, retaining safety checks across an armed session.
KzError kz_preflight(KzControl *control);
KzError kz_validate(const KzSnapshot *snapshot, const int *rpm, int count);
KzError kz_set(KzControl *control, const int *rpm, int count);
// A command may be delayed by authorization or arrive between two checks.
KzError kz_set_manual(KzControl *control, const int *rpm, int count,
                      KzCooling observed, bool allowHotEdit);
KzError kz_start_probe(KzControl *control);
KzError kz_check_sample(KzControl *control, bool checkActual, KzSnapshot *sample);
KzError kz_check(KzControl *control, bool checkActual);
bool kz_restore(KzControl *control);
bool kz_claimed(const KzControl *control);
const char *kz_error_key(KzError error);
#endif
