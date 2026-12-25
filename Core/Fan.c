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
    return (isfinite(t) && t >= 1 && t < KZ_MAX_TEMP_C) ? (int)(t + 0.5f) : -1;
}

static int hottest(const KzBus *b, uint64_t *sensors) {
    // Only known CPU/GPU temperature channels. Missing keys are common.
    static const char keys[][5] = {
        "TC0P","TC0D","TC0E","TC0F","TC0H","TCXC","TCGC","TCMz","TG0D","TG0P",
        "TG1D","TC1C","TC2C","Tp01","Tp05","Tp09","Tp0D","Tp0H","Tp0L","Tp0P",
        "Tp0E","Tp0T","Tp0X","Tp3P","Tp0b","Tp0f","Tp0j","Tp0n","Tp0r","Tp0v","Tp0z",
        "Tp0g","Tp0h","Tp1V","Tp1Y","Tp1b","Tp1e","Tp1h","Tp1k","Tp1n","Tp1q",
        "Te05","Te0L","Te0P","Te0S","Te09","Te0D","Tg05","Tg0D","Tg0L","Tg0T","Tg0P"
    };
    _Static_assert(sizeof(keys)/sizeof(*keys)<=64, "temperature channel mask exhausted");
    *sensors=0;
    int max = -1;
    for (size_t i=0; i<sizeof(keys)/sizeof(*keys); ++i) {
        const char *s = keys[i];
        KzValue v;
        if (b->read(b->ctx, KZ_KEY(s[0],s[1],s[2],s[3]), &v) != KZ_FOUND) continue;
        int t = kz_temperature(&v);
        if (t>0) *sensors |= UINT64_C(1)<<i;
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

KzCooling kz_cooling(int temp,int thermal) {
    if (thermal>=2 || temp>=KZ_FULL_C) return KZ_FULL_ONLY;
    return temp>=KZ_RAISE_C ? KZ_RAISE_ONLY : KZ_NORMAL;
}

static KzError heat(int thermal,int cpu) {
    if (thermal<0 || thermal>3 || cpu<=0 || cpu>KZ_MAX_TEMP_C) return KZ_SENSOR;
    return thermal==3 ? KZ_HOT : KZ_OK;
}

static KzError control_heat(KzControl *c,int thermal,int temp,uint64_t sensors) {
    KzError err=heat(thermal,temp);
    if (err) return err;
    // Missing optional sensor keys are normal on a fresh machine. A valid
    // channel disappearing during control must not look like a temperature drop.
    if (!sensors || (c->watchedSensors & sensors)!=c->watchedSensors)
        return KZ_SENSOR;
    if (c->intent==KZ_PROBE_CONTROL && (thermal!=0 || temp>=KZ_PROBE_LIMIT_C)) return KZ_HOT;
    KzCooling cooling=kz_cooling(temp,thermal);
    if (cooling>c->cooling) c->cooling=cooling;
    c->watchedSensors=sensors;
    return KZ_OK;
}

static int minimum_speed(const KzBus *b, int i, int maximum) {
    int minimum=speed(b,i,'M','n',NULL);
    // Zero means the fan can stop under system control, not a manual target.
    if (minimum==0 && maximum>0) return maximum>=3000 ? 1200 : (maximum+2)/3;
    return minimum;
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
    s->hottest = hottest(b,&s->sensors);
    bool invalid = false, busy = false;
    if (!b->appleSilicon) {
        KzValue mask;
        KzIO r = get_mask(b,&mask);
        if (r == KZ_FOUND) {
            s->useMask = true;
            s->mask=(uint16_t)be16(&mask);
            if (s->mask & ((1 << n)-1)) busy = true;
        } else if (r == KZ_IO_ERROR) invalid = true;
    } else {
        KzIO r = b->read(b->ctx, KZ_TEST, &s->testValue);
        if (r == KZ_FOUND && flag(&s->testValue) >= 0) {
            s->hasTestKey = true;
            if (flag(&s->testValue) != 0) busy = true;
        } else if (r!=KZ_ABSENT) invalid=true;
        // Only a definitely absent Ftst permits direct mode without this check.
    }
    for (int i=0; i<n; ++i) {
        KzFan *f = &s->fans[i];
        f->rpm = speed(b,i,'A','c',NULL);
        f->maximum = speed(b,i,'M','x',NULL);
        f->minimum = minimum_speed(b,i,f->maximum);
        f->target = speed(b,i,'T','g',&f->targetValue);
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
        } else if (r==KZ_ABSENT && s->useMask) {
            f->mode=(int)((s->mask>>i)&1u);
        } else {
            f->mode=-1;
            invalid=true;
        }
    }
    if (invalid) return s->status = KZ_READ_ONLY;
    if (busy) return s->status = KZ_IN_USE;
    return s->status=heat(s->thermal,s->hottest);
}

KzError kz_preflight(KzControl *c) {
    if (c->active || kz_claimed(c)) return KZ_IN_USE;
    KzSnapshot s;
    KzError err=kz_scan(&c->bus,&s);
    if (err) return err;
    // An armed app rule can wait minutes before it takes over. A cooler
    // surviving channel must not hide a sensor or fan that vanished meanwhile.
    const KzSnapshot *was=&c->initial;
    if (c->watchedSensors) {
        if (was->count!=s.count || was->hasTestKey!=s.hasTestKey || was->useMask!=s.useMask)
            return KZ_VERIFY;
        for (int i=0;i<s.count;i++) {
            const KzFan *a=&was->fans[i],*b=&s.fans[i];
            if (a->minimum!=b->minimum || a->maximum!=b->maximum || a->modeKey!=b->modeKey ||
                a->targetValue.type!=b->targetValue.type) return KZ_VERIFY;
        }
    }
    c->cooling=KZ_NORMAL;
    err=control_heat(c,s.thermal,s.hottest,s.sensors);
    if (!err) c->initial=s;
    return err;
}

KzError kz_validate(const KzSnapshot *s, const int *rpm, int n) {
    if (n != s->count || n < 1 || n > KZ_MAX_FANS || !rpm) return KZ_INVALID;
    for (int i=0; i<n; ++i) {
        const KzFan *f = &s->fans[i];
        if (f->minimum<1 || f->maximum<=f->minimum || f->maximum>KZ_MAX_RPM ||
            rpm[i]<f->minimum || rpm[i]>f->maximum) return KZ_INVALID;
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
    if (fan_count(b)!=c->initial.count) return false;
    if (c->initial.hasTestKey && read_mode(b,KZ_TEST) != 0) return false;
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
    c->watchedSensors=0;
    if (!kz_claimed(c)) return true;
    // A cancelled or failed write can still be in the firmware queue.
    // Explicitly request automatic even when a first read still says auto.
    // 3 is a system-reported state, not a mode the app should force.
    c->restoring=true;
    // If firmware rejected a release, an unchanged auto reading can still
    // predate a queued manual command. Require an ACK for each reset AND
    // stable readback. Always attempt every reset even when one has failed.
    bool accepted=true;
    for (int i=0;i<c->initial.count;++i) {
        const KzFan *f=&c->initial.fans[i];
        if ((c->touched & (1u<<i)) && f->modeKey && !write_mode(b,f->modeKey,f->modeValue,0))
            accepted=false;
    }
    if (c->maskBits && !set_mask(b,c->maskBits,false)) accepted=false;
    if (c->touchedTest && !write_mode(b,KZ_TEST,c->initial.testValue,0)) accepted=false;
    c->restoring=false;
    // Require stable readback after the normal SMC propagation delay.
    bool previous=false;
    for (unsigned poll=1;poll<=9;++poll) {
        if (!b->delay(b->ctx,200,true)) return false;
        bool clear=released(c);
        if (poll>=9 && accepted && clear && previous) {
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
    uint64_t sensors;
    int temp=hottest(b,&sensors);
    KzCooling before=c->cooling;
    KzError err=control_heat(c,b->thermal(b->ctx),temp,sensors);
    // An ordinary request can become unsafe while waiting for firmware.
    if (before==KZ_NORMAL && c->cooling==KZ_RAISE_ONLY) c->cooling=KZ_FULL_ONLY;
    return err;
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
    if (c->initial.hasTestKey && read_mode(b,KZ_TEST)!=(int)c->touchedTest)
        return KZ_IN_USE;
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

// Recheck both the tachometer and the controller's demand after acquiring
// each fan. Firmware may have raised either during the authorization delay.
static KzError protect_goal(KzControl *c,int fan,int *goal) {
    const KzFan *f=&c->initial.fans[fan];
    if (c->cooling==KZ_NORMAL || *goal==f->maximum) return KZ_OK;
    if (c->cooling==KZ_FULL_ONLY || c->intent==KZ_SMART_CONTROL) {
        *goal=f->maximum;
        return KZ_OK;
    }
    // A measured overshoot is not a new request. Leave an untouched
    // independent fan alone when its peer is edited.
    if (c->active && *goal<=c->goals[fan]) {
        *goal=c->goals[fan];
        return KZ_OK;
    }
    int rpm=speed(&c->bus,fan,'A','c',NULL);
    int demand=speed(&c->bus,fan,'T','g',NULL);
    if (rpm<0 || demand<0) return KZ_SENSOR;
    if (*goal<f->rpm) *goal=f->rpm;
    if (*goal<f->target) *goal=f->target;
    if (*goal<rpm) *goal=rpm;
    if (*goal<demand) *goal=demand;
    if (*goal>f->maximum) *goal=f->maximum;
    return KZ_OK;
}

static KzError target(KzControl *c,int fan,int goal) {
    const KzBus *b = &c->bus;
    KzValue v = c->initial.fans[fan].targetValue;
    // A successful write may take a second to become visible (e.g. M4 mini).
    // Never restart that interval by repeatedly writing an acknowledged target.
    bool ack=false;
    for (int i=0;i<16 && !ack;++i) {
        if (i && !b->delay(b->ctx,100,false)) return KZ_CANCELLED;
        const KzFan *base=&c->initial.fans[fan];
        int maximum=speed(b,fan,'M','x',NULL);
        int minimum=minimum_speed(b,fan,maximum);
        if (fan_count(b)!=c->initial.count || maximum<=minimum || minimum<1) return KZ_SENSOR;
        if (maximum!=base->maximum || minimum!=base->minimum) return KZ_VERIFY;
        KzError err=settle(c,0);
        if (!err) err=protect_goal(c,fan,&goal);
        if (err) return err;
        if (!kz_encode_rpm(&v,goal)) return KZ_INVALID;
        if (!i && c->active && goal==c->goals[fan]) return KZ_OK;
        ack=b->write(b->ctx,kz_fan_key(fan,'T','g'),&v);
    }
    if (!ack) return KZ_WRITE;
    for (int i=0;i<=15;++i) {
        int actual=speed(b,fan,'T','g',NULL);
        if (actual>=goal-2 && actual<=goal+2) {
            c->goals[fan]=goal;
            return KZ_OK;
        }
        if (i<15) {
            KzError err=settle(c,100);
            if (err) return err;
        }
    }
    return KZ_VERIFY;
}

// Check and consume the SAME scan for mode ownership, limits, policy decisions
// and probe readings. Never certify a later, unchecked second tachometer read.
KzError kz_check_sample(KzControl *c,bool checkActual,KzSnapshot *s) {
    if (!c->active) return KZ_SENSOR;
    KzError status=kz_scan(&c->bus,s);
    if (s->count!=c->initial.count || status==KZ_READ_ONLY) return KZ_SENSOR;
    KzError temp=control_heat(c,s->thermal,s->hottest,s->sensors);
    if (temp) return temp;
    if (status!=KZ_IN_USE || s->hasTestKey!=c->initial.hasTestKey ||
        (s->hasTestKey && flag(&s->testValue)!=(int)c->touchedTest) ||
        s->useMask!=c->initial.useMask || (s->mask & c->maskBits)!=c->maskBits)
        return KZ_VERIFY;
    bool stalled=false;
    for (int i=0;i<s->count;i++) {
        const KzFan *f=&s->fans[i],*base=&c->initial.fans[i];
        int goal=c->goals[i];
        if (f->modeKey!=base->modeKey || (f->modeKey && f->mode!=1) ||
            f->minimum!=base->minimum || f->maximum!=base->maximum ||
            f->targetValue.type!=base->targetValue.type ||
            f->target<goal-2 || f->target>goal+2) return KZ_VERIFY;
        if (checkActual) {
            int margin=goal/7;
            if (margin<250) margin=250;
            if (!f->rpm || f->rpm<goal-margin || f->rpm>goal+margin) stalled=true;
        }
    }
    return stalled ? KZ_STALLED : KZ_OK;
}

KzError kz_check(KzControl *c,bool checkActual) {
    KzSnapshot sample;
    return kz_check_sample(c,checkActual,&sample);
}

int kz_avoid(const KzFan *fan, int rpm, KzBand band) {
    // Never slow a fan down to skip an acoustic band. Migrated settings
    // outside the current hardware range have no effect.
    if (band.low<fan->minimum || band.high<=band.low || band.high>=fan->maximum ||
        rpm<band.low || rpm>band.high) return rpm;
    return fan->maximum-band.high<50 ? fan->maximum : band.high+50;
}

static KzError write_goals(KzControl *c,const int *rpm,int n) {
    for (int i=0;i<n;++i) {
        KzError err=settle(c,0);
        if (!err && !c->active) err=enter_mode(c,i);
        if (!err) err=target(c,i,rpm[i]);
        if (err) return err;
    }
    c->active=true;
    KzError err=kz_check(c,false);
    for (int attempt=0;err==KZ_VERIFY && attempt<15;++attempt) {
        err=settle(c,100);
        if (!err) err=kz_check(c,false);
    }
    return err;
}

static KzError commit_goals(KzControl *c,const int *rpm,int n,KzError err) {
    KzCooling initial=c->cooling;
    if (!err) err=kz_validate(&c->initial,rpm,n);
    if (!err && !c->bus.write) err=KZ_READ_ONLY;
    if (!err) err=write_goals(c,rpm,n);
    // A rise while writing a later fan or checking readback must also cover
    // earlier fans. Only a single additional pass is needed at full speed.
    if (!err && c->cooling>initial) {
        c->cooling=KZ_FULL_ONLY;
        for (int i=0;i<n;i++) {
            if (c->goals[i]!=c->initial.fans[i].maximum) {
                err=write_goals(c,rpm,n);
                break;
            }
        }
    }
    if (err && !kz_restore(c)) return KZ_RESTORE;
    return err;
}

static KzError set_goals(KzControl *c,const int *rpm,int n,KzCooling observed,bool allowHotEdit) {
    if (!c->active && kz_claimed(c)) return KZ_RESTORE;
    // Keep the strictest heat constraint from the response check and
    // preflight. A cool draft cannot become a deliberate hot edit in transit.
    c->cooling=observed;
    KzError err=c->active ? kz_check(c,false) : kz_preflight(c);
    if (!allowHotEdit && c->cooling==KZ_RAISE_ONLY) c->cooling=KZ_FULL_ONLY;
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

KzError kz_set(KzControl *c,const int *rpm,int n) {
    return set_goals(c,rpm,n,KZ_NORMAL,true);
}

KzError kz_set_manual(KzControl *c,const int *rpm,int n,KzCooling observed,bool allowHotEdit) {
    if (c->intent!=KZ_MANUAL_CONTROL) return KZ_INVALID;
    return set_goals(c,rpm,n,observed,allowHotEdit);
}

KzError kz_start_probe(KzControl *c) {
    if (c->active || kz_claimed(c)) return KZ_IN_USE;
    c->intent=KZ_PROBE_CONTROL;
    c->watchedSensors=0;
    KzSnapshot *s=&c->initial;
    KzError err=kz_preflight(c);
    if (err) return err;
    // Take the baseline and calculate the step from the same fresh scan.
    // Refuse the entire test before claiming any fan if one lacks headroom.
    int goals[KZ_MAX_FANS]={0};
    for (int i=0;i<s->count;i++) {
        const KzFan *f=&s->fans[i];
        int floor=f->rpm>f->target ? f->rpm : f->target;
        if (floor<f->minimum) floor=f->minimum;
        if (f->maximum-floor<500) { c->watchedSensors=0;return KZ_HEADROOM; }
        goals[i]=floor+700>f->maximum ? f->maximum : floor+700;
    }
    return commit_goals(c,goals,s->count,KZ_OK);
}
