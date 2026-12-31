#pragma once

#include "core/builtins.h"
#include "core/not_null.h"
#include "core/span.h"
#include "core/string.h"
#include "core/string_view.h"
#include "core/vector.h"
#include "gpu/id.h"
#include "gpu/system.h"
#include "math/aabb.h"

#include "core/sparse_pool.h"
#include "handles.h"
#include "mesh_preprocessor.h"
#include "render/render_scene.h"
#include "type.h"

using namespace soul;

namespace renderlab
{
  struct MaterialAssetDesc
  {
    StringView name = ""_str;
    TextureAssetId base_color_texture;
    TextureAssetId metallic_roughness_texture;
    TextureAssetId normal_texture;
    TextureAssetId emissive_texture;
    vec4f32 base_color_factor = vec4f32(1.0f);
    f32 metallic_factor       = 0.0f;
    f32 roughness_factor      = 1.0f;
    vec3f32 emissive_factor   = vec3f32(0.0f);
  };

  struct MaterialAsset
  {
    String name;
    TextureAssetId base_color_texture;
    TextureAssetId metallic_roughness_texture;
    TextureAssetId normal_texture;
    TextureAssetId emissive_texture;
    vec4f32 base_color_factor = vec4f32(1.0f);
    f32 metallic_factor       = 0.0f;
    f32 roughness_factor      = 1.0f;
    vec3f32 emissive_factor   = vec3f32(0.0f);
  };

  struct MeshAsset
  {
    String name;
    Vector<MaterialAssetId> default_materials;
    math::AABB aabb;
  };

  class AssetRegistry
  {
  private:
    struct TextureRecord
    {
      String name;
      gpu::TextureID gpu_texture;
      u32 ref_count = 1;
    };

    struct MaterialRecord
    {
      MaterialAsset asset;
      RenderMaterialId render_material_id;
      u32 ref_count = 1;
      b8 dirty      = false;
    };

    struct MeshRecord
    {
      MeshAsset asset;
      RenderMeshId render_mesh_id;
      u32 ref_count = 1;
    };

    NotNull<gpu::System*> gpu_system_;
    NotNull<RenderScene*> render_scene_;

    SparsePool<TextureRecord, TextureAssetId> textures_;
    SparsePool<MaterialRecord, MaterialAssetId> materials_;
    SparsePool<MeshRecord, MeshAssetId> meshes_;

    Vector<MaterialAssetId> dirty_materials_;

    [[nodiscard]] auto pack_gpu_material(const MaterialAsset& asset) const -> Material;

  public:
    AssetRegistry(NotNull<gpu::System*> gpu_system, NotNull<RenderScene*> render_scene);
    AssetRegistry(const AssetRegistry&)                    = delete;
    AssetRegistry(AssetRegistry&&)                         = delete;
    auto operator=(const AssetRegistry&) -> AssetRegistry& = delete;
    auto operator=(AssetRegistry&&) -> AssetRegistry&      = delete;
    ~AssetRegistry();

    [[nodiscard]] auto upload_gpu_texture(const MaterialTextureDesc& desc) -> gpu::TextureID;
    [[nodiscard]] auto upload_texture(const MaterialTextureDesc& desc) -> TextureAssetId;
    [[nodiscard]] auto adopt_texture(StringView name, gpu::TextureID gpu_texture) -> TextureAssetId;
    void retain_texture(TextureAssetId id);
    void release_texture(TextureAssetId id);
    [[nodiscard]] auto is_valid_texture(TextureAssetId id) const -> b8;
    [[nodiscard]] auto get_gpu_texture(TextureAssetId id) const -> gpu::TextureID;
    [[nodiscard]]
    auto get_srv_handle(TextureAssetId id) const -> gpu::SampledImageHandle;

    [[nodiscard]] auto create_material(const MaterialAssetDesc& desc) -> MaterialAssetId;
    void update_material(MaterialAssetId id, const MaterialAssetDesc& desc);
    void retain_material(MaterialAssetId id);
    void release_material(MaterialAssetId id);
    [[nodiscard]] auto is_valid_material(MaterialAssetId id) const -> b8;
    [[nodiscard]] auto material_cref(MaterialAssetId id) const -> const MaterialAsset&;
    [[nodiscard]] auto get_render_material_id(MaterialAssetId id) const -> RenderMaterialId;

    [[nodiscard]] auto create_mesh(
      StringView name,
      Span<const PreparedMesh*, u32> prepared_meshes,
      Span<const MaterialAssetId*, u32> default_materials) -> MeshAssetId;
    void retain_mesh(MeshAssetId id);
    void release_mesh(MeshAssetId id);
    [[nodiscard]] auto is_valid_mesh(MeshAssetId id) const -> b8;
    [[nodiscard]] auto mesh_cref(MeshAssetId id) const -> const MeshAsset&;
    [[nodiscard]] auto get_render_mesh_id(MeshAssetId id) const -> RenderMeshId;

    template <typename Fn>
    void for_each_mesh(Fn&& fn) const
    {
      meshes_.for_each(
        [&fn](MeshAssetId id, const MeshRecord& rec)
        {
          fn(id, rec.asset);
        });
    }

    template <typename Fn>
    void for_each_material(Fn&& fn) const
    {
      materials_.for_each(
        [&fn](MaterialAssetId id, const MaterialRecord& rec)
        {
          fn(id, rec.asset);
        });
    }

    void sync_to_render_scene();

    [[nodiscard]] auto get_gpu_system() const -> NotNull<gpu::System*> { return gpu_system_; }
    [[nodiscard]] auto get_render_scene() const -> NotNull<RenderScene*> { return render_scene_; }
  };
}
