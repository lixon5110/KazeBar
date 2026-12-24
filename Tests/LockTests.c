#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "GuardLock.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"LockTests:%d: %s, errno %d\n",__LINE__,#x,errno); exit(1); } } while (0)

static void check_child(pid_t pid) {
    int status;
    CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
}

int main(void) {
    char dir[]="/tmp/KazeBarLock.XXXXXXXX";
    CHECK(mkdtemp(dir) && !chdir(dir));
    int ready[2],done[2];
    CHECK(!pipe(ready) && !pipe(done));
    pid_t worker=fork();
    CHECK(worker>=0);
    if (!worker) {
        close(ready[0]);close(done[1]);
        int lock=kz_acquire_guard("owner");
        if (lock<0 || fcntl(lock,F_GETFD)!=FD_CLOEXEC || write(ready[1],"y",1)!=1) _exit(1);
        char token;
        if (read(done[0],&token,1)!=1) _exit(2);
        // Deliberately leave lock open. A helper crash must release ownership.
        _exit(0);
    }
    close(ready[1]);close(done[0]);
    char token;
    CHECK(read(ready[0],&token,1)==1);
    pid_t contender[8];
    for (int i=0;i<8;i++) {
        contender[i]=fork();
        CHECK(contender[i]>=0);
        if (!contender[i]) _exit(kz_acquire_guard("owner")<0 && errno==EWOULDBLOCK ? 0 : 3);
    }
    for (int i=0;i<8;i++) check_child(contender[i]);
    CHECK(write(done[1],"y",1)==1);
    close(ready[0]);close(done[1]);
    check_child(worker);
    int lock=kz_acquire_guard("owner");
    struct stat st;
    CHECK(lock>=0 && !fstat(lock,&st) && !st.st_size && !(st.st_mode&077));
    close(lock);
    CHECK(!symlink("owner","pointer") && kz_acquire_guard("pointer")<0);
    CHECK(!link("owner","copy") && kz_acquire_guard("owner")<0 && !unlink("copy"));
    CHECK(!chmod("owner",0666) && kz_acquire_guard("owner")<0);
    CHECK(!chmod("owner",0600) && (lock=kz_acquire_guard("owner"))>=0);
    CHECK(write(lock,"x",1)==1);
    close(lock);
    CHECK(kz_acquire_guard("owner")<0);
    CHECK(!mkfifo("pipe",0600) && kz_acquire_guard("pipe")<0);
    CHECK(kz_acquire_guard(".")<0);
    CHECK(!unlink("owner") && !unlink("pointer") && !unlink("pipe"));
    CHECK(!chdir("/") && !rmdir(dir));
    puts("PASS guard lock: 8 contenders, process exit, permissions, links and invalid files");
    return 0;
}
