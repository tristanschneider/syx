#include <CppUnitTest.h>

extern "C" {
#include <std/AssignedBuffer.h>
}
#include <c/TestAllocator.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Test {
  TEST_CLASS(AssignedBufferTest) {
    static constexpr int DEFAULT_SIZE = 3;
    class TestBuffer {
    public:
      TestBuffer(int size = DEFAULT_SIZE) {
        std_AssignedBuffer_allocBuffer(*this, alloc, sizeof(int32_t), static_cast<uint32_t>(size));
      }

      ~TestBuffer() {
        std_AssignedBuffer_dtor(*this, alloc);
      }

      int32_t& getOrAssert(uint32_t handle) {
        void* result = std_AssignedBuffer_get(*this, handle);
        Assert::IsNotNull(result);
        return *static_cast<int32_t*>(result);
      }

      operator std_AssignedBuffer*() {
        return &buffer;
      }

      TestAllocator alloc;
      struct std_AssignedBuffer buffer{ 0 };
    };

    TEST_METHOD(AssignedBufferBasic) {
      TestBuffer b;
      std::array<uint32_t, DEFAULT_SIZE> handles;
      //Insertion when empty
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        handles[i] = std_AssignedBuffer_createHandle(b);
        b.getOrAssert(handles[i]) = i;
      }
      //Ensure capacity is obeyed
      Assert::IsNull(std_AssignedBuffer_get(b, std_AssignedBuffer_createHandle(b)));

      //Exercising single element free list by removing just one and replacing it
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        uint32_t& h = handles[i];
        Assert::AreEqual(i, b.getOrAssert(h));
        std_AssignedBuffer_freeHandle(b, h);
        h = std_AssignedBuffer_createHandle(b);
        b.getOrAssert(h) = i + DEFAULT_SIZE;
      }

      //Multi-element fre list by removing multiple, but not all
      for(int i = 0; i < DEFAULT_SIZE - 1; ++i) {
        uint32_t& h = handles[i];
        Assert::AreEqual(i + DEFAULT_SIZE, b.getOrAssert(h));
        std_AssignedBuffer_freeHandle(b, h);
      }
      //Replace the multiple that were removed
      for(int i = 0; i < DEFAULT_SIZE - 1; ++i) {
        uint32_t& h = handles[i];
        h = std_AssignedBuffer_createHandle(b);
        b.getOrAssert(h) = i + DEFAULT_SIZE * 2;
      }

      //Ensure capacity is obeyed again
      Assert::IsNull(std_AssignedBuffer_get(b, std_AssignedBuffer_createHandle(b)));

      //Remove everything
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        uint32_t& h = handles[i];
        //Match assignment done in the DEFAULT_SIZE - 1 iteration above
        const int offset = i == DEFAULT_SIZE - 1 ? DEFAULT_SIZE : DEFAULT_SIZE * 2;
        Assert::AreEqual(i + offset, b.getOrAssert(h));
        std_AssignedBuffer_freeHandle(b, h);
      }

      //Allocate everything to ensure emptied free list works
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        b.getOrAssert(std_AssignedBuffer_createHandle(b));
      }
    }
  };
}
