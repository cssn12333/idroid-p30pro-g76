// Android 29-only declarations. Build the implementation as C, once per ELF.
#ifndef IDROID_GPU_API29_COMPAT_H
#define IDROID_GPU_API29_COMPAT_H

#include <pthread.h>
#include <time.h>

#if defined(__ANDROID__) && __ANDROID_API__ == 29
#ifdef __cplusplus
extern "C" {
#endif

__attribute__((visibility("hidden")))
int pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                           clockid_t clock_id, const struct timespec *deadline);
__attribute__((visibility("hidden")))
int memfd_create(const char *name, unsigned int flags);

#ifdef __cplusplus
}
#endif
#endif
#endif

