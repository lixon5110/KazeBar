#import <Foundation/Foundation.h>
#import "Channel.h"
#import "Hardware.h"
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
        KzHardware hw={0};
        if (!kz_connect(&hw)) {
            KzReply end={.protocol=KZ_PROTOCOL,.state=KZ_ENDED,.reason=KZ_OFFLINE};
            kz_send(fd,&end,sizeof(end));
            close(fd);return 66;
        }
        KzError end=kz_serve((KzService){fd,kz_bus(&hw),kz_millis,&interrupted});
        kz_close(&hw);close(fd);
        return end==KZ_RESTORE ? 70 : 0;
    }
}
