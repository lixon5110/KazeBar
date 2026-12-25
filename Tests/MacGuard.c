// Runs in a disposable build directory as the ordinary CI user. No IOKit.
#include "Channel.h"
#include "Fake.h"
#include "Session.h"
#include <signal.h>
#include <time.h>
#include <unistd.h>

static bool delay(void *ctx,unsigned ms,bool restoring) {
    if (ms) usleep(ms*1000);
    return pause_fake(ctx,ms,restoring);
}

static uint64_t ticks(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (uint64_t)now.tv_sec*1000+(uint64_t)now.tv_nsec/1000000;
}
int main(int argc,const char **argv) {
    CHECK(argc==4 && geteuid()!=0);
    signal(SIGPIPE,SIG_IGN);
    uid_t caller=(uid_t)atoi(argv[2]);
    pid_t gui=(pid_t)atoi(argv[3]);
    CHECK(caller==getuid());
    int fd=kz_join_gui(argv[1],caller,gui);
    CHECK(fd>=0);
    Fake hw;
    volatile sig_atomic_t stop=0;
#ifdef __x86_64__
    KzControl device=fake_open(&hw,false,KAZE_TEST_FANS);
#else
    KzControl device=fake_open(&hw,true,KAZE_TEST_FANS);
#endif
    device.bus.delay=delay;
    hw.mirror=true;
    if (KAZE_TEST_HOT) {
        put(&hw,TEMP_KEY,real(91));
        for (int i=0;i<KAZE_TEST_FANS;i++) {
            int rpm=i?5111:4737;
            bool apple=device.bus.appleSilicon;
            put(&hw,kz_fan_key(i,'M','n'),apple?real(2317):fixed(2317));
            put(&hw,kz_fan_key(i,'M','x'),apple?real(7826):fixed(7826));
            put(&hw,kz_fan_key(i,'T','g'),apple?real(rpm):fixed(rpm));
            put(&hw,kz_fan_key(i,'A','c'),apple?real(rpm):fixed(rpm));
        }
    } else if (KAZE_TEST_FANS==2) put(&hw,kz_fan_key(1,'M','x'),real(6450));
    CHECK(kz_announce(fd,KZ_OK));
    KzError reason=kz_serve((KzService){fd,device.bus,ticks,&stop});
    if (device.bus.appleSilicon) CHECK(!look(&hw,KZ_TEST)->bytes[0]);
    else CHECK(!look(&hw,KZ_MASK)->bytes[1]);
    char mode=device.bus.appleSilicon?'m':'M';
    CHECK(!look(&hw,kz_fan_key(0,mode,'d'))->bytes[0]);
    if (KAZE_TEST_FANS==2) CHECK(!look(&hw,kz_fan_key(1,mode,'d'))->bytes[0]);
    close(fd);
    return reason==KZ_OK ? 0 : 2;
}
