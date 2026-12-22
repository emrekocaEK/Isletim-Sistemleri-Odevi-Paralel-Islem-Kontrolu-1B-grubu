#define _POSIX_C_SOURCE 199309L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>
#include <sched.h>
#include <time.h>

#include "txtConfig.h"
#include "buffer.h"
#include "producer.h"
#include "consumer.h"
#include "monitor.h"
#include "utils.h"

// 3.deney için barrier oluşturduk
typedef struct DeadlockBarrier {
    pthread_mutex_t mtx;
    pthread_cond_t cond;
    int ready;
    int released;
    int cancelled;
} DeadlockBarrier;

typedef struct ThreadTask {
    Producer *prod;
    Consumer *cons;
    Buffer *src_buf;
    Buffer *dst_buf;
    Monitor *mon;
    long interval_ms;
    int seed_offset;

    int deadlock_role;
    DeadlockBarrier *deadlock_barrier;
} ThreadTask;

// monitörün çalışma durumunu alıyoruz ve döndürüyoruz.
static int monitor_is_running(Monitor *mon) {
    pthread_mutex_lock(&mon->mtx);
    int running = mon->is_running;
    pthread_mutex_unlock(&mon->mtx);
    return running;
}

// tampona veri yazmak için tamponu alma
static Buffer *tampon_bul(
    const txtConfig *cfg,
    Buffer **bufs,
    const char *ad
) {
    if (!ad || !*ad) {
        return NULL;
    }

    int idx = txtConfig_tampon_bul(cfg, ad);
    return (idx >= 0) ? bufs[idx] : NULL;
}

// bariyeri bekleme için fonksiyon
static int deadlock_barrier_wait(DeadlockBarrier *b) {
    pthread_mutex_lock(&b->mtx);

    if (b->cancelled) {
        pthread_mutex_unlock(&b->mtx);
        return 0;
    }

    b->ready++;

    if (b->ready == 2) {
        b->released = 1;
        pthread_cond_broadcast(&b->cond);
    }

    while (!b->released && !b->cancelled) {
        pthread_cond_wait(&b->cond, &b->mtx);
    }

    int result = !b->cancelled;
    pthread_mutex_unlock(&b->mtx);
    return result;
}

static void deadlock_barrier_cancel(DeadlockBarrier *b) {
    pthread_mutex_lock(&b->mtx);
    b->cancelled = 1;
    b->released = 1;
    pthread_cond_broadcast(&b->cond);
    pthread_mutex_unlock(&b->mtx);
}

