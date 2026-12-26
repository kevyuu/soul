#include "asset/asset_registry.h"

#include <algorithm>

#include "math/scalar.h"

namespace renderlab
{
  AssetRegistry::AssetRegistry(NotNull<gpu::System*> gpu_system, NotNull<RenderScene*> render_scene)
      : gpu_system_(gpu_system), render_scene_(render_scene)
  {
  }

  AssetRegistry::~AssetRegistry()
  {
    textures_.for_each(
      [this](TextureAssetId, const TextureRecord& rec)
      {
        if (!rec.gpu_texture.is_null())
        {
          gpu_system_->destroy_texture(rec.gpu_texture);
        }
      });
  }

  auto AssetRegistry::upload_gpu_texture(const MaterialTextureDesc& desc) -> gpu::TextureID
  {
    SOUL_ASSERT(
      0, desc.format == gpu::TextureFormat::RGBA8 || desc.format == gpu::TextureFormat::SRGBA8, "");
    const auto usage = gpu::TextureUsageFlags({gpu::TextureUsage::SAMPLED});
    const auto mip_levels =
      std::max<u16>(cast<u16>(math::floor_log2(std::max(desc.dimension.x, desc.dimension.y))), 1);
    const auto gpu_texture_desc = gpu::TextureDesc::d2(
      desc.format, mip_levels, usage, {gpu::QueueType::GRAPHIC}, desc.dimension);

    const gpu::TextureRegionUpdate region_load = {
      .subresource = {.layer_count = 1},
      .extent      = vec3u32(desc.dimension, 1),
    };

    const u64 data_size = cast<u64>(desc.dimension.x) * desc.dimension.y * 4;
    const gpu::TextureLoadDesc load_desc = {
      .data            = desc.data,
      .data_size       = data_size,
      .regions         = {&region_load, 1},
      .generate_mipmap = true,
    };
    const auto texture =
      gpu_system_->create_texture(String::From(desc.name), gpu_texture_desc, load_desc);
    gpu_system_->flush_texture(texture, usage);
    return texture;
  }

  auto AssetRegistry::upload_texture(const MaterialTextureDesc& desc) -> TextureAssetId
  {
    return adopt_texture(desc.name, upload_gpu_texture(desc));
  }

  auto AssetRegistry::adopt_texture(StringView name, gpu::TextureID gpu_texture) -> TextureAssetId
  {
    return textures_.create(TextureRecord{
      .name        = String::From(name),
      .gpu_texture = gpu_texture,
      .ref_count   = 1,
    });
  }

  void AssetRegistry::retain_texture(TextureAssetId id)
  {
    if (!textures_.is_exist(id))
    {
      return;
    }
    textures_.ref(id).ref_count++;
  }

  void AssetRegistry::release_texture(TextureAssetId id)
  {
    if (!textures_.is_exist(id))
    {
      return;
    }
    auto& rec = textures_.ref(id);
    SOUL_ASSERT(0, rec.ref_count > 0, "TextureAsset ref_count underflow");
    if (--rec.ref_count == 0)
    {
      if (!rec.gpu_texture.is_null())
      {
        gpu_system_->destroy_texture(rec.gpu_texture);
      }
      textures_.destroy(id);
    }
  }

  auto AssetRegistry::is_valid_texture(TextureAssetId id) const -> b8
  {
    return textures_.is_exist(id);
  }

  auto AssetRegistry::get_gpu_texture(TextureAssetId id) const -> gpu::TextureID
  {
    if (!textures_.is_exist(id))
    {
      return gpu::TextureID();
    }
    return textures_.cref(id).gpu_texture;
  }

  auto AssetRegistry::get_srv_descriptor_id(TextureAssetId id) const -> gpu::DescriptorID
  {
    if (!textures_.is_exist(id))
    {
      return gpu::DescriptorID();
    }
    const auto tex = textures_.cref(id).gpu_texture;
    return tex.is_null() ? gpu::DescriptorID() : gpu_system_->get_srv_descriptor_id(tex);
  }

