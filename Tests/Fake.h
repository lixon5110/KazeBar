#ifndef KZ_FAKE_H
#define KZ_FAKE_H
#include "Fan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %s:%d  %s\n",__FILE__,__LINE__,#x); abort(); } } while(0)
#ifndef KZ_FAKE_CAPACITY
#define KZ_FAKE_CAPACITY 128
#endif
typedef struct { uint32_t key; KzValue value; } Entry;
typedef struct {
    Entry keys[KZ_FAKE_CAPACITY];
    int count, pressure, writes, readCount, delayTotal;
    bool requireTest, cancel, hotDuringRequest, failRestore, shadow, mirror;
    uint32_t deny, missing, ioError, altered;
    int rejectUntil;
} Fake;
static inline KzValue byte(int n) {
    return (KzValue){.type=KZ_U8,.size=1,.bytes={(uint8_t)n}};
}
static inline KzValue word(int n) {
    return (KzValue){.type=KZ_U16,.size=2,.bytes={(uint8_t)(n>>8),(uint8_t)n}};
}
static inline KzValue real(float r) {
    KzValue v = {.type=KZ_FLT,.size=4};
    memcpy(v.bytes,&r,4);
    return v;
}
static inline KzValue fixed(int rpm) {
    KzValue v = word(rpm*4); v.type = KZ_FPE2; return v;
}
static inline KzValue *look(Fake *m, uint32_t key) {
    for (int i=0;i<m->count;i++) if (m->keys[i].key==key) return &m->keys[i].value;
    return NULL;
}
static inline void put(Fake *m,uint32_t key,KzValue v) {
    KzValue *old = look(m,key);
    if (old) { *old=v; return; }
    CHECK(m->count<KZ_FAKE_CAPACITY);
    m->keys[m->count++] = (Entry){key,v};
}
static inline KzIO read_fake(void *ctx, uint32_t key, KzValue *v) {
    Fake *m = ctx; m->readCount++;
    if (m->ioError==key) return KZ_IO_ERROR;
    KzValue *entry = look(m,key);
    if (!entry || key==m->missing) return KZ_ABSENT;
    *v=*entry; return KZ_FOUND;
}
static inline bool write_fake(void *ctx, uint32_t key, const KzValue *v) {
    Fake *m = ctx; m->writes++;
    KzValue *old = look(m,key);
    CHECK(old && old->type==v->type && old->size==v->size);
    bool isMode = (key & 255)=='d';
    bool isTarget = (key & 65535)==('T'<<8|'g');
    CHECK(isMode || isTarget || key==KZ_MASK || key==KZ_TEST);
    if (isMode && v->bytes[0] && m->requireTest &&
        (!look(m,KZ_TEST)->bytes[0] || m->delayTotal<m->rejectUntil)) return false;
    if (m->failRestore && !isTarget && !v->bytes[0] && !v->bytes[1]) return false;
    if (m->deny==key && !m->shadow) return false;
    if (m->altered==key) return true;
    *old=*v;
    if (isTarget && m->mirror) put(m,(key&0xffff0000u) | ('A'<<8|'c'),*v);
    return m->deny!=key;
}
static inline int thermal_fake(void *ctx) { return ((Fake *)ctx)->pressure; }
static inline bool pause_fake(void *ctx,unsigned ms,bool restoring) {
    Fake *m=ctx;
    m->delayTotal+=(int)ms;
    if (m->hotDuringRequest && ms) m->pressure=3;
    return restoring || !m->cancel || !ms;
}
#define TEMP_KEY KZ_KEY('T','C','0','P')
static inline KzControl fake_open(Fake *m, bool arm, int n) {
    *m=(Fake){0};
    put(m,KZ_FNUM,byte(n)); put(m,TEMP_KEY,real(48.5f));
    if (!arm) put(m,KZ_MASK,word(0));
    else put(m,KZ_TEST,byte(0));
    for (int i=0; i<n && i<KZ_MAX_FANS; ++i) {
        put(m,kz_fan_key(i,'A','c'),arm?real(0):fixed(1400));
        put(m,kz_fan_key(i,'M','n'),arm?real(0):fixed(1200));
        put(m,kz_fan_key(i,'M','x'),arm?real(6100+i):fixed(6000+i));
        put(m,kz_fan_key(i,'T','g'),arm?real(0):fixed(1400));
        put(m,kz_fan_key(i,arm?'m':'M','d'),byte(0));
    }
    return (KzControl){.bus={m,read_fake,write_fake,thermal_fake,pause_fake,arm}};
}
#endif
