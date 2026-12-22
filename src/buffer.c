#define _POSIX_C_SOURCE 200112L

#include "buffer.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <time.h>
// semafor bekleme için süre ölçüm fonksiyonu
static int waitSemaphoreTimed(sem_t *sem, long timeout_ms) {
    struct timespec ts;
    int result;

    if (clock_gettime(CLOCK_REALTIME, &ts) == -1) {
        return -1;
    }

    ts.tv_sec += timeout_ms / 1000L;
    ts.tv_nsec += (timeout_ms % 1000L) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }

    do {
        result = sem_timedwait(sem, &ts);
    } while (result == -1 && errno == EINTR);

    return result;
}

// buffer kurucu fonksiyonu new gibi oluşturmak için
Buffer* buf_init(int Capacity, char* name) {
    if (Capacity <= 0) return NULL;
    Buffer* new_Buffer = (Buffer*)malloc(sizeof(Buffer));

    if (!new_Buffer) return NULL;

    new_Buffer->List = (int*)malloc(sizeof(int) * (size_t)Capacity);
    if (!new_Buffer->List) {
        free(new_Buffer);
        return NULL;
    }

    new_Buffer->this_bf = new_Buffer;
    new_Buffer->Name = (name && *name) ? name : "Bilinmeyen";
    new_Buffer->is_closed = 0;

    new_Buffer->buf_push = buf_push;
    new_Buffer->buf_pop = buf_pop;
    new_Buffer->close_buffer = buf_close;
    new_Buffer->clean_self = clean_self;

    new_Buffer->Capacity = Capacity;
    new_Buffer->Head = 0;
    new_Buffer->Tail = 0;

    if (pthread_mutex_init(&new_Buffer->mtx, NULL) != 0) {
        free(new_Buffer->List);
        free(new_Buffer);
        return NULL;
    }

    if (sem_init(&new_Buffer->EmptyCount, 0, (unsigned int)Capacity) != 0) {
        pthread_mutex_destroy(&new_Buffer->mtx);
        free(new_Buffer->List);
        free(new_Buffer);
        return NULL;
    }

    if (sem_init(&new_Buffer->FullCount, 0, 0) != 0) {
        sem_destroy(&new_Buffer->EmptyCount);
        pthread_mutex_destroy(&new_Buffer->mtx);
        free(new_Buffer->List);
        free(new_Buffer);
        return NULL;
    }

    return new_Buffer;
}
// program bitince heapteki parçaları temizleme 
void clean_self(Buffer *this_bf) {
    if (!this_bf) return;

    sem_destroy(&this_bf->EmptyCount);
    sem_destroy(&this_bf->FullCount);
    pthread_mutex_destroy(&this_bf->mtx);

    free(this_bf->List);
    this_bf->List = NULL;

    free(this_bf);
}