  auto AssetRegistry::pack_gpu_material(const MaterialAsset& asset) const -> Material
  {
    return Material{
      .base_color_texture_id         = get_srv_descriptor_id(asset.base_color_texture),
      .metallic_roughness_texture_id = get_srv_descriptor_id(asset.metallic_roughness_texture),
      .normal_texture_id             = get_srv_descriptor_id(asset.normal_texture),
      .emissive_texture_id           = get_srv_descriptor_id(asset.emissive_texture),
      .base_color_factor             = asset.base_color_factor,
      .metallic_factor               = asset.metallic_factor,
      .roughness_factor              = asset.roughness_factor,
      .emissive_factor               = asset.emissive_factor,
    };
  }

  auto AssetRegistry::create_material(const MaterialAssetDesc& desc) -> MaterialAssetId
  {
    retain_texture(desc.base_color_texture);
    retain_texture(desc.metallic_roughness_texture);
    retain_texture(desc.normal_texture);
    retain_texture(desc.emissive_texture);

    MaterialAsset asset = {
      .name                       = String::From(desc.name),
      .base_color_texture         = desc.base_color_texture,
      .metallic_roughness_texture = desc.metallic_roughness_texture,
      .normal_texture             = desc.normal_texture,
      .emissive_texture           = desc.emissive_texture,
      .base_color_factor          = desc.base_color_factor,
      .metallic_factor            = desc.metallic_factor,
      .roughness_factor           = desc.roughness_factor,
      .emissive_factor            = desc.emissive_factor,
    };

    const RenderMaterialId render_mat_id = render_scene_->create_material(pack_gpu_material(asset));
    return materials_.create(MaterialRecord{
      .asset              = std::move(asset),
      .render_material_id = render_mat_id,
      .ref_count          = 1,
      .dirty              = false,
    });
  }

  void AssetRegistry::update_material(MaterialAssetId id, const MaterialAssetDesc& desc)
  {
    SOUL_ASSERT(0, materials_.is_exist(id), "Updating invalid MaterialAssetId");
    auto& rec = materials_.ref(id);

    retain_texture(desc.base_color_texture);
    retain_texture(desc.metallic_roughness_texture);
    retain_texture(desc.normal_texture);
    retain_texture(desc.emissive_texture);

    release_texture(rec.asset.base_color_texture);
    release_texture(rec.asset.metallic_roughness_texture);
    release_texture(rec.asset.normal_texture);
    release_texture(rec.asset.emissive_texture);

    rec.asset.name                       = String::From(desc.name);
    rec.asset.base_color_texture         = desc.base_color_texture;
    rec.asset.metallic_roughness_texture = desc.metallic_roughness_texture;
    rec.asset.normal_texture             = desc.normal_texture;
    rec.asset.emissive_texture           = desc.emissive_texture;
    rec.asset.base_color_factor          = desc.base_color_factor;
    rec.asset.metallic_factor            = desc.metallic_factor;
    rec.asset.roughness_factor           = desc.roughness_factor;
    rec.asset.emissive_factor            = desc.emissive_factor;

    if (!rec.dirty)
    {
      rec.dirty = true;
      dirty_materials_.push_back(id);
    }
  }

  void AssetRegistry::retain_material(MaterialAssetId id)
  {
    if (!materials_.is_exist(id))
    {
      return;
    }
    materials_.ref(id).ref_count++;
  }

  void AssetRegistry::release_material(MaterialAssetId id)
  {
    if (!materials_.is_exist(id))
    {
      return;
    }
    auto& rec = materials_.ref(id);
    SOUL_ASSERT(0, rec.ref_count > 0, "MaterialAsset ref_count underflow");
    if (--rec.ref_count == 0)
    {
      release_texture(rec.asset.base_color_texture);
      release_texture(rec.asset.metallic_roughness_texture);
      release_texture(rec.asset.normal_texture);
      release_texture(rec.asset.emissive_texture);
      render_scene_->destroy_material(rec.render_material_id);
      materials_.destroy(id);
    }
  }

  auto AssetRegistry::is_valid_material(MaterialAssetId id) const -> b8
  {
    return materials_.is_exist(id);
  }

  auto AssetRegistry::material_cref(MaterialAssetId id) const -> const MaterialAsset&
  {
    return materials_.cref(id).asset;
  }

