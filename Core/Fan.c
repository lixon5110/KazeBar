#include "Fan.h"
#include <math.h>
#include <string.h>

_Static_assert(sizeof(float) == 4, "AppleSMC flt values are 32-bit");

const char *kz_error_key(KzError error) {
    static const char *const keys[] = {
        "ok", "offline", "fanless", "readOnly", "inUse", "invalid", "hot",
        "write", "verify", "restore", "stalled", "expired", "disconnected",
        "cancelled", "sleep", "unauthorized", "sensor", "preparing", "unconfirmed", "integrity", "headroom"
    };
    _Static_assert(sizeof(keys) / sizeof(*keys) == KZ_ERROR_COUNT, "missing status text");
    return (unsigned)error < KZ_ERROR_COUNT ? keys[error] : "unconfirmed";
}

uint32_t kz_fan_key(int fan, char a, char b) {
    if (fan < 0 || fan >= KZ_MAX_FANS) return 0;
    return KZ_KEY('F', '0' + fan, a, b);
}

static int be16(const KzValue *v) {
    return (v->bytes[0] << 8) | v->bytes[1];
}

static int flag(const KzValue *v) {
    if (v->size != 1 || (v->type != KZ_U8 && v->type != KZ_FLAG)) return -1;
    return v->bytes[0];
}

int kz_decode_rpm(const KzValue *v) {
    if (v->type == KZ_FLT && v->size == 4) {
        float r;
        memcpy(&r, v->bytes, sizeof(r));
        return (isfinite(r) && r >= 0 && r <= KZ_MAX_RPM) ? (int)(r + 0.5f) : -1;
    }
    if (v->type == KZ_FPE2 && v->size == 2) return be16(v) >> 2;
    if (v->type == KZ_U16 && v->size == 2 && be16(v) <= KZ_MAX_RPM) return be16(v);
    return -1;
}

bool kz_encode_rpm(KzValue *v, int rpm) {
    if (rpm <= 0 || rpm > KZ_MAX_RPM) return false;
    if (v->type == KZ_FLT && v->size == 4) {
        float r = (float)rpm;
        memcpy(v->bytes, &r, sizeof(r));
        return true;
    }
    if (v->type == KZ_FPE2 && v->size == 2) {
        v->bytes[0] = (uint8_t)(rpm >> 6);
        v->bytes[1] = (uint8_t)(rpm << 2);
        return true;
    }
    return false;
}

int kz_temperature(const KzValue *v) {
    float t;
    if (v->type == KZ_FLT && v->size == 4) memcpy(&t, v->bytes, sizeof(t));
    else if (v->type == KZ_SP78 && v->size == 2) t = (float)(int16_t)be16(v) / 256;
    else return -1;
    return (isfinite(t) && t >= 1 && t < 127) ? (int)(t + 0.5f) : -1;
}

static int hottest(const KzBus *b) {
    // Only known CPU/GPU temperature channels. Missing keys are common.
    static const char keys[][5] = {
        "TC0P","TC0D","TC0E","TC0F","TC0H","TCXC","TCGC","TCMz","TG0D","TG0P",
        "TG1D","TC1C","TC2C","Tp01","Tp05","Tp09","Tp0D","Tp0H","Tp0L","Tp0P",
        "Tp0E","Tp0T","Tp0X","Tp3P","Tp0b","Tp0f","Tp0j","Tp0n","Tp0r","Tp0v","Tp0z",
        "Tp0g","Tp0h","Tp1V","Tp1Y","Tp1b","Tp1e","Tp1h","Tp1k","Tp1n","Tp1q",
        "Te05","Te0L","Te0P","Te0S","Te09","Te0D","Tg05","Tg0D","Tg0L","Tg0T","Tg0P"
    };
    int max = -1;
    for (size_t i=0; i<sizeof(keys)/sizeof(*keys); ++i) {
        const char *s = keys[i];
        KzValue v;
        if (b->read(b->ctx, KZ_KEY(s[0],s[1],s[2],s[3]), &v) != KZ_FOUND) continue;
        int t = kz_temperature(&v);
        if (t > max) max = t;
    }
    return max;
}

