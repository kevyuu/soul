#pragma once

#include <algorithm>
#include <cstring>

#include "core/builtins.h"
#include "core/not_null.h"
#include "core/span.h"
#include "core/string.h"
#include "core/string_view.h"
#include "core/vector.h"
#include "gpu/render_graph.h"
#include "gpu/render_graph_registry.h"
#include "gpu/system.h"
#include "gpu/type.h"
#include "memory/allocator.h"

#include "render/free_list_allocator.h"

namespace renderlab
{
  template <typename T, soul::memory::allocator_type AllocatorT = soul::memory::Allocator>
  class GpuMegaBuffer
  {
  private:
    struct PendingUpload
    {
      soul::u32 offset = 0;
      soul::Vector<T, AllocatorT> data;
    };

    soul::NotNull<soul::gpu::System*> gpu_system_;
    AllocatorT* cpu_allocator_;
    soul::String debug_name_;
    soul::gpu::BufferUsageFlags usage_flags_;
    soul::gpu::QueueFlags queue_flags_;

    FreeListAllocator<AllocatorT> allocator_;
    soul::gpu::BufferID buffer_id_;
    soul::gpu::BufferNodeID buffer_node_id_;
    soul::u32 gpu_capacity_ = 0;
    soul::b8 needs_resize_  = false;

    soul::Vector<PendingUpload, AllocatorT> pending_uploads_;

  public:
    GpuMegaBuffer(
      soul::NotNull<soul::gpu::System*> gpu_system,
      soul::StringView debug_name,
      soul::gpu::BufferUsageFlags usage_flags,
      soul::gpu::QueueFlags queue_flags,
      soul::u32 initial_capacity_elements = 1024,
      AllocatorT* allocator               = soul::get_default_allocator())
        : gpu_system_(gpu_system),
          cpu_allocator_(allocator),
          debug_name_(soul::String::From(debug_name)),
          usage_flags_(usage_flags),
          queue_flags_(queue_flags),
          allocator_(initial_capacity_elements, allocator),
          pending_uploads_(allocator)
    {
      usage_flags_.set(soul::gpu::BufferUsage::TRANSFER_SRC);
      usage_flags_.set(soul::gpu::BufferUsage::TRANSFER_DST);
      queue_flags_.set(soul::gpu::QueueType::TRANSFER);
    }

    GpuMegaBuffer(const GpuMegaBuffer&)                    = delete;
    GpuMegaBuffer(GpuMegaBuffer&&)                         = delete;
    auto operator=(const GpuMegaBuffer&) -> GpuMegaBuffer& = delete;
    auto operator=(GpuMegaBuffer&&) -> GpuMegaBuffer&      = delete;

    ~GpuMegaBuffer()
    {
      if (!buffer_id_.is_null())
      {
        gpu_system_->destroy_buffer(buffer_id_);
      }
    }

    [[nodiscard]]
    auto allocate_and_upload(soul::Span<const T*> data) -> SubAllocation
    {
      const auto count = soul::cast<soul::u32>(data.size());
      if (count == 0)
      {
        return SubAllocation{};
      }

      auto alloc_opt = allocator_.allocate(count);
      if (!alloc_opt.is_some())
      {
        const soul::u32 cur_cap = allocator_.capacity();
        const soul::u32 new_cap =
          std::max<soul::u32>(std::max<soul::u32>(cur_cap * 2, cur_cap + count), 1024u);
        allocator_.grow_to(new_cap);
        needs_resize_ = true;
        alloc_opt     = allocator_.allocate(count);
        SOUL_ASSERT(0, alloc_opt.is_some(), "Failed to allocate after growing GpuMegaBuffer");
      }

      const SubAllocation alloc = alloc_opt.some_ref();
      soul::Vector<T, AllocatorT> staging(cpu_allocator_);
      staging.resize(count);
      std::memcpy(staging.data(), data.data(), count * sizeof(T));
      pending_uploads_.push_back(PendingUpload{
        .offset = alloc.offset,
        .data   = std::move(staging),
      });
      return alloc;
    }

    void free(SubAllocation allocation)
    {
      allocator_.free(allocation);
    }

