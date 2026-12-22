#ifndef MONITOR_H
#define MONITOR_H

#include <pthread.h>

typedef struct Monitor {
    pthread_mutex_t mtx;
    pthread_cond_t exp3_cond;

    long total_produced;
    long total_consumed;

    long long total_semaphore_wait_ms;
    long long total_mutex_wait_ms;
    long long total_critical_section_ms;

    long wait_count;
    long critical_section_count;

    int deadlock_count;
    int no_progress_warning_count;

    long long last_progress_ms;
    int no_progress_reported;
    int is_running;

    int exp3_test_active;
    int exp3_waiting[2];
    int exp3_deadlock_detected;
    int exp3_abort;

    char exp3_thread_name[2][64];
    char exp3_held_buffer[2][64];
    char exp3_wait_buffer[2][64];

    void (*recordProduce)(
        struct Monitor *m,
        long long semaphore_wait_ms,
        long long mutex_wait_ms,
        long long critical_section_ms
    );

    void (*recordConsume)(
        struct Monitor *m,
        long long semaphore_wait_ms,
        long long mutex_wait_ms,
        long long critical_section_ms
    );

    void (*checkDeadlock)(
        struct Monitor *m,
        long long timeout_ms
    );

    void (*printReport)(
        struct Monitor *m,
        double duration_sec
    );

    void (*destroy)(struct Monitor *m);

} Monitor;

Monitor* new_Monitor(void);

#endif