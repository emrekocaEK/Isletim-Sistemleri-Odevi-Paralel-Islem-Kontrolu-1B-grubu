#include "producer.h"
#include "buffer.h"
#include "stdlib.h"
#include "utils.h"

// Producer fonksiyonunun kurucusu gerekli fonksiyon atamaları ve ilk nesne oluşumları ayarlanıyor.
Producer* new_Producer(const char *name) {
    Producer* newProducer = (Producer*)malloc(sizeof(Producer));
    if (!newProducer) return NULL;
    newProducer->Name = name;
    newProducer->ProduceToBuffer = ProduceToBuffer;
    return newProducer;
}
// üretici için buffera veri üretme 
long long ProduceToBuffer(
    Buffer *b,
    Producer *self,
    int value,
    BufferTiming *timing
) {
    if (!b || !self || !b->buf_push) return -1;

    BufferTiming local = {0};
    if (!timing) timing = &local;

    int rc = b->buf_push(b, value, self->Name, timing);
    if (rc == -2) {
        return -2;
    }
    if (rc != 0) {
        return -1;
    }

    return timing->semaphore_wait_ms +
           timing->mutex_wait_ms;
}