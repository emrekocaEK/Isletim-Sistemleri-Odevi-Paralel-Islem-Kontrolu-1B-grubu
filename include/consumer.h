#ifndef CONSUMER_H
#define CONSUMER_H
#include "buffer.h"

typedef struct Consumer 
{
    char* Name;
    long long (*ConsumeFromBuffer)(Buffer *b,struct Consumer *self, int *out_val,BufferTiming *timing);// tampondan veri okuyup silme. tüketme
    long long (*ProduceToBufferForConsumer)(Buffer *b,struct Consumer *self, int value,BufferTiming *timing);
}Consumer;

Consumer* new_Consumer(char* name);
long long ConsumeFromBuffer(Buffer *b, Consumer *self, int *out_val,BufferTiming *timing);
long long ProduceToBufferForConsumer(Buffer *b, Consumer *self, int value,BufferTiming *timing);

#endif