#include "render/render_scene.h"

#include <algorithm>
#include <cstring>
#include <memory>

#include "core/flag_map.h"
#include "gpu/system.h"
#include "math/math.h"
#include "math/scalar.h"
#include "runtime/scope_allocator.h"

namespace
{
  auto halton_sequence(i32 base, i32 index) -> f32
  {
    f32 result = 0;
    f32 f      = 1;
    while (index > 0)
    {
      f /= base;
      result += f * (index % base);
      index = index / base;
    }
    return result;
  }
}

namespace renderlab
{
  RenderScene::RenderScene(NotNull<gpu::System*> gpu_system)
      : gpu_system_(gpu_system),
        vertex_buffer_(
          gpu_system,
          "Static Vertex MegaBuffer"_str,
          {gpu::BufferUsage::VERTEX, gpu::BufferUsage::STORAGE, gpu::BufferUsage::AS_BUILD_INPUT},
          {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE},
          100000),
        index_buffer_(
          gpu_system,
          "Index MegaBuffer"_str,
          {gpu::BufferUsage::INDEX, gpu::BufferUsage::STORAGE, gpu::BufferUsage::AS_BUILD_INPUT},
          {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE},
          100000),
        dlss_(gpu_system)
  {
    for (i32 i = 0; i < jitter_samples_.size(); ++i)
    {
      jitter_samples_[i] = vec2f32(
        (2.0f * halton_sequence(2, i + 1) - 1.0f), (2.0f * halton_sequence(3, i + 1) - 1.0f));
    }

    env_map_.setting_data = {
      .transform     = mat4f32::Identity(),
      .inv_transform = mat4f32::Identity(),
      .tint          = vec3f32(1.0f),
      .intensity     = 1.0f,
    };

    render_data_.blas_group_id = gpu_system_->create_blas_group("RenderScene Blas Group"_str);
  }

