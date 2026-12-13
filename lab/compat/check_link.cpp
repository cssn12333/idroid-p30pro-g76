// Compile/link smoke test only. This DSO is never packaged or installed.
#include "api29_compat.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <sys/mman.h>

extern "C" int check_compat_link(pthread_cond_t *cv, pthread_mutex_t *mu,
                                  const struct timespec *limit) {
    if (!cv) return memfd_create("idroid-check-link", MFD_CLOEXEC);
    return pthread_cond_clockwait(cv, mu, CLOCK_MONOTONIC, limit);
}

extern "C" void check_cpp_wait(std::condition_variable *cv, std::mutex *mu) {
    std::unique_lock<std::mutex> guard(*mu);
    cv->wait_for(guard, std::chrono::milliseconds(200));
}