// deney 3 için kilitleri zıt sırada ayarlamak için ayaarlamalar yapılıyor
static int exp3_kilitlenme_ayarla(
    const txtConfig *cfg,
    ThreadTask *tasks,
    int *is_producer,
    int n_workers,
    Monitor *mon,
    DeadlockBarrier *barrier,
    int *barrier_initialized
) {
    if (cfg->tampon_sayisi != 2) {
        return 0;
    }

    int a_idx = txtConfig_tampon_bul(cfg, "A");
    int b_idx = txtConfig_tampon_bul(cfg, "B");

    if (a_idx < 0 || b_idx < 0) {
        return 0;
    }

    if (cfg->tamponlar[a_idx].kapasite != 5 ||
        cfg->tamponlar[b_idx].kapasite != 5) {
        return 0;
    }

    int producer_count = 0;
    int consumer_count = 0;
    int producer_a = 0;
    int producer_b = 0;
    int transfer_ab = 0;
    int transfer_ba = 0;
    int first_ab = -1;
    int first_ba = -1;

    for (int i = 0; i < n_workers; i++) {
        if (tasks[i].interval_ms != 10) {
            return 0;
        }

        if (is_producer[i]) {
            producer_count++;
            if (!tasks[i].dst_buf) {
                return 0;
            }
            if (strcmp(tasks[i].dst_buf->Name, "A") == 0) {
                producer_a++;
            } else if (strcmp(tasks[i].dst_buf->Name, "B") == 0) {
                producer_b++;
            }
            continue;
        }

        consumer_count++;

        if (!tasks[i].src_buf || !tasks[i].dst_buf) {
            continue;
        }

        if (strcmp(tasks[i].src_buf->Name, "A") == 0 &&
            strcmp(tasks[i].dst_buf->Name, "B") == 0) {
            transfer_ab++;
            if (first_ab == -1) {
                first_ab = i;
            }
        }

        if (strcmp(tasks[i].src_buf->Name, "B") == 0 &&
            strcmp(tasks[i].dst_buf->Name, "A") == 0) {
            transfer_ba++;
            if (first_ba == -1) {
                first_ba = i;
            }
        }
    }

    if (producer_count != 4 ||
        consumer_count != 5 ||
        producer_a != 2 ||
        producer_b != 2 ||
        transfer_ab != 3 ||
        transfer_ba != 2) {
        return 0;
    }

    if (pthread_mutex_init(&barrier->mtx, NULL) != 0) {
        return -1;
    }

    if (pthread_cond_init(&barrier->cond, NULL) != 0) {
        pthread_mutex_destroy(&barrier->mtx);
        return -1;
    }

    barrier->ready = 0;
    barrier->released = 0;
    barrier->cancelled = 0;
    *barrier_initialized = 1;

    tasks[first_ab].deadlock_role = 1;
    tasks[first_ba].deadlock_role = 2;
    tasks[first_ab].deadlock_barrier = barrier;
    tasks[first_ba].deadlock_barrier = barrier;

    pthread_mutex_lock(&mon->mtx);
    mon->exp3_test_active = 1;
    mon->exp3_waiting[0] = 0;
    mon->exp3_waiting[1] = 0;
    mon->exp3_deadlock_detected = 0;
    mon->exp3_abort = 0;

    snprintf(mon->exp3_thread_name[0], sizeof(mon->exp3_thread_name[0]), "%s", tasks[first_ab].cons->Name);
    snprintf(mon->exp3_held_buffer[0], sizeof(mon->exp3_held_buffer[0]), "%s", tasks[first_ab].src_buf->Name);
    snprintf(mon->exp3_wait_buffer[0], sizeof(mon->exp3_wait_buffer[0]), "%s", tasks[first_ab].dst_buf->Name);

    snprintf(mon->exp3_thread_name[1], sizeof(mon->exp3_thread_name[1]), "%s", tasks[first_ba].cons->Name);
    snprintf(mon->exp3_held_buffer[1], sizeof(mon->exp3_held_buffer[1]), "%s", tasks[first_ba].src_buf->Name);
    snprintf(mon->exp3_wait_buffer[1], sizeof(mon->exp3_wait_buffer[1]), "%s", tasks[first_ba].dst_buf->Name);
    pthread_mutex_unlock(&mon->mtx);

    printf("\n[EXP3] Ters mutex sirasi testi etkinlestirildi (tespit + duzeltme).\n");
    printf("%s: %s -> %s\n", tasks[first_ab].cons->Name, tasks[first_ab].src_buf->Name, tasks[first_ab].dst_buf->Name);
    printf("%s: %s -> %s\n\n", tasks[first_ba].cons->Name, tasks[first_ba].src_buf->Name, tasks[first_ba].dst_buf->Name);

    return 1;
}

