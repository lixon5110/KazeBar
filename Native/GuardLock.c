#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#include "GuardLock.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

int kz_acquire_guard(const char *path) {
    int fd=open(path,O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
    if (fd<0) return -1;
    struct stat info;
    if (!fstat(fd,&info)) {
        if (!S_ISREG(info.st_mode) || info.st_uid!=geteuid() || info.st_nlink!=1 ||
            (info.st_mode & 077) || info.st_size) errno=EACCES;
        else if (!flock(fd,LOCK_EX|LOCK_NB)) return fd;
    }
    int error=errno;
    close(fd);
    errno=error;
    return -1;
}
