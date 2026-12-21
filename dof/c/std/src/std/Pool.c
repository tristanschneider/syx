#include <std/Pool.h>

#include <std/Buffer.h>
#include <std/Diagnostics.h>

std_Buffer std_Pool_getBuffer(struct std_Pool* self) {
  return (std_Buffer) {
    .data = self->buffer,
    .sizeBytes = std_Pool_sizeBytes(self)
  };
}

void std_Pool_allocPool(
  struct std_Pool* self,
  std_Allocator* alloc,
  uint32_t elementSize,
  uint32_t elementCount
) {
  std_Buffer oldBuffer = std_Pool_getBuffer(self);
  std_Buffer_dtor(&oldBuffer, alloc);

  STD_ASSERT(elementSize >= 4 && "Elements must be large enough to contain free list entries");
  self->elementSizeBytes = elementSize;
  self->capacity = elementCount;
  self->size = 0;
  self->buffer = std_Allocator_zalloc(alloc, std_Pool_sizeBytes(self));
  self->freeList = self->capacity;
}

void std_Pool_dtor(
  struct std_Pool* self,
  std_Allocator* alloc
) {
  std_Buffer oldBuffer = std_Pool_getBuffer(self);
  std_Buffer_dtor(&oldBuffer, alloc);
  self->buffer = NULL;
}

uint32_t std_Pool_createHandle(struct std_Pool* self) {
  //If there are free elements, pop that from the linked list
  if(self->freeList < self->capacity) {
    uint32_t result = self->freeList;
    uint32_t* nextFree = std_Pool_get(self, self->freeList);
    self->freeList = *nextFree;
    self->size++;
    return result;
  }

  //No free elements, return a new one on the end and advance it
  if(self->size < self->capacity) {
    return self->size++;
  }

  //No free elements and no space, return invalid handle
  return self->capacity;
}

void std_Pool_freeHandle(struct std_Pool* self, uint32_t handle) {
  uint32_t* freeSlot = std_Pool_get(self, handle);
  if(!freeSlot) {
    return;
  }

  STD_ASSERT(self->size);
  //If size goes back to zero reset free list to avoid unnecessary ordering on future creation
  if(!--self->size) {
    self->freeList = self->capacity;
    return;
  }

  //Add to free linked list
  *freeSlot = self->freeList;
  self->freeList = handle;
}

void* std_Pool_get(struct std_Pool* self, uint32_t handle) {
  uint8_t* bytes = self->buffer;
  return handle < self->capacity ? &bytes[handle * self->elementSizeBytes] : NULL;
}

size_t std_Pool_sizeBytes(const struct std_Pool* self) {
  return self->elementSizeBytes * self->size;
}