int buf_push(
    Buffer *b,
    int val,
    const char *thread_name,
    BufferTiming *timing
) {
    if (!b) return -1;

    BufferTiming local = {0};
    if (!timing) timing = &local;

    timing->semaphore_wait_ms = 0;
    timing->mutex_wait_ms = 0;
    timing->critical_section_ms = 0;

    const char *owner =
        (thread_name && *thread_name) ? thread_name : "Bilinmeyen";

    long long start = calculateProcessTime();

    if (waitSemaphoreTimed(&b->EmptyCount, 250L) == -1) {
        if (errno == ETIMEDOUT) {
            timing->semaphore_wait_ms = calculateProcessTime() - start;
            return -2;
        }
        perror("EmptyCount semaphore hatasi");
        return -1;
    }

    timing->semaphore_wait_ms = calculateProcessTime() - start;

    start = calculateProcessTime();

    int result = pthread_mutex_lock(&b->mtx);

    if (result != 0) {
        fprintf(stderr, "Mutex kilitleme hatasi: %d\n", result);
        sem_post(&b->EmptyCount);
        return -1;
    }

    long long lock_time = calculateProcessTime();

    timing->mutex_wait_ms = lock_time - start;

    if (b->is_closed) {
        pthread_mutex_unlock(&b->mtx);
        sem_post(&b->EmptyCount);
        return -1;
    }

    int index = b->Tail;

    b->List[index] = val;
    b->Tail = (b->Tail + 1) % b->Capacity;

    long long unlock_time = calculateProcessTime();

    timing->critical_section_ms = unlock_time - lock_time;

    pthread_mutex_unlock(&b->mtx);

    if (sem_post(&b->FullCount) == -1) {
        perror("FullCount semaphore bildirim hatasi");
    }

    // Kilit alma, ekleme ve kilit birakma loglarini tek printf cagrisinda yazdirarak
    // stdout kilit cekismesini azaltir ve satirlarin baska thread'lerle karismasini onler.
    printf("[%lld ms] Is parcacigi %s, %s kilidini aldi\n"
           "[%lld ms] %s, %s tamponuna %d degerini ekledi (Tail=%d)\n"
           "[%lld ms] Is parcacigi %s, %s kilidini birakti\n",
           lock_time, owner, b->Name,
           unlock_time, owner, b->Name, val, index,
           unlock_time, owner, b->Name);

    return 0;
}
// bufferdan elemanı out val ile aktarıyor dönülen şey işlem yapılmış mı yapılmamış mı onun kontrolü
int buf_pop(
    Buffer *b,
    const char *thread_name,
    int *out_val,
    BufferTiming *timing
) {
    if (!b || !out_val) return -1;

    BufferTiming local = {0};
    if (!timing) timing = &local;

    timing->semaphore_wait_ms = 0;
    timing->mutex_wait_ms = 0;
    timing->critical_section_ms = 0;

    const char *owner =
        (thread_name && *thread_name) ? thread_name : "Bilinmeyen";

    long long start = calculateProcessTime();

    if (waitSemaphoreTimed(&b->FullCount, 250L) == -1) {
        if (errno == ETIMEDOUT) {
            timing->semaphore_wait_ms = calculateProcessTime() - start;
            return -2;
        }
        perror("FullCount semaphore hatasi");
        return -1;
    }

    timing->semaphore_wait_ms = calculateProcessTime() - start;

    start = calculateProcessTime();

    int result = pthread_mutex_lock(&b->mtx);

    if (result != 0) {
        fprintf(stderr, "Mutex kilitleme hatasi: %d\n", result);
        sem_post(&b->FullCount);
        return -1;
    }

    long long lock_time = calculateProcessTime();

    timing->mutex_wait_ms = lock_time - start;

    if (b->is_closed) {
        pthread_mutex_unlock(&b->mtx);
        sem_post(&b->FullCount);
        return -1;
    }

    int index = b->Head;
    int val = b->List[index];

    b->Head = (b->Head + 1) % b->Capacity;

    *out_val = val;

    long long unlock_time = calculateProcessTime();

    timing->critical_section_ms = unlock_time - lock_time;

    pthread_mutex_unlock(&b->mtx);

    if (sem_post(&b->EmptyCount) == -1) {
        perror("EmptyCount semaphore bildirim hatasi");
    }

    // Kilit alma, tuketme ve kilit birakma loglarini tek printf cagrisinda yazdirarak
    // stdout kilit cekismesini azaltir ve satirlarin baska thread'lerle karismasini onler.
    printf("[%lld ms] Is parcacigi %s, %s kilidini aldi\n"
           "[%lld ms] %s, %s tamponundan %d degerini aldi (Head=%d)\n"
           "[%lld ms] Is parcacigi %s, %s kilidini birakti\n",
           lock_time, owner, b->Name,
           unlock_time, owner, b->Name, val, index,
           unlock_time, owner, b->Name);

    return 0;
}

// bufferı kapatmak için fonksiyon
void buf_close(Buffer *b, int wake_count) {
    if (!b) return;

    int result = pthread_mutex_lock(&b->mtx);

    if (result != 0) {
        fprintf(stderr, "[CLOSE ERROR] Mutex kilitlenemedi: %d\n", result);
        return;
    }

    int already_closed = b->is_closed;
    b->is_closed = 1;

    pthread_mutex_unlock(&b->mtx);

    if (already_closed) return;

    if (wake_count < 0) wake_count = 0;

    for (int i = 0; i < wake_count; i++) {
        if (sem_post(&b->EmptyCount) == -1) {
            perror("EmptyCount sem_post hatasi");
        }

        if (sem_post(&b->FullCount) == -1) {
            perror("FullCount sem_post hatasi");
        }
    }
}