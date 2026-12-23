#pragma once

#include <std/Allocator.h>
#include <stdint.h>
#include <stdbool.h>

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
//Get bytes of size `elementSizeBytes` corresponding to `handle`. Undefined if handle is invalid.
void* std_Pool_get(struct std_Pool* self, uint32_t handle);
size_t std_Pool_sizeBytes(const struct std_Pool* self);

//Wrapper around pool that contains linked lists within the pool
void std_LinkedPool_allocPool(
  struct std_Pool* self,
  std_Allocator* alloc,
  uint32_t elementSize,
  uint32_t elementCount
);
void std_LinkedPool_dtor(
  struct std_Pool* self,
  std_Allocator* alloc
);
uint32_t std_LinkedPool_createHandle(struct std_Pool* self);
//Caller must ensure they have unlinked the handle
void std_LinkedPool_freeHandle(struct std_Pool* self, uint32_t handle);
void* std_LinkedPool_get(struct std_Pool* self, uint32_t handle);
//Next element handle in the linked list of `handle`
uint32_t std_LinkedPool_next(struct std_Pool* self, uint32_t handle);
//Next element from the return value of _get
void* std_LinkedPool_nextPtr(struct std_Pool* self, void* node);
//Insert `insert` after `head` in linked list
void std_LinkedPool_insert(struct std_Pool* self, uint32_t head, uint32_t insert);
//Erase the next element in the linked list starting at `head`. Returns true if there were any before removal.
bool std_LinkedPool_eraseNext(struct std_Pool* self, uint32_t head);
//Size including the internal linked list headers
size_t std_LinkedPool_sizeBytes(const struct std_Pool* self);
