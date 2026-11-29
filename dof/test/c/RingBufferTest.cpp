#include <CppUnitTest.h>

extern "C" {
#include <std/RingBuffer.h>
}
#include <c/TestAllocator.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Test {
  TEST_CLASS(RingBufferTest) {
    static constexpr int DEFAULT_SIZE = 3;
    class TestRingBuffer {
    public:
      TestRingBuffer(int size = DEFAULT_SIZE) {
        ring = std_ringbuffer_ctor(alloc, sizeof(int), static_cast<uint32_t>(size));
      }

      ~TestRingBuffer() {
        std_ringbuffer_dtor(*this, alloc);
      }

      operator std_ringbuffer*() {
        return &ring;
      }

      static int32_t& getOrAssert(void* result) {
        Assert::IsNotNull(result);
        return *(int32_t*)result;
      }

      void pushBack(int32_t v) {
        getOrAssert(std_ringbuffer_pushBack(*this)) = v;
      }

      void pushBackRing(int32_t v) {
        getOrAssert(std_ringbuffer_pushBackRing(*this)) = v;
      }

      int32_t popFront() {
        return getOrAssert(std_ringbuffer_popFront(*this));
      }

      int32_t popBack() {
        return getOrAssert(std_ringbuffer_popBack(*this));
      }

      int32_t peekFront() {
        return getOrAssert(std_ringbuffer_peekFront(*this));
      }

      int32_t peekBack() {
        return getOrAssert(std_ringbuffer_peekBack(*this));
      }

      void assertEnds(int32_t front, int32_t back) {
        Assert::AreEqual(back, peekBack());
        Assert::AreEqual(front, peekFront());
      }

      int capacity() {
        return ring.capacity;
      }

      int size() {
        return static_cast<int>(ring.size);
      }

      TestAllocator alloc;
      std_ringbuffer ring;
    };

    TEST_METHOD(RingBufferBasic) {
      TestRingBuffer ring;
      Assert::IsNull(std_ringbuffer_peekFront(ring));
      Assert::IsNull(std_ringbuffer_peekBack(ring));

      ring.pushBack(1);
      ring.assertEnds(1, 1);
      Assert::AreEqual(1, ring.popBack());

      ring.pushBack(1);
      ring.assertEnds(1, 1);
      Assert::AreEqual(1, ring.popFront());

      for(int i = 0; i < ring.capacity(); ++i) {
        ring.pushBack(i);
      }
      ring.assertEnds(0, 2);

      for(int i = 0; i < ring.capacity(); ++i) {
        Assert::AreEqual(i, ring.popFront());
        ring.pushBack(i + 3);
      }
      ring.assertEnds(3, 5);

      for(int i = 0; i < ring.capacity(); ++i) {
        Assert::AreEqual(5 - i, ring.popBack());
      }

      Assert::AreEqual(0, ring.size());

      for(int i = 0; i < ring.capacity(); ++i) {
        ring.pushBackRing(i);
      }
      ring.assertEnds(0, 2);

      for(int i = 0; i < ring.capacity(); ++i) {
        ring.pushBackRing(i + ring.capacity());
      }
      ring.assertEnds(3, 5);
    }
  };
}
