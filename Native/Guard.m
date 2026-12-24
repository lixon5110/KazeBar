#import <Foundation/Foundation.h>
#import "Channel.h"
#import "Hardware.h"
#import "GuardLock.h"
#include <errno.h>
#import "Session.h"
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t interrupted=0;
static void on_signal(int signum) { (void)signum;interrupted=1; }

static long number(const char *s) {
    if (!*s || strspn(s,"0123456789")!=strlen(s)) return -1;
    long n=strtol(s,NULL,10);
    return n>0 && n<=INT_MAX ? n : -1;
}

int main(int argc,const char *argv[]) {
    @autoreleasepool {
        if (argc!=4 || geteuid()!=0 || kz_translated()) return 64;
        long uid=number(argv[2]), pid=number(argv[3]);
        if (uid<1 || pid<=1) return 64;
        signal(SIGPIPE,SIG_IGN);
        signal(SIGTERM,on_signal);
        signal(SIGINT,on_signal);
        signal(SIGHUP,on_signal);
        int fd=kz_join_gui(argv[1],(uid_t)uid,(pid_t)pid);
        if (fd<0) return 65;
        int lock=kz_acquire_guard("/private/var/run/io.github.lixon5110.KazeBar.lock");
        if (lock<0) {
            kz_announce(fd,errno==EWOULDBLOCK ? KZ_IN_USE : KZ_READ_ONLY);
            close(fd);return 66;
        }
        KzHardware hw={0};
        if (!kz_connect(&hw)) {
            kz_announce(fd,KZ_OFFLINE);
            close(lock);close(fd);return 66;
        }
        KzError end=KZ_DISCONNECTED;
        if (kz_announce(fd,KZ_OK))
            end=kz_serve((KzService){fd,kz_bus(&hw),kz_millis,&interrupted});
        kz_close(&hw);close(lock);close(fd);
        return end==KZ_RESTORE ? 70 : 0;
    }
}
