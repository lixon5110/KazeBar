#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#import <IOKit/ps/IOPSKeys.h>
#import <IOKit/ps/IOPowerSources.h>
#import "Metrics.h"
#include <math.h>

static int processor(KzMeter *meter) {
    host_cpu_load_info_data_t ticks={0};
    mach_msg_type_number_t count=HOST_CPU_LOAD_INFO_COUNT;
    host_t host=mach_host_self();
    kern_return_t result=host_statistics(host,HOST_CPU_LOAD_INFO,(host_info_t)&ticks,&count);
    mach_port_deallocate(mach_task_self(),host);
    if (result!=KERN_SUCCESS || count!=HOST_CPU_LOAD_INFO_COUNT) {
        meter->ready=false;
        return -1;
    }
    uint64_t total=0,idle=0;
    if (meter->ready) for (int i=0;i<CPU_STATE_MAX;i++) {
        // Subtract in the counters' unsigned type to handle wraparound.
        natural_t delta=ticks.cpu_ticks[i]-meter->last.cpu_ticks[i];
        total+=delta;
        if (i==CPU_STATE_IDLE) idle=delta;
    }
    meter->last=ticks;
    meter->ready=true;
    return total ? (int)(((total-idle)*100+total/2)/total) : -1;
}

// Aggregate registry statistics are optional and driver-specific. Never
// substitute memory usage or a made-up number on machines that lack them.
static int graphics(void) {
    io_iterator_t iterator=IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching("IOAccelerator"),
                                      &iterator)!=KERN_SUCCESS) return -1;
    int peak=-1;
    io_service_t gpu;
    while ((gpu=IOIteratorNext(iterator))) {
        id stats=CFBridgingRelease(IORegistryEntryCreateCFProperty(gpu,CFSTR("PerformanceStatistics"),
                                                                   kCFAllocatorDefault,0));
        IOObjectRelease(gpu);
        if (![stats isKindOfClass:NSDictionary.class]) continue;
        for (NSString *key in @[@"Device Utilization %",@"GPU Activity(%)",@"GPU Activity %"]) {
            NSNumber *value=stats[key];
            if (![value isKindOfClass:NSNumber.class]) continue;
            double percent=value.doubleValue;
            if (isfinite(percent) && percent>=0 && percent<=100) peak=MAX(peak,(int)lround(percent));
        }
    }
    IOObjectRelease(iterator);
    return peak;
}

static KzSource source(void) {
    CFTypeRef snapshot=IOPSCopyPowerSourcesInfo();
    if (!snapshot) return KzNoBattery;
    KzSource state=KzNoBattery;
    CFArrayRef devices=IOPSCopyPowerSourcesList(snapshot);
    if (devices) {
        for (CFIndex i=0;i<CFArrayGetCount(devices);i++) {
            CFDictionaryRef info=IOPSGetPowerSourceDescription(snapshot,CFArrayGetValueAtIndex(devices,i));
            if (!info) continue;
            CFTypeRef kind=CFDictionaryGetValue(info,CFSTR(kIOPSTypeKey));
            if (!kind || !CFEqual(kind,CFSTR(kIOPSInternalBatteryType))) continue;
            CFTypeRef power=CFDictionaryGetValue(info,CFSTR(kIOPSPowerSourceStateKey));
            if (power && CFEqual(power,CFSTR(kIOPSBatteryPowerValue))) state=KzOnBattery;
            if (power && CFEqual(power,CFSTR(kIOPSACPowerValue))) state=KzOnAC;
            break;
        }
        CFRelease(devices);
    }
    CFRelease(snapshot);
    return state;
}

KzMetrics kz_metrics(KzMeter *meter) {
    return (KzMetrics){processor(meter),graphics(),source()};
}
