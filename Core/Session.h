#ifndef KAZE_SESSION_H
#define KAZE_SESSION_H
#include "Fan.h"
#include <signal.h>

// Fixed-size local messages. No paths, arbitrary SMC keys or shell commands.
#define KZ_PROTOCOL 0x4b5a0002u
#define KZ_DEADMAN_MS 6000
#define KZ_SETTLE_MS 15000

typedef enum { KZ_PING = 1, KZ_APPLY, KZ_STOP, KZ_ARM } KzAction;
typedef enum { KZ_STARTING = 1, KZ_ACTIVE, KZ_ENDING, KZ_ENDED, KZ_ARMED } KzState;
#define KZ_CURVE 1u
#define KZ_BOOST 2u
typedef struct {
    uint32_t protocol, action, count, seconds;
    uint32_t policyFlags;
    int32_t rpm[KZ_MAX_FANS];
} KzRequest;
typedef struct {
    uint32_t protocol, state, reason, secondsLeft;
} KzReply;

typedef struct {
    int fd;
    KzBus hardware;
    uint64_t (*clockMillis)(void);
    volatile sig_atomic_t *interrupted;
} KzService;

bool kz_duration_ok(uint32_t seconds);
KzError kz_serve(KzService service);
int kz_receive(int fd, void *packet, size_t size, size_t *have);
bool kz_send(int fd, const void *packet, size_t size);
#endif
