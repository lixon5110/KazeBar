#include "SMC.h"
#include <string.h>
_Static_assert(sizeof(KzFrame)==80 && offsetof(KzFrame,size)==28 &&
               offsetof(KzFrame,result)==40 && offsetof(KzFrame,command)==42 &&
               offsetof(KzFrame,bytes)==48, "unexpected SMC frame ABI");

enum { read_bytes=5, write_bytes=6, get_info=9, key_not_found=0x84 };

static KzIO exchange(KzSMC *smc,const KzFrame *in,KzFrame *out) {
    if (!smc->call || !in->key) return KZ_IO_ERROR;
    size_t n=sizeof(*out);
    *out=(KzFrame){0};
    KzIO result=smc->call(smc->context,in,out,&n);
    if (result!=KZ_FOUND) return result;
    if (n!=sizeof(*out)) return KZ_IO_ERROR;
    if (out->result==key_not_found) return KZ_ABSENT;
    return out->result==0 ? KZ_FOUND : KZ_IO_ERROR;
}

static KzIO metadata(KzSMC *smc,uint32_t key,KzMetadata *info) {
    for (size_t i=0;i<smc->count;i++) {
        if (smc->metadata[i].key != key) continue;
        *info=smc->metadata[i];
        return info->absent ? KZ_ABSENT : KZ_FOUND;
    }
    KzFrame cmd={.key=key,.command=get_info},out;
    KzIO result=exchange(smc,&cmd,&out);
    if (result==KZ_IO_ERROR) return result;
    if (result==KZ_FOUND && (!out.size || out.size>sizeof(out.bytes) || !out.type)) return KZ_IO_ERROR;
    *info=(KzMetadata){key,out.size,out.type,result==KZ_ABSENT};
    if (smc->count<sizeof(smc->metadata)/sizeof(*info)) smc->metadata[smc->count++]=*info;
    return result;
}

KzIO kz_smc_read(KzSMC *smc, uint32_t key, KzValue *v) {
    *v=(KzValue){0};
    KzMetadata info;
    KzIO result=metadata(smc,key,&info);
    if (result!=KZ_FOUND) return result;
    KzFrame cmd={.key=key,.size=info.size,.command=read_bytes},out;
    result=exchange(smc,&cmd,&out);
    // The metadata established that the key exists. Even "not found" at
    // this point means the read failed, not that a safety key is optional.
    if (result!=KZ_FOUND) { smc->count=0; return KZ_IO_ERROR; }
    v->size=info.size;
    v->type=info.type;
    memcpy(v->bytes,out.bytes,v->size);
    return KZ_FOUND;
}

// Defense in depth: even privileged callers can only change fan-related keys.
static bool allowed(uint32_t key, const KzValue *v) {
    if (key==KZ_MASK) return v->type==KZ_U16 && v->size==2;
    if (key==KZ_TEST) return (v->type==KZ_U8 || v->type==KZ_FLAG) && v->size==1 && v->bytes[0]<=1;
    if ((key>>16)<0x4630 || (key>>16)>0x4639) return false;
    switch (key & 0xffff) {
        case ('T'<<8)|'g':
            return (v->type==KZ_FLT || v->type==KZ_FPE2) && kz_decode_rpm(v)>0;
        case ('M'<<8)|'d':
        case ('m'<<8)|'d':
            return (v->type==KZ_U8 || v->type==KZ_FLAG) && v->size==1 &&
                v->bytes[0]<=1;
        default: return false;
    }
}

bool kz_smc_write(KzSMC *smc, uint32_t key, const KzValue *v) {
    if (!allowed(key,v)) return false;
    KzMetadata info;
    if (metadata(smc,key,&info)!=KZ_FOUND || info.size!=v->size || info.type!=v->type) return false;
    KzFrame cmd={.key=key,.size=v->size,.command=write_bytes},out;
    memcpy(cmd.bytes,v->bytes,v->size);
    if (exchange(smc,&cmd,&out)==KZ_FOUND) return true;
    smc->count=0;
    return false;
}
