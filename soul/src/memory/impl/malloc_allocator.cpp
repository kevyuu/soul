#if defined(__linux__)
#  include "linux/allocation.h"
#else
#  include <malloc.h>
#endif

#include "memory/allocators/malloc_allocator.h"

namespace soul::memory
{

  MallocAllocator::MallocAllocator(CompStr name) : Allocator(name) {}

  auto MallocAllocator::reset() -> void
  {
    SOUL_NOT_IMPLEMENTED();
  }

  auto MallocAllocator::try_allocate(usize size, usize alignment, StringView /* tag */)
    -> Allocation
  {
#if defined(__linux__)
    return impl::allocate_linux(size, alignment);
#else
    void* addr = malloc(size); // NOLINT
    return {addr, size};
#endif
  }

  auto MallocAllocator::get_allocation_size(void* addr) const -> usize
  {
    if (addr == nullptr)
    {
      return 0;
    }
#if defined(__linux__)
    return impl::linux_header(addr)->size;
#else
    return _msize(addr);
#endif
  }

  void MallocAllocator::deallocate(void* addr)
  {
#if defined(__linux__)
    impl::deallocate_linux(addr);
#else
    free(addr); // NOLINT
#endif
  }

} // namespace soul::memory
