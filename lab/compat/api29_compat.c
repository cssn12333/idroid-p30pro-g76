// Source-level compatibility for the Android 10 GPU host and reims-vgpu.
// Link this object directly into each consumer. No hooks or private Bionic ABI.
#include "api29_compat.h"

#if !defined(__ANDROID__) || __ANDROID_API__ != 29 || !defined(__aarch64__)
#error Build this object only for arm64-v8a Android API 29
#endif

#include <errno.h>
#include <sys/syscall.h>
#include <unistd.h>

int memfd_create(const char *name, unsigned int flags) {
    // syscall() already returns -1 and sets errno on Linux errors, including
    // ENOSYS. Never retry with different flags or call memfd_create indirectly.
    return (int)syscall(SYS_memfd_create, name, (unsigned long)flags);
}

static int realtime_wait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                         const struct timespec *deadline) {
    // API 29 cannot query the clock of an existing condvar. timedwait() could
    // interpret a wall-clock deadline as monotonic. Use the public explicit
    // monotonic wait with a projection bounded to one second. A clock step or
    // a longer wait may cause a permitted spurious wakeup. Let the caller
    // check its predicate instead of risking a lost signal inside a retry.
    struct timespec real, mono;
    if (clock_gettime(CLOCK_REALTIME, &real) != 0 ||
        clock_gettime(CLOCK_MONOTONIC, &mono) != 0)
        return errno;

    const long ns = 1000000000L;
    // Wide intermediates avoid overflow even for far-future deadlines.
    __int128 left = ((__int128)deadline->tv_sec - real.tv_sec) * ns
                    + deadline->tv_nsec - real.tv_nsec;
    if (left < 0) left = 0;
    if (left > ns) left = ns;
    mono.tv_nsec += (long)left;
    if (mono.tv_nsec >= ns) {
        ++mono.tv_sec;
        mono.tv_nsec -= ns;
    }

    int rc = pthread_cond_timedwait_monotonic_np(cond, mutex, &mono);
    if (rc != ETIMEDOUT) return rc;
    if (clock_gettime(CLOCK_REALTIME, &real) != 0) return errno;
    if (real.tv_sec < deadline->tv_sec ||
        (real.tv_sec == deadline->tv_sec && real.tv_nsec < deadline->tv_nsec))
        return 0;
    return ETIMEDOUT;
}

static int cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                     clockid_t clock_id, const struct timespec *deadline) {
    if (clock_id != CLOCK_MONOTONIC && clock_id != CLOCK_REALTIME) return EINVAL;
    // Bionic accepts a null timeout and waits indefinitely.
    if (deadline == NULL) return pthread_cond_wait(cond, mutex);
    if (deadline->tv_nsec < 0 || deadline->tv_nsec >= 1000000000L) return EINVAL;
    if (deadline->tv_sec < 0) return ETIMEDOUT;
    if (clock_id == CLOCK_MONOTONIC)
        return pthread_cond_timedwait_monotonic_np(cond, mutex, deadline);
    return realtime_wait(cond, mutex, deadline);
}

int pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                           clockid_t clock_id, const struct timespec *deadline) {
    int saved_errno = errno;
    int rc = cond_wait(cond, mutex, clock_id, deadline);
    errno = saved_errno;  // pthread APIs return the error number directly.
    return rc;
}

