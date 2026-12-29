#pragma once

#include "core/array.h"
#include "core/flag_map.h"
#include "core/not_null.h"
#include "core/span.h"
#include "core/string.h"
#include "core/string_view.h"
#include "core/vector.h"
#include "gpu/render_graph.h"
#include "gpu/dlss.h"
#include "gpu/render_graph_registry.h"
#include "gpu/type.h"
#include "math/aabb.h"

#include "core/sparse_pool.h"
#include "handles.h"
#include "render/gpu_mega_buffer.h"
#include "scene.hlsl"
#include "type.h"
#include "type.shared.hlsl"

using namespace soul;

namespace renderlab
{
  struct RenderSubMeshDesc
  {
    Span<const StaticVertexData*> vertices;
    IndexSpan indices;
    RenderMaterialId default_material_id;
    math::AABB aabb;
  };

  struct RenderMeshDesc
  {
    StringView name = ""_str;
    Span<const RenderSubMeshDesc*, u32> sub_meshes;
  };

  struct RenderInstanceDesc
  {
    RenderMeshId mesh_id;
    Span<const RenderMaterialId*> material_overrides;
    mat4f32 world_transform  = mat4f32::Identity();
    mat4f32 normal_transform = mat4f32::Identity();
    b8 visible               = true;
  };

  struct RenderCameraDesc
  {
    mat4f32 world_transform = mat4f32::Identity();
    f32 fovy                = math::radians(45.0f);
    f32 near_z              = 0.1f;
    f32 far_z               = 100000.0f;
    f32 aspect_ratio        = 16.0f / 9.0f;
  };

  class RenderScene
  {
  public:
    struct RasterizeDesc
    {
      const void* push_constant_data = nullptr;
      u32 push_constant_size         = 0;
      gpu::ProgramID program_id;
      gpu::Viewport viewport;
      gpu::Rect2D scissor;
      u8 color_attachment_count = 0;
      Array<gpu::ColorAttachmentDesc, gpu::MAX_COLOR_ATTACHMENT_PER_SHADER> color_attachments;
      gpu::DepthStencilAttachmentDesc depth_stencil_attachment;
      gpu::DepthBiasDesc depth_bias_desc;
      b8 position_only = false;
      RenderInstanceId instance = RenderInstanceId::Null();
    };

    struct DrawRange
    {
      u32 first = 0;
      u32 count = 0;
    };

    struct DrawArgs
    {
      gpu::BufferID buffer;
      usize count               = 0;
      gpu::IndexType index_type = gpu::IndexType::UINT16;
    };

    struct RenderData
    {
      math::AABB scene_aabb;
      GPUCameraData prev_camera_data;
      GPUCameraData current_camera_data;

      gpu::BufferID world_matrixes_buffer;
      gpu::BufferNodeID world_matrixes_buffer_node;

      gpu::BufferID prev_world_matrixes_buffer;
      gpu::BufferNodeID prev_world_matrixes_buffer_node;

      gpu::BufferID normal_matrixes_buffer;
      gpu::BufferNodeID normal_matrixes_buffer_node;

      gpu::BufferID prev_normal_matrixes_buffer;
      gpu::BufferNodeID prev_normal_matrixes_buffer_node;

      gpu::BufferID static_vertex_buffer;
      gpu::BufferID index_buffer;

      gpu::BufferID material_buffer;

      Vector<MeshInstance> mesh_instances;
      gpu::BufferID mesh_instances_buffer;

      Vector<GPULightInstance> light_instances;
      gpu::BufferID light_instance_buffer;

      Vector<DrawArgs> draw_args_list;
      Vector<FlagMap<gpu::IndexType, DrawRange>> instance_draws;

      gpu::BlasGroupID blas_group_id;
      gpu::BlasGroupNodeID blas_group_node_id;

