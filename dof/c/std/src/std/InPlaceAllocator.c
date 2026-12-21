#include <std/InPlaceAllocator.h>
#include <std/Diagnostics.h>

#include <stdbool.h>

void* std_InPlaceFreelessAllocator_alloc(void* data, size_t amount) {
  struct std_InPlaceFreelessAllocator* self = data;
  const size_t newSize = self->sizeBytes + amount;

  //If there's no space, fall back to parent allocator if available, otherwise null
  if(newSize > self->capacityBytes) {
    if(self->parent) {
      return std_Allocator_alloc(self->parent, amount);
    }
    return NULL;
  }

  //Return current head and avance it
  uint8_t* bytes = self->buffer;
  void* result = bytes + self->sizeBytes;
  self->sizeBytes = newSize;
  return result;
}

void std_InPlaceFreelessAllocator_dealloc(void* data, void* buffer) {
  struct std_InPlaceFreelessAllocator* self = data;
  uint8_t* bytes = self->buffer;
  //If it's out of range it must be a parent allocation, unless there is no parent
  if(self->parent && buffer < self->buffer || buffer > (void*)(bytes + self->capacityBytes)) {
    std_Allocator_dealloc(self->parent, buffer);
  }
}

std_Allocator std_InPlaceFreelessAllocator_toAllocator(struct std_InPlaceFreelessAllocator* alloc) {
  return (std_Allocator) {
    .data = alloc,
    .alloc = &std_InPlaceFreelessAllocator_alloc,
    .dealloc = &std_InPlaceFreelessAllocator_dealloc
  };
}

void std_InPlaceFreelessAllocator_setBuffer(struct std_InPlaceFreelessAllocator* alloc, void* buffer, size_t sizeBytes) {
  alloc->buffer = buffer;
  alloc->capacityBytes = sizeBytes;
}
