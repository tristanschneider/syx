#pragma once

#include <stdbool.h>
#include <stdint.h>

struct std_Allocator;
struct sbx_SandGrid;
struct sbx_SandGridHistory;

typedef struct std_Allocator std_Allocator;
typedef struct sbx_SandGrid sbx_SandGrid;

//Create a history buffer that stores `historySize` count instances of sand grids
struct sbx_SandGridHistory* sbx_SandGridHistory_ctor(
  const sbx_SandGrid* src,
  uint32_t historySize,
  std_Allocator* alloc
);
void sbx_SandGridHistory_dtor(struct sbx_SandGridHistory* self, std_Allocator* alloc);

//Push a copy of src into a circular buffer
void sbx_SandGridHistory_push(struct sbx_SandGridHistory* self, const sbx_SandGrid* src);
//Copies the latest pushed from `self` to `dst`, returning true if there was an element to copy.
//Removes the copied element from history.
bool sbx_SandGridHistory_pop(struct sbx_SandGridHistory* self, sbx_SandGrid* dst);
size_t sbx_SandGridHistory_size(const struct sbx_SandGridHistory* self);