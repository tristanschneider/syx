#pragma once

#include <std/Allocator.h>
#include <stdint.h>

//Container that assigns elements within a pool.
//Users are expected to create handles then access by those handles.
struct std_Pool {
  uint32_t elementSizeBytes;
  uint32_t size;
  uint32_t capacity;
  //An element index into the buffer which is a uint32_t pointing at the next free element
  uint32_t freeList;
  void* buffer;
};

void std_Pool_allocPool(
  struct std_Pool* self,
  std_Allocator* alloc,
  uint32_t elementSize,
  uint32_t elementCount
);

void std_Pool_dtor(
  struct std_Pool* self,
  std_Allocator* alloc
);

uint32_t std_Pool_createHandle(struct std_Pool* self);
void std_Pool_freeHandle(struct std_Pool* self, uint32_t handle);
void* std_Pool_get(struct std_Pool* self, uint32_t handle);
size_t std_Pool_sizeBytes(const struct std_Pool* self);