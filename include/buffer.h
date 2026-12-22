#ifndef BUFFER_H
#define BUFFER_H

#include <string.h>
#include <semaphore.h>
#include <pthread.h>

typedef struct BufferTiming {
    long long semaphore_wait_ms;
    long long mutex_wait_ms;
    long long critical_section_ms;
} BufferTiming;

typedef struct Buffer Buffer;

struct Buffer {
    /* Mevcut Buffer alanların */
    Buffer *this_bf;
    char *Name;
    int *List;
    int Capacity;
    int Head;
    int Tail;

    pthread_mutex_t mtx;
    sem_t EmptyCount;
    sem_t FullCount;

    int is_closed;

    int (*buf_push)(Buffer *b, int val, const char *thread_name, BufferTiming *timing);

    int (*buf_pop)(
        Buffer *b,
        const char *thread_name,
        int *out_val,
        BufferTiming *timing
    );

    void (*close_buffer)(Buffer *b, int wake_count);
    void (*clean_self)(Buffer *b);
};

Buffer* buf_init(int Capacity,char* name);

int buf_push(Buffer *b, int val, const char *thread_name, BufferTiming *timing);
int buf_pop(Buffer *b, const char *thread_name,int *out_val, BufferTiming *timing);
void clean_self(Buffer * this_bf);
void buf_close(Buffer *b, int wake_count);

#endif