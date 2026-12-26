#pragma once

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <new>

#include "memory/allocator.h"

namespace soul::memory::impl
{
  // malloc_usable_size includes libc padding. BoundGuardProxy needs the exact
  // size requested when it placed the trailing guard.
  struct LinuxAllocationHeader
  {
    void* base;
    usize size;
  };

  inline auto allocate_linux(usize size, usize alignment) -> Allocation
  {
    alignment = std::max<usize>(alignment, alignof(std::max_align_t));
    const usize prefix = std::max<usize>(alignment, sizeof(LinuxAllocationHeader));
    void* base = nullptr;
    if (size == 0 || !std::has_single_bit(alignment) || size > SIZE_MAX - prefix ||
        posix_memalign(&base, alignment, prefix + size) != 0)
    {
      return {nullptr, 0};
    }

    auto* addr = static_cast<byte*>(base) + prefix;
    new (addr - sizeof(LinuxAllocationHeader)) LinuxAllocationHeader{base, size};
    return {addr, size};
  }

  inline auto linux_header(void* addr) -> LinuxAllocationHeader*
  {
    return reinterpret_cast<LinuxAllocationHeader*>(
      static_cast<byte*>(addr) - sizeof(LinuxAllocationHeader));
  }

  inline void deallocate_linux(void* addr)
  {
    if (addr != nullptr)
    {
      std::free(linux_header(addr)->base);
    }
  }
} // namespace soul::memory::impl