// deadlock için özel test worker yazıyoruz 
static void deadlock_test_worker(ThreadTask *t) {
    int slot = t->deadlock_role - 1;
    int other = 1 - slot;

    pthread_mutex_t *first = &t->src_buf->mtx;
    pthread_mutex_t *second = &t->dst_buf->mtx;

    int attempts = 0;
    while (monitor_is_running(t->mon) && attempts < 5) {
        attempts++;

        if (pthread_mutex_lock(first) != 0) return;
        long long held_us = calculateProcessTimeUs();

        if (attempts == 1 && !deadlock_barrier_wait(t->deadlock_barrier)) {
            pthread_mutex_unlock(first);
            return;
        }

        long long wait_us = calculateProcessTimeUs();
        int rc = pthread_mutex_trylock(second);

        if (rc == 0) {
            long long end_us = calculateProcessTimeUs();
            pthread_mutex_unlock(second);
            pthread_mutex_unlock(first);

            pthread_mutex_lock(&t->mon->mtx);
            t->mon->exp3_waiting[slot] = 0;
            if (end_us >= wait_us) {
                t->mon->total_mutex_wait_ms += (end_us - wait_us) / 1000LL;
                t->mon->wait_count++;
            }
            if (end_us >= held_us) {
                t->mon->total_critical_section_ms += (end_us - held_us) / 1000LL;
                t->mon->critical_section_count++;
            }
            t->mon->last_progress_ms = calculateProcessTime();
            t->mon->no_progress_reported = 0;
            pthread_mutex_unlock(&t->mon->mtx);
            return;
        }

        if (rc != EBUSY) {
            pthread_mutex_unlock(first);
            return;
        }

        pthread_mutex_lock(&t->mon->mtx);
        t->mon->exp3_waiting[slot] = 1;
        printf("[%lld ms] [WAIT] %s %s tutuyor, %s bekliyor (diger: %s).\n",
               calculateProcessTime(), t->cons->Name, t->src_buf->Name,
               t->dst_buf->Name, t->mon->exp3_thread_name[other]);

        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        long long add_ns = (long long)(slot + 1) * 150000000LL;
        ts.tv_sec += (time_t)(add_ns / 1000000000LL);
        ts.tv_nsec += (long)(add_ns % 1000000000LL);
        if (ts.tv_nsec >= 1000000000L) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000L;
        }

        while (t->mon->is_running && !t->mon->exp3_abort && !t->mon->exp3_deadlock_detected) {
            if (pthread_cond_timedwait(&t->mon->exp3_cond, &t->mon->mtx, &ts) == ETIMEDOUT) {
                break;
            }
        }

        int detected_now = t->mon->exp3_deadlock_detected;
        int abort_now = (!t->mon->is_running || t->mon->exp3_abort);
        long long end_us = calculateProcessTimeUs();

        if (end_us >= wait_us) {
            t->mon->total_mutex_wait_ms += (end_us - wait_us) / 1000LL;
            t->mon->wait_count++;
        }
        if (end_us >= held_us) {
            t->mon->total_critical_section_ms += (end_us - held_us) / 1000LL;
            t->mon->critical_section_count++;
        }

        t->mon->exp3_waiting[slot] = 0;
        pthread_mutex_unlock(&t->mon->mtx);

        pthread_mutex_unlock(first);

        if (detected_now) {
            printf("[%lld ms] [DEADLOCK COZULDU] %s, %s kilidini birakarak geri cekildi ve devam ediyor.\n",
                   calculateProcessTime(), t->cons->Name, t->src_buf->Name);
            fflush(stdout);
            return;
        }

        if (abort_now) {
            return;
        }

        sleepMs((long)(slot + 1) * 5L);
        sched_yield();
    }
}

// üretici çalışanı alt taraflarda da tüketici çalışanını tanımlayacağız.
static void *producer_worker(void *arg) {
    ThreadTask *t = (ThreadTask *)arg;
    int seq = t->seed_offset;

    while (monitor_is_running(t->mon)) {
        BufferTiming timing = {0};

        long long wait_ms = t->prod->ProduceToBuffer(t->dst_buf, t->prod, seq++, &timing);
        if (wait_ms == -2) {
            seq--;
            continue;
        }
        if (wait_ms < 0) {
            if (!monitor_is_running(t->mon)) {
                break;
            }
            fprintf(stderr, "%s uretim islemi basarisiz!\n", t->prod->Name);
            break;
        }

        t->mon->recordProduce(
            t->mon,
            timing.semaphore_wait_ms,
            timing.mutex_wait_ms,
            timing.critical_section_ms
        );

        if (!monitor_is_running(t->mon)) {
            break;
        }

        sleepMs(t->interval_ms);
    }

    return NULL;
}

