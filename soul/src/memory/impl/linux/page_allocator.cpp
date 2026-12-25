#include "memory/allocators/page_allocator.h"

#include "allocation.h"
#include <unistd.h>

namespace soul::memory
{
  PageAllocator::PageAllocator(CompStr name) : Allocator(name), page_size_(getpagesize()) {}

  void PageAllocator::reset() {}

  auto PageAllocator::try_allocate(usize size, usize alignment, StringView /* tag */) -> Allocation
  {
    if (size == 0 || size > SIZE_MAX - (page_size_ - 1))
    {
      return {nullptr, 0};
    }
    const usize rounded = (size + page_size_ - 1) & ~(page_size_ - 1);
    return impl::allocate_linux(rounded, std::max(page_size_, alignment));
  }

  auto PageAllocator::get_allocation_size(void* addr) const -> usize
  {
    return addr == nullptr ? 0 : impl::linux_header(addr)->size;
  }

  void PageAllocator::deallocate(void* addr)
  {
    impl::deallocate_linux(addr);
  }
} // namespace soul::memory
