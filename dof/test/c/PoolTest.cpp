#include <CppUnitTest.h>

extern "C" {
#include <std/Pool.h>
}
#include <c/TestAllocator.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Test {
  void check() {
    Assert::IsTrue(_CrtCheckMemory());
  }

  TEST_CLASS(PoolTest) {
    static constexpr int DEFAULT_SIZE = 3;
    class TestBuffer {
    public:
      TestBuffer(int size = DEFAULT_SIZE) {
        std_Pool_allocPool(*this, alloc, sizeof(int32_t), static_cast<uint32_t>(size));
      }

      ~TestBuffer() {
        std_Pool_dtor(*this, alloc);
      }

      int32_t& getOrAssert(uint32_t handle) {
        void* result = std_Pool_get(*this, handle);
        Assert::IsNotNull(result);
        return *static_cast<int32_t*>(result);
      }

      operator std_Pool*() {
        return &buffer;
      }

      TestAllocator alloc;
      struct std_Pool buffer{ 0 };
    };

    class TestLink {
    public:
      TestLink(int size = DEFAULT_SIZE) {
        std_LinkedPool_allocPool(*this, alloc, sizeof(int32_t), static_cast<uint32_t>(size));
      }

      ~TestLink() {
        std_LinkedPool_dtor(*this, alloc);
      }

      int32_t& getOrAssert(uint32_t handle) {
        void* result = std_LinkedPool_get(*this, handle);
        Assert::IsNotNull(result);
        return *static_cast<int32_t*>(result);
      }

      void assertNull(uint32_t handle) {
        Assert::IsNull(std_LinkedPool_get(*this, handle));
      }

      void assertEraseNext(uint32_t handle) {
        Assert::IsTrue(std_LinkedPool_eraseNext(*this, handle));
      }

      uint32_t next(uint32_t handle) {
        uint32_t nextHandle = std_LinkedPool_next(*this, handle);
        void* next = std_LinkedPool_get(*this, nextHandle);
        void* pNext = std_LinkedPool_nextPtr(*this, std_LinkedPool_get(*this, handle));
        Assert::AreEqual(next, pNext, L"Both nexts should always agree");
        return nextHandle;
      }

      operator std_Pool*() {
        return &buffer;
      }

      TestAllocator alloc;
      struct std_Pool buffer{ 0 };
    };

    TEST_METHOD(PoolBasic) {
      TestBuffer b;
      std::array<uint32_t, DEFAULT_SIZE> handles;
      //Insertion when empty
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        handles[i] = std_Pool_createHandle(b);
        b.getOrAssert(handles[i]) = i;
      }
      //Ensure capacity is obeyed
      Assert::IsNull(std_Pool_get(b, std_Pool_createHandle(b)));

      //Exercising single element free list by removing just one and replacing it
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        uint32_t& h = handles[i];
        Assert::AreEqual(i, b.getOrAssert(h));
        std_Pool_freeHandle(b, h);
        h = std_Pool_createHandle(b);
        b.getOrAssert(h) = i + DEFAULT_SIZE;
      }

      //Multi-element fre list by removing multiple, but not all
      for(int i = 0; i < DEFAULT_SIZE - 1; ++i) {
        uint32_t& h = handles[i];
        Assert::AreEqual(i + DEFAULT_SIZE, b.getOrAssert(h));
        std_Pool_freeHandle(b, h);
      }
      //Replace the multiple that were removed
      for(int i = 0; i < DEFAULT_SIZE - 1; ++i) {
        uint32_t& h = handles[i];
        h = std_Pool_createHandle(b);
        b.getOrAssert(h) = i + DEFAULT_SIZE * 2;
      }

      //Ensure capacity is obeyed again
      Assert::IsNull(std_Pool_get(b, std_Pool_createHandle(b)));

      //Remove everything
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        uint32_t& h = handles[i];
        //Match assignment done in the DEFAULT_SIZE - 1 iteration above
        const int offset = i == DEFAULT_SIZE - 1 ? DEFAULT_SIZE : DEFAULT_SIZE * 2;
        Assert::AreEqual(i + offset, b.getOrAssert(h));
        std_Pool_freeHandle(b, h);
      }

      //Allocate everything to ensure emptied free list works
      for(int i = 0; i < DEFAULT_SIZE; ++i) {
        b.getOrAssert(std_Pool_createHandle(b));
      }
    }

    TEST_METHOD(LinkedPoolBasic) {
      TestLink link;
      uint32_t a = std_LinkedPool_createHandle(link);
      uint32_t b = std_LinkedPool_createHandle(link);
      uint32_t c = std_LinkedPool_createHandle(link);

      //Empty list has no next
      link.assertNull(link.next(a));

      //Erasing empty list returns false
      Assert::IsFalse(std_LinkedPool_eraseNext(link, a));

      //Insert matches next
      std_LinkedPool_insert(link, a, b);
      Assert::AreEqual(b, link.next(a));

      //Erasing end of the list works
      link.assertEraseNext(a);
      link.assertNull(link.next(a));

      //Create a->b->c
      std_LinkedPool_insert(link, a, c);
      std_LinkedPool_insert(link, a, b);

      Assert::AreEqual(b, link.next(a));
      Assert::AreEqual(c, link.next(b));

      //Erase from middle of the list a->[b]->c
      link.assertEraseNext(a);
      Assert::AreEqual(c, link.next(a));

      //Erase the rest of it, same as above a->[c]
      link.assertEraseNext(a);
      link.assertNull(link.next(a));
    }
  };
}
