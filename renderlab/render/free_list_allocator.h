#pragma once

#include "core/builtins.h"
#include "core/option.h"
#include "core/panic.h"
#include "core/vector.h"
#include "memory/allocator.h"

namespace renderlab
{
  struct SubAllocation
  {
    soul::u32 offset = 0;
    soul::u32 count  = 0;

    [[nodiscard]]
    auto is_valid() const -> soul::b8
    {
      return count > 0;
    }

    auto operator==(const SubAllocation& other) const -> soul::b8 = default;
  };

  template <soul::memory::allocator_type AllocatorT = soul::memory::Allocator>
  class FreeListAllocator
  {
  private:
    struct Block
    {
      soul::u32 offset;
      soul::u32 count;
    };

    soul::Vector<Block, AllocatorT> free_blocks_;
    soul::u32 capacity_        = 0;
    soul::u32 allocated_count_ = 0;

    void erase_block_ordered(soul::usize idx)
    {
      for (soul::usize i = idx; i + 1 < free_blocks_.size(); ++i)
      {
        free_blocks_[i] = free_blocks_[i + 1];
      }
      free_blocks_.pop_back();
    }

    void insert_block_ordered(soul::usize idx, Block block)
    {
      free_blocks_.push_back(block);
      for (soul::usize i = free_blocks_.size() - 1; i > idx; --i)
      {
        free_blocks_[i] = free_blocks_[i - 1];
      }
      free_blocks_[idx] = block;
    }

  public:
    explicit FreeListAllocator(
      soul::u32 initial_capacity = 0, AllocatorT* allocator = soul::get_default_allocator())
        : free_blocks_(allocator), capacity_(initial_capacity)
    {
      if (initial_capacity > 0)
      {
        free_blocks_.push_back(Block{.offset = 0, .count = initial_capacity});
      }
    }

    [[nodiscard]]
    auto allocate(soul::u32 count) -> soul::Option<SubAllocation>
    {
      if (count == 0)
      {
        return soul::someopt(SubAllocation{.offset = 0, .count = 0});
      }

      for (soul::usize i = 0; i < free_blocks_.size(); ++i)
      {
        if (free_blocks_[i].count >= count)
        {
          const soul::u32 offset = free_blocks_[i].offset;
          if (free_blocks_[i].count == count)
          {
            erase_block_ordered(i);
          } else
          {
            free_blocks_[i].offset += count;
            free_blocks_[i].count -= count;
          }
          allocated_count_ += count;
          return soul::someopt(SubAllocation{.offset = offset, .count = count});
        }
      }
      return soul::nilopt;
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

      soul::usize insert_idx = 0;
      while (insert_idx < free_blocks_.size() && free_blocks_[insert_idx].offset < alloc.offset)
      {
        ++insert_idx;
      }

      const soul::b8 merge_left =
        insert_idx > 0 &&
        (free_blocks_[insert_idx - 1].offset + free_blocks_[insert_idx - 1].count == alloc.offset);
      const soul::b8 merge_right =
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

    void grow_to(soul::u32 new_capacity)
    {
      if (new_capacity <= capacity_)
      {
        return;
      }
      const soul::u32 added   = new_capacity - capacity_;
      const soul::u32 old_cap = capacity_;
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
    auto capacity() const -> soul::u32
    {
      return capacity_;
    }

    [[nodiscard]]
    auto allocated_count() const -> soul::u32
    {
      return allocated_count_;
    }

    [[nodiscard]]
    auto free_block_count() const -> soul::usize
    {
      return free_blocks_.size();
    }
  };
}