    auto flush(soul::NotNull<soul::gpu::RenderGraph*> render_graph) -> soul::b8
    {
      soul::b8 reallocated            = false;
      const soul::u32 target_capacity = std::max<soul::u32>(allocator_.capacity(), 1u);

      if (buffer_id_.is_null() || needs_resize_ || gpu_capacity_ < target_capacity)
      {
        const soul::gpu::BufferID old_buffer = buffer_id_;
        const soul::u32 old_gpu_capacity     = gpu_capacity_;
        const soul::gpu::BufferID new_buffer = gpu_system_->create_buffer(
          debug_name_.clone(),
          {
            .size        = soul::usize(target_capacity) * sizeof(T),
            .usage_flags = usage_flags_,
            .queue_flags = queue_flags_,
          });

        buffer_id_    = new_buffer;
        gpu_capacity_ = target_capacity;
        needs_resize_ = false;
        reallocated   = true;

        buffer_node_id_ = render_graph->import_buffer(debug_name_.clone(), buffer_id_);

        if (!old_buffer.is_null() && old_gpu_capacity > 0)
        {
          const auto old_node =
            render_graph->import_buffer(soul::String::Format("{} (old)", debug_name_), old_buffer);

          struct CopyParam
          {
            soul::gpu::BufferNodeID src;
            soul::gpu::BufferNodeID dst;
          };

          const soul::usize copy_bytes = soul::usize(old_gpu_capacity) * sizeof(T);
          const auto& copy_pass        = render_graph->add_non_shader_pass<CopyParam>(
            soul::String::Format("Grow {}", debug_name_),
            soul::gpu::QueueType::TRANSFER,
            [old_node, dst_node = buffer_node_id_](CopyParam& param, auto& builder)
            {
              param.src = builder.add_src_buffer(old_node);
              param.dst = builder.add_dst_buffer(dst_node);
            },
            [copy_bytes](const CopyParam& param, const auto& registry, auto& command_list)
            {
              const soul::gpu::BufferRegionCopy region = {
                .src_offset = 0,
                .dst_offset = 0,
                .size       = copy_bytes,
              };
              command_list.push(soul::gpu::RenderCommandCopyBuffer{
                .src_buffer = registry.get_buffer(param.src),
                .dst_buffer = registry.get_buffer(param.dst),
                .regions    = soul::u32cspan(&region, 1),
              });
            });
          buffer_node_id_ = copy_pass.get_parameter().dst;
          gpu_system_->destroy_buffer(old_buffer);
        }
      } else
      {
        buffer_node_id_ = render_graph->import_buffer(debug_name_.clone(), buffer_id_);
      }

      if (!pending_uploads_.empty())
      {
        auto uploads =
          std::make_shared<soul::Vector<PendingUpload, AllocatorT>>(std::move(pending_uploads_));
        pending_uploads_.clear();

        struct UploadParam
        {
          soul::gpu::BufferNodeID dst;
        };

        const auto& upload_pass = render_graph->add_non_shader_pass<UploadParam>(
          soul::String::Format("Upload {}", debug_name_),
          soul::gpu::QueueType::TRANSFER,
          [dst_node = buffer_node_id_](UploadParam& param, auto& builder)
          {
            param.dst = builder.add_dst_buffer(dst_node, soul::gpu::TransferDataSource::CPU);
          },
          [uploads](const UploadParam& param, const auto& registry, auto& command_list)
          {
            const auto dst_buffer = registry.get_buffer(param.dst);
            for (const auto& upload : *uploads)
            {
              const soul::gpu::BufferRegionCopy region = {
                .src_offset = 0,
                .dst_offset = soul::usize(upload.offset) * sizeof(T),
                .size       = upload.data.size_in_bytes(),
              };
              command_list.push(soul::gpu::RenderCommandUpdateBuffer{
                .dst_buffer = dst_buffer,
                .data       = soul::cast<void*>(upload.data.data()),
                .regions    = soul::u32cspan(&region, 1),
              });
            }
          });
        buffer_node_id_ = upload_pass.get_parameter().dst;
      }

      return reallocated;
    }

    [[nodiscard]]
    auto buffer_id() const -> soul::gpu::BufferID
    {
      return buffer_id_;
    }

    [[nodiscard]]
    auto buffer_node_id() const -> soul::gpu::BufferNodeID
    {
      return buffer_node_id_;
    }

    [[nodiscard]]
    auto capacity() const -> soul::u32
    {
      return allocator_.capacity();
    }

    [[nodiscard]]
    auto allocated_count() const -> soul::u32
    {
      return allocator_.allocated_count();
    }
  };
}