      Vector<gpu::RTInstanceDesc> rt_instance_descs;
      gpu::BufferNodeID rt_instances_node_id;
      gpu::TlasID tlas_id;
      gpu::TlasNodeID tlas_node_id;

      gpu::BufferNodeID scene_buffer_node;

      usize num_frames = 0;

      void rasterize(
        const RasterizeDesc& desc,
        NotNull<gpu::RenderGraphRegistry*> registry,
        NotNull<gpu::RasterCommandList*> command_list) const;
    };

  private:
    struct RenderSubMesh
    {
      MeshInstanceFlags flags = {};
      SubAllocation vb_alloc;
      SubAllocation ib_alloc;
      u32 vertex_count = 0;
      u32 index_count  = 0;
      RenderMaterialId default_material_id;
      math::AABB aabb;

      [[nodiscard]]
      auto get_gpu_index_type() const -> gpu::IndexType
      {
        return flags.test(MeshInstanceFlag::USE_16_BIT_INDICES) ? gpu::IndexType::UINT16
                                                                : gpu::IndexType::UINT32;
      }
    };

    struct RenderMeshRecord
    {
      String name;
      Vector<RenderSubMesh> sub_meshes;
      math::AABB aabb;
      gpu::BlasID blas_id;
      b8 blas_built = false;
    };

    struct RenderInstanceRecord
    {
      RenderMeshId mesh_id;
      Vector<RenderMaterialId> material_overrides;
      b8 visible = true;
    };

    NotNull<gpu::System*> gpu_system_;

    GpuMegaBuffer<StaticVertexData> vertex_buffer_;
    GpuMegaBuffer<u32> index_buffer_;

    SparsePool<RenderMeshRecord, RenderMeshId> meshes_;
    SparsePool<Material, RenderMaterialId> materials_;
    SparsePool<RenderInstanceRecord, RenderInstanceId> instances_;
    SparsePool<GPULightInstance, RenderLightId> lights_;

    Vector<mat4f32> curr_world_matrices_;
    Vector<mat4f32> prev_world_matrices_;
    Vector<mat4f32> curr_normal_matrices_;
    Vector<mat4f32> prev_normal_matrices_;
    u32 transform_buffer_capacity_ = 0;

    Vector<u32> dirty_curr_transform_slots_;
    Vector<u32> dirty_prev_transform_slots_;

    Vector<Material> gpu_materials_mirror_;
    u32 material_buffer_capacity_ = 0;
    Vector<u32> dirty_material_slots_;

    u32 light_buffer_capacity_ = 0;
    b8 lights_dirty_           = false;

    Vector<RenderMeshId> pending_blas_builds_;
    b8 instances_dirty_  = false;
    b8 tlas_dirty_       = false;
    b8 scene_aabb_dirty_ = true;

    RenderCameraDesc camera_desc_;
    Array<vec2f32, 32> jitter_samples_;
    vec2u32 display_size_ = {1920, 1080};
    vec2u32 viewport_     = display_size_;
    gpu::Dlss dlss_;
    b8 history_valid_ = false;
    EnvMap env_map_;
    RenderSetting render_setting_ = {};

    RenderData render_data_;

    void ensure_transform_slot_capacity(u32 slot_count);
    void prepare_transforms(NotNull<gpu::RenderGraph*> render_graph);
    void prepare_materials(NotNull<gpu::RenderGraph*> render_graph);
    void prepare_mesh_instances_and_draw_args(NotNull<gpu::RenderGraph*> render_graph);
    void prepare_lights(NotNull<gpu::RenderGraph*> render_graph);
    void prepare_blas(NotNull<gpu::RenderGraph*> render_graph);
    void prepare_tlas(NotNull<gpu::RenderGraph*> render_graph);
    void prepare_gpu_scene(NotNull<gpu::RenderGraph*> render_graph);
    [[nodiscard]] auto compute_camera_data() const -> GPUCameraData;
    [[nodiscard]] auto compute_scene_aabb() const -> math::AABB;

