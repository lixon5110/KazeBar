#include "Fake.h"
#include "SMC.h"
typedef struct {
    Fake fake;
    int calls, sizeDelta, errorCommand, fwStatus;
} Transport;

static KzIO emulate(void *ctx,const KzFrame *in,KzFrame *out,size_t *size) {
    Transport *t=ctx;
    t->calls++;
    CHECK(*size==80 && in->type==0 && !in->status);
    if (t->sizeDelta) *size-=1;
    if (t->errorCommand==in->command) {
        out->result=(uint8_t)t->fwStatus;
        return t->fwStatus ? KZ_FOUND : KZ_IO_ERROR;
    }
    KzValue *value=look(&t->fake,in->key);
    if (!value) { out->result=0x84; return KZ_FOUND; }
    switch(in->command) {
        case 9:
            CHECK(!in->size);
            out->type=value->type; out->size=value->size; break;
        case 5:
            CHECK(in->size==value->size);
            memcpy(out->bytes,value->bytes,value->size); break;
        case 6:
            CHECK(in->size==value->size);
            memcpy(value->bytes,in->bytes,value->size); break;
        default: CHECK(false);
    }
    return KZ_FOUND;
}
static KzIO bus_read(void *ctx,uint32_t key,KzValue *v) {return kz_smc_read(ctx,key,v);}
static bool bus_write(void *ctx,uint32_t key,const KzValue *v) {return kz_smc_write(ctx,key,v);}
static int thermal(void *ctx) { (void)ctx;return 0; }
static bool pause_ok(void *ctx,unsigned ms,bool restoring) { (void)ctx;(void)ms;(void)restoring;return true; }
int main(void) {
    for (int a=0;a<2;a++) {
        Transport t={0};
        fake_open(&t.fake,a,2);
        KzSMC smc={.context=&t,.call=emulate};
        KzValue v;
        CHECK(kz_smc_read(&smc,KZ_FNUM,&v)==KZ_FOUND && v.bytes[0]==2 && t.calls==2);
        CHECK(kz_smc_read(&smc,KZ_FNUM,&v)==KZ_FOUND && t.calls==3);
        CHECK(kz_smc_read(&smc,4000,&v)==KZ_ABSENT && t.calls==4);
        CHECK(kz_smc_read(&smc,4000,&v)==KZ_ABSENT && t.calls==4);
        t.sizeDelta=1;CHECK(kz_smc_read(&smc,KZ_FNUM,&v)==KZ_IO_ERROR);
        t.sizeDelta=0;
        put(&t.fake,123,(KzValue){.type=1,.size=33});
        CHECK(kz_smc_read(&smc,123,&v)==KZ_IO_ERROR);
        put(&t.fake,123,(KzValue){.type=1,.size=0});
        CHECK(kz_smc_read(&smc,123,&v)==KZ_IO_ERROR);
        t.errorCommand=9; t.fwStatus=1; CHECK(kz_smc_read(&smc,124,&v)==KZ_IO_ERROR);
        t.errorCommand=5; t.fwStatus=0; CHECK(kz_smc_read(&smc,KZ_FNUM,&v)==KZ_IO_ERROR);
        // A missing key during metadata lookup is optional. Failure to
        // fetch the value of a key which did exist is a lost reading.
        t.errorCommand=5; t.fwStatus=0x84;
        uint32_t switchKey=a?KZ_TEST:KZ_MASK;
        CHECK(kz_smc_read(&smc,switchKey,&v)==KZ_IO_ERROR && !smc.count && !v.size);
        t.errorCommand=0;
        CHECK(kz_smc_read(&smc,switchKey,&v)==KZ_FOUND);
        t.errorCommand=6; t.fwStatus=1;
        v=a?real(2300):fixed(2300);
        CHECK(!kz_smc_write(&smc,kz_fan_key(1,'T','g'),&v) && !smc.count);
        t.errorCommand=0;
        CHECK(!kz_smc_write(&smc,kz_fan_key(1,'M','n'),&v));
        CHECK(!kz_smc_write(&smc,kz_fan_key(1,'M','x'),&v));
        CHECK(!kz_smc_write(&smc,TEMP_KEY,&v));
        v=byte(2); CHECK(!kz_smc_write(&smc,KZ_TEST,&v));
        KzControl c={.bus={&smc,bus_read,bus_write,thermal,pause_ok,a}};
        for (int i=0;i<50;i++) {
            CHECK(kz_set(&c,(int[]){3000,4500},2)==KZ_OK);
            CHECK(kz_check(&c,false)==KZ_OK);
            CHECK(kz_restore(&c));
        }
    }
    puts("PASS SMC: byte layout, metadata, rejected writes, 100 end-to-end simulated control cycles");
}
