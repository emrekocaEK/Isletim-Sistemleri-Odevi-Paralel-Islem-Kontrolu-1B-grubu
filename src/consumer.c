#include "consumer.h"
#include "stdlib.h"
#include "utils.h"
#include <stdio.h>

// kurucu fonksiyon diğerlerinde tanımladığımız gibi
Consumer* new_Consumer(char* name) {
    Consumer* newConsumer = (Consumer*)malloc(sizeof(Consumer));
    if (!newConsumer) return NULL;
    newConsumer->Name = name;
    newConsumer->ConsumeFromBuffer = ConsumeFromBuffer;
    newConsumer->ProduceToBufferForConsumer = ProduceToBufferForConsumer;
    return newConsumer;
}
// tüketici için bufferdan veri tüketme 
long long ConsumeFromBuffer(
    Buffer *b,
    Consumer *self,
    int *out_val,
    BufferTiming *timing
) {
    if (!b || !self || !b->buf_pop) return -1;

    BufferTiming local = {0};
    if (!timing) timing = &local;

    int item;
    int rc = b->buf_pop(b, self->Name, &item, timing);
    if (rc == -2) {
        return -2;
    }
    if (rc != 0) {
        return -1;
    }

    if (out_val) {
        *out_val = item;
    }

    return timing->semaphore_wait_ms +
           timing->mutex_wait_ms;
}

// tüketicinin buffera veri üretmesi ödevde olduğu için ekledik
long long ProduceToBufferForConsumer(
    Buffer *b,
    Consumer *self,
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