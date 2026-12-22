#include "monitor.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// üretici tüketici için yazılmış yan fonksiyon ona göre üretim tüketim işlem sayısı hesaplanıyor
static void mon_recordOperation(
    Monitor *m,
    int is_produce,
    long long semaphore_wait_ms,
    long long mutex_wait_ms,
    long long critical_section_ms
) {
    if (!m) return;

    if (semaphore_wait_ms < 0 ||
        mutex_wait_ms < 0 ||
        critical_section_ms < 0) {
        return;
    }

    pthread_mutex_lock(&m->mtx);

    if (is_produce) {
        m->total_produced++;
    } else {
        m->total_consumed++;
    }

    m->total_semaphore_wait_ms += semaphore_wait_ms;
    m->total_mutex_wait_ms += mutex_wait_ms;
    m->total_critical_section_ms += critical_section_ms;

    m->wait_count++;
    m->critical_section_count++;

    m->last_progress_ms = calculateProcessTime();
    m->no_progress_reported = 0;

    pthread_mutex_unlock(&m->mtx);
}
// üretici verilerinin işleme 
static void mon_recordProduce(
    Monitor *m,
    long long semaphore_wait_ms,
    long long mutex_wait_ms,
    long long critical_section_ms
) {
    mon_recordOperation(
        m, 1,
        semaphore_wait_ms,
        mutex_wait_ms,
        critical_section_ms
    );
}
// tüketici verilerini işleme monitörde
static void mon_recordConsume(
    Monitor *m,
    long long semaphore_wait_ms,
    long long mutex_wait_ms,
    long long critical_section_ms
) {
    mon_recordOperation(
        m, 0,
        semaphore_wait_ms,
        mutex_wait_ms,
        critical_section_ms
    );
}
// deney3 için dairesel bekleme karşılıklı kilitleri bekleme yani
static int exp3_has_circular_wait(const Monitor *m) {
    return m->exp3_test_active &&
           m->exp3_waiting[0] &&
           m->exp3_waiting[1] &&
           strcmp(m->exp3_held_buffer[0], m->exp3_wait_buffer[1]) == 0 &&
           strcmp(m->exp3_held_buffer[1], m->exp3_wait_buffer[0]) == 0;
}

