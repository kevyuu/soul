#pragma once

#include "core/builtins.h"
#include "core/option.h"
#include "core/panic.h"
#include "core/vector.h"
#include "memory/allocator.h"

using namespace soul;

namespace renderlab
{
  struct SubAllocation
  {
    u32 offset = 0;
    u32 count  = 0;

    [[nodiscard]]
    auto is_valid() const -> b8
    {
      return count > 0;
    }

    auto operator==(const SubAllocation& other) const -> b8 = default;
  };

  template <memory::allocator_type AllocatorT = memory::Allocator>
  class FreeListAllocator
  {
  private:
    struct Block
    {
      u32 offset;
      u32 count;
    };

    Vector<Block, AllocatorT> free_blocks_;
    u32 capacity_        = 0;
    u32 allocated_count_ = 0;

    void erase_block_ordered(usize idx)
    {
      for (usize i = idx; i + 1 < free_blocks_.size(); ++i)
      {
        free_blocks_[i] = free_blocks_[i + 1];
      }
      free_blocks_.pop_back();
    }

    void insert_block_ordered(usize idx, Block block)
    {
      free_blocks_.push_back(block);
      for (usize i = free_blocks_.size() - 1; i > idx; --i)
      {
        free_blocks_[i] = free_blocks_[i - 1];
      }
      free_blocks_[idx] = block;
    }

  public:
    explicit FreeListAllocator(
      u32 initial_capacity = 0, AllocatorT* allocator = get_default_allocator())
        : free_blocks_(allocator), capacity_(initial_capacity)
    {
      if (initial_capacity > 0)
      {
        free_blocks_.push_back(Block{.offset = 0, .count = initial_capacity});
      }
    }

    [[nodiscard]]
    auto allocate(u32 count) -> Option<SubAllocation>
    {
      if (count == 0)
      {
        return someopt(SubAllocation{.offset = 0, .count = 0});
      }

      for (usize i = 0; i < free_blocks_.size(); ++i)
      {
        if (free_blocks_[i].count >= count)
        {
          const u32 offset = free_blocks_[i].offset;
          if (free_blocks_[i].count == count)
          {
            erase_block_ordered(i);
          } else
          {
            free_blocks_[i].offset += count;
            free_blocks_[i].count -= count;
          }
          allocated_count_ += count;
          return someopt(SubAllocation{.offset = offset, .count = count});
        }
      }
      return nilopt;
    }

    void free(SubAllocation alloc)
    {
      if (alloc.count == 0)
      {
        return;
      }
      SOUL_ASSERT(0, alloc.offset + alloc.count <= capacity_, "SubAllocation out of bounds");
      SOUL_ASSERT(0, allocated_count_ >= alloc.count, "Double free detected");
      allocated_count_ -= alloc.count;

      usize insert_idx = 0;
      while (insert_idx < free_blocks_.size() && free_blocks_[insert_idx].offset < alloc.offset)
      {
        ++insert_idx;
      }

      const b8 merge_left =
        insert_idx > 0 &&
        (free_blocks_[insert_idx - 1].offset + free_blocks_[insert_idx - 1].count == alloc.offset);
      const b8 merge_right =
        insert_idx < free_blocks_.size() &&
        (alloc.offset + alloc.count == free_blocks_[insert_idx].offset);

      if (merge_left && merge_right)
      {
        free_blocks_[insert_idx - 1].count += alloc.count + free_blocks_[insert_idx].count;
        erase_block_ordered(insert_idx);
      } else if (merge_left)
      {
        free_blocks_[insert_idx - 1].count += alloc.count;
      } else if (merge_right)
      {
        free_blocks_[insert_idx].offset = alloc.offset;
        free_blocks_[insert_idx].count += alloc.count;
      } else
      {
        insert_block_ordered(insert_idx, Block{.offset = alloc.offset, .count = alloc.count});
      }
    }

    void grow_to(u32 new_capacity)
    {
      if (new_capacity <= capacity_)
      {
        return;
      }
      const u32 added   = new_capacity - capacity_;
      const u32 old_cap = capacity_;
      capacity_               = new_capacity;

      if (!free_blocks_.empty())
      {
        auto& last = free_blocks_.back();
        if (last.offset + last.count == old_cap)
        {
          last.count += added;
          return;
        }
      }
      free_blocks_.push_back(Block{.offset = old_cap, .count = added});
    }

    [[nodiscard]]
    auto capacity() const -> u32
    {
      return capacity_;
    }

    [[nodiscard]]
    auto allocated_count() const -> u32
    {
      return allocated_count_;
    }

    [[nodiscard]]
    auto free_block_count() const -> usize
    {
      return free_blocks_.size();
    }
  };
}
