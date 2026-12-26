#pragma once

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

#include "core/bit_vector.h"
#include "core/compiler.h"
#include "core/config.h"
#include "core/not_null.h"
#include "core/option.h"
#include "core/panic.h"
#include "core/type.h"
#include "core/type_traits.h"
#include "memory/allocator.h"

namespace soul
{
  template <typename T, typename RidT, memory::allocator_type AllocatorT = memory::Allocator>
  class SparsePool
  {
  private:
    static constexpr u64 SENTINEL_INDEX = std::numeric_limits<u64>::max();

  public:
    using value_type      = T;
    using rid_type        = RidT;
    using pointer         = T*;
    using const_pointer   = const T*;
    using reference       = T&;
    using const_reference = const T&;

    explicit SparsePool(NotNull<AllocatorT*> allocator = get_default_allocator())
        : allocator_(allocator),
          bit_vector_(allocator.get()),
          buffer_(nullptr),
          metadatas_(nullptr),
          size_(0),
          slot_count_(0),
          free_list_head_(SENTINEL_INDEX),
          free_list_tail_(SENTINEL_INDEX)
    {
    }

    void reserve(u64 capacity)
    {
      const u64 old_capacity = bit_vector_.size();
      if (capacity <= old_capacity)
      {
        return;
      }

      const b8 was_full       = old_capacity == size_;
      T* new_buffer           = allocator_->template allocate_array<T>(capacity);
      Metadata* new_metadatas = allocator_->template allocate_array<Metadata>(capacity);
      if (buffer_ != nullptr)
      {
        relocate_objects(new_buffer, new_metadatas);
        destroy_objects();
        allocator_->deallocate_array(buffer_, old_capacity);
        allocator_->deallocate_array(metadatas_, old_capacity);
      }
      buffer_    = new_buffer;
      metadatas_ = new_metadatas;

      for (u64 i = old_capacity; i + 1 < capacity; ++i)
      {
        metadatas_[i] = {
          .generation = 0,
          .next       = i + 1,
        };
      }
      metadatas_[capacity - 1] = {
        .generation = 0,
        .next       = SENTINEL_INDEX,
      };

      if (was_full)
      {
        free_list_head_ = old_capacity;
        free_list_tail_ = capacity - 1;
      } else
      {
        metadatas_[free_list_tail_].next = old_capacity;
        free_list_tail_                  = capacity - 1;
      }
      bit_vector_.resize(capacity);
    }

    ~SparsePool()
    {
      cleanup();
    }

    SparsePool(const SparsePool&)                        = delete;
    auto operator=(const SparsePool& rhs) -> SparsePool& = delete;
    SparsePool(SparsePool&&)                             = delete;
    auto operator=(SparsePool&& rhs) -> SparsePool&      = delete;

    template <typename... Args>
    [[nodiscard]]
    auto create(Args&&... args) -> RidT
    {
      if (size_ == bit_vector_.size())
      {
        reserve(size_ * 2 + 8);
      }
      const u64 index       = free_list_head_;
      const u64 generation  = metadatas_[index].generation;
      T* ptr                = buffer_ + index;
      new (ptr) T(std::forward<Args>(args)...);
      free_list_head_       = metadatas_[index].next;
      if (free_list_head_ == SENTINEL_INDEX)
      {
        free_list_tail_ = SENTINEL_INDEX;
      }
      metadatas_[index].next = SENTINEL_INDEX;
      bit_vector_.set(index);
      size_++;
      if (index + 1 > slot_count_)
      {
        slot_count_ = index + 1;
      }
      return RidT::Create(index, generation);
    }

    auto destroy(RidT id) -> void
    {
      SOUL_ASSERT(0, is_exist(id), "Destroying invalid or stale RidT");
      const u64 index = id.index();
      buffer_[index].~T();
      bit_vector_.set(index, false);
      if (free_list_head_ == SENTINEL_INDEX)
      {
        free_list_head_ = index;
        free_list_tail_ = index;
      } else
      {
        metadatas_[free_list_tail_].next = index;
        free_list_tail_                  = index;
      }
      metadatas_[index].generation++;
      metadatas_[index].next = SENTINEL_INDEX;
      size_--;
    }

    auto try_destroy(RidT id) -> b8
    {
      if (!is_exist(id))
      {
        return false;
      }
      destroy(id);
      return true;
    }

    [[nodiscard]]
    auto is_exist(RidT rid) const -> b8
    {
      if (rid.is_null())
      {
        return false;
      }
      const u64 index = rid.index();
      return index < bit_vector_.size() && bit_vector_[index] &&
             metadatas_[index].generation == rid.generation();
    }

