#pragma once
#include <memory>

#include "core/hash_map.h"
#include "core/not_null.h"
#include "core/path.h"
#include "gpu/type.h"

#include "ecs.h"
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
  class Scene;

  class GLTFImporter
  {
  public:
    GLTFImporter(const Path& path, NotNull<Scene*> scene, bool load_environment);
    GLTFImporter(const GLTFImporter& other)                    = delete;
    GLTFImporter(GLTFImporter&& other)                         = delete;
    auto operator=(const GLTFImporter& other) -> GLTFImporter& = delete;
    auto operator=(GLTFImporter&& other) -> GLTFImporter&      = delete;
    ~GLTFImporter();
    void cancel();
    auto poll() -> bool;
    auto error() const -> const char*;
    auto progress() const -> float;
    auto status() const -> std::string;
    auto warnings() const -> size_t;

  private:
    struct State;
    std::unique_ptr<State> state_;
    void commit();

    struct ImportContext
    {
      NotNull<const cgltf_data*> asset;

      NotNull<Scene*> scene;
    };

    struct TextureData
    {
      MaterialTextureID srgb;
      MaterialTextureID linear;
    };

    using TextureMap = Vector<TextureData>;
    TextureMap texture_map_;

    using MaterialMap = Vector<MaterialID>;
    MaterialMap material_map_;

    using MeshGroupMap = Vector<MeshGroupID>;
    MeshGroupMap mesh_group_map_;

    using EntityMap = HashMap<const cgltf_node*, EntityId>;
    EntityMap entity_map_;

    auto material_texture(
      const cgltf_texture* src_texture, gpu::TextureFormat format, ImportContext import_context)
      -> MaterialTextureID;

    auto create_material(const cgltf_material& src_material, ImportContext import_context)
      -> MaterialID;

    auto create_entity(const cgltf_node& src_node, ImportContext import_context) -> EntityId;
  };
} // namespace renderlab
