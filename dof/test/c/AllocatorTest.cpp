#include <CppUnitTest.h>

extern "C" {
#include <std/Allocator.h>
#include <std/CountingAllocator.h>
#include <std/MallocAllocator.h>
#include <std/InPlaceAllocator.h>
}

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Test {
  TEST_CLASS(AllocatorTest) {
    static void exerciseAllocator(std_Allocator& a) {
      std_CountingAllocator counter{
        .parent = &a
      };
      std_Allocator wrapped = std_CountingAllocator_toAlloc(&counter);

      int* i = (int*)std_Allocator_alloc(&wrapped, sizeof(int));
      Assert::IsNotNull(i);
      *i = 5;
      std_Allocator_dealloc(&wrapped, i);

      Assert::AreEqual(size_t(0), counter.bytesInUse);
    }

    TEST_METHOD(MallocAllocator) {
      std_Allocator a = std_MallocAllocator_ctor();
      exerciseAllocator(a);
    }

    TEST_METHOD(InPlaceFreelessAllocator) {
      struct std_InPlaceFreelessAllocator a = { 0 };
      int32_t buffer[5] = { 0 };
      void* allocs[4];
      a.capacityBytes = sizeof(int32_t) * 4;
      a.buffer = buffer;
      std_Allocator alloc = std_InPlaceFreelessAllocator_toAllocator(&a);

      for(int i = 0; i < 4; ++i) {
        allocs[i] = std_Allocator_alloc(&alloc, sizeof(int32_t));
        int32_t* p = static_cast<int32_t*>(allocs[i]);
        *p = i;
        Assert::AreEqual(i, buffer[i], L"Should write to underlying buffer");
      }

      Assert::IsNull(std_Allocator_alloc(&alloc, sizeof(int32_t)));

      for(int i = 0; i < 4; ++i) {
        std_Allocator_dealloc(&alloc, allocs[i]);
        Assert::AreEqual(i, buffer[i], L"Buffer should remain unchanged");
      }

      Assert::AreEqual(0, buffer[4], L"Should only modify memory in bounds");
    }
  };
}
