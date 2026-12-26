#pragma once
#include <memory>

#include "core/hash_map.h"
#include "core/not_null.h"
#include "core/path.h"
#include "gpu/type.h"

#include "handles.h"
#include "type.h"

struct cgltf_node;
struct cgltf_data;
struct cgltf_attribute;
struct cgltf_mesh;
struct cgltf_primitive;
struct cgltf_material;
struct cgltf_texture;

using namespace soul;

namespace renderlab
{
  class AssetRegistry;
  class World;

  class GLTFImporter
  {
  public:
    GLTFImporter(
      const Path& path,
      NotNull<World*> world,
      NotNull<AssetRegistry*> asset_registry,
      bool load_environment);
    GLTFImporter(const GLTFImporter& other)                    = delete;
    GLTFImporter(GLTFImporter&& other)                         = delete;
    auto operator=(const GLTFImporter& other) -> GLTFImporter& = delete;
    auto operator=(GLTFImporter&& other) -> GLTFImporter&      = delete;
    ~GLTFImporter();
    void cancel();
    auto poll() -> bool;
    auto error() const -> const char*;
    auto progress() const -> float;
    auto status() const -> String;
    auto warnings() const -> size_t;

  private:
    struct State;
    std::unique_ptr<State> state_;
    void commit();

    struct ImportContext
    {
      NotNull<const cgltf_data*> asset;
      NotNull<World*> world;
      NotNull<AssetRegistry*> asset_registry;
    };

    struct TextureData
    {
      TextureAssetId srgb;
      TextureAssetId linear;
    };

    using TextureMap = Vector<TextureData>;
    TextureMap texture_map_;

    using MaterialMap = Vector<MaterialAssetId>;
    MaterialMap material_map_;

    using MeshMap = Vector<MeshAssetId>;
    MeshMap mesh_map_;

    using EntityMap = HashMap<const cgltf_node*, EntityId>;
    EntityMap entity_map_;

    auto material_texture(
      const cgltf_texture* src_texture, gpu::TextureFormat format, ImportContext import_context)
      -> TextureAssetId;

    auto create_material(const cgltf_material& src_material, ImportContext import_context)
      -> MaterialAssetId;

    auto create_entity(const cgltf_node& src_node, ImportContext import_context) -> EntityId;
  };
} // namespace renderlab