static void *consumer_worker(void *arg) {
    ThreadTask *t = (ThreadTask *)arg;

    if (t->deadlock_role != 0) {
        deadlock_test_worker(t);
        if (!monitor_is_running(t->mon)) {
            return NULL;
        }
    }

    while (monitor_is_running(t->mon)) {
        int item = 0;
        BufferTiming consume_timing = {0};

        long long wait_cons = t->cons->ConsumeFromBuffer(t->src_buf, t->cons, &item, &consume_timing);
        if (wait_cons == -2) {
            continue;
        }
        if (wait_cons < 0) {
            if (!monitor_is_running(t->mon)) {
                break;
            }
            fprintf(stderr, "%s tuketim islemi basarisiz!\n", t->cons->Name);
            break;
        }

        t->mon->recordConsume(
            t->mon,
            consume_timing.semaphore_wait_ms,
            consume_timing.mutex_wait_ms,
            consume_timing.critical_section_ms
        );

        if (!monitor_is_running(t->mon)) {
            break;
        }

        sleepMs(t->interval_ms);

        if (!monitor_is_running(t->mon)) {
            break;
        }

        if (t->dst_buf != NULL) {
            BufferTiming produce_timing = {0};

            long long wait_prod = t->cons->ProduceToBufferForConsumer(t->dst_buf, t->cons, item, &produce_timing);
            if (wait_prod == -2) {
                pthread_mutex_lock(&t->mon->mtx);
                t->mon->deadlock_count++;
                t->mon->total_semaphore_wait_ms += produce_timing.semaphore_wait_ms;
                t->mon->wait_count++;
                t->mon->last_progress_ms = calculateProcessTime();
                t->mon->no_progress_reported = 0;
                pthread_mutex_unlock(&t->mon->mtx);

                printf("[%lld ms] [KAPASITE DEADLOCK COZULDU] %s, %s dolu oldugu icin %d degerini serbest birakti, devam ediliyor.\n",
                       calculateProcessTime(), t->cons->Name, t->dst_buf->Name, item);
                continue;
            }
            if (wait_prod < 0) {
                if (!monitor_is_running(t->mon)) {
                    break;
                }
                fprintf(stderr, "%s aktarim islemi basarisiz!\n", t->cons->Name);
                break;
            }

            t->mon->recordProduce(
                t->mon,
                produce_timing.semaphore_wait_ms,
                produce_timing.mutex_wait_ms,
                produce_timing.critical_section_ms
            );
        }
    }

    return NULL;
}