static int speed(const KzBus *b, int fan, char a, char d, KzValue *out) {
    KzValue tmp = {0};
    if (b->read(b->ctx, kz_fan_key(fan,a,d), &tmp) != KZ_FOUND) return -1;
    if (out) *out = tmp;
    return kz_decode_rpm(&tmp);
}

static KzIO get_mask(const KzBus *b, KzValue *v) {
    KzIO result = b->read(b->ctx, KZ_MASK, v);
    if (result == KZ_FOUND && (v->type != KZ_U16 || v->size != 2)) return KZ_IO_ERROR;
    return result;
}

static int fan_count(const KzBus *b) {
    KzValue v;
    if (b->read(b->ctx, KZ_FNUM, &v) != KZ_FOUND || v.type != KZ_U8) return -1;
    return flag(&v);
}

static bool automatic(int mode) { return mode == 0 || mode == 3; }

static KzError heat(int thermal, int cpu) {
    if (thermal < 0 || thermal > 3) return KZ_SENSOR;
    if (thermal >= 2 || cpu >= KZ_LIMIT_C) return KZ_HOT;
    return KZ_OK;
}

static KzError control_heat(const KzControl *c,int thermal,int temp) {
    KzError err=heat(thermal,temp);
    if (err) return err;
    if (temp<=0) return KZ_SENSOR;
    if (c->intent==KZ_PROBE_CONTROL && (thermal!=0 || temp>=KZ_PROBE_LIMIT_C)) return KZ_HOT;
    return KZ_OK;
}

KzError kz_scan(const KzBus *b, KzSnapshot *s) {
    memset(s, 0, sizeof(*s));
    s->thermal = b->thermal(b->ctx);
    s->hottest = -1;
    int n = fan_count(b);
    if (n < 0) return s->status = KZ_OFFLINE;
    if (n == 0) return s->status = KZ_FANLESS;
    if (n > KZ_MAX_FANS) return s->status = KZ_READ_ONLY;
    s->count = n;
    s->hottest = hottest(b);
    bool invalid = false, busy = false;
    if (!b->appleSilicon) {
        KzValue mask;
        KzIO r = get_mask(b,&mask);
        if (r == KZ_FOUND) {
            s->useMask = true;
            if (be16(&mask) & ((1 << n)-1)) busy = true;
        } else if (r == KZ_IO_ERROR) invalid = true;
    } else {
        KzIO r = b->read(b->ctx, KZ_TEST, &s->testValue);
        if (r == KZ_FOUND && flag(&s->testValue) >= 0) {
            s->hasTestKey = true;
            if (flag(&s->testValue) != 0) busy = true;
        }
        // Missing Ftst does not rule out a direct per-fan mode switch.
    }
    for (int i=0; i<n; ++i) {
        KzFan *f = &s->fans[i];
        f->rpm = speed(b,i,'A','c',NULL);
        f->minimum = speed(b,i,'M','n',NULL);
        f->maximum = speed(b,i,'M','x',NULL);
        f->target = speed(b,i,'T','g',&f->targetValue);
        if (f->minimum == 0 && f->maximum > 0) {
            // A stopped fan in automatic mode is not a valid manual target.
            f->minimum = f->maximum >= 3000 ? 1200 : (f->maximum + 2) / 3;
        }
        KzValue test = f->targetValue;
        if (f->rpm < 0 || f->minimum <= 0 || f->maximum <= f->minimum ||
            f->target < 0 || !kz_encode_rpm(&test, f->maximum)) invalid = true;
        uint32_t key = kz_fan_key(i, b->appleSilicon ? 'm' : 'M', 'd');
        KzIO r = b->read(b->ctx, key, &f->modeValue);
        if (b->appleSilicon && r == KZ_ABSENT) {
            key = kz_fan_key(i,'M','d');
            r = b->read(b->ctx, key, &f->modeValue);
        }
        if (r == KZ_FOUND) {
            f->modeKey = key;
            f->mode = flag(&f->modeValue);
            if (f->mode == 1) busy = true;
            else if (!automatic(f->mode)) invalid = true;
        } else if (r != KZ_ABSENT || !s->useMask) invalid = true;
    }
    if (invalid) return s->status = KZ_READ_ONLY;
    if (busy) return s->status = KZ_IN_USE;
    KzError status=heat(s->thermal,s->hottest);
    if (status==KZ_OK && s->hottest<=0) status=KZ_SENSOR;
    return s->status=status;
}