  RenderScene::~RenderScene()
  {
    if (!render_data_.world_matrixes_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.world_matrixes_buffer);
    }
    if (!render_data_.prev_world_matrixes_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.prev_world_matrixes_buffer);
    }
    if (!render_data_.normal_matrixes_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.normal_matrixes_buffer);
    }
    if (!render_data_.prev_normal_matrixes_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.prev_normal_matrixes_buffer);
    }
    if (!render_data_.material_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.material_buffer);
    }
    if (!render_data_.mesh_instances_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.mesh_instances_buffer);
    }
    if (!render_data_.light_instance_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.light_instance_buffer);
    }
    for (const auto& draw_arg : render_data_.draw_args_list)
    {
      if (!draw_arg.buffer.is_null())
      {
        gpu_system_->destroy_buffer(draw_arg.buffer);
      }
    }
    if (!render_data_.tlas_id.is_null())
    {
      gpu_system_->destroy_tlas(render_data_.tlas_id);
    }
    if (!render_data_.blas_group_id.is_null())
    {
      gpu_system_->destroy_blas_group(render_data_.blas_group_id);
    }
  }

  auto RenderScene::create_mesh(const RenderMeshDesc& desc) -> RenderMeshId
  {
    Vector<RenderSubMesh> sub_meshes;
    sub_meshes.reserve(desc.sub_meshes.size());
    math::AABB group_aabb;

    for (const auto& src : desc.sub_meshes)
    {
      const SubAllocation vb_alloc = vertex_buffer_.allocate_and_upload(src.vertices);

      SubAllocation ib_alloc;
      MeshInstanceFlags flags = {};
      u32 index_count         = 0;

      const auto upload_indices = VisitorSet{
        [&](const u32IndexSpan& indices)
        {
          index_count = cast<u32>(indices.size());
          ib_alloc    = index_buffer_.allocate_and_upload(indices);
        },
        [&](const u16IndexSpan& indices)
        {
          flags.set(MeshInstanceFlag::USE_16_BIT_INDICES);
          index_count                 = cast<u32>(indices.size());
          const usize u32_word_count  = indices.size() / 2 + (indices.size() % 2);
          Vector<u32> packed_u32;
          packed_u32.resize(u32_word_count);
          if (u32_word_count > 0)
          {
            packed_u32.back() = 0;
            std::memcpy(packed_u32.data(), indices.data(), indices.size() * sizeof(u16));
          }
          ib_alloc = index_buffer_.allocate_and_upload(packed_u32.cspan());
        },
      };
      src.indices.visit(upload_indices);

      sub_meshes.push_back(RenderSubMesh{
        .flags               = flags,
        .vb_alloc            = vb_alloc,
        .ib_alloc            = ib_alloc,
        .vertex_count        = cast<u32>(src.vertices.size()),
        .index_count         = index_count,
        .default_material_id = src.default_material_id,
        .aabb                = src.aabb,
      });
      group_aabb = math::combine(group_aabb, src.aabb);
    }

    const RenderMeshId mesh_id = meshes_.create(RenderMeshRecord{
      .name       = String::From(desc.name),
      .sub_meshes = std::move(sub_meshes),
      .aabb       = group_aabb,
      .blas_id    = gpu::BlasID(),
      .blas_built = false,
    });
    pending_blas_builds_.push_back(mesh_id);
    return mesh_id;
  }

  void RenderScene::destroy_mesh(RenderMeshId mesh_id)
  {
    if (!meshes_.is_exist(mesh_id))
    {
      return;
    }
    auto& mesh = meshes_.ref(mesh_id);
    for (const auto& sub : mesh.sub_meshes)
    {
      vertex_buffer_.free(sub.vb_alloc);
      index_buffer_.free(sub.ib_alloc);
    }
    if (!mesh.blas_id.is_null())
    {
      gpu_system_->destroy_blas(mesh.blas_id);
    }
    meshes_.destroy(mesh_id);
  }

  auto RenderScene::get_mesh_aabb(RenderMeshId mesh_id) const -> math::AABB
  {
    return meshes_.cref(mesh_id).aabb;
  }

  auto RenderScene::create_material(const Material& gpu_material) -> RenderMaterialId
  {
    const RenderMaterialId id = materials_.create(gpu_material);
    const u32 slot            = cast<u32>(id.index());
    if (gpu_materials_mirror_.size() <= slot)
    {
      gpu_materials_mirror_.resize(slot + 1);
    }
    gpu_materials_mirror_[slot] = gpu_material;
    dirty_material_slots_.push_back(slot);
    return id;
  }

  void RenderScene::update_material(RenderMaterialId material_id, const Material& gpu_material)
  {
    SOUL_ASSERT(0, materials_.is_exist(material_id), "Updating invalid RenderMaterialId");
    materials_.ref(material_id)       = gpu_material;
    const u32 slot                    = cast<u32>(material_id.index());
    gpu_materials_mirror_[slot]       = gpu_material;
    dirty_material_slots_.push_back(slot);
  }

  void RenderScene::destroy_material(RenderMaterialId material_id)
  {
    materials_.try_destroy(material_id);
  }

  void RenderScene::ensure_transform_slot_capacity(u32 slot_count)
  {
    if (curr_world_matrices_.size() < slot_count)
    {
      const usize old_size = curr_world_matrices_.size();
      curr_world_matrices_.resize(slot_count);
      prev_world_matrices_.resize(slot_count);
      curr_normal_matrices_.resize(slot_count);
      prev_normal_matrices_.resize(slot_count);
      for (usize i = old_size; i < slot_count; ++i)
      {
        curr_world_matrices_[i]  = mat4f32::Identity();
        prev_world_matrices_[i]  = mat4f32::Identity();
        curr_normal_matrices_[i] = mat4f32::Identity();
        prev_normal_matrices_[i] = mat4f32::Identity();
      }
    }
  }

  auto RenderScene::create_instance(const RenderInstanceDesc& desc) -> RenderInstanceId
  {
    SOUL_ASSERT(0, meshes_.is_exist(desc.mesh_id), "Creating instance with invalid RenderMeshId");
    Vector<RenderMaterialId> overrides;
    overrides.reserve(desc.material_overrides.size());
    for (const auto& mat_id : desc.material_overrides)
    {
      overrides.push_back(mat_id);
    }

    const RenderInstanceId id = instances_.create(RenderInstanceRecord{
      .mesh_id            = desc.mesh_id,
      .material_overrides = std::move(overrides),
      .visible            = desc.visible,
    });

    const u32 slot = cast<u32>(id.index());
    ensure_transform_slot_capacity(cast<u32>(instances_.slot_count()));
    curr_world_matrices_[slot]  = desc.world_transform;
    prev_world_matrices_[slot]  = desc.world_transform;
    curr_normal_matrices_[slot] = desc.normal_transform;
    prev_normal_matrices_[slot] = desc.normal_transform;

    dirty_curr_transform_slots_.push_back(slot);
    dirty_prev_transform_slots_.push_back(slot);

    instances_dirty_  = true;
    tlas_dirty_       = true;
    scene_aabb_dirty_ = true;
    return id;
  }

  void RenderScene::update_instance_transform(
    RenderInstanceId instance_id,
    const mat4f32& world_transform,
    const mat4f32& normal_transform)
  {
    SOUL_ASSERT(0, instances_.is_exist(instance_id), "Updating transform of invalid instance");
    const u32 slot              = cast<u32>(instance_id.index());
    curr_world_matrices_[slot]  = world_transform;
    curr_normal_matrices_[slot] = normal_transform;
    dirty_curr_transform_slots_.push_back(slot);
    tlas_dirty_       = true;
    scene_aabb_dirty_ = true;
  }

  void RenderScene::update_instance_materials(
    RenderInstanceId instance_id, Span<const RenderMaterialId*> material_overrides)
  {
    SOUL_ASSERT(0, instances_.is_exist(instance_id), "Updating materials of invalid instance");
    auto& inst = instances_.ref(instance_id);
    inst.material_overrides.clear();
    inst.material_overrides.reserve(material_overrides.size());
    for (const auto& mat_id : material_overrides)
    {
      inst.material_overrides.push_back(mat_id);
    }
    instances_dirty_ = true;
  }

  void RenderScene::set_instance_visible(RenderInstanceId instance_id, b8 visible)
  {
    SOUL_ASSERT(0, instances_.is_exist(instance_id), "Setting visibility of invalid instance");
    auto& inst = instances_.ref(instance_id);
    if (inst.visible != visible)
    {
      inst.visible      = visible;
      instances_dirty_  = true;
      tlas_dirty_       = true;
      scene_aabb_dirty_ = true;
    }
  }

  void RenderScene::destroy_instance(RenderInstanceId instance_id)
  {
    if (!instances_.try_destroy(instance_id))
    {
      return;
    }
    instances_dirty_  = true;
    tlas_dirty_       = true;
    scene_aabb_dirty_ = true;
  }

  auto RenderScene::create_light(const GPULightInstance& light) -> RenderLightId
  {
    const RenderLightId id = lights_.create(light);
    lights_dirty_          = true;
    return id;
  }

  void RenderScene::update_light(RenderLightId light_id, const GPULightInstance& light)
  {
    SOUL_ASSERT(0, lights_.is_exist(light_id), "Updating invalid RenderLightId");
    lights_.ref(light_id) = light;
    lights_dirty_         = true;
  }

  void RenderScene::destroy_light(RenderLightId light_id)
  {
    if (lights_.try_destroy(light_id))
    {
      lights_dirty_ = true;
    }
  }

  void RenderScene::set_camera(const RenderCameraDesc& camera)
  {
    camera_desc_ = camera;
  }

  void RenderScene::set_viewport(vec2u32 viewport)
  {
    display_size_ = viewport;
  }

  auto RenderScene::upload_environment(vec2u32 dimension, const byte* pixels) -> gpu::TextureID
  {
    const auto usage        = gpu::TextureUsageFlags({gpu::TextureUsage::SAMPLED});
    const auto texture_desc = gpu::TextureDesc::d2(
      gpu::TextureFormat::RGBA32F,
      1,
      usage,
      {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE},
      dimension);

    const gpu::TextureRegionUpdate region_load = {
      .subresource = {.layer_count = 1},
      .extent      = vec3u32(dimension, 1),
    };

    const gpu::TextureLoadDesc load_desc = {
      .data            = pixels,
      .data_size       = usize(dimension.x) * dimension.y * 4 * sizeof(float),
      .regions         = {&region_load, 1},
      .generate_mipmap = false,
    };
    const auto texture_id = gpu_system_->create_texture("EnvMap"_str, texture_desc, load_desc);
    gpu_system_->flush_texture(texture_id, usage);
    return texture_id;
  }

  void RenderScene::set_environment(gpu::TextureID texture_id)
  {
    env_map_.texture_id = texture_id;
  }

  void RenderScene::set_env_map_setting(const EnvMapSetting& setting)
  {
    env_map_.setting_data.transform     = setting.transform;
    env_map_.setting_data.inv_transform = math::inverse(setting.transform);
    env_map_.setting_data.tint          = setting.tint;
    env_map_.setting_data.intensity     = setting.intensity;
  }

  void RenderScene::set_render_setting(const RenderSetting& setting)
  {
    render_setting_ = setting;
  }

  auto RenderScene::get_env_map_setting() const -> EnvMapSetting
  {
    return {
      .transform = env_map_.setting_data.transform,
      .tint      = env_map_.setting_data.tint,
      .intensity = env_map_.setting_data.intensity,
    };
  }

  auto RenderScene::compute_camera_data() const -> GPUCameraData
  {
    const auto phase_count = all(viewport_ == display_size_) ? 16u : jitter_samples_.size();
    const vec2f32 current_jitter =
      (render_setting_.enable_jitter || dlss_.active())
        ? jitter_samples_[render_data_.num_frames % phase_count] /
            vec2f32(f32(viewport_.x), f32(viewport_.y)) * 0.5f
        : vec2f32(0.0f, 0.0f);

    const auto near_z = camera_desc_.near_z;
    const auto far_z  = camera_desc_.far_z;

    const auto proj_mat_no_jitter =
      math::perspective(camera_desc_.fovy, camera_desc_.aspect_ratio, near_z, far_z);
    const auto proj_mat =
      math::mul(math::translate(vec3f32(current_jitter, 0.0f) * 2.0f), proj_mat_no_jitter);
    const auto model_mat         = camera_desc_.world_transform;
    const auto view_mat          = math::inverse(model_mat);
    const auto proj_view_mat     = math::mul(proj_mat, view_mat);
    const auto inv_view_mat      = math::inverse(view_mat);
    const auto inv_proj_mat      = math::inverse(proj_mat);
    const auto inv_proj_view_mat = math::inverse(proj_view_mat);

    const auto camera_transform = CameraTransform::FromModelMat(model_mat);
    const auto camera_w         = camera_transform.target - camera_transform.position;
    const auto camera_u         = model_mat.col(0).xyz();
    const auto camera_v         = camera_transform.up;

    return {
      .view_mat                = view_mat,
      .proj_mat                = proj_mat,
      .proj_view_mat           = proj_view_mat,
      .proj_view_mat_no_jitter = math::mul(proj_mat_no_jitter, view_mat),
      .inv_view_mat            = inv_view_mat,
      .inv_proj_mat            = inv_proj_mat,
      .inv_proj_view_mat       = inv_proj_view_mat,
      .position                = camera_transform.position,
      .target                  = camera_transform.target,
      .up                      = camera_transform.up,
      .near_z                  = near_z,
      .far_z                   = far_z,
      .camera_w                = camera_w,
      .camera_u                = camera_u,
      .camera_v                = camera_v,
      .jitter                  = current_jitter,
    };
  }

  auto RenderScene::get_render_camera_data() const -> GPUCameraData
  {
    return compute_camera_data();
  }

  auto RenderScene::compute_scene_aabb() const -> math::AABB
  {
    math::AABB scene_aabb;
    instances_.for_each(
      [this, &scene_aabb](RenderInstanceId id, const RenderInstanceRecord& inst)
      {
        if (!inst.visible || !meshes_.is_exist(inst.mesh_id))
        {
          return;
        }
        const auto& local_aabb = meshes_.cref(inst.mesh_id).aabb;
        const auto& world_mat  = curr_world_matrices_[id.index()];
        scene_aabb             = math::combine(scene_aabb, math::transform(local_aabb, world_mat));
      });
    return scene_aabb;
  }

  void RenderScene::prepare_transforms(NotNull<gpu::RenderGraph*> render_graph)
  {
    const u32 required_slots = std::max<u32>(cast<u32>(curr_world_matrices_.size()), 1u);
    ensure_transform_slot_capacity(required_slots);

    const b8 need_reallocate =
      render_data_.world_matrixes_buffer.is_null() || transform_buffer_capacity_ < required_slots;

    if (need_reallocate)
    {
      const u32 new_cap = std::max<u32>(std::max<u32>(transform_buffer_capacity_ * 2, required_slots), 64u);
      ensure_transform_slot_capacity(new_cap);

      auto recreate = [&](gpu::BufferID& buf, StringView name, const Vector<mat4f32>& data)
      {
        if (!buf.is_null())
        {
          gpu_system_->destroy_buffer(buf);
        }
        buf = gpu_system_->create_buffer(
          String::From(name),
          {
            .size        = usize(new_cap) * sizeof(mat4f32),
            .usage_flags = {gpu::BufferUsage::STORAGE, gpu::BufferUsage::TRANSFER_DST},
            .queue_flags = {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE, gpu::QueueType::TRANSFER},
          },
          data.data());
        gpu_system_->flush_buffer(buf);
      };

      recreate(render_data_.world_matrixes_buffer, "World Transforms"_str, curr_world_matrices_);
      recreate(render_data_.prev_world_matrixes_buffer, "Prev World Transforms"_str, prev_world_matrices_);
      recreate(render_data_.normal_matrixes_buffer, "Normal Matrices"_str, curr_normal_matrices_);
      recreate(render_data_.prev_normal_matrixes_buffer, "Prev Normal Matrices"_str, prev_normal_matrices_);
      transform_buffer_capacity_ = new_cap;

      render_data_.world_matrixes_buffer_node =
        render_graph->import_buffer("World transform buffer"_str, render_data_.world_matrixes_buffer);
      render_data_.prev_world_matrixes_buffer_node = render_graph->import_buffer(
        "Prev world transform buffer"_str, render_data_.prev_world_matrixes_buffer);
      render_data_.normal_matrixes_buffer_node =
        render_graph->import_buffer("Normal matrices buffer"_str, render_data_.normal_matrixes_buffer);
      render_data_.prev_normal_matrixes_buffer_node = render_graph->import_buffer(
        "Prev normal matrices buffer"_str, render_data_.prev_normal_matrixes_buffer);
    } else
    {
      render_data_.world_matrixes_buffer_node =
        render_graph->import_buffer("World transform buffer"_str, render_data_.world_matrixes_buffer);
      render_data_.prev_world_matrixes_buffer_node = render_graph->import_buffer(
        "Prev world transform buffer"_str, render_data_.prev_world_matrixes_buffer);
      render_data_.normal_matrixes_buffer_node =
        render_graph->import_buffer("Normal matrices buffer"_str, render_data_.normal_matrixes_buffer);
      render_data_.prev_normal_matrixes_buffer_node = render_graph->import_buffer(
        "Prev normal matrices buffer"_str, render_data_.prev_normal_matrixes_buffer);

      if (!dirty_curr_transform_slots_.empty() || !dirty_prev_transform_slots_.empty())
      {
        struct SlotUpload
        {
          u32 slot;
          mat4f32 world;
          mat4f32 normal;
        };

        auto curr_uploads = std::make_shared<Vector<SlotUpload>>();
        curr_uploads->reserve(dirty_curr_transform_slots_.size());
        for (const u32 slot : dirty_curr_transform_slots_)
        {
          curr_uploads->push_back(SlotUpload{
            .slot   = slot,
            .world  = curr_world_matrices_[slot],
            .normal = curr_normal_matrices_[slot],
          });
        }

        auto prev_uploads = std::make_shared<Vector<SlotUpload>>();
        prev_uploads->reserve(dirty_prev_transform_slots_.size());
        for (const u32 slot : dirty_prev_transform_slots_)
        {
          prev_uploads->push_back(SlotUpload{
            .slot   = slot,
            .world  = prev_world_matrices_[slot],
            .normal = prev_normal_matrices_[slot],
          });
        }

        struct TransformUploadParam
        {
          gpu::BufferNodeID curr_world;
          gpu::BufferNodeID curr_normal;
          gpu::BufferNodeID prev_world;
          gpu::BufferNodeID prev_normal;
        };

        const auto& pass = render_graph->add_non_shader_pass<TransformUploadParam>(
          "Upload Dirty Transforms"_str,
          gpu::QueueType::TRANSFER,
          [&rd = render_data_](TransformUploadParam& param, auto& builder)
          {
            param.curr_world  = builder.add_dst_buffer(rd.world_matrixes_buffer_node, gpu::TransferDataSource::CPU);
            param.curr_normal = builder.add_dst_buffer(rd.normal_matrixes_buffer_node, gpu::TransferDataSource::CPU);
            param.prev_world  = builder.add_dst_buffer(rd.prev_world_matrixes_buffer_node, gpu::TransferDataSource::CPU);
            param.prev_normal = builder.add_dst_buffer(rd.prev_normal_matrixes_buffer_node, gpu::TransferDataSource::CPU);
          },
          [curr_uploads, prev_uploads](
            const TransformUploadParam& param, auto& registry, auto& command_list)
          {
            const auto curr_w = registry.get_buffer(param.curr_world);
            const auto curr_n = registry.get_buffer(param.curr_normal);
            const auto prev_w = registry.get_buffer(param.prev_world);
            const auto prev_n = registry.get_buffer(param.prev_normal);

            for (auto& u : *curr_uploads)
            {
              const gpu::BufferRegionCopy region = {
                .src_offset = 0,
                .dst_offset = usize(u.slot) * sizeof(mat4f32),
                .size       = sizeof(mat4f32),
              };
              command_list.push(gpu::RenderCommandUpdateBuffer{
                .dst_buffer = curr_w,
                .data       = cast<void*>(&u.world),
                .regions    = u32cspan(&region, 1),
              });
              command_list.push(gpu::RenderCommandUpdateBuffer{
                .dst_buffer = curr_n,
                .data       = cast<void*>(&u.normal),
                .regions    = u32cspan(&region, 1),
              });
            }
            for (auto& u : *prev_uploads)
            {
              const gpu::BufferRegionCopy region = {
                .src_offset = 0,
                .dst_offset = usize(u.slot) * sizeof(mat4f32),
                .size       = sizeof(mat4f32),
              };
              command_list.push(gpu::RenderCommandUpdateBuffer{
                .dst_buffer = prev_w,
                .data       = cast<void*>(&u.world),
                .regions    = u32cspan(&region, 1),
              });
              command_list.push(gpu::RenderCommandUpdateBuffer{
                .dst_buffer = prev_n,
                .data       = cast<void*>(&u.normal),
                .regions    = u32cspan(&region, 1),
              });
            }
          });

        render_data_.world_matrixes_buffer_node       = pass.get_parameter().curr_world;
        render_data_.normal_matrixes_buffer_node      = pass.get_parameter().curr_normal;
        render_data_.prev_world_matrixes_buffer_node  = pass.get_parameter().prev_world;
        render_data_.prev_normal_matrixes_buffer_node = pass.get_parameter().prev_normal;
      }
    }

    dirty_prev_transform_slots_.clear();
    for (const u32 slot : dirty_curr_transform_slots_)
    {
      prev_world_matrices_[slot]  = curr_world_matrices_[slot];
      prev_normal_matrices_[slot] = curr_normal_matrices_[slot];
      dirty_prev_transform_slots_.push_back(slot);
    }
    dirty_curr_transform_slots_.clear();
  }

  void RenderScene::prepare_materials(NotNull<gpu::RenderGraph*> render_graph)
  {
    const u32 required_slots = std::max<u32>(cast<u32>(gpu_materials_mirror_.size()), 1u);
    if (gpu_materials_mirror_.size() < required_slots)
    {
      gpu_materials_mirror_.resize(required_slots);
    }

    if (render_data_.material_buffer.is_null() || material_buffer_capacity_ < required_slots)
    {
      const u32 new_cap = std::max<u32>(std::max<u32>(material_buffer_capacity_ * 2, required_slots), 64u);
      gpu_materials_mirror_.resize(new_cap);
      if (!render_data_.material_buffer.is_null())
      {
        gpu_system_->destroy_buffer(render_data_.material_buffer);
      }
      render_data_.material_buffer = gpu_system_->create_buffer(
        "Material Buffer"_str,
        {
          .size        = usize(new_cap) * sizeof(Material),
          .usage_flags = {gpu::BufferUsage::STORAGE, gpu::BufferUsage::TRANSFER_DST},
          .queue_flags = {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE, gpu::QueueType::TRANSFER},
        },
        gpu_materials_mirror_.data());
      gpu_system_->flush_buffer(render_data_.material_buffer);
      material_buffer_capacity_ = new_cap;
      dirty_material_slots_.clear();
      return;
    }

    if (dirty_material_slots_.empty())
    {
      return;
    }

    struct MatUpload
    {
      u32 slot;
      Material material;
    };
    auto uploads = std::make_shared<Vector<MatUpload>>();
    uploads->reserve(dirty_material_slots_.size());
    for (const u32 slot : dirty_material_slots_)
    {
      uploads->push_back(MatUpload{.slot = slot, .material = gpu_materials_mirror_[slot]});
    }
    dirty_material_slots_.clear();

    const auto mat_node =
      render_graph->import_buffer("Material Buffer"_str, render_data_.material_buffer);
    struct MatParam
    {
      gpu::BufferNodeID dst;
    };
    render_graph->add_non_shader_pass<MatParam>(
      "Upload Dirty Materials"_str,
      gpu::QueueType::TRANSFER,
      [mat_node](MatParam& param, auto& builder)
      {
        param.dst = builder.add_dst_buffer(mat_node, gpu::TransferDataSource::CPU);
      },
      [uploads](const MatParam& param, auto& registry, auto& command_list)
      {
        const auto dst = registry.get_buffer(param.dst);
        for (auto& u : *uploads)
        {
          const gpu::BufferRegionCopy region = {
            .src_offset = 0,
            .dst_offset = usize(u.slot) * sizeof(Material),
            .size       = sizeof(Material),
          };
          command_list.push(gpu::RenderCommandUpdateBuffer{
            .dst_buffer = dst,
            .data       = cast<void*>(&u.material),
            .regions    = u32cspan(&region, 1),
          });
        }
      });
  }

  void RenderScene::prepare_mesh_instances_and_draw_args(NotNull<gpu::RenderGraph*>)
  {
    if (!instances_dirty_)
    {
      return;
    }
    instances_dirty_ = false;

    if (!render_data_.mesh_instances_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.mesh_instances_buffer);
      render_data_.mesh_instances_buffer = gpu::BufferID::Null();
    }
    for (const auto& draw_args : render_data_.draw_args_list)
    {
      gpu_system_->destroy_buffer(draw_args.buffer);
    }
    render_data_.draw_args_list.clear();
    render_data_.mesh_instances.clear();
    render_data_.instance_draws.clear();
    render_data_.instance_draws.resize(instances_.slot_count());

    instances_.for_each(
      [this](RenderInstanceId inst_id, const RenderInstanceRecord& inst)
      {
        if (!inst.visible || !meshes_.is_exist(inst.mesh_id))
        {
          return;
        }
        const auto& mesh = meshes_.cref(inst.mesh_id);
        const u32 mesh_slot = cast<u32>(inst.mesh_id.index());
        const u32 inst_slot = cast<u32>(inst_id.index());

        for (u32 sub_idx = 0; sub_idx < mesh.sub_meshes.size(); ++sub_idx)
        {
          const auto& sub = mesh.sub_meshes[sub_idx];
          RenderMaterialId mat_id = sub.default_material_id;
          if (sub_idx < inst.material_overrides.size() && !inst.material_overrides[sub_idx].is_null())
          {
            mat_id = inst.material_overrides[sub_idx];
          }
          const u32 material_index = mat_id.is_null() ? 0u : cast<u32>(mat_id.index());

          render_data_.mesh_instances.push_back(MeshInstance{
            .flags          = sub.flags,
            .vb_offset      = sub.vb_alloc.offset,
            .ib_offset      = sub.ib_alloc.offset,
            .index_count    = sub.index_count,
            .mesh_id        = (mesh_slot << 16) | (sub_idx & 0xFFFFu),
            .material_index = material_index,
            .matrix_index   = inst_slot,
          });
        }
      });

    if (render_data_.mesh_instances.empty())
    {
      return;
    }

    render_data_.mesh_instances_buffer = gpu_system_->create_buffer(
      "Mesh instance buffer"_str,
      {
        .size        = render_data_.mesh_instances.size_in_bytes(),
        .usage_flags = {gpu::BufferUsage::STORAGE},
        .queue_flags = {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE},
      },
      render_data_.mesh_instances.data());
    gpu_system_->flush_buffer(render_data_.mesh_instances_buffer);

    using IndirectCommandList = Vector<gpu::DrawIndexedIndirectCommand>;
    FlagMap<gpu::IndexType, IndirectCommandList> draw_commands;

    for (u32 i = 0; i < render_data_.mesh_instances.size(); ++i)
    {
      const auto& mi        = render_data_.mesh_instances[i];
      const auto index_type = mi.flags.test(MeshInstanceFlag::USE_16_BIT_INDICES)
                                ? gpu::IndexType::UINT16
                                : gpu::IndexType::UINT32;
      const b8 use_16_bits  = index_type == gpu::IndexType::UINT16;
      auto& range = render_data_.instance_draws[mi.matrix_index][index_type];
      if (range.count == 0)
      {
        range.first = cast<u32>(draw_commands[index_type].size());
      }
      ++range.count;
      draw_commands[index_type].push_back(gpu::DrawIndexedIndirectCommand{
        .index_count    = mi.index_count,
        .instance_count = 1,
        .first_index    = mi.ib_offset * (use_16_bits ? 2u : 1u),
        .vertex_offset  = cast<i32>(mi.vb_offset),
        .first_instance = i,
      });
    }

    for (const auto index_type : FlagIter<gpu::IndexType>())
    {
      if (draw_commands[index_type].empty())
      {
        continue;
      }
      const gpu::BufferID buffer = gpu_system_->create_buffer(
        "Indirect draw buffer"_str,
        {
          .size        = draw_commands[index_type].size_in_bytes(),
          .usage_flags = {gpu::BufferUsage::INDIRECT},
          .queue_flags = {gpu::QueueType::GRAPHIC},
        },
        draw_commands[index_type].data());
      gpu_system_->flush_buffer(buffer);

      render_data_.draw_args_list.push_back(DrawArgs{
        .buffer     = buffer,
        .count      = draw_commands[index_type].size(),
        .index_type = index_type,
      });
    }
  }

  void RenderScene::prepare_lights(NotNull<gpu::RenderGraph*>)
  {
    if (!lights_dirty_)
    {
      return;
    }
    lights_dirty_ = false;

    render_data_.light_instances.clear();
    lights_.for_each(
      [this](RenderLightId, const GPULightInstance& light)
      {
        render_data_.light_instances.push_back(light);
      });

    if (!render_data_.light_instance_buffer.is_null())
    {
      gpu_system_->destroy_buffer(render_data_.light_instance_buffer);
      render_data_.light_instance_buffer = gpu::BufferID::Null();
    }

    if (render_data_.light_instances.empty())
    {
      return;
    }

    render_data_.light_instance_buffer = gpu_system_->create_buffer(
      "Light instance buffer"_str,
      {
        .size        = render_data_.light_instances.size_in_bytes(),
        .usage_flags = {gpu::BufferUsage::STORAGE},
        .queue_flags = {gpu::QueueType::GRAPHIC, gpu::QueueType::COMPUTE},
      },
      render_data_.light_instances.data());
    gpu_system_->flush_buffer(render_data_.light_instance_buffer);
  }

  void RenderScene::prepare_blas(NotNull<gpu::RenderGraph*> render_graph)
  {
    render_data_.blas_group_node_id =
      render_graph->import_blas_group("RenderScene Blas Group"_str, render_data_.blas_group_id);

    if (pending_blas_builds_.empty())
    {
      return;
    }

    auto builds_to_run = std::make_shared<Vector<RenderMeshId>>();
    builds_to_run->reserve(pending_blas_builds_.size());

    runtime::ScopeAllocator scope_allocator("prepare_blas"_str);
    for (const RenderMeshId mesh_id : pending_blas_builds_)
    {
      if (!meshes_.is_exist(mesh_id))
      {
        continue;
      }
      auto& mesh = meshes_.ref(mesh_id);
      if (mesh.sub_meshes.empty())
      {
        mesh.blas_built = true;
        continue;
      }

      const auto geometry_descs = Vector<gpu::RTGeometryDesc>::Transform(
        mesh.sub_meshes,
        [](const RenderSubMesh& sub) -> gpu::RTGeometryDesc
        {
          return {
            .type    = gpu::RTGeometryType::TRIANGLE,
            .content = {
              .triangles =
                {
                  .vertex_format = gpu::TextureFormat::RGB32F,
                  .vertex_stride = sizeof(StaticVertexData),
                  .vertex_count  = sub.vertex_count,
                  .index_type    = sub.get_gpu_index_type(),
                  .index_count   = sub.index_count,
                },
            }};
        },
        scope_allocator);

      const gpu::BlasBuildDesc build_desc = {
        .geometry_count = cast<u32>(geometry_descs.size()),
        .geometry_descs = geometry_descs.data(),
      };
      const auto blas_size = gpu_system_->get_blas_size_requirement(build_desc);
      mesh.blas_id         = gpu_system_->create_blas(
        mesh.name.clone(), {.size = blas_size}, render_data_.blas_group_id);
      mesh.blas_built = true;
      builds_to_run->push_back(mesh_id);
    }
    pending_blas_builds_.clear();

    if (builds_to_run->empty())
    {
      return;
    }

    tlas_dirty_ = true;

    struct BuildBlasParameter
    {
      gpu::BlasGroupNodeID blas_group_node_id;
      gpu::BufferNodeID vertex_buffer_node;
      gpu::BufferNodeID index_buffer_node;
    };

    const auto& build_pass = render_graph->add_non_shader_pass<BuildBlasParameter>(
      "Build New BLASes"_str,
      gpu::QueueType::COMPUTE,
      [this](BuildBlasParameter& param, auto& builder)
      {
        param.blas_group_node_id = builder.add_as_build_dst(render_data_.blas_group_node_id);
        param.vertex_buffer_node = builder.add_as_build_input(vertex_buffer_.buffer_node_id());
        param.index_buffer_node  = builder.add_as_build_input(index_buffer_.buffer_node_id());
      },
      [this, builds_to_run](const BuildBlasParameter& param, const auto& registry, auto& command_list)
      {
        runtime::ScopeAllocator exec_alloc("build_blas_execute"_str);
        const auto vb = registry.get_buffer(param.vertex_buffer_node);
        const auto ib = registry.get_buffer(param.index_buffer_node);

        usize total_geometries = 0;
        for (const RenderMeshId mesh_id : *builds_to_run)
        {
          if (meshes_.is_exist(mesh_id))
          {
            total_geometries += meshes_.cref(mesh_id).sub_meshes.size();
          }
        }

        auto geometry_descs = Vector<gpu::RTGeometryDesc>::WithCapacity(total_geometries, exec_alloc);
        auto render_commands =
          Vector<gpu::RenderCommandBuildBlas>::WithCapacity(builds_to_run->size(), exec_alloc);

        for (const RenderMeshId mesh_id : *builds_to_run)
        {
          if (!meshes_.is_exist(mesh_id))
          {
            continue;
          }
          const auto& mesh       = meshes_.cref(mesh_id);
          const auto* geom_start = geometry_descs.end();

          for (const auto& sub : mesh.sub_meshes)
          {
            const auto vtx_addr =
              gpu_system_->get_gpu_address(vb, usize(sub.vb_alloc.offset) * sizeof(StaticVertexData));
            const auto idx_addr =
              gpu_system_->get_gpu_address(ib, usize(sub.ib_alloc.offset) * sizeof(u32));

            geometry_descs.push_back(gpu::RTGeometryDesc{
              .type  = gpu::RTGeometryType::TRIANGLE,
              .flags = {gpu::RTGeometryFlag::OPAQUE},
              .content =
                {
                  .triangles =
                    {
                      .vertex_format = gpu::TextureFormat::RGB32F,
                      .vertex_data   = vtx_addr,
                      .vertex_stride = sizeof(StaticVertexData),
                      .vertex_count  = sub.vertex_count,
                      .index_type    = sub.get_gpu_index_type(),
                      .index_data    = idx_addr,
                      .index_count   = sub.index_count,
                    },
                },
            });
          }

          render_commands.push_back(gpu::RenderCommandBuildBlas{
            .src_blas_id = gpu::BlasID(),
            .dst_blas_id = mesh.blas_id,
            .build_mode  = gpu::RTBuildMode::REBUILD,
            .build_desc  = {
              .flags          = {gpu::RTBuildFlag::PREFER_FAST_BUILD},
              .geometry_count = cast<u32>(mesh.sub_meshes.size()),
              .geometry_descs = geom_start,
            }});
        }

        static constexpr auto MAX_BLAS_BUILD_MEMORY = 1ull << 28;
        command_list.push(gpu::RenderCommandBatchBuildBlas{
          .builds                = u32cspan(render_commands.data(), render_commands.size()),
          .max_build_memory_size = MAX_BLAS_BUILD_MEMORY,
        });
      });

    render_data_.blas_group_node_id = build_pass.get_parameter().blas_group_node_id;
  }

  void RenderScene::prepare_tlas(NotNull<gpu::RenderGraph*> render_graph)
  {
    if (!tlas_dirty_)
    {
      if (!render_data_.tlas_id.is_null())
      {
        render_data_.tlas_node_id = render_graph->import_tlas("Tlas"_str, render_data_.tlas_id);
      }
      return;
    }
    tlas_dirty_ = false;

    render_data_.rt_instance_descs.clear();
    if (!render_data_.tlas_id.is_null())
    {
      gpu_system_->destroy_tlas(render_data_.tlas_id);
      render_data_.tlas_id = gpu::TlasID();
    }

    u32 instance_id = 0;
    instances_.for_each(
      [this, &instance_id](RenderInstanceId inst_id, const RenderInstanceRecord& inst)
      {
        if (!inst.visible || !meshes_.is_exist(inst.mesh_id))
        {
          return;
        }
        const auto& mesh = meshes_.cref(inst.mesh_id);
        if (mesh.blas_id.is_null())
        {
          return;
        }
        render_data_.rt_instance_descs.push_back(gpu::RTInstanceDesc(
          curr_world_matrices_[inst_id.index()],
          instance_id,
          0xFF,
          0,
          gpu::RTGeometryInstanceFlags{gpu::RTGeometryInstanceFlag::TRIANGLE_FACING_CULL_DISABLE},
          gpu_system_->get_gpu_address(mesh.blas_id)));
        instance_id += cast<u32>(mesh.sub_meshes.size());
      });

    if (render_data_.rt_instance_descs.empty())
    {
      return;
    }

    const gpu::BufferNodeID instance_buffer_node = render_graph->create_buffer(
      "RT Instance Buffer"_str,
      {
        .size = render_data_.rt_instance_descs.size_in_bytes(),
      });

    struct UploadParameter
    {
      gpu::BufferNodeID instance_buffer;
    };

    const auto& upload_pass = render_graph->add_non_shader_pass<UploadParameter>(
      "Upload RT instance buffer"_str,
      gpu::QueueType::TRANSFER,
      [instance_buffer_node](UploadParameter& param, auto& builder)
      {
        param.instance_buffer = builder.add_dst_buffer(instance_buffer_node);
      },
      [this](const UploadParameter& param, const auto& registry, auto& command_list)
      {
        const gpu::BufferRegionCopy region = {
          .src_offset = 0,
          .dst_offset = 0,
          .size       = render_data_.rt_instance_descs.size_in_bytes(),
        };
        command_list.push(gpu::RenderCommandUpdateBuffer{
          .dst_buffer = registry.get_buffer(param.instance_buffer),
          .data       = render_data_.rt_instance_descs.data(),
          .regions    = u32cspan(&region, 1),
        });
      });

    render_data_.rt_instances_node_id = upload_pass.get_parameter().instance_buffer;

    const auto tlas_size = gpu_system_->get_tlas_size_requirement({
      .build_flags    = {gpu::RTBuildFlag::PREFER_FAST_BUILD},
      .instance_count = cast<u32>(render_data_.rt_instance_descs.size()),
    });

    render_data_.tlas_id = gpu_system_->create_tlas("Scene Tlas"_str, {.size = tlas_size});
    render_data_.tlas_node_id = render_graph->import_tlas("Tlas"_str, render_data_.tlas_id);

    struct BuildParameter
    {
      gpu::BlasGroupNodeID blas_group_node_id;
      gpu::TlasNodeID tlas_node_id;
      gpu::BufferNodeID instance_buffer;
    };

    const auto& build_pass = render_graph->add_non_shader_pass<BuildParameter>(
      "Build Tlas"_str,
      gpu::QueueType::COMPUTE,
      [this](BuildParameter& param, auto& builder)
      {
        param.blas_group_node_id = builder.add_as_build_input(render_data_.blas_group_node_id);
        param.tlas_node_id       = builder.add_as_build_dst(render_data_.tlas_node_id);
        param.instance_buffer    = builder.add_as_build_input(render_data_.rt_instances_node_id);
      },
      [this](const BuildParameter& param, const auto& registry, auto& command_list)
      {
        const gpu::BufferID instance_buffer = registry.get_buffer(param.instance_buffer);
        command_list.push(gpu::RenderCommandBuildTlas{
          .tlas_id    = registry.get_tlas(param.tlas_node_id),
          .build_desc = {
            .build_flags    = {gpu::RTBuildFlag::PREFER_FAST_BUILD},
            .geometry_flags = {gpu::RTGeometryFlag::OPAQUE},
            .instance_data  = gpu_system_->get_gpu_address(instance_buffer),
            .instance_count = cast<u32>(render_data_.rt_instance_descs.size()),
          }});
      });

    render_data_.tlas_node_id = build_pass.get_parameter().tlas_node_id;
  }

  void RenderScene::prepare_gpu_scene(NotNull<gpu::RenderGraph*> render_graph)
  {
    const auto scene_buffer_node = render_graph->create_buffer(
      "GPU scene buffer"_str,
      {
        .size = sizeof(GPUScene),
      });

    struct Parameter
    {
      gpu::BufferNodeID scene_buffer;
    };

    const auto& node = render_graph->add_non_shader_pass<Parameter>(
      "GPUScene upload"_str,
      gpu::QueueType::TRANSFER,
      [scene_buffer_node](Parameter& param, auto& builder)
      {
        param.scene_buffer = builder.add_dst_buffer(scene_buffer_node, gpu::TransferDataSource::CPU);
      },
      [this](const Parameter& param, auto& registry, auto& command_list)
      {
        const gpu::SamplerID linear_clamp_sampler_id =
          gpu_system_->request_sampler(gpu::SamplerDesc::same_filter_wrap(
            gpu::TextureFilter::LINEAR, gpu::TextureWrap::CLAMP_TO_EDGE, true, 10.0f));
        const gpu::SamplerID linear_repeat_sampler_id =
          gpu_system_->request_sampler(gpu::SamplerDesc::same_filter_wrap(
            gpu::TextureFilter::LINEAR, gpu::TextureWrap::REPEAT, true, 10.0f));
        const gpu::SamplerID nearest_clamp_sampler_id = gpu_system_->request_sampler(
          gpu::SamplerDesc::same_filter_wrap(
            gpu::TextureFilter::NEAREST, gpu::TextureWrap::CLAMP_TO_EDGE));

        const auto gpu_scene = GPUScene{
          .world_matrixes_buffer =
            gpu_system_->get_ssbo_descriptor_id(render_data_.world_matrixes_buffer),
          .normal_matrixes_buffer =
            gpu_system_->get_ssbo_descriptor_id(render_data_.normal_matrixes_buffer),
          .prev_world_matrixes_buffer =
            gpu_system_->get_ssbo_descriptor_id(render_data_.prev_world_matrixes_buffer),
          .prev_normal_matrixes_buffer =
            gpu_system_->get_ssbo_descriptor_id(render_data_.prev_normal_matrixes_buffer),
          .mesh_instance_buffer =
            gpu_system_->get_ssbo_descriptor_id(render_data_.mesh_instances_buffer),
          .vertices        = gpu_system_->get_ssbo_descriptor_id(render_data_.static_vertex_buffer),
          .indexes         = gpu_system_->get_ssbo_descriptor_id(render_data_.index_buffer),
          .material_buffer = gpu_system_->get_ssbo_descriptor_id(render_data_.material_buffer),
          .env_map_data =
            {
              .descriptor_id = gpu_system_->get_srv_descriptor_id(env_map_.texture_id),
              .setting_data  = env_map_.setting_data,
            },
          .linear_repeat_sampler = gpu_system_->get_sampler_descriptor_id(linear_repeat_sampler_id),
          .linear_clamp_sampler  = gpu_system_->get_sampler_descriptor_id(linear_clamp_sampler_id),
          .nearest_clamp_sampler = gpu_system_->get_sampler_descriptor_id(nearest_clamp_sampler_id),
          .tlas                  = gpu_system_->get_as_descriptor_id(render_data_.tlas_id),
          .camera_data           = render_data_.current_camera_data,
          .prev_camera_data      = render_data_.prev_camera_data,
          .light_count           = render_data_.light_instances.size(),
          .light_instance_buffer =
            gpu_system_->get_ssbo_descriptor_id(render_data_.light_instance_buffer),
          .history_valid = history_valid_,
        };

        const auto region_copy = gpu::BufferRegionCopy{
          .src_offset = 0,
          .dst_offset = 0,
          .size       = sizeof(GPUScene),
        };
        command_list.push(gpu::RenderCommandUpdateBuffer{
          .dst_buffer = registry.get_buffer(param.scene_buffer),
          .data       = cast<void*>(&gpu_scene),
          .regions    = {&region_copy, 1},
        });
      });

    render_data_.scene_buffer_node = node.get_parameter().scene_buffer;
  }

  void RenderScene::prepare_frame(NotNull<gpu::RenderGraph*> render_graph)
  {
    const auto previous_viewport = viewport_;
    viewport_                    = dlss_.prepare(display_size_);
    history_valid_               = render_data_.num_frames != 0 && all(previous_viewport == viewport_);
    if (!history_valid_)
    {
      render_data_.prev_camera_data = compute_camera_data();
    } else
    {
      render_data_.prev_camera_data = render_data_.current_camera_data;
    }
    if (scene_aabb_dirty_)
    {
      render_data_.scene_aabb = compute_scene_aabb();
      scene_aabb_dirty_       = false;
    }
    render_data_.current_camera_data = compute_camera_data();
    render_data_.num_frames++;

    vertex_buffer_.flush(render_graph);
    index_buffer_.flush(render_graph);
    render_data_.static_vertex_buffer = vertex_buffer_.buffer_id();
    render_data_.index_buffer         = index_buffer_.buffer_id();

    prepare_transforms(render_graph);
    prepare_materials(render_graph);
    prepare_mesh_instances_and_draw_args(render_graph);
    prepare_lights(render_graph);
    prepare_blas(render_graph);
    prepare_tlas(render_graph);
    prepare_gpu_scene(render_graph);
  }

  auto RenderScene::build_scene_dependencies(
    NotNull<gpu::RGRasterDependencyBuilder*> builder) const -> gpu::BufferNodeID
  {
    if (!render_data_.world_matrixes_buffer.is_null())
    {
      builder->add_shader_buffer(
        render_data_.world_matrixes_buffer_node,
        {gpu::ShaderStage::VERTEX, gpu::ShaderStage::FRAGMENT},
        gpu::ShaderBufferReadUsage::STORAGE);
      builder->add_shader_buffer(
        render_data_.normal_matrixes_buffer_node,
        {gpu::ShaderStage::VERTEX, gpu::ShaderStage::FRAGMENT},
        gpu::ShaderBufferReadUsage::STORAGE);
      builder->add_shader_buffer(
        render_data_.prev_world_matrixes_buffer_node,
        {gpu::ShaderStage::VERTEX, gpu::ShaderStage::FRAGMENT},
        gpu::ShaderBufferReadUsage::STORAGE);
      builder->add_shader_buffer(
        render_data_.prev_normal_matrixes_buffer_node,
        {gpu::ShaderStage::VERTEX, gpu::ShaderStage::FRAGMENT},
        gpu::ShaderBufferReadUsage::STORAGE);
    }

    return builder->add_shader_buffer(
      render_data_.scene_buffer_node,
      {gpu::ShaderStage::VERTEX, gpu::ShaderStage::FRAGMENT},
      gpu::ShaderBufferReadUsage::STORAGE);
  }

  auto RenderScene::build_scene_dependencies(
    NotNull<gpu::RGComputeDependencyBuilder*> builder) const -> gpu::BufferNodeID
  {
    if (!render_data_.world_matrixes_buffer.is_null())
    {
      builder->add_shader_buffer(
        render_data_.world_matrixes_buffer_node,
        {gpu::ShaderStage::COMPUTE},
        gpu::ShaderBufferReadUsage::STORAGE);
      builder->add_shader_buffer(
        render_data_.normal_matrixes_buffer_node,
        {gpu::ShaderStage::COMPUTE},
        gpu::ShaderBufferReadUsage::STORAGE);
    }

    return builder->add_shader_buffer(
      render_data_.scene_buffer_node,
      {gpu::ShaderStage::COMPUTE},
      gpu::ShaderBufferReadUsage::STORAGE);
  }

  auto RenderScene::build_scene_dependencies(
    NotNull<gpu::RGRayTracingDependencyBuilder*> builder) const -> gpu::BufferNodeID
  {
    if (!render_data_.world_matrixes_buffer.is_null())
    {
      builder->add_shader_buffer(
        render_data_.world_matrixes_buffer_node,
        gpu::SHADER_STAGES_RAY_TRACING,
        gpu::ShaderBufferReadUsage::STORAGE);
      builder->add_shader_buffer(
        render_data_.normal_matrixes_buffer_node,
        gpu::SHADER_STAGES_RAY_TRACING,
        gpu::ShaderBufferReadUsage::STORAGE);
    }

    return builder->add_shader_buffer(
      render_data_.scene_buffer_node,
      gpu::SHADER_STAGES_RAY_TRACING,
      gpu::ShaderBufferReadUsage::STORAGE);
  }

  void RenderScene::build_rasterize_dependencies(
    NotNull<gpu::RGRasterDependencyBuilder*> builder) const
  {
    if (!vertex_buffer_.buffer_id().is_null())
    {
      builder->add_vertex_buffer(vertex_buffer_.buffer_node_id());
    }
    if (!index_buffer_.buffer_id().is_null())
    {
      builder->add_index_buffer(index_buffer_.buffer_node_id());
    }
  }

  void RenderScene::rasterize(
    const RasterizeDesc& desc,
    NotNull<gpu::RenderGraphRegistry*> registry,
    NotNull<gpu::RasterCommandList*> command_list) const
  {
    if (desc.instance.is_null() || instances_.is_exist(desc.instance))
    {
      render_data_.rasterize(desc, registry, command_list);
    }
  }

  void RenderScene::RenderData::rasterize(
    const RasterizeDesc& desc,
    NotNull<gpu::RenderGraphRegistry*> registry,
    NotNull<gpu::RasterCommandList*> command_list) const
  {
    if (draw_args_list.empty())
    {
      return;
    }

    gpu::GraphicPipelineStateDesc pipeline_desc = {
      .program_id = desc.program_id,
      .input_bindings =
        {
          .list = {{.stride = sizeof(StaticVertexData)}},
        },
      .input_attributes =
        {
          .list =
            {
              {
                .binding = 0,
                .offset  = offsetof(StaticVertexData, position),
                .type    = gpu::VertexElementType::FLOAT3,
              },
              {
                .binding = 0,
                .offset  = offsetof(StaticVertexData, normal),
                .type    = gpu::VertexElementType::FLOAT3,
              },
              {
                .binding = 0,
                .offset  = offsetof(StaticVertexData, tangent),
                .type    = gpu::VertexElementType::FLOAT4,
              },
              {
                .binding = 0,
                .offset  = offsetof(StaticVertexData, tex_coord),
                .type    = gpu::VertexElementType::FLOAT2,
              },
            },
        },
      .viewport = desc.viewport,
      .scissor  = desc.scissor,
      .raster =
        {
          .cull_mode  = {gpu::CullMode::BACK},
          .front_face = gpu::FrontFace::COUNTER_CLOCKWISE,
        },
      .color_attachment_count   = desc.color_attachment_count,
      .color_attachments        = desc.color_attachments,
      .depth_stencil_attachment = desc.depth_stencil_attachment,
    };
    if (desc.position_only)
    {
      pipeline_desc.input_attributes[1] = {};
      pipeline_desc.input_attributes[2] = {};
      pipeline_desc.input_attributes[3] = {};
    }
    const auto pipeline_state_id = registry->get_pipeline_state(pipeline_desc);

    for (const auto& draw_arg : draw_args_list)
    {
      const auto range = desc.instance.is_null()
                           ? DrawRange{0, cast<u32>(draw_arg.count)}
                           : instance_draws[desc.instance.index()][draw_arg.index_type];
      if (range.count == 0)
      {
        continue;
      }
      command_list->push(gpu::RenderCommandDrawIndexedIndirect{
        .pipeline_state_id  = pipeline_state_id,
        .push_constant_data = desc.push_constant_data,
        .push_constant_size = desc.push_constant_size,
        .vertex_buffer_ids  = {static_vertex_buffer},
        .index_buffer_id    = index_buffer,
        .index_type         = draw_arg.index_type,
        .buffer_id          = draw_arg.buffer,
        .offset             = range.first * sizeof(gpu::DrawIndexedIndirectCommand),
        .draw_count         = range.count,
        .stride             = sizeof(gpu::DrawIndexedIndirectCommand),
      });
    }
  }
}
