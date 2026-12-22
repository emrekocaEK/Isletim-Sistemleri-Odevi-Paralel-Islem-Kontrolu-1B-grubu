#define _POSIX_C_SOURCE 199309L
#include "utils.h"
#include <time.h>
#include <errno.h>
#include "semaphore.h"

// zaman hesaplamak için dğeişkenler
static struct timespec g_start_ts;
static int g_timer_started = 0;

// uyutma metodu
int sleepMs(long ms) {
    if (ms <= 0) return 0;

    struct timespec req, rem;
    req.tv_sec = ms / 1000;
    req.tv_nsec = (ms % 1000L) * 1000000L;

    while (nanosleep(&req, &rem) == -1) {
        if (errno == EINTR) {
            req = rem;
        } else {
            return -1;
        }
    }
    return 0;
}

// timer ölçümünü başlatma 
void startProcessTimer(void) {
    clock_gettime(CLOCK_MONOTONIC, &g_start_ts);
    g_timer_started = 1;
}

// geçen zamanı hesaplama en altta küsüratı fazla alabilmek için mikro saniyede hesapladık
// burda ise milisaniyede hesapladık
long long calculateProcessTime(void) {
    long long time_us = calculateProcessTimeUs();

    if (time_us < 0) return -1;

    return time_us / 1000LL;
}

// mikro saniyede hesaplama ekrana küsüratı az yazdığı için bunu ekledim ve üstekinin içine koyduk
long long calculateProcessTimeUs(void) {
    if (!g_timer_started) {
        startProcessTimer();
        return 0;
    }

    struct timespec now_ts;

    if (clock_gettime(CLOCK_MONOTONIC, &now_ts) != 0) {
        return -1;
    }

    /* Once toplam gecen nanosaniyeyi hesapla. */
    long long elapsed_ns =
        ((long long)now_ts.tv_sec - (long long)g_start_ts.tv_sec)
        * 1000000000LL
        + ((long long)now_ts.tv_nsec - (long long)g_start_ts.tv_nsec);

    /* Nanosaniyeyi mikrosaniyeye cevir. */
    return elapsed_ns / 1000LL;
}
