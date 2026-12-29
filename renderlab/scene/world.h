#pragma once

#include "core/hash_map.h"
#include "core/not_null.h"
#include "core/option.h"
#include "core/string_view.h"
#include "core/vector.h"
#include "math/quaternion.h"

#include "asset/asset_registry.h"
#include "ecs.h"
#include "handles.h"
#include "render/render_scene.h"
#include "type.h"

using namespace soul;

namespace renderlab
{
  struct TransformTRS
  {
    vec3f32 position       = vec3f32(0.0f);
    math::quatf32 rotation = math::quatf32::Identity();
    vec3f32 scale          = vec3f32(1.0f);
  };

  struct RenderableComponent
  {
    MeshAssetId mesh_id;
    Vector<MaterialAssetId> material_overrides;
    b8 visible = true;
  };

  class World
  {
  private:
    struct RenderableSyncState
    {
      RenderInstanceId instance_id = RenderInstanceId::Null();
      MeshAssetId synced_mesh_id   = MeshAssetId::Null();
    };

    NotNull<AssetRegistry*> asset_registry_;
    EntityManager<RenderableComponent, LightComponent, CameraComponent> entity_manager_;
    EntityId render_camera_ = EntityId::Null();

    HashMap<EntityId, RenderableSyncState> render_instances_;
    HashMap<EntityId, RenderLightId> render_lights_;

    Vector<EntityId> dirty_transforms_;
    Vector<EntityId> dirty_renderables_;
    Vector<EntityId> dirty_lights_;
    Vector<RenderInstanceId> destroyed_render_instances_;
    Vector<RenderLightId> destroyed_render_lights_;

    void collect_subtree_post_order(EntityId entity_id, Vector<EntityId>& out) const;
    void mark_transform_dirty(EntityId entity_id);

  public:
    explicit World(NotNull<AssetRegistry*> asset_registry);
    World(const World&)                    = delete;
    World(World&&)                         = delete;
    auto operator=(const World&) -> World& = delete;
    auto operator=(World&&) -> World&      = delete;
    ~World();

    [[nodiscard]] auto create_entity(const EntityDesc& desc) -> EntityId;
    void destroy_entity(EntityId entity_id);
    void reparent_entity(EntityId entity_id, EntityId new_parent_id);

    [[nodiscard]] auto is_alive(EntityId entity_id) const -> b8;
    [[nodiscard]] auto root_entity_id() const -> EntityId;
    [[nodiscard]] auto parent_of(EntityId entity_id) const -> EntityId;
    [[nodiscard]] auto first_child_of(EntityId entity_id) const -> EntityId;
    [[nodiscard]] auto next_sibling_of(EntityId entity_id) const -> EntityId;

    [[nodiscard]] auto entity_name(EntityId entity_id) const -> StringView;
    void set_entity_name(EntityId entity_id, StringView name);

    [[nodiscard]] auto local_transform_cref(EntityId entity_id) const -> const mat4f32&;
    [[nodiscard]] auto world_transform_cref(EntityId entity_id) const -> const mat4f32&;
    [[nodiscard]] auto normal_transform_cref(EntityId entity_id) const -> const mat4f32&;
    void set_local_transform(EntityId entity_id, const mat4f32& local_transform);
    void set_world_transform(EntityId entity_id, const mat4f32& world_transform);
    void set_local_trs(EntityId entity_id, const TransformTRS& trs);

    void add_renderable(EntityId entity_id, const RenderableComponent& component);
    void set_renderable_mesh(EntityId entity_id, MeshAssetId mesh_id);
    void set_renderable_material_override(
      EntityId entity_id, u32 sub_mesh_index, MaterialAssetId material_id);
    void set_renderable_visible(EntityId entity_id, b8 visible);
    void remove_renderable(EntityId entity_id);
    [[nodiscard]] auto try_get_renderable(EntityId entity_id) const
      -> MaybeNull<const RenderableComponent*>;

    void add_light(EntityId entity_id, const LightComponent& light);
    void set_light(EntityId entity_id, const LightComponent& light);
    void remove_light(EntityId entity_id);
    [[nodiscard]] auto try_get_light(EntityId entity_id) const -> MaybeNull<const LightComponent*>;

    [[nodiscard]] auto create_camera_entity(const CameraEntityDesc& desc) -> EntityId;
    void add_camera(EntityId entity_id, const CameraComponent& camera);
    void set_camera(EntityId entity_id, const CameraComponent& camera);
    [[nodiscard]] auto try_get_camera(EntityId entity_id) const
      -> MaybeNull<const CameraComponent*>;
    [[nodiscard]] auto render_camera_entity_id() const -> EntityId { return render_camera_; }
    void set_render_camera_entity_id(EntityId entity_id);

    template <typename Component, typename Fn>
    void for_each_component(Fn fn) const
    {
      entity_manager_.for_each_component_with_entity_id<Component>(fn);
    }

    [[nodiscard]] auto snapshot_render_entities() const -> Vector<EntityId>;
    [[nodiscard]] auto render_instance_id(EntityId entity) const -> RenderInstanceId;
    void sync_to_render_scene(NotNull<RenderScene*> render_scene);
  };
}