// monitörün parametrelerini takip etmek için bir çalışan lazım 
static void *monitor_worker(void *arg) {
    Monitor *mon = (Monitor *)arg;

    for (;;) {
        sleepMs(10);

        if (!monitor_is_running(mon)) {
            break;
        }

        mon->checkDeadlock(mon, 1000);
    }

    return NULL;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    const char *cfg_path = (argc > 1) ? argv[1] : "configs/exp3.txt";

    int exit_code = 0;
    int n_workers = 0;
    int started = 0;
    int mon_thread_created = 0;
    int workers_joined = 0;
    int exp3_barrier_initialized = 0;

    pthread_t mon_thread;
    DeadlockBarrier exp3_barrier;

    Buffer **bufs = NULL;
    Monitor *mon = NULL;

    Producer **prods = NULL;
    Consumer **cons = NULL;
    ThreadTask *tasks = NULL;
    pthread_t *threads = NULL;
    int *is_producer = NULL;

    txtConfig cfg;
    char hata[256] = {0};

    if (txtConfig_yukle(&cfg, cfg_path, hata, sizeof(hata)) != 0) {
        fprintf(stderr, "Yapilandirma hatasi: %s\n", hata);
        return 1;
    }

    startProcessTimer();

    bufs = (Buffer **)calloc(
        (size_t)(cfg.tampon_sayisi > 0 ? cfg.tampon_sayisi : 1),
        sizeof(Buffer *)
    );
    mon = new_Monitor();

    if (!bufs || !mon) {
        fprintf(stderr, "Bellek ayirma hatasi!\n");
        exit_code = 1;
        goto cleanup;
    }

    for (int i = 0; i < cfg.tampon_sayisi; i++) {
        if (cfg.tamponlar[i].kapasite <= 0) {
            fprintf(stderr, "%s tampon kapasitesi gecersiz!\n", cfg.tamponlar[i].ad);
            exit_code = 1;
            goto cleanup;
        }

        bufs[i] = buf_init(cfg.tamponlar[i].kapasite, cfg.tamponlar[i].ad);
        if (!bufs[i]) {
            fprintf(stderr, "%s tamponu olusturulamadi!\n", cfg.tamponlar[i].ad);
            exit_code = 1;
            goto cleanup;
        }
    }

    n_workers = cfg.isci_sayisi;

    prods = (Producer **)calloc((size_t)n_workers, sizeof(Producer *));
    cons = (Consumer **)calloc((size_t)n_workers, sizeof(Consumer *));
    tasks = (ThreadTask *)calloc((size_t)n_workers, sizeof(ThreadTask));
    threads = (pthread_t *)calloc((size_t)n_workers, sizeof(pthread_t));
    is_producer = (int *)calloc((size_t)n_workers, sizeof(int));

    if (!prods || !cons || !tasks || !threads || !is_producer) {
        fprintf(stderr, "Isci dizileri icin bellek ayirma hatasi!\n");
        exit_code = 1;
        goto cleanup;
    }

    for (int i = 0; i < n_workers; i++) {
        const TxtIsci *w = &cfg.isciler[i];

        tasks[i].mon = mon;
        tasks[i].interval_ms = w->aralik_ms;
        tasks[i].seed_offset = (i + 1) * 1000;

        if (w->rol == TXT_ROL_URETICI) {
            prods[i] = new_Producer((char *)w->ad);
            if (!prods[i]) {
                fprintf(stderr, "%s ureticisi olusturulamadi!\n", w->ad);
                exit_code = 1;
                goto cleanup;
            }

            tasks[i].prod = prods[i];
            tasks[i].dst_buf = tampon_bul(&cfg, bufs, w->cikis_tamponu);
            is_producer[i] = 1;

            if (!tasks[i].dst_buf) {
                fprintf(stderr, "%s icin cikis tamponu bulunamadi!\n", w->ad);
                exit_code = 1;
                goto cleanup;
            }
        } else {
            cons[i] = new_Consumer((char *)w->ad);
            if (!cons[i]) {
                fprintf(stderr, "%s tuketicisi olusturulamadi!\n", w->ad);
                exit_code = 1;
                goto cleanup;
            }

            tasks[i].cons = cons[i];
            tasks[i].src_buf = tampon_bul(&cfg, bufs, w->giris_tamponu);
            tasks[i].dst_buf = (w->rol == TXT_ROL_AKTARICI)
                ? tampon_bul(&cfg, bufs, w->cikis_tamponu)
                : NULL;
            is_producer[i] = 0;

            if (!tasks[i].src_buf) {
                fprintf(stderr, "%s icin giris tamponu bulunamadi!\n", w->ad);
                exit_code = 1;
                goto cleanup;
            }

            if (w->rol == TXT_ROL_AKTARICI && !tasks[i].dst_buf) {
                fprintf(stderr, "%s icin cikis tamponu bulunamadi!\n", w->ad);
                exit_code = 1;
                goto cleanup;
            }
        }
    }

    int exp3_result = exp3_kilitlenme_ayarla(
        &cfg,
        tasks,
        is_producer,
        n_workers,
        mon,
        &exp3_barrier,
        &exp3_barrier_initialized
    );

    if (exp3_result < 0) {
        fprintf(stderr, "Deney 3 bariyeri olusturulamadi!\n");
        exit_code = 1;
        goto cleanup;
    }

    if (!exp3_result) {
        printf("[INFO] Normal Producer-Consumer modu etkin.\n");
    }

    if (pthread_create(&mon_thread, NULL, monitor_worker, mon) != 0) {
        fprintf(stderr, "Monitor thread olusturulamadi!\n");
        exit_code = 1;
        goto cleanup;
    }
    mon_thread_created = 1;

    for (int i = 0; i < n_workers; i++) {
        void *(*fn)(void *) = is_producer[i] ? producer_worker : consumer_worker;

        if (pthread_create(&threads[i], NULL, fn, &tasks[i]) != 0) {
            fprintf(stderr, "%s thread olusturulamadi!\n", cfg.isciler[i].ad);
            exit_code = 1;
            break;
        }
        started++;
    }

    if (started < n_workers && exp3_barrier_initialized) {
        deadlock_barrier_cancel(&exp3_barrier);
    }

    sleepMs((long)cfg.sure_sn * 1000L);

    fflush(stdout);
    fprintf(stderr, "\n[DEBUG 1] Calisma suresi doldu.\n");

    pthread_mutex_lock(&mon->mtx);
    mon->is_running = 0;
    mon->exp3_abort = 1;
    pthread_cond_broadcast(&mon->exp3_cond);
    pthread_mutex_unlock(&mon->mtx);

    fprintf(stderr, "[DEBUG 2] Sistem durduruldu.\n");

    if (exp3_barrier_initialized) {
        deadlock_barrier_cancel(&exp3_barrier);
    }

    for (int i = 0; i < cfg.tampon_sayisi; i++) {
        if (bufs[i] != NULL && bufs[i]->close_buffer != NULL) {
            fprintf(stderr, "[DEBUG] %s close cagriliyor.\n", bufs[i]->Name);
            bufs[i]->close_buffer(bufs[i], started);
            fprintf(stderr, "[DEBUG] %s close tamamlandi.\n", bufs[i]->Name);
        }
    }

    fprintf(stderr, "[DEBUG 3] Tamponlar kapatildi.\n");

    if (mon_thread_created) {
        fprintf(stderr, "[DEBUG 4] Monitor thread bekleniyor...\n");
        pthread_join(mon_thread, NULL);
        mon_thread_created = 0;
        fprintf(stderr, "[DEBUG 5] Monitor thread sonlandi.\n");
    }

    for (int i = 0; i < started; i++) {
        fprintf(stderr, "[DEBUG] Worker %d bekleniyor...\n", i);
        pthread_join(threads[i], NULL);
        fprintf(stderr, "[DEBUG] Worker %d sonlandi.\n", i);
    }
    workers_joined = 1;

    fflush(stdout);
    fprintf(stderr, "[DEBUG 6] Rapor fonksiyonu cagriliyor.\n");

    pthread_mutex_lock(&mon->mtx);
    if (mon->exp3_test_active && mon->exp3_deadlock_detected) {
        printf("[MAIN SON OZET] Deadlock tespit edildi ve duzeltildi: %s (%s) <-> %s (%s)\n",
               mon->exp3_thread_name[0], mon->exp3_held_buffer[0],
               mon->exp3_thread_name[1], mon->exp3_held_buffer[1]);
    }
    pthread_mutex_unlock(&mon->mtx);

    mon->printReport(mon, (double)cfg.sure_sn);

    fflush(stdout);
    fprintf(stderr, "[DEBUG 7] Rapor tamamlandi.\n");

cleanup:
    if (mon) {
        pthread_mutex_lock(&mon->mtx);
        mon->is_running = 0;
        mon->exp3_abort = 1;
        pthread_cond_broadcast(&mon->exp3_cond);
        pthread_mutex_unlock(&mon->mtx);
    }

    if (exp3_barrier_initialized) {
        deadlock_barrier_cancel(&exp3_barrier);
    }

    if (mon_thread_created) {
        pthread_join(mon_thread, NULL);
    }

    if (!workers_joined) {
        for (int i = 0; i < started; i++) {
            pthread_join(threads[i], NULL);
        }
    }

    if (exp3_barrier_initialized) {
        pthread_cond_destroy(&exp3_barrier.cond);
        pthread_mutex_destroy(&exp3_barrier.mtx);
    }

    if (prods) {
        for (int i = 0; i < n_workers; i++) {
            free(prods[i]);
        }
    }

    if (cons) {
        for (int i = 0; i < n_workers; i++) {
            free(cons[i]);
        }
    }

    free(prods);
    free(cons);
    free(tasks);
    free(threads);
    free(is_producer);

    if (mon) {
        mon->destroy(mon);
    }

    if (bufs) {
        for (int i = 0; i < cfg.tampon_sayisi; i++) {
            if (bufs[i] != NULL) {
                bufs[i]->clean_self(bufs[i]);
            }
        }
    }

    free(bufs);

    return exit_code;
}