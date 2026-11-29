#pragma once

#include <stdint.h>
#include <std/Allocator.h>

struct std_ringbuffer {
  uint8_t* buffer;
  uint32_t elementSizeBytes;
  uint32_t capacity;
  uint32_t size;
  //Points at front
  uint32_t head;
  //Points one past the end
  uint32_t tail;
};
typedef struct std_ringbuffer std_ringbuffer;

std_ringbuffer std_ringbuffer_ctor(std_Allocator* alloc, uint32_t elementSize, uint32_t capacity);
void std_ringbuffer_dtor(std_ringbuffer* ring, std_Allocator* alloc);

//Push to the end of the circular buffer and return the new slot of memory.
//Caller must ensure size can accomodate the element.
void* std_ringbuffer_pushBack(std_ringbuffer* ring);
//Push to the end of the circular buffer and overwrite the other end if needed.
void* std_ringbuffer_pushBackRing(std_ringbuffer* ring);
//Pop from front of circular buffer and return the popped memory.
//Returns null if the container was empty
void* std_ringbuffer_popFront(std_ringbuffer* ring);
void* std_ringbuffer_popBack(std_ringbuffer* ring);
void* std_ringbuffer_peekFront(std_ringbuffer* ring);
void* std_ringbuffer_peekBack(std_ringbuffer* ring);
