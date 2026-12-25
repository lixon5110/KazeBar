#ifndef KAZE_SESSION_H
#define KAZE_SESSION_H
#include "Policy.h"
#include <signal.h>

// Fixed-size local messages. No paths, arbitrary SMC keys or shell commands.
#define KZ_PROTOCOL 0x4b5a0006u
#define KZ_DEADMAN_MS 6000
#define KZ_SETTLE_MS 15000
#define KZ_PROBE_SECONDS 15

typedef enum { KZ_PING = 1, KZ_APPLY, KZ_STOP, KZ_ARM, KZ_TURBO, KZ_PROBE, KZ_RESUME } KzAction;
typedef enum { KZ_STARTING = 1, KZ_ACTIVE, KZ_ENDING, KZ_ENDED, KZ_ARMED, KZ_READY } KzState;

typedef struct {
    uint32_t protocol, action, count, seconds, serial;
    uint32_t hotEdit; // The user saw the high-temperature limits before applying.
    int32_t rpm[KZ_MAX_FANS];
    KzPlan plan;
    KzSignals signals;
} KzRequest;
typedef struct {
    uint32_t count, passed, restored;
    int32_t before[KZ_MAX_FANS], goal[KZ_MAX_FANS], previous[KZ_MAX_FANS], measured[KZ_MAX_FANS];
} KzProbe;
typedef struct {
    uint32_t protocol, state, reason, secondsLeft, serial, boostLeft;
    int32_t goals[KZ_MAX_FANS];
    KzDecision decision;
    KzProbe probe;
} KzReply;

typedef struct {
    int fd;
    KzBus hardware;
    uint64_t (*clockMillis)(void);
    volatile sig_atomic_t *interrupted;
} KzService;

bool kz_duration_ok(uint32_t seconds);
bool kz_turbo_duration_ok(uint32_t seconds);
bool kz_announce(int fd, KzError reason);
KzError kz_serve(KzService service);
int kz_receive(int fd, void *packet, size_t size, size_t *have);
bool kz_send(int fd, const void *packet, size_t size);
#endif
