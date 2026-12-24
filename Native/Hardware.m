#import <Foundation/Foundation.h>
#import "Hardware.h"
#include <mach/mach.h>
#include <errno.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

uint64_t kz_millis(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (uint64_t)now.tv_sec*1000 + (uint64_t)now.tv_nsec/1000000;
}

bool kz_translated(void) {
#if defined(__x86_64__)
    int translated=0;
    size_t size=sizeof(translated);
    return sysctlbyname("sysctl.proc_translated",&translated,&size,NULL,0)==0 && translated==1;
#else
    return false;
#endif
}

static KzIO exchange(void *ctx,const KzFrame *in,KzFrame *out,size_t *n) {
    KzHardware *dev=ctx;
#ifndef KAZE_GUARD
    if (in->command!=5 && in->command!=9) return KZ_IO_ERROR;
#endif
    kern_return_t result=IOConnectCallStructMethod(dev->port,2,in,sizeof(*in),out,n);
    if (result==kIOReturnNotFound) return KZ_ABSENT;
    return result==KERN_SUCCESS ? KZ_FOUND : KZ_IO_ERROR;
}

void kz_close(KzHardware *d) {
    if (d->port) IOServiceClose(d->port);
    *d=(KzHardware){0};
}

bool kz_connect(KzHardware *d) {
    if (d->port) return true;
    io_service_t device=IOServiceGetMatchingService(kIOMainPortDefault,IOServiceMatching("AppleSMC"));
    if (!device) return false;
    io_connect_t conn=0;
    kern_return_t result=IOServiceOpen(device,mach_task_self(),0,&conn);
    IOObjectRelease(device);
    if (result!=KERN_SUCCESS || !conn) return false;
    d->port=conn;
    d->smc=(KzSMC){.context=d,.call=exchange};
    return true;
}

static KzIO read_value(void *ctx,uint32_t key,KzValue *v) {
    return kz_smc_read(&((KzHardware *)ctx)->smc,key,v);
}
#ifdef KAZE_GUARD
static bool write_value(void *ctx,uint32_t key,const KzValue *v) {
    return kz_smc_write(&((KzHardware *)ctx)->smc,key,v);
}
#endif

static int thermal(void *ctx) {
    (void)ctx;
    @autoreleasepool {
        return (int)[NSProcessInfo processInfo].thermalState;
    }
}
static bool wait_for_controller(void *ctx,unsigned ms,bool restoring) {
    (void)ctx;
    if (!ms) return true;
    struct timespec left={.tv_sec=ms/1000,.tv_nsec=(long)(ms%1000)*1000000};
    // A signal must not shorten the interval used to confirm auto mode.
    while (nanosleep(&left,&left)<0) {
        if (errno!=EINTR || !restoring) return false;
    }
    return true;
}
KzBus kz_bus(KzHardware *device) {
    KzBus bus={.ctx=device,.read=read_value,.thermal=thermal,.delay=wait_for_controller};
#ifdef KAZE_GUARD
    bus.write=write_value;
#endif
#if defined(__arm64__) || defined(__aarch64__)
    bus.appleSilicon=true;
#endif
    return bus;
}
