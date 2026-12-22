#ifndef KAZE_CHANNEL_H
#define KAZE_CHANNEL_H
#include <stdbool.h>
#include <sys/types.h>
typedef struct {
    int fd;
    char directory[64];
    char path[96];
} KzListener;
bool kz_listen(KzListener *listener);
void kz_unlisten(KzListener *listener);
int kz_accept_guard(KzListener *listener);
int kz_join_gui(const char *path,uid_t uid,pid_t gui);
#endif
