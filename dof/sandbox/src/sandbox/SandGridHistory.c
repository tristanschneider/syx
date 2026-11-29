#include <sandbox/SandGridHistory.h>

#include <sandbox/SandGrid.h>
#include <std/Allocator.h>
#include <std/Diagnostics.h>
#include <std/RingBuffer.h>

struct sbx_SandGridHistory {
  std_ringbuffer ring;
};

struct sbx_SandGridHistory* sbx_SandGridHistory_ctor(
  const sbx_SandGrid* src,
  uint32_t historySize,
  std_Allocator* alloc
) {
  const size_t gridSizeBytes = sbx_SandGrid_sizeBytes(src);

  struct sbx_SandGridHistory* result = std_Allocator_zalloc(alloc, sizeof(struct sbx_SandGridHistory));
  result->ring = std_ringbuffer_ctor(alloc, (uint32_t)gridSizeBytes, historySize);

  return result;
}

void sbx_SandGridHistory_dtor(struct sbx_SandGridHistory* self, std_Allocator* alloc) {
  std_ringbuffer_dtor(&self->ring, alloc);
  std_Allocator_dealloc(alloc, self);
}

//Push a copy of src into a circular buffer
void sbx_SandGridHistory_push(struct sbx_SandGridHistory* self, const sbx_SandGrid* src) {
  STD_ASSERT(self->ring.elementSizeBytes >= sbx_SandGrid_sizeBytes(src));
  sbx_SandGrid* dst = std_ringbuffer_pushBackRing(&self->ring);
  size_t size = (size_t)self->ring.elementSizeBytes;
  sbx_SandGrid_copy(src, dst, &size);
}

//Copies the latest pushed from `self` to `dst`, returning true if there was an element to copy.
//Removes the copied element from history.
bool sbx_SandGridHistory_pop(struct sbx_SandGridHistory* self, sbx_SandGrid* dst) {
  STD_ASSERT(self->ring.elementSizeBytes >= sbx_SandGrid_sizeBytes(dst));
  const sbx_SandGrid* src = std_ringbuffer_popBack(&self->ring);
  if(!src) {
    return false;
  }

  size_t size = (size_t)self->ring.elementSizeBytes;
  sbx_SandGrid_copy(src, dst, &size);
  return true;
}

size_t sbx_SandGridHistory_size(const struct sbx_SandGridHistory* self) {
  return (size_t)self->ring.size;
}