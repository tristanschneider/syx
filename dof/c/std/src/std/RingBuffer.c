#include <std/RingBuffer.h>

#include <std/Diagnostics.h>

std_ringbuffer std_ringbuffer_ctor(std_Allocator* alloc, uint32_t elementSize, uint32_t capacity) {
  const size_t neededBytes = elementSize * capacity;
  std_ringbuffer result = {
    .buffer = std_Allocator_zalloc(alloc, neededBytes),
    .elementSizeBytes = elementSize,
    .capacity = capacity,
  };
  return result;
}

void std_ringbuffer_dtor(std_ringbuffer* ring, std_Allocator* alloc) {
  if(ring->buffer) {
    std_Allocator_dealloc(alloc, ring->buffer);
    ring->buffer = NULL;
  }
}

void* std_ringbuffer_index(std_ringbuffer* self, uint32_t i) {
  STD_ASSERT(i < self->capacity);
  return &self->buffer[self->elementSizeBytes * (size_t)i];
}

uint32_t std_ringbuffer_modAdd(const std_ringbuffer* self, uint32_t value, int amount) {
  //Add capacity so it always wraps back to capacity rather than try to go negative
  return (value + self->capacity + amount) % self->capacity;
}

void std_ringbuffer_moveEnd(std_ringbuffer* self, uint32_t* end, int amount, int sizeChange) {
  STD_ASSERT(self->size + sizeChange <= self->capacity);
  *end = std_ringbuffer_modAdd(self, *end, amount);
  self->size += sizeChange;
}

void* std_ringbuffer_pushBack(std_ringbuffer* ring) {
  void* result = std_ringbuffer_index(ring, ring->tail);
  std_ringbuffer_moveEnd(ring, &ring->tail, 1, 1);
  return result;
}

void* std_ringbuffer_pushBackRing(std_ringbuffer* ring) {
  while(ring->size >= ring->capacity) {
    std_ringbuffer_popFront(ring);
  }
  return std_ringbuffer_pushBack(ring);
}

void* std_ringbuffer_popFront(std_ringbuffer* ring) {
  if(!ring->size) {
    return NULL;
  }
  void* result = std_ringbuffer_index(ring, ring->head);
  std_ringbuffer_moveEnd(ring, &ring->head, 1, -1);
  return result;
}

void* std_ringbuffer_popBack(std_ringbuffer* ring) {
  if(!ring->size) {
    return NULL;
  }
  std_ringbuffer_moveEnd(ring, &ring->tail, -1, -1);
  return std_ringbuffer_index(ring, ring->tail);
}

void* std_ringbuffer_peekFront(std_ringbuffer* ring) {
  if(!ring->size) {
    return NULL;
  }
  return std_ringbuffer_index(ring, ring->head);
}

void* std_ringbuffer_peekBack(std_ringbuffer* ring) {
  if(!ring->size) {
    return NULL;
  }
  return std_ringbuffer_index(ring, std_ringbuffer_modAdd(ring, ring->tail, -1));
}