KzError kz_validate(const KzSnapshot *s, const int *rpm, int n) {
    if (n != s->count || n < 1 || n > KZ_MAX_FANS || !rpm) return KZ_INVALID;
    for (int i=0; i<n; ++i) {
        const KzFan *f = &s->fans[i];
        if (rpm[i] < f->minimum || rpm[i] > f->maximum || rpm[i] <= 0 ||
            rpm[i] > KZ_MAX_RPM) return KZ_INVALID;
    }
    return KZ_OK;
}

static int read_mode(const KzBus *b, uint32_t key) {
    KzValue v;
    return b->read(b->ctx, key, &v) == KZ_FOUND ? flag(&v) : -1;
}

static bool write_mode(const KzBus *b, uint32_t key, KzValue v, int mode) {
    if (flag(&v) < 0) return false;
    v.bytes[0] = (uint8_t)mode;
    return b->write(b->ctx,key,&v);
}

static bool set_mask(const KzBus *b, uint16_t bits, bool enabled) {
    KzValue v;
    if (get_mask(b,&v) != KZ_FOUND) return false;
    uint16_t now = (uint16_t)be16(&v);
    uint16_t next = enabled ? (now | bits) : (now & ~bits);
    if (next == now && enabled) return true;
    v.bytes[0] = (uint8_t)(next >> 8);
    v.bytes[1] = (uint8_t)next;
    return b->write(b->ctx,KZ_MASK,&v);
}

bool kz_claimed(const KzControl *c) {
    return c->touched || c->maskBits || c->touchedTest;
}

static bool released(const KzControl *c) {
    const KzBus *b=&c->bus;
    if (c->touchedTest && read_mode(b,KZ_TEST) != 0) return false;
    if (c->maskBits) {
        KzValue v;
        if (get_mask(b,&v)!=KZ_FOUND || (be16(&v)&c->maskBits)) return false;
    }
    for (int i=0;i<c->initial.count;++i) {
        const KzFan *f=&c->initial.fans[i];
        if ((c->touched & (1u<<i)) && f->modeKey && !automatic(read_mode(b,f->modeKey)))
            return false;
    }
    return true;
}

bool kz_restore(KzControl *c) {
    const KzBus *b=&c->bus;
    c->active=false;
    if (!kz_claimed(c)) return true;
    // A cancelled or failed write can still be in the firmware queue.
    // Explicitly request automatic even when a first read still says auto.
    // 3 is a system-reported state, not a mode the app should force.
    for (int i=0;i<c->initial.count;++i) {
        const KzFan *f=&c->initial.fans[i];
        if ((c->touched & (1u<<i)) && f->modeKey)
            write_mode(b,f->modeKey,f->modeValue,0);
    }
    if (c->maskBits) set_mask(b,c->maskBits,false);
    if (c->touchedTest) write_mode(b,KZ_TEST,c->initial.testValue,0);
    // Require stable readback after the normal SMC propagation delay.
    bool previous=false;
    for (unsigned poll=1;poll<=9;++poll) {
        b->delay(b->ctx,200,true);
        bool clear=released(c);
        if (poll>=9 && clear && previous) {
            c->touched=c->maskBits=0;
            c->touchedTest=false;
            return true;
        }
        previous=clear;
    }
    return false; // Caller retries while keeping ownership information.
}

static KzError settle(KzControl *c, unsigned ms) {
    const KzBus *b=&c->bus;
    if (!b->delay(b->ctx,ms,false)) return KZ_CANCELLED;
    int temp=hottest(b);
    return control_heat(c,b->thermal(b->ctx),temp);
}

