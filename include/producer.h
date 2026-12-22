#ifndef PRODUCER_H
#define PRODUCER_H

#include <stdio.h>
#include "buffer.h"

typedef struct Producer 
{
    const char* Name;
    long long (*ProduceToBuffer)(Buffer *b,struct Producer* self,int value,BufferTiming *timing);// tampona veri yazıyor bir sayı
}Producer;

Producer* new_Producer(const char *name);
long long ProduceToBuffer(Buffer *b, Producer* self,int value,BufferTiming *timing);

#endif