// deadlock kontrolünün yapıldığı yer
static void mon_checkDeadlock(Monitor *m, long long timeout_ms) {
    if (!m) return;

    long long now = calculateProcessTime();

    pthread_mutex_lock(&m->mtx);

    int cycle = exp3_has_circular_wait(m);
    if (cycle && !m->exp3_deadlock_detected) {
        m->deadlock_count++;
        m->exp3_deadlock_detected = 1;

        printf(
            "\n[%lld ms] [DEADLOCK TESPIT EDILDI]\n"
            "%s, %s mutex kilidini tutuyor ve %s kilidini bekliyor.\n"
            "%s, %s mutex kilidini tutuyor ve %s kilidini bekliyor.\n"
            "Circular wait tespit edildi! Geri cekilme baslatiliyor.\n\n",
            now,
            m->exp3_thread_name[0],
            m->exp3_held_buffer[0],
            m->exp3_wait_buffer[0],
            m->exp3_thread_name[1],
            m->exp3_held_buffer[1],
            m->exp3_wait_buffer[1]
        );

        pthread_cond_broadcast(&m->exp3_cond);
        fflush(stdout);
    }

    if (m->is_running &&
        (now - m->last_progress_ms) >= timeout_ms) {

        if (!m->no_progress_reported) {
            m->no_progress_warning_count++;
            m->no_progress_reported = 1;

            printf(
                "[%lld ms] [ILERLEME YOK UYARISI] "
                "Sistem %lld ms boyunca ilerleme kaydetmedi!\n",
                now,
                now - m->last_progress_ms
            );
        }
    }

    pthread_mutex_unlock(&m->mtx);
}
// en son parametreleri yazdırma fonksiyonu kitlenme bekleme işlem sayısı üretme tüketme ve oranlamalar var
static void mon_printReport(Monitor *m, double duration_sec) {
    if (!m) return;

    pthread_mutex_lock(&m->mtx);

    long total_produced = m->total_produced;
    long total_consumed = m->total_consumed;
    long long total_semaphore_wait_ms = m->total_semaphore_wait_ms;
    long long total_mutex_wait_ms = m->total_mutex_wait_ms;
    long long total_critical_section_ms = m->total_critical_section_ms;
    long wait_count = m->wait_count;
    long critical_section_count = m->critical_section_count;
    int deadlock_count = m->deadlock_count;
    int no_progress_warning_count = m->no_progress_warning_count;

    pthread_mutex_unlock(&m->mtx);

    long total_ops = total_produced + total_consumed;
    long long total_wait_ms = total_semaphore_wait_ms + total_mutex_wait_ms;

    double throughput = (duration_sec > 0.0)
        ? (double)total_ops / duration_sec
        : 0.0;

    double avg_wait_ms = (wait_count > 0)
        ? (double)total_wait_ms / (double)wait_count
        : 0.0;

    double avg_critical_ms = (critical_section_count > 0)
        ? (double)total_critical_section_ms / (double)critical_section_count
        : 0.0;

    printf("\n");
    printf("==================== PERFORMANS VE ANALIZ RAPORU ====================\n");

    printf("Calisma Suresi                  : %.2f sn\n", duration_sec);
    printf("Toplam Uretilen Oge             : %ld\n", total_produced);
    printf("Toplam Tuketilen Oge            : %ld\n", total_consumed);
    printf("Verim (Throughput)              : %.2f islem/sn\n", throughput);

    printf("Semaphore Bekleme Toplami       : %.3f ms\n", (double)total_semaphore_wait_ms);
    printf("Mutex Bekleme Toplami           : %.3f ms\n", (double)total_mutex_wait_ms);
    printf("Toplam Bloke Olma Suresi        : %.3f ms\n", (double)total_wait_ms);
    printf("Ortalama Bekleme Suresi         : %.6f ms\n", avg_wait_ms);
    printf("Toplam Kritik Bolge Suresi      : %.3f ms\n", (double)total_critical_section_ms);
    printf("Ortalama Kritik Bolge Suresi    : %.6f ms\n", avg_critical_ms);
    double deadlock_freq_min = (duration_sec > 0.0)
        ? ((double)deadlock_count * 60.0) / duration_sec
        : 0.0;

    printf("Tespit Edilen Deadlock          : %d\n", deadlock_count);
    printf("Kilitlenme Sikligi              : %.2f olay/dk\n", deadlock_freq_min);
    printf("Ilerleme Durmasi Uyarisi        : %d\n", no_progress_warning_count);

    printf("=====================================================================\n");
}
// monitör içindeki parçaları yok etme
static void mon_destroy(Monitor *m) {
    if (!m) return;

    pthread_cond_destroy(&m->exp3_cond);
    pthread_mutex_destroy(&m->mtx);

    free(m);
}
// yeni monitör oluşturma fonksiyonu gerekli fonksiyonlar göstericilere atanıyor vs 
Monitor* new_Monitor(void) {
    Monitor *m = (Monitor*)malloc(sizeof(Monitor));

    if (!m) return NULL;

    if (pthread_mutex_init(&m->mtx, NULL) != 0) {
        free(m);
        return NULL;
    }

    if (pthread_cond_init(&m->exp3_cond, NULL) != 0) {
        pthread_mutex_destroy(&m->mtx);
        free(m);
        return NULL;
    }

    m->total_produced = 0;
    m->total_consumed = 0;

    m->total_semaphore_wait_ms = 0;
    m->total_mutex_wait_ms = 0;
    m->total_critical_section_ms = 0;

    m->wait_count = 0;
    m->critical_section_count = 0;

    m->deadlock_count = 0;
    m->no_progress_warning_count = 0;

    m->last_progress_ms = calculateProcessTime();
    m->no_progress_reported = 0;
    m->is_running = 1;

    m->exp3_test_active = 0;
    m->exp3_waiting[0] = 0;
    m->exp3_waiting[1] = 0;
    m->exp3_deadlock_detected = 0;
    m->exp3_abort = 0;

    memset(m->exp3_thread_name, 0, sizeof(m->exp3_thread_name));
    memset(m->exp3_held_buffer, 0, sizeof(m->exp3_held_buffer));
    memset(m->exp3_wait_buffer, 0, sizeof(m->exp3_wait_buffer));

    m->recordProduce = mon_recordProduce;
    m->recordConsume = mon_recordConsume;
    m->checkDeadlock = mon_checkDeadlock;
    m->printReport = mon_printReport;
    m->destroy = mon_destroy;

    return m;
}