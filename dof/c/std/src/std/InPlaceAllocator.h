#pragma once

#include <std/Allocator.h>

//Allocates memory in the provided buffer, falling back to parent if provided.
//Freeing does nothing, the caller is expected to discard the entire buffer at once.
struct std_InPlaceFreelessAllocator {
  //Optional, either falls back to this when out of space or returns null
  std_Allocator* parent;
  //Buffer of size `capacityBytes` this will allocate into if able
  void* buffer;
  //Available space in `buffer`
  size_t capacityBytes;
  //Currently used amount of `buffer`
  size_t sizeBytes;
};

//Create `std_Allocator` pointing at `alloc`. The latter memory must outlive the result.
std_Allocator std_InPlaceFreelessAllocator_toAllocator(struct std_InPlaceFreelessAllocator* alloc);
void std_InPlaceFreelessAllocator_setBuffer(struct std_InPlaceFreelessAllocator* alloc, void* buffer, size_t sizeBytes);
