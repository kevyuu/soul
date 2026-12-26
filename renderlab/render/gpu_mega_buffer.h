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

using namespace soul;

namespace renderlab
{
  template <typename T, memory::allocator_type AllocatorT = memory::Allocator>
  class GpuMegaBuffer
  {
  private:
    struct PendingUpload
    {
      u32 offset = 0;
      Vector<T, AllocatorT> data;
    };

    NotNull<gpu::System*> gpu_system_;
    AllocatorT* cpu_allocator_;
    String debug_name_;
    gpu::BufferUsageFlags usage_flags_;
    gpu::QueueFlags queue_flags_;

    FreeListAllocator<AllocatorT> allocator_;
    gpu::BufferID buffer_id_;
    gpu::BufferNodeID buffer_node_id_;
    u32 gpu_capacity_ = 0;
    b8 needs_resize_  = false;

    Vector<PendingUpload, AllocatorT> pending_uploads_;

  public:
    GpuMegaBuffer(
      NotNull<gpu::System*> gpu_system,
      StringView debug_name,
      gpu::BufferUsageFlags usage_flags,
      gpu::QueueFlags queue_flags,
      u32 initial_capacity_elements = 1024,
      AllocatorT* allocator               = get_default_allocator())
        : gpu_system_(gpu_system),
          cpu_allocator_(allocator),
          debug_name_(String::From(debug_name)),
          usage_flags_(usage_flags),
          queue_flags_(queue_flags),
          allocator_(initial_capacity_elements, allocator),
          pending_uploads_(allocator)
    {
      usage_flags_.set(gpu::BufferUsage::TRANSFER_SRC);
      usage_flags_.set(gpu::BufferUsage::TRANSFER_DST);
      queue_flags_.set(gpu::QueueType::TRANSFER);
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
    auto allocate_and_upload(Span<const T*> data) -> SubAllocation
    {
      const auto count = cast<u32>(data.size());
      if (count == 0)
      {
        return SubAllocation{};
      }

      auto alloc_opt = allocator_.allocate(count);
      if (!alloc_opt.is_some())
      {
        const u32 cur_cap = allocator_.capacity();
        const u32 new_cap =
          std::max<u32>(std::max<u32>(cur_cap * 2, cur_cap + count), 1024u);
        allocator_.grow_to(new_cap);
        needs_resize_ = true;
        alloc_opt     = allocator_.allocate(count);
        SOUL_ASSERT(0, alloc_opt.is_some(), "Failed to allocate after growing GpuMegaBuffer");
      }

      const SubAllocation alloc = alloc_opt.some_ref();
      Vector<T, AllocatorT> staging(cpu_allocator_);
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

    auto flush(NotNull<gpu::RenderGraph*> render_graph) -> b8
    {
      b8 reallocated            = false;
      const u32 target_capacity = std::max<u32>(allocator_.capacity(), 1u);

      if (buffer_id_.is_null() || needs_resize_ || gpu_capacity_ < target_capacity)
      {
        const gpu::BufferID old_buffer = buffer_id_;
        const u32 old_gpu_capacity     = gpu_capacity_;
        const gpu::BufferID new_buffer = gpu_system_->create_buffer(
          debug_name_.clone(),
          {
            .size        = usize(target_capacity) * sizeof(T),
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
            render_graph->import_buffer(String::Format("{} (old)", debug_name_), old_buffer);

          struct CopyParam
          {
            gpu::BufferNodeID src;
            gpu::BufferNodeID dst;
          };

          const usize copy_bytes = usize(old_gpu_capacity) * sizeof(T);
          const auto& copy_pass        = render_graph->add_non_shader_pass<CopyParam>(
            String::Format("Grow {}", debug_name_),
            gpu::QueueType::TRANSFER,
            [old_node, dst_node = buffer_node_id_](CopyParam& param, auto& builder)
            {
              param.src = builder.add_src_buffer(old_node);
              param.dst = builder.add_dst_buffer(dst_node);
            },
            [copy_bytes](const CopyParam& param, const auto& registry, auto& command_list)
            {
              const gpu::BufferRegionCopy region = {
                .src_offset = 0,
                .dst_offset = 0,
                .size       = copy_bytes,
              };
              command_list.push(gpu::RenderCommandCopyBuffer{
                .src_buffer = registry.get_buffer(param.src),
                .dst_buffer = registry.get_buffer(param.dst),
                .regions    = u32cspan(&region, 1),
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
          std::make_shared<Vector<PendingUpload, AllocatorT>>(std::move(pending_uploads_));
        pending_uploads_.clear();

        struct UploadParam
        {
          gpu::BufferNodeID dst;
        };

        const auto& upload_pass = render_graph->add_non_shader_pass<UploadParam>(
          String::Format("Upload {}", debug_name_),
          gpu::QueueType::TRANSFER,
          [dst_node = buffer_node_id_](UploadParam& param, auto& builder)
          {
            param.dst = builder.add_dst_buffer(dst_node, gpu::TransferDataSource::CPU);
          },
          [uploads](const UploadParam& param, const auto& registry, auto& command_list)
          {
            const auto dst_buffer = registry.get_buffer(param.dst);
            for (const auto& upload : *uploads)
            {
              const gpu::BufferRegionCopy region = {
                .src_offset = 0,
                .dst_offset = usize(upload.offset) * sizeof(T),
                .size       = upload.data.size_in_bytes(),
              };
              command_list.push(gpu::RenderCommandUpdateBuffer{
                .dst_buffer = dst_buffer,
                .data       = cast<void*>(upload.data.data()),
                .regions    = u32cspan(&region, 1),
              });
            }
          });
        buffer_node_id_ = upload_pass.get_parameter().dst;
      }

      return reallocated;
    }

    [[nodiscard]]
    auto buffer_id() const -> gpu::BufferID
    {
      return buffer_id_;
    }

    [[nodiscard]]
    auto buffer_node_id() const -> gpu::BufferNodeID
    {
      return buffer_node_id_;
    }

    [[nodiscard]]
    auto capacity() const -> u32
    {
      return allocator_.capacity();
    }

    [[nodiscard]]
    auto allocated_count() const -> u32
    {
      return allocator_.allocated_count();
    }
  };
}