  auto AssetRegistry::get_render_material_id(MaterialAssetId id) const -> RenderMaterialId
  {
    if (!materials_.is_exist(id))
    {
      return RenderMaterialId::Null();
    }
    return materials_.cref(id).render_material_id;
  }

  auto AssetRegistry::create_mesh(
    StringView name,
    Span<const PreparedMesh*, u32> prepared_meshes,
    Span<const MaterialAssetId*, u32> default_materials) -> MeshAssetId
  {
    SOUL_ASSERT(
      0,
      prepared_meshes.size() == default_materials.size(),
      "prepared_meshes and default_materials size mismatch");

    Vector<RenderSubMeshDesc> sub_descs;
    sub_descs.reserve(prepared_meshes.size());
    Vector<MaterialAssetId> owned_materials;
    owned_materials.reserve(default_materials.size());
    math::AABB aggregate_aabb;

    for (u32 i = 0; i < prepared_meshes.size(); ++i)
    {
      const auto& pm     = prepared_meshes[i];
      const auto mat_id  = default_materials[i];
      retain_material(mat_id);
      owned_materials.push_back(mat_id);

      const IndexSpan idx_span = pm.geometry.indexes.visit(
        soul::VisitorSet{
          [](const Vector<u16>& v) -> IndexSpan { return IndexSpan::From(v.cspan()); },
          [](const Vector<u32>& v) -> IndexSpan { return IndexSpan::From(v.cspan()); },
        });

      sub_descs.push_back(RenderSubMeshDesc{
        .vertices            = pm.geometry.vertexes.cspan(),
        .indices             = idx_span,
        .default_material_id = get_render_material_id(mat_id),
        .aabb                = pm.aabb,
      });
      aggregate_aabb = math::combine(aggregate_aabb, pm.aabb);
    }

    const RenderMeshId render_mesh_id = render_scene_->create_mesh(RenderMeshDesc{
      .name       = name,
      .sub_meshes = {sub_descs.data(), cast<u32>(sub_descs.size())},
    });

    return meshes_.create(MeshRecord{
      .asset =
        MeshAsset{
          .name              = String::From(name),
          .default_materials = std::move(owned_materials),
          .aabb              = aggregate_aabb,
        },
      .render_mesh_id = render_mesh_id,
      .ref_count      = 1,
    });
  }

  void AssetRegistry::retain_mesh(MeshAssetId id)
  {
    if (!meshes_.is_exist(id))
    {
      return;
    }
    meshes_.ref(id).ref_count++;
  }

  void AssetRegistry::release_mesh(MeshAssetId id)
  {
    if (!meshes_.is_exist(id))
    {
      return;
    }
    auto& rec = meshes_.ref(id);
    SOUL_ASSERT(0, rec.ref_count > 0, "MeshAsset ref_count underflow");
    if (--rec.ref_count == 0)
    {
      for (const MaterialAssetId mat_id : rec.asset.default_materials)
      {
        release_material(mat_id);
      }
      render_scene_->destroy_mesh(rec.render_mesh_id);
      meshes_.destroy(id);
    }
  }

  auto AssetRegistry::is_valid_mesh(MeshAssetId id) const -> b8
  {
    return meshes_.is_exist(id);
  }

  auto AssetRegistry::mesh_cref(MeshAssetId id) const -> const MeshAsset&
  {
    return meshes_.cref(id).asset;
  }

  auto AssetRegistry::get_render_mesh_id(MeshAssetId id) const -> RenderMeshId
  {
    if (!meshes_.is_exist(id))
    {
      return RenderMeshId::Null();
    }
    return meshes_.cref(id).render_mesh_id;
  }

  void AssetRegistry::sync_to_render_scene()
  {
    for (const MaterialAssetId id : dirty_materials_)
    {
      if (!materials_.is_exist(id))
      {
        continue;
      }
      auto& rec = materials_.ref(id);
      if (rec.dirty)
      {
        render_scene_->update_material(rec.render_material_id, pack_gpu_material(rec.asset));
        rec.dirty = false;
      }
    }
    dirty_materials_.clear();
  }
}
