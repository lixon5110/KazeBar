#include "Channel.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static int local_socket(void) {
    int fd=socket(AF_UNIX,SOCK_STREAM,0);
    if (fd>=0 && fcntl(fd,F_SETFD,FD_CLOEXEC)<0) { close(fd);return -1; }
    return fd;
}

static struct sockaddr_un address(const char *path) {
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_len=sizeof(struct sockaddr_un)};
    strlcpy(addr.sun_path,path,sizeof(addr.sun_path));
    return addr;
}

#ifndef KAZE_GUARD
void kz_unlisten(KzListener *l) {
    if (l->fd>=0) close(l->fd);
    if (*l->path) unlink(l->path);
    if (*l->directory) rmdir(l->directory);
    *l=(KzListener){.fd=-1};
}

bool kz_listen(KzListener *l) {
    *l=(KzListener){.fd=-1,.directory="/tmp/KazeBar.XXXXXXXXXXXX"};
    if (!mkdtemp(l->directory)) { *l->directory=0;return false; }
    snprintf(l->path,sizeof(l->path),"%s/control",l->directory);
    struct sockaddr_un addr=address(l->path);
    l->fd=local_socket();
    if (l->fd<0 || fcntl(l->fd,F_SETFL,O_NONBLOCK)<0 ||
        bind(l->fd,(const struct sockaddr*)&addr,sizeof(addr)) || listen(l->fd,1)) {
        kz_unlisten(l);
        return false;
    }
    return true;
}

int kz_accept_guard(KzListener *l) {
    int client=accept(l->fd,NULL,NULL);
    if (client<0) return -1;
    uid_t uid;
    gid_t gid;
#ifdef KAZE_SMOKE
    const uid_t expected=getuid();
#else
    const uid_t expected=0;
#endif
    if (getpeereid(client,&uid,&gid) || uid!=expected || fcntl(client,F_SETFD,FD_CLOEXEC)<0) {
        close(client);
        return -1;
    }
    return client;
}
#else
int kz_join_gui(const char *path,uid_t uid,pid_t gui) {
    // Packets can only go back to the requesting process, not another
    // listener sharing its user account. No globally writable daemon socket.
    const char *prefix="/tmp/KazeBar.";
    if (strncmp(path,prefix,strlen(prefix)) || strlen(path)!=strlen(prefix)+12+8 ||
        strcmp(path+strlen(prefix)+12,"/control") || !uid || gui<=1) return -1;
    const char *part=path+strlen(prefix);
    if (strcspn(part,"/.")!=12) return -1;
    struct stat st;
    if (lstat(path,&st) || !S_ISSOCK(st.st_mode) || st.st_uid!=uid) return -1;
    struct sockaddr_un addr=address(path);
    int fd=local_socket();
    if (fd<0) return -1;
    uid_t owner;
    gid_t group;
    pid_t pid=0;
    socklen_t size=sizeof(pid);
    if (connect(fd,(struct sockaddr*)&addr,sizeof(addr)) ||
        getpeereid(fd,&owner,&group) || owner!=uid ||
        getsockopt(fd,SOL_LOCAL,LOCAL_PEERPID,&pid,&size) || size!=sizeof(pid) || pid!=gui) {
        close(fd);
        return -1;
    }
    return fd;
}
#endif