static KzError enter_mode(KzControl *c, int i) {
    const KzBus *b = &c->bus;
    const KzFan *f = &c->initial.fans[i];
    uint16_t bit = (uint16_t)(1u << i);
    if (c->initial.useMask) {
        KzValue current;
        if (get_mask(b,&current)!=KZ_FOUND) return KZ_SENSOR;
        if (be16(&current)&bit) return KZ_IN_USE;
    }
    if (f->modeKey) {
        if (!automatic(read_mode(b,f->modeKey))) return KZ_IN_USE;
        c->touched |= bit;
        if (c->initial.useMask) c->maskBits |= bit;
        bool success = write_mode(b,f->modeKey,f->modeValue,1);
        if (!success && b->appleSilicon && c->initial.hasTestKey) {
            // Some Apple Silicon firmware requires the shared fan-test flag.
            // Try the direct route first and never adopt another app's flag.
            if (!c->touchedTest) {
                // The global test switch can suspend system thermal control.
                // Do not use it without a direct temperature channel.
                if (c->initial.hottest<0) return KZ_SENSOR;
                if (read_mode(b,KZ_TEST)!=0) return KZ_IN_USE;
                c->touchedTest=true;
                bool accepted=false;
                for (int attempt=0;attempt<15;++attempt) {
                    if (!accepted) accepted=write_mode(b,KZ_TEST,c->initial.testValue,1);
                    if (read_mode(b,KZ_TEST)==1) break;
                    KzError err=settle(c,100);
                    if (err) return err;
                }
                if (read_mode(b,KZ_TEST)!=1) return KZ_WRITE;
            }
            for (int attempt=0; attempt<80 && !success; ++attempt) {
                if (attempt%5==0) {
                    KzError temp=settle(c,100);
                    if (temp) return temp;
                } else if (!b->delay(b->ctx,100,false)) return KZ_CANCELLED;
                success = write_mode(b,f->modeKey,f->modeValue,1);
            }
        }
        if (!success) return KZ_WRITE;
    }
    if (c->initial.useMask) {
        c->maskBits |= bit;
        // The previous fan's bit may still be queued. Preserve all bits we
        // claimed as well as unrelated bits from the controller's last read.
        if (!set_mask(b,c->maskBits,true)) return KZ_WRITE;
    }
    return KZ_OK;
}

static KzError target(KzControl *c, int fan, int goal) {
    const KzBus *b = &c->bus;
    KzValue v = c->initial.fans[fan].targetValue;
    if (!kz_encode_rpm(&v,goal)) return KZ_INVALID;
    // A successful write may take a second to become visible (e.g. M4 mini).
    // Never restart that interval by repeatedly writing an acknowledged target.
    bool ack=false;
    for (int i=0;i<16 && !ack;++i) {
        if (i) {
            KzError err=settle(c,100);
            if (err) return err;
        }
        ack=b->write(b->ctx,kz_fan_key(fan,'T','g'),&v);
    }
    if (!ack) return KZ_WRITE;
    for (int i=0;i<=15;++i) {
        int actual=speed(b,fan,'T','g',NULL);
        if (actual>=goal-2 && actual<=goal+2) return KZ_OK;
        if (i<15) {
            KzError err=settle(c,100);
            if (err) return err;
        }
    }
    return KZ_VERIFY;
}

KzError kz_check(const KzControl *c, bool checkActual) {
    const KzBus *b = &c->bus;
    if (!c->active || fan_count(b) != c->initial.count) return KZ_SENSOR;
    int max = hottest(b);
    KzError temp=control_heat(c,b->thermal(b->ctx),max);
    if (temp) return temp;
    if (c->touchedTest && read_mode(b,KZ_TEST) != 1) return KZ_VERIFY;
    if (c->maskBits) {
        KzValue mask;
        if (get_mask(b,&mask) != KZ_FOUND || (be16(&mask) & c->maskBits) != c->maskBits)
            return KZ_VERIFY;
    }
    // A settling fan is allowed to lag, but a bad reading or lost mode
    // on another fan must end the session immediately.
    bool stalled=false;
    for (int i=0; i<c->initial.count; ++i) {
        const KzFan *f = &c->initial.fans[i];
        if (f->modeKey && read_mode(b,f->modeKey) != 1) return KZ_VERIFY;
        int goal = c->goals[i];
        int actual = speed(b,i,'A','c',NULL);
        int wanted = speed(b,i,'T','g',NULL);
        if (actual < 0 || wanted < 0) return KZ_SENSOR;
        if (wanted < goal-2 || wanted > goal+2) return KZ_VERIFY;
        if (checkActual) {
            int margin = goal / 7;
            if (margin < 250) margin = 250;
            if (actual == 0 || actual < goal-margin || actual > goal+margin) stalled=true;
        }
    }
    return stalled ? KZ_STALLED : KZ_OK;
}

