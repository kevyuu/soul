#pragma once

#include <bit>
#include <limits>

#include "core/array.h"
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
    static constexpr u32 INVALID_NODE = std::numeric_limits<u32>::max();

    u32 offset = 0;
    u32 count  = 0;
    u32 node   = INVALID_NODE;

    [[nodiscard]]
    auto is_valid() const -> b8
    {
      return count > 0 && node != INVALID_NODE;
    }

    auto operator==(const SubAllocation& other) const -> b8 = default;
  };

  template <memory::allocator_type AllocatorT = memory::Allocator>
  class TlsfAllocator
  {
  private:
    static constexpr u32 NULL_NODE          = SubAllocation::INVALID_NODE;
    static constexpr u32 SL_COUNT_LOG2      = 4;
    static constexpr u32 SL_COUNT           = 1u << SL_COUNT_LOG2;
    static constexpr u32 FL_COUNT           = 32;
    static constexpr u32 SMALL_BLOCK_SIZE   = SL_COUNT;

    struct Node
    {
      u32 offset    = 0;
      u32 count     = 0;
      u32 prev_phys = NULL_NODE;
      u32 next_phys = NULL_NODE;
      u32 prev_free = NULL_NODE;
      u32 next_free = NULL_NODE;
      b8 is_free    = false;
    };

    u32 fl_bitmap_ = 0;
    Array<u32, FL_COUNT> sl_bitmaps_;
    Array<Array<u32, SL_COUNT>, FL_COUNT> free_lists_;

    Vector<Node, AllocatorT> nodes_;
    Vector<u32, AllocatorT> free_node_indices_;
    u32 tail_phys_        = NULL_NODE;
    u32 capacity_         = 0;
    u32 allocated_count_  = 0;
    u32 free_block_count_ = 0;

    static void mapping_insert(u32 size, u32& fl, u32& sl)
    {
      if (size < SMALL_BLOCK_SIZE)
      {
        fl = 0;
        sl = size;
      } else
      {
        fl = cast<u32>(std::bit_width(size)) - 1u;
        sl = (size >> (fl - SL_COUNT_LOG2)) ^ SL_COUNT;
      }
    }

    static auto mapping_search(u32 size, u32& fl, u32& sl) -> b8
    {
      if (size >= SMALL_BLOCK_SIZE)
      {
        const u32 fl_raw = cast<u32>(std::bit_width(size)) - 1u;
        const u32 round  = (1u << (fl_raw - SL_COUNT_LOG2)) - 1u;
        if (size > std::numeric_limits<u32>::max() - round)
        {
          return false;
        }
        size += round;
      }
      mapping_insert(size, fl, sl);
      return true;
    }

    auto alloc_node(const Node& node) -> u32
    {
      if (!free_node_indices_.empty())
      {
        const u32 idx = free_node_indices_.back();
        free_node_indices_.pop_back();
        nodes_[idx] = node;
        return idx;
      }
      const u32 idx = cast<u32>(nodes_.size());
      nodes_.push_back(node);
      return idx;
    }

    void release_node(u32 idx)
    {
      nodes_[idx] = Node{};
      free_node_indices_.push_back(idx);
    }

    void insert_free_block(u32 node_idx)
    {
      auto& node = nodes_[node_idx];
      SOUL_ASSERT(0, node.count > 0);
      u32 fl = 0;
      u32 sl = 0;
      mapping_insert(node.count, fl, sl);

      const u32 head = free_lists_[fl][sl];
      node.is_free   = true;
      node.prev_free = NULL_NODE;
      node.next_free = head;
      if (head != NULL_NODE)
      {
        nodes_[head].prev_free = node_idx;
      }
      free_lists_[fl][sl] = node_idx;
      fl_bitmap_ |= (1u << fl);
      sl_bitmaps_[fl] |= (1u << sl);
      ++free_block_count_;
    }

    void remove_free_block(u32 node_idx)
    {
      auto& node = nodes_[node_idx];
      SOUL_ASSERT(0, node.is_free);
      u32 fl = 0;
      u32 sl = 0;
      mapping_insert(node.count, fl, sl);

      const u32 prev = node.prev_free;
      const u32 next = node.next_free;
      if (prev != NULL_NODE)
      {
        nodes_[prev].next_free = next;
      } else
      {
        free_lists_[fl][sl] = next;
      }
      if (next != NULL_NODE)
      {
        nodes_[next].prev_free = prev;
      }
      if (free_lists_[fl][sl] == NULL_NODE)
      {
        sl_bitmaps_[fl] &= ~(1u << sl);
        if (sl_bitmaps_[fl] == 0)
        {
          fl_bitmap_ &= ~(1u << fl);
        }
      }
      node.is_free   = false;
      node.prev_free = NULL_NODE;
      node.next_free = NULL_NODE;
      --free_block_count_;
    }

    auto find_suitable_block(u32 size) const -> u32
    {
      u32 fl = 0;
      u32 sl = 0;
      if (mapping_search(size, fl, sl))
      {
        u32 sl_map = sl_bitmaps_[fl] & (~0u << sl);
        if (sl_map != 0)
        {
          const u32 found_sl = cast<u32>(std::countr_zero(sl_map));
          return free_lists_[fl][found_sl];
        }

        if (fl + 1 < FL_COUNT)
        {
          const u32 fl_map = fl_bitmap_ & (~0u << (fl + 1));
          if (fl_map != 0)
          {
            const u32 found_fl = cast<u32>(std::countr_zero(fl_map));
            const u32 found_sl = cast<u32>(std::countr_zero(sl_bitmaps_[found_fl]));
            return free_lists_[found_fl][found_sl];
          }
        }
      }

      u32 raw_fl = 0;
      u32 raw_sl = 0;
      mapping_insert(size, raw_fl, raw_sl);
      u32 curr = free_lists_[raw_fl][raw_sl];
      while (curr != NULL_NODE)
      {
        if (nodes_[curr].count >= size)
        {
          return curr;
        }
        curr = nodes_[curr].next_free;
      }
      return NULL_NODE;
    }

  public:
    explicit TlsfAllocator(
      u32 initial_capacity = 0, AllocatorT* allocator = get_default_allocator())
        : nodes_(allocator), free_node_indices_(allocator), capacity_(initial_capacity)
    {
      for (u32 fl = 0; fl < FL_COUNT; ++fl)
      {
        sl_bitmaps_[fl] = 0;
        for (u32 sl = 0; sl < SL_COUNT; ++sl)
        {
          free_lists_[fl][sl] = NULL_NODE;
        }
      }

      if (initial_capacity > 0)
      {
        const u32 idx = alloc_node(Node{
          .offset = 0,
          .count  = initial_capacity,
        });
        tail_phys_ = idx;
        insert_free_block(idx);
      }
    }

    [[nodiscard]]
    auto allocate(u32 count) -> Option<SubAllocation>
    {
      if (count == 0)
      {
        return someopt(SubAllocation{.offset = 0, .count = 0, .node = NULL_NODE});
      }

      const u32 node_idx = find_suitable_block(count);
      if (node_idx == NULL_NODE)
      {
        return nilopt;
      }

      remove_free_block(node_idx);

      const u32 offset    = nodes_[node_idx].offset;
      const u32 remainder = nodes_[node_idx].count - count;
      if (remainder > 0)
      {
        const u32 old_next_phys = nodes_[node_idx].next_phys;
        nodes_[node_idx].count  = count;

        const u32 split_idx = alloc_node(Node{
          .offset    = offset + count,
          .count     = remainder,
          .prev_phys = node_idx,
          .next_phys = old_next_phys,
        });

        nodes_[node_idx].next_phys = split_idx;
        if (old_next_phys != NULL_NODE)
        {
          nodes_[old_next_phys].prev_phys = split_idx;
        } else
        {
          tail_phys_ = split_idx;
        }
        insert_free_block(split_idx);
      }

      allocated_count_ += count;
      return someopt(SubAllocation{
        .offset = offset,
        .count  = count,
        .node   = node_idx,
      });
    }

    void free(SubAllocation alloc)
    {
      if (alloc.count == 0)
      {
        return;
      }
      SOUL_ASSERT(0, alloc.node != NULL_NODE && alloc.node < nodes_.size());
      SOUL_ASSERT(0, !nodes_[alloc.node].is_free);
      SOUL_ASSERT(0, nodes_[alloc.node].offset == alloc.offset);
      SOUL_ASSERT(0, nodes_[alloc.node].count == alloc.count);
      SOUL_ASSERT(0, allocated_count_ >= alloc.count);

      allocated_count_ -= alloc.count;
      u32 node_idx = alloc.node;

      const u32 prev_idx = nodes_[node_idx].prev_phys;
      if (prev_idx != NULL_NODE && nodes_[prev_idx].is_free)
      {
        remove_free_block(prev_idx);
        const u32 next_idx = nodes_[node_idx].next_phys;
        nodes_[prev_idx].count += nodes_[node_idx].count;
        nodes_[prev_idx].next_phys = next_idx;
        if (next_idx != NULL_NODE)
        {
          nodes_[next_idx].prev_phys = prev_idx;
        } else
        {
          tail_phys_ = prev_idx;
        }
        release_node(node_idx);
        node_idx = prev_idx;
      }

      const u32 next_idx = nodes_[node_idx].next_phys;
      if (next_idx != NULL_NODE && nodes_[next_idx].is_free)
      {
        remove_free_block(next_idx);
        const u32 after_next = nodes_[next_idx].next_phys;
        nodes_[node_idx].count += nodes_[next_idx].count;
        nodes_[node_idx].next_phys = after_next;
        if (after_next != NULL_NODE)
        {
          nodes_[after_next].prev_phys = node_idx;
        } else
        {
          tail_phys_ = node_idx;
        }
        release_node(next_idx);
      }

      insert_free_block(node_idx);
    }

    void grow_to(u32 new_capacity)
    {
      if (new_capacity <= capacity_)
      {
        return;
      }
      const u32 added   = new_capacity - capacity_;
      const u32 old_cap = capacity_;
      capacity_         = new_capacity;

      if (tail_phys_ != NULL_NODE && nodes_[tail_phys_].is_free)
      {
        remove_free_block(tail_phys_);
        nodes_[tail_phys_].count += added;
        insert_free_block(tail_phys_);
        return;
      }

      const u32 prev_tail = tail_phys_;
      const u32 new_idx   = alloc_node(Node{
        .offset    = old_cap,
        .count     = added,
        .prev_phys = prev_tail,
        .next_phys = NULL_NODE,
      });
      if (prev_tail != NULL_NODE)
      {
        nodes_[prev_tail].next_phys = new_idx;
      }
      tail_phys_ = new_idx;
      insert_free_block(new_idx);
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
      return free_block_count_;
    }
  };
}
