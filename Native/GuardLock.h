#ifndef KAZE_GUARD_LOCK_H
#define KAZE_GUARD_LOCK_H

// Keep the returned fd open until the last restore attempt. Use a permanent
// name in a private, trusted directory. Unlinking it would allow two locks.
int kz_acquire_guard(const char *path);

#endif