int kz_avoid(const KzFan *fan, int rpm, KzBand band) {
    // Never slow a fan down to skip an acoustic band. Migrated settings
    // outside the current hardware range have no effect.
    if (band.low<fan->minimum || band.high<=band.low || band.high>=fan->maximum ||
        rpm<band.low || rpm>band.high) return rpm;
    return fan->maximum-band.high<50 ? fan->maximum : band.high+50;
}

static KzError commit_goals(KzControl *c, const int *rpm, int n, KzError err) {
    bool starting=!c->active;
    if (!err) err=kz_validate(&c->initial,rpm,n);
    if (!err && !c->bus.write) err = KZ_READ_ONLY;
    for (int i=0; !err && i<n; ++i) {
        if (!c->bus.delay(c->bus.ctx,0,false)) { err = KZ_CANCELLED; break; }
        err=settle(c,0);
        if (!err && starting) err=enter_mode(c,i);
        if (!err && starting) err=settle(c,0);
        if (!err && (starting || rpm[i]!=c->goals[i])) err=target(c,i,rpm[i]);
    }
    if (!err) {
        memcpy(c->goals,rpm,(size_t)n*sizeof(*rpm));
        c->active = true;
        err = kz_check(c,false);
        for (int attempt=0; err==KZ_VERIFY && attempt<15; ++attempt) {
            err=settle(c,100);
            if (!err) err=kz_check(c,false);
        }
    }
    if (err && kz_claimed(c) && !kz_restore(c)) return KZ_RESTORE;
    return err;
}

KzError kz_set(KzControl *c,const int *rpm,int n) {
    if (!c->active && kz_claimed(c)) return KZ_RESTORE;
    KzError err=c->active ? kz_check(c,false) : kz_scan(&c->bus,&c->initial);
    if (!err && !c->active) err=control_heat(c,c->initial.thermal,c->initial.hottest);
    if (!err && c->intent==KZ_SMART_CONTROL && !kz_validate(&c->initial,rpm,n)) {
        // The firmware can raise demand between the policy sample and this
        // preflight. Preserve the most recent system floor before taking over.
        int goals[KZ_MAX_FANS]={0};
        for (int i=0;i<n;i++) {
            const KzFan *f=&c->initial.fans[i];
            int floor=f->target>f->rpm ? f->target : f->rpm;
            goals[i]=floor>rpm[i] ? floor : rpm[i];
            if (goals[i]>f->maximum) goals[i]=f->maximum;
            goals[i]=kz_avoid(f,goals[i],c->bands[i]);
        }
        return commit_goals(c,goals,n,KZ_OK);
    }
    return commit_goals(c,rpm,n,err);
}

KzError kz_start_probe(KzControl *c) {
    if (c->active || kz_claimed(c)) return KZ_IN_USE;
    c->intent=KZ_PROBE_CONTROL;
    KzSnapshot *s=&c->initial;
    KzError err=kz_scan(&c->bus,s);
    if (err) return err;
    err=control_heat(c,s->thermal,s->hottest);
    if (err) return err;
    // Take the baseline and calculate the step from the same fresh scan.
    // Refuse the entire test before claiming any fan if one lacks headroom.
    int goals[KZ_MAX_FANS]={0};
    for (int i=0;i<s->count;i++) {
        const KzFan *f=&s->fans[i];
        int floor=f->rpm>f->target ? f->rpm : f->target;
        if (floor<f->minimum) floor=f->minimum;
        if (f->maximum-floor<500) return KZ_HEADROOM;
        goals[i]=floor+700>f->maximum ? f->maximum : floor+700;
    }
    return commit_goals(c,goals,s->count,KZ_OK);
}
