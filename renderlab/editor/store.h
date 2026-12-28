#pragma once

#include "app/gui.h"
#include "asset/asset_registry.h"
#include "ecs.h"
#include "gpu/render_graph.h"
#include "handles.h"
#include "importer/gltf_importer.h"
#include "render/render_scene.h"
#include "render_pipeline.h"
#include "scene/world.h"
#include "type.h"

using namespace soul;

namespace soul::app
{
  class Gui;
}

namespace renderlab
{
  struct EditorIcons
  {
    gpu::TextureID gear;
    gpu::TextureID search;
  };

  class EditorStore
  {
  private:
    NotNull<World*> world_;
    NotNull<AssetRegistry*> asset_registry_;
    NotNull<RenderScene*> render_scene_;
    RenderPipeline render_pipeline_;
    EntityId active_entity_id_;
    u64 selection_revision_ = 0;
    EditorIcons icons_;
    std::unique_ptr<GLTFImporter> importer_;
    Path import_path_ = Path::From(""_str);
    app::Gui::Activity activity_;
    bool ready_   = false;
    bool startup_ = false;

  public:
    EditorStore(
      NotNull<World*> world,
      NotNull<AssetRegistry*> asset_registry,
      NotNull<RenderScene*> render_scene);

    void import(const Path& path, bool startup = false);
    auto update_import() -> bool;
    void render_import(app::Gui& gui);

    auto activity() -> app::Gui::Activity&
    {
      return activity_;
    }

    auto ready() const -> bool
    {
      return ready_;
    }

    [[nodiscard]] auto world_cref() const -> const World& { return *world_; }
    [[nodiscard]] auto asset_registry_cref() const -> const AssetRegistry&
    {
      return *asset_registry_;
    }
    [[nodiscard]] auto render_scene_cref() const -> const RenderScene& { return *render_scene_; }

    void set_world_transform(EntityId entity_id, const mat4f32& world_transform);
    void set_local_transform(EntityId entity_id, const mat4f32& local_transform);

    [[nodiscard]] auto active_render_pipeline_ref() -> RenderPipeline&;
    [[nodiscard]] auto active_render_pipeline_ref() const -> const RenderPipeline&;
    [[nodiscard]] auto get_render_output() const -> gpu::TextureNodeID;

    void select_entity(EntityId entity_id);
    [[nodiscard]] auto selection_revision() const -> u64 { return selection_revision_; }
    [[nodiscard]] auto get_selected_entity() const -> EntityId;

    void create_entity();
    void create_renderable_entity(MeshAssetId mesh_id);
    void destroy_entity(EntityId entity_id);
    void rename_entity(EntityId entity_id, StringView name);
    void reparent_entity(EntityId entity_id, EntityId parent);

    void set_renderable_mesh(EntityId entity_id, MeshAssetId mesh_id);
    void set_material_override(EntityId entity, u32 slot, MaterialAssetId material);
    void set_local_material(EntityId entity, u32 slot, const MaterialAssetDesc& material);
    void set_renderable_visible(EntityId entity_id, b8 visible);
    void remove_renderable(EntityId entity_id);

    void create_light_entity(LightRadiationType radiation_type);
    void set_light_component(EntityId entity_id, const LightComponent& light_component);

    auto get_env_map_setting() -> EnvMapSetting;
    void set_env_map_setting(const EnvMapSetting& env_map_setting);

    auto get_render_setting() -> RenderSetting;
    void set_render_setting(const RenderSetting& render_setting);
  };
} // namespace renderlab