  public:
    explicit RenderScene(NotNull<gpu::System*> gpu_system);
    RenderScene(const RenderScene&)                    = delete;
    RenderScene(RenderScene&&)                         = delete;
    auto operator=(const RenderScene&) -> RenderScene& = delete;
    auto operator=(RenderScene&&) -> RenderScene&      = delete;
    ~RenderScene();

    [[nodiscard]] auto create_mesh(const RenderMeshDesc& desc) -> RenderMeshId;
    void destroy_mesh(RenderMeshId mesh_id);
    [[nodiscard]] auto get_mesh_aabb(RenderMeshId mesh_id) const -> math::AABB;

    [[nodiscard]] auto create_material(const Material& gpu_material) -> RenderMaterialId;
    void update_material(RenderMaterialId material_id, const Material& gpu_material);
    void destroy_material(RenderMaterialId material_id);

    [[nodiscard]] auto create_instance(const RenderInstanceDesc& desc) -> RenderInstanceId;
    void update_instance_transform(
      RenderInstanceId instance_id,
      const mat4f32& world_transform,
      const mat4f32& normal_transform);
    void update_instance_materials(
      RenderInstanceId instance_id,
      Span<const RenderMaterialId*> material_overrides);
    void set_instance_visible(RenderInstanceId instance_id, b8 visible);
    void destroy_instance(RenderInstanceId instance_id);

    [[nodiscard]] auto create_light(const GPULightInstance& light) -> RenderLightId;
    void update_light(RenderLightId light_id, const GPULightInstance& light);
    void destroy_light(RenderLightId light_id);

    void set_camera(const RenderCameraDesc& camera);
    void set_viewport(vec2u32 viewport);
    auto upload_environment(vec2u32 dimension, const byte* pixels) -> gpu::TextureID;
    void set_environment(gpu::TextureID texture_id);
    void set_env_map_setting(const EnvMapSetting& setting);
    void set_render_setting(const RenderSetting& setting);

    void prepare_frame(NotNull<gpu::RenderGraph*> render_graph);

    [[nodiscard]]
    auto build_scene_dependencies(NotNull<gpu::RGRasterDependencyBuilder*> builder) const
      -> gpu::BufferNodeID;

    [[nodiscard]]
    auto build_scene_dependencies(NotNull<gpu::RGComputeDependencyBuilder*> builder) const
      -> gpu::BufferNodeID;

    [[nodiscard]]
    auto build_scene_dependencies(NotNull<gpu::RGRayTracingDependencyBuilder*> builder) const
      -> gpu::BufferNodeID;

    void build_rasterize_dependencies(NotNull<gpu::RGRasterDependencyBuilder*> builder) const;

    void rasterize(
      const RasterizeDesc& raster_desc,
      NotNull<gpu::RenderGraphRegistry*> registry,
      NotNull<gpu::RasterCommandList*> command_list) const;

    [[nodiscard]] auto render_data_cref() const -> const RenderData& { return render_data_; }
    auto dlss() -> gpu::Dlss& { return dlss_; }
    auto dlss() const -> const gpu::Dlss& { return dlss_; }
    [[nodiscard]] auto get_display_size() const -> vec2u32 { return display_size_; }
    [[nodiscard]] auto get_viewport() const -> vec2u32 { return viewport_; }
    [[nodiscard]] auto get_scene_aabb() const -> math::AABB { return render_data_.scene_aabb; }
    [[nodiscard]] auto get_frame_index() const -> usize { return render_data_.num_frames; }
    [[nodiscard]] auto get_render_camera_data() const -> GPUCameraData;
    [[nodiscard]] auto get_env_map_setting() const -> EnvMapSetting;
    [[nodiscard]] auto get_render_setting() const -> RenderSetting { return render_setting_; }
    [[nodiscard]] auto get_gpu_system() const -> NotNull<gpu::System*> { return gpu_system_; }
  };
}