    [[nodiscard]]
    auto operator[](RidT rid) -> reference
    {
      return ref(rid);
    }

    [[nodiscard]]
    auto operator[](RidT rid) const -> const_reference
    {
      return cref(rid);
    }

    [[nodiscard]]
    auto ref(RidT rid) -> reference
    {
      SOUL_ASSERT(0, is_exist(rid), "Accessing invalid or stale RidT");
      return buffer_[rid.index()];
    }

    [[nodiscard]]
    auto cref(RidT rid) const -> const_reference
    {
      SOUL_ASSERT(0, is_exist(rid), "Accessing invalid or stale RidT");
      return buffer_[rid.index()];
    }

    [[nodiscard]]
    auto try_get(RidT rid) -> MaybeNull<T*>
    {
      if (is_exist(rid))
      {
        return buffer_ + rid.index();
      }
      return nullptr;
    }

    [[nodiscard]]
    auto try_get(RidT rid) const -> MaybeNull<const T*>
    {
      if (is_exist(rid))
      {
        return buffer_ + rid.index();
      }
      return nullptr;
    }

    [[nodiscard]]
    auto size() const -> u64
    {
      return size_;
    }

    [[nodiscard]]
    auto slot_count() const -> u64
    {
      return slot_count_;
    }

    [[nodiscard]]
    auto capacity() const -> u64
    {
      return bit_vector_.size();
    }

    [[nodiscard]]
    auto empty() const -> b8
    {
      return size_ == 0;
    }

    template <typename Fn>
    void for_each(Fn&& fn)
    {
      for (u64 i = 0; i < slot_count_; ++i)
      {
        if (bit_vector_[i])
        {
          fn(RidT::Create(i, metadatas_[i].generation), buffer_[i]);
        }
      }
    }

    template <typename Fn>
    void for_each(Fn&& fn) const
    {
      for (u64 i = 0; i < slot_count_; ++i)
      {
        if (bit_vector_[i])
        {
          fn(RidT::Create(i, metadatas_[i].generation), buffer_[i]);
        }
      }
    }

    void clear()
    {
      destroy_objects();
      const u64 cap = bit_vector_.size();
      if (cap > 0)
      {
        for (u64 i = 0; i + 1 < cap; ++i)
        {
          metadatas_[i] = {
            .generation = metadatas_[i].generation + 1,
            .next       = i + 1,
          };
        }
        metadatas_[cap - 1] = {
          .generation = metadatas_[cap - 1].generation + 1,
          .next       = SENTINEL_INDEX,
        };
        free_list_head_ = 0;
        free_list_tail_ = cap - 1;
      } else
      {
        free_list_head_ = SENTINEL_INDEX;
        free_list_tail_ = SENTINEL_INDEX;
      }

      size_       = 0;
      slot_count_ = 0;
      bit_vector_.reset();
    }

    void cleanup()
    {
      destroy_objects();
      const u64 cap = bit_vector_.size();
      if (buffer_ != nullptr)
      {
        allocator_->deallocate_array(buffer_, cap);
        buffer_ = nullptr;
      }
      if (metadatas_ != nullptr)
      {
        allocator_->deallocate_array(metadatas_, cap);
        metadatas_ = nullptr;
      }
      size_           = 0;
      slot_count_     = 0;
      free_list_head_ = SENTINEL_INDEX;
      free_list_tail_ = SENTINEL_INDEX;
      bit_vector_.cleanup();
    }

  private:
    struct Metadata
    {
      u64 generation;
      u64 next;
    };

    NotNull<AllocatorT*> allocator_;
    BitVector<> bit_vector_;
    T* buffer_;
    Metadata* metadatas_;
    u64 size_;
    u64 slot_count_;
    u64 free_list_head_;
    u64 free_list_tail_;

    void relocate_objects(T* buffer_dst, Metadata* metadatas_dst)
    {
      const u64 old_cap = bit_vector_.size();
      std::memcpy(metadatas_dst, metadatas_, old_cap * sizeof(Metadata));
      if constexpr (ts_copy<T>)
      {
        std::memcpy(buffer_dst, buffer_, old_cap * sizeof(T));
      } else
      {
        for (u64 i = 0; i < old_cap; ++i)
        {
          if (bit_vector_[i])
          {
            new (buffer_dst + i) T(std::move(buffer_[i]));
          }
        }
      }
    }

    void destroy_objects()
    {
      if constexpr (can_nontrivial_destruct_v<T>)
      {
        for (u64 i = 0; i < slot_count_; ++i)
        {
          if (bit_vector_[i])
          {
            buffer_[i].~T();
          }
        }
      }
    }
  };
} // namespace soul
