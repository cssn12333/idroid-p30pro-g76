// Standalone Android arm64 PIE. A zero exit and the final PASS line mean all
// checks ran on the device. The executable has an APK-compatible .so name.
#include "api29_compat.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) {                                      \
    fprintf(stderr, "FAIL line %d: %s (errno %d)\n", __LINE__, #expr, errno); \
    exit(1); } } while (0)
#define OK(expr) do { int result_ = (expr); if (result_) {                    \
    fprintf(stderr, "FAIL line %d: %s returned %d\n", __LINE__, #expr, result_); \
    exit(1); } } while (0)

static pthread_cond_t cv;
static pthread_mutex_t lock;
static int ready;

static struct timespec after_ms(clockid_t clock_id, long delay) {
    struct timespec t;
    CHECK(clock_gettime(clock_id, &t) == 0);
    t.tv_nsec += delay * 1000000L;
    t.tv_sec += t.tv_nsec / 1000000000L;
    t.tv_nsec %= 1000000000L;
    return t;
}

static void *signal_worker(void *unused) {
    (void)unused;
    OK(pthread_mutex_lock(&lock));
    ready = 1;
    OK(pthread_cond_signal(&cv));
    OK(pthread_mutex_unlock(&lock));
    return NULL;
}

static void check_signal(clockid_t id, int untimed) {
    pthread_t worker;
    OK(pthread_mutex_lock(&lock));
    ready = 0;
    // The worker cannot signal until the wait atomically releases the lock.
    OK(pthread_create(&worker, NULL, signal_worker, NULL));
    struct timespec t = after_ms(id, 2500);
    while (!ready) {
        OK(pthread_cond_clockwait(&cv, &lock, id, untimed ? NULL : &t));
    }
    OK(pthread_mutex_unlock(&lock));
    OK(pthread_join(worker, NULL));
}

static void check_clock(clockid_t attr_id, clockid_t id) {
    pthread_condattr_t attr;
    OK(pthread_condattr_init(&attr));
    OK(pthread_condattr_setclock(&attr, attr_id));
    OK(pthread_cond_init(&cv, &attr));
    OK(pthread_condattr_destroy(&attr));
    OK(pthread_mutex_lock(&lock));
    struct timespec t = {0, 1000000000L};
    CHECK(pthread_cond_clockwait(&cv, &lock, id, &t) == EINVAL);
    t.tv_nsec = -1;
    CHECK(pthread_cond_clockwait(&cv, &lock, id, &t) == EINVAL);
    t = (struct timespec){-1, 0};
    CHECK(pthread_cond_clockwait(&cv, &lock, id, &t) == ETIMEDOUT);
    CHECK(pthread_cond_clockwait(&cv, &lock, (clockid_t)-1, NULL) == EINVAL);
    t = after_ms(id, 30);
    int rc;
    do {
        errno = EDOM;
        rc = pthread_cond_clockwait(&cv, &lock, id, &t);
        CHECK(errno == EDOM);
    } while (rc == 0);
    CHECK(rc == ETIMEDOUT);
    struct timespec now = after_ms(id, 0);
    CHECK(now.tv_sec > t.tv_sec || (now.tv_sec == t.tv_sec && now.tv_nsec >= t.tv_nsec));
    // An error-checking mutex rejects an unlock without ownership.
    OK(pthread_mutex_unlock(&lock));
    check_signal(id, 0);
    check_signal(id, 1);
    OK(pthread_cond_destroy(&cv));
    printf("PASS cond attr=%d wait=%d timeout, signal, null timeout, errors\n", attr_id, id);
}

static void check_memfd(void) {
    const char text[] = "api29 memfd readback";
    char copy[sizeof(text)];
    int fd = memfd_create("idroid-compatcheck", MFD_CLOEXEC);
    CHECK(fd >= 0);
    int flags = fcntl(fd, F_GETFD);
    CHECK(flags >= 0 && (flags & FD_CLOEXEC));
    CHECK(write(fd, text, sizeof(text)) == (ssize_t)sizeof(text));
    CHECK(lseek(fd, 0, SEEK_SET) == 0);
    CHECK(read(fd, copy, sizeof(copy)) == (ssize_t)sizeof(copy));
    CHECK(memcmp(text, copy, sizeof(text)) == 0);
    CHECK(close(fd) == 0);
    errno = 0;
    CHECK(memfd_create("idroid-invalid", ~0U) == -1 && errno == EINVAL);
    puts("PASS memfd read/write, close-on-exec, invalid flags");
}

int main(void) {
    setbuf(stdout, NULL);
    alarm(12);  // Stop a stuck implementation, including an infinite wait.
    pthread_mutexattr_t attr;
    OK(pthread_mutexattr_init(&attr));
    OK(pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK));
    OK(pthread_mutex_init(&lock, &attr));
    OK(pthread_mutexattr_destroy(&attr));
    check_clock(CLOCK_REALTIME, CLOCK_MONOTONIC);
    check_clock(CLOCK_MONOTONIC, CLOCK_REALTIME);
    check_clock(CLOCK_REALTIME, CLOCK_REALTIME);
    check_clock(CLOCK_MONOTONIC, CLOCK_MONOTONIC);
    OK(pthread_mutex_destroy(&lock));
    check_memfd();
    alarm(0);
    puts("PASS api29_compat");
    return 0;
}

