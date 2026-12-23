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
  return self->elementSizeBytes * self->capacity;
}

const uint32_t STD_LINKED_END = UINT32_MAX;

struct std_LinkedHeader {
  uint32_t next;
};

void std_LinkedPool_allocPool(
  struct std_Pool* self,
  std_Allocator* alloc,
  uint32_t elementSize,
  uint32_t elementCount
) {
  std_Pool_allocPool(self, alloc, elementSize + sizeof(struct std_LinkedHeader), elementCount);
}

void std_LinkedPool_dtor(
  struct std_Pool* self,
  std_Allocator* alloc
) {
  std_Pool_dtor(self, alloc);
}

uint32_t std_LinkedPool_createHandle(struct std_Pool* self) {
  uint32_t result = std_Pool_createHandle(self);
  //Clear the linked list head since only the inner contents will be returned to the user
  struct std_LinkedHeader* header = std_Pool_get(self, result);
  if(header) {
    header->next = STD_LINKED_END;
  }
  return result;
}

void std_LinkedPool_freeHandle(struct std_Pool* self, uint32_t handle) {
  //Assert that this doesn't have forward links, this can't know if something else is pointing at it.
  STD_ASSERT(!std_Pool_get(self, handle) || ((struct std_LinkedHeader*)std_Pool_get(self, handle))->next == STD_LINKED_END && "Must not be an active link");
  std_Pool_freeHandle(self, handle);
}

void* std_LinkedPool_get(struct std_Pool* self, uint32_t handle) {
  struct std_LinkedHeader* result = std_Pool_get(self, handle);
  return result ? result + 1 : NULL;
}

uint32_t std_LinkedPool_next(struct std_Pool* self, uint32_t handle) {
  struct std_LinkedHeader* result = std_Pool_get(self, handle);
  return result ? result->next : STD_LINKED_END;
}

void* std_LinkedPool_nextPtr(struct std_Pool* self, void* node) {
  if(!node) {
    return NULL;
  }
  struct std_LinkedHeader* header = node;
  header -= 1;
  return std_LinkedPool_get(self, header->next);
}

void std_LinkedPool_insert(struct std_Pool* self, uint32_t head, uint32_t insert) {
  struct std_LinkedHeader* headNode = std_Pool_get(self, head);
  struct std_LinkedHeader* insertNode = std_Pool_get(self, insert);
  if(headNode && insertNode) {
    uint32_t oldNext = headNode->next;
    headNode->next = insert;
    insertNode->next = oldNext;
  }
}

bool std_LinkedPool_eraseNext(struct std_Pool* self, uint32_t head) {
  struct std_LinkedHeader* headNode = std_Pool_get(self, head);
  struct std_LinkedHeader* toErase = headNode ? std_Pool_get(self, headNode->next) : NULL;
  if(toErase) {
    headNode->next = toErase->next;
    toErase->next = STD_LINKED_END;
    return true;
  }
  return false;
}

size_t std_LinkedPool_sizeBytes(const struct std_Pool* self) {
  return std_Pool_sizeBytes(self);
}
