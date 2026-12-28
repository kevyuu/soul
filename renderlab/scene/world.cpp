#include "scene/world.h"

#include "math/math.h"
#include "math/matrix.h"

namespace renderlab
{
  World::World(NotNull<AssetRegistry*> asset_registry) : asset_registry_(asset_registry)
  {
    render_camera_ = create_camera_entity(CameraEntityDesc{
      .name = "Camera"_str,
      .camera_transform =
        {
          .position = vec3f32(0.0f, 0.0f, 20.0f),
          .target   = vec3f32(0.0f),
          .up       = vec3f32(0.0f, 1.0f, 0.0f),
        },
      .parent_entity_id = EntityId::Null(),
      .camera_component =
        {
          .fovy         = math::radians(45.0f),
          .near_z       = 0.1f,
          .far_z        = 100000.0f,
          .aspect_ratio = 1920.0f / 1080.0f,
        },
    });
  }

  World::~World()
  {
    entity_manager_.for_each_component<RenderableComponent>(
      [this](const RenderableComponent& comp)
      {
        asset_registry_->release_mesh(comp.mesh_id);
        for (const MaterialAssetId mat_id : comp.material_overrides)
        {
          asset_registry_->release_material(mat_id);
        }
      });
  }

  void World::collect_subtree_post_order(EntityId entity_id, Vector<EntityId>& out) const
  {
    EntityId child = entity_manager_.hierarchy_data_ref(entity_id).first_child;
    while (!child.is_null())
    {
      const EntityId next = entity_manager_.hierarchy_data_ref(child).next_sibling;
      collect_subtree_post_order(child, out);
      child = next;
    }
    out.push_back(entity_id);
  }

  void World::mark_transform_dirty(EntityId entity_id)
  {
    dirty_transforms_.push_back(entity_id);
  }

  auto World::create_entity(const EntityDesc& desc) -> EntityId
  {
    return entity_manager_.create(desc);
  }

  void World::destroy_entity(EntityId entity_id)
  {
    if (!entity_manager_.is_alive(entity_id) || entity_id == entity_manager_.root_entity_id())
    {
      return;
    }

    Vector<EntityId> to_destroy;
    collect_subtree_post_order(entity_id, to_destroy);

    for (const EntityId e : to_destroy)
    {
      if (entity_manager_.has_component<RenderableComponent>(e))
      {
        const auto& comp = entity_manager_.component_ref<RenderableComponent>(e);
        asset_registry_->release_mesh(comp.mesh_id);
        for (const MaterialAssetId mat_id : comp.material_overrides)
        {
          asset_registry_->release_material(mat_id);
        }
      }
      if (render_instances_.contains(e))
      {
        const auto state = render_instances_[e];
        if (!state.instance_id.is_null())
        {
          destroyed_render_instances_.push_back(state.instance_id);
        }
        render_instances_.remove(e);
      }
      if (render_lights_.contains(e))
      {
        const auto light_id = render_lights_[e];
        if (!light_id.is_null())
        {
          destroyed_render_lights_.push_back(light_id);
        }
        render_lights_.remove(e);
      }
      if (e == render_camera_)
      {
        render_camera_ = EntityId::Null();
      }
      entity_manager_.destroy(e);
    }
  }

  void World::reparent_entity(EntityId entity_id, EntityId new_parent_id)
  {
    entity_manager_.reparent(entity_id, new_parent_id);
    entity_manager_.set_local_transform(
      entity_id,
      entity_manager_.local_transform_ref(entity_id),
      [this](EntityId e)
      {
        mark_transform_dirty(e);
      });
  }

  auto World::is_alive(EntityId entity_id) const -> b8
  {
    return entity_manager_.is_alive(entity_id);
  }

  auto World::root_entity_id() const -> EntityId
  {
    return entity_manager_.root_entity_id();
  }

  auto World::parent_of(EntityId entity_id) const -> EntityId
  {
    return entity_manager_.hierarchy_data_ref(entity_id).parent;
  }

  auto World::first_child_of(EntityId entity_id) const -> EntityId
  {
    return entity_manager_.hierarchy_data_ref(entity_id).first_child;
  }

  auto World::next_sibling_of(EntityId entity_id) const -> EntityId
  {
    return entity_manager_.hierarchy_data_ref(entity_id).next_sibling;
  }

  auto World::entity_name(EntityId entity_id) const -> StringView
  {
    return entity_manager_.name_ref(entity_id).cview();
  }

  void World::set_entity_name(EntityId entity_id, StringView name)
  {
    entity_manager_.name_ref(entity_id) = String::From(name);
  }

  auto World::local_transform_cref(EntityId entity_id) const -> const mat4f32&
  {
    return entity_manager_.local_transform_ref(entity_id);
  }

  auto World::world_transform_cref(EntityId entity_id) const -> const mat4f32&
  {
    return entity_manager_.world_transform_ref(entity_id);
  }

  auto World::normal_transform_cref(EntityId entity_id) const -> const mat4f32&
  {
    return entity_manager_.normal_transform_ref(entity_id);
  }

  void World::set_local_transform(EntityId entity_id, const mat4f32& local_transform)
  {
    entity_manager_.set_local_transform(
      entity_id,
      local_transform,
      [this](EntityId e)
      {
        mark_transform_dirty(e);
      });
  }

  void World::set_world_transform(EntityId entity_id, const mat4f32& world_transform)
  {
    entity_manager_.set_world_transform(
      entity_id,
      world_transform,
      [this](EntityId e)
      {
        mark_transform_dirty(e);
      });
  }

  void World::set_local_trs(EntityId entity_id, const TransformTRS& trs)
  {
    set_local_transform(
      entity_id, math::compose_transform(trs.position, trs.rotation, trs.scale));
  }

  void World::add_renderable(EntityId entity_id, const RenderableComponent& component)
  {
    asset_registry_->retain_mesh(component.mesh_id);
    for (const MaterialAssetId mat_id : component.material_overrides)
    {
      asset_registry_->retain_material(mat_id);
    }

    RenderableComponent copy;
    copy.mesh_id = component.mesh_id;
    copy.visible = component.visible;
    copy.material_overrides.reserve(component.material_overrides.size());
    for (const MaterialAssetId mat_id : component.material_overrides)
    {
      copy.material_overrides.push_back(mat_id);
    }

    entity_manager_.add_component<RenderableComponent>(entity_id, std::move(copy));
    dirty_renderables_.push_back(entity_id);
  }

  void World::set_renderable_mesh(EntityId entity_id, MeshAssetId mesh_id)
  {
    auto& comp = entity_manager_.component_ref<RenderableComponent>(entity_id);
    if (comp.mesh_id == mesh_id)
    {
      return;
    }
    asset_registry_->retain_mesh(mesh_id);
    asset_registry_->release_mesh(comp.mesh_id);
    comp.mesh_id = mesh_id;

    for (const MaterialAssetId mat_id : comp.material_overrides)
    {
      asset_registry_->release_material(mat_id);
    }
    comp.material_overrides.clear();
    dirty_renderables_.push_back(entity_id);
  }

  void World::set_renderable_material_override(
    EntityId entity_id, u32 sub_mesh_index, MaterialAssetId material_id)
  {
    auto& comp = entity_manager_.component_ref<RenderableComponent>(entity_id);
    if (comp.material_overrides.size() <= sub_mesh_index)
    {
      const usize old_size = comp.material_overrides.size();
      comp.material_overrides.resize(sub_mesh_index + 1);
      for (usize i = old_size; i < comp.material_overrides.size(); ++i)
      {
        comp.material_overrides[i] = MaterialAssetId::Null();
      }
    }
    asset_registry_->retain_material(material_id);
    asset_registry_->release_material(comp.material_overrides[sub_mesh_index]);
    comp.material_overrides[sub_mesh_index] = material_id;
    dirty_renderables_.push_back(entity_id);
  }

  void World::set_renderable_visible(EntityId entity_id, b8 visible)
  {
    auto& comp = entity_manager_.component_ref<RenderableComponent>(entity_id);
    if (comp.visible != visible)
    {
      comp.visible = visible;
      dirty_renderables_.push_back(entity_id);
    }
  }

  void World::remove_renderable(EntityId entity_id)
  {
    if (!entity_manager_.has_component<RenderableComponent>(entity_id))
    {
      return;
    }
    const auto& comp = entity_manager_.component_ref<RenderableComponent>(entity_id);
    asset_registry_->release_mesh(comp.mesh_id);
    for (const MaterialAssetId mat_id : comp.material_overrides)
    {
      asset_registry_->release_material(mat_id);
    }
    entity_manager_.remove_component<RenderableComponent>(entity_id);

    if (render_instances_.contains(entity_id))
    {
      const auto state = render_instances_[entity_id];
      if (!state.instance_id.is_null())
      {
        destroyed_render_instances_.push_back(state.instance_id);
      }
      render_instances_.remove(entity_id);
    }
  }

  auto World::try_get_renderable(EntityId entity_id) const -> MaybeNull<const RenderableComponent*>
  {
    if (entity_manager_.has_component<RenderableComponent>(entity_id))
    {
      return &entity_manager_.component_ref<RenderableComponent>(entity_id);
    }
    return nilopt;
  }

  void World::add_light(EntityId entity_id, const LightComponent& light)
  {
    entity_manager_.add_component<LightComponent>(entity_id, light);
    dirty_lights_.push_back(entity_id);
  }

  void World::set_light(EntityId entity_id, const LightComponent& light)
  {
    entity_manager_.component_ref<LightComponent>(entity_id) = light;
    dirty_lights_.push_back(entity_id);
  }

  void World::remove_light(EntityId entity_id)
  {
    if (!entity_manager_.has_component<LightComponent>(entity_id))
    {
      return;
    }
    entity_manager_.remove_component<LightComponent>(entity_id);
    if (render_lights_.contains(entity_id))
    {
      const auto light_id = render_lights_[entity_id];
      if (!light_id.is_null())
      {
        destroyed_render_lights_.push_back(light_id);
      }
      render_lights_.remove(entity_id);
    }
  }

  auto World::try_get_light(EntityId entity_id) const -> MaybeNull<const LightComponent*>
  {
    if (entity_manager_.has_component<LightComponent>(entity_id))
    {
      return &entity_manager_.component_ref<LightComponent>(entity_id);
    }
    return nilopt;
  }

  auto World::create_camera_entity(const CameraEntityDesc& desc) -> EntityId
  {
    const EntityId entity_id = create_entity({
      .name             = desc.name,
      .local_transform  = math::inverse(math::look_at(
        desc.camera_transform.position, desc.camera_transform.target, desc.camera_transform.up)),
      .parent_entity_id = desc.parent_entity_id,
    });
    entity_manager_.add_component<CameraComponent>(entity_id, desc.camera_component);
    return entity_id;
  }

  void World::add_camera(EntityId entity_id, const CameraComponent& camera)
  {
    entity_manager_.add_component<CameraComponent>(entity_id, camera);
  }

  void World::set_camera(EntityId entity_id, const CameraComponent& camera)
  {
    entity_manager_.component_ref<CameraComponent>(entity_id) = camera;
  }

  auto World::try_get_camera(EntityId entity_id) const -> MaybeNull<const CameraComponent*>
  {
    if (entity_manager_.has_component<CameraComponent>(entity_id))
    {
      return &entity_manager_.component_ref<CameraComponent>(entity_id);
    }
    return nilopt;
  }

  void World::set_render_camera_entity_id(EntityId entity_id)
  {
    render_camera_ = entity_id;
  }

  auto World::render_instance_id(EntityId entity) const -> RenderInstanceId
  {
    return render_instances_.contains(entity) ? render_instances_[entity].instance_id
                                              : RenderInstanceId::Null();
  }

  auto World::snapshot_render_entities() const -> Vector<EntityId>
  {
    // Instance slots can be recycled before an asynchronous GPU pick arrives.
    auto entities = Vector<EntityId>::WithCapacity(render_instances_.size());
    for_each_component<RenderableComponent>(
      [&](const RenderableComponent&, EntityId entity)
      {
        const auto instance = render_instance_id(entity);
        if (instance.is_null())
        {
          return;
        }
        const auto slot = instance.index();
        while (slot >= entities.size())
        {
          entities.push_back(EntityId::Null());
        }
        entities[slot] = entity;
      });
    return entities;
  }

  void World::sync_to_render_scene(NotNull<RenderScene*> render_scene)
  {
    for (const RenderInstanceId id : destroyed_render_instances_)
    {
      render_scene->destroy_instance(id);
    }
    destroyed_render_instances_.clear();

    for (const RenderLightId id : destroyed_render_lights_)
    {
      render_scene->destroy_light(id);
    }
    destroyed_render_lights_.clear();

    for (const EntityId e : dirty_renderables_)
    {
      if (!entity_manager_.is_alive(e) || !entity_manager_.has_component<RenderableComponent>(e))
      {
        continue;
      }
      const auto& comp              = entity_manager_.component_ref<RenderableComponent>(e);
      const RenderMeshId render_mesh = asset_registry_->get_render_mesh_id(comp.mesh_id);

      Vector<RenderMaterialId> render_overrides;
      render_overrides.reserve(comp.material_overrides.size());
      for (const MaterialAssetId mat_id : comp.material_overrides)
      {
        render_overrides.push_back(asset_registry_->get_render_material_id(mat_id));
      }

      const b8 has_existing = render_instances_.contains(e);
      if (has_existing && render_instances_[e].synced_mesh_id == comp.mesh_id)
      {
        const RenderInstanceId inst_id = render_instances_[e].instance_id;
        if (!inst_id.is_null())
        {
          render_scene->update_instance_materials(inst_id, render_overrides.cspan());
          render_scene->set_instance_visible(inst_id, comp.visible);
        }
      } else
      {
        if (has_existing)
        {
          if (!render_instances_[e].instance_id.is_null())
          {
            render_scene->destroy_instance(render_instances_[e].instance_id);
          }
          render_instances_.remove(e);
        }
        if (!render_mesh.is_null())
        {
          const RenderInstanceId inst_id = render_scene->create_instance(RenderInstanceDesc{
            .mesh_id            = render_mesh,
            .material_overrides = render_overrides.cspan(),
            .world_transform    = entity_manager_.world_transform_ref(e),
            .normal_transform   = entity_manager_.normal_transform_ref(e),
            .visible            = comp.visible,
          });
          render_instances_.insert(
            e, RenderableSyncState{.instance_id = inst_id, .synced_mesh_id = comp.mesh_id});
        }
      }
    }
    dirty_renderables_.clear();

    for (const EntityId e : dirty_transforms_)
    {
      if (!entity_manager_.is_alive(e))
      {
        continue;
      }
      if (render_instances_.contains(e))
      {
        const RenderInstanceId inst_id = render_instances_[e].instance_id;
        if (!inst_id.is_null())
        {
          render_scene->update_instance_transform(
            inst_id, entity_manager_.world_transform_ref(e), entity_manager_.normal_transform_ref(e));
        }
      }
      if (entity_manager_.has_component<LightComponent>(e))
      {
        dirty_lights_.push_back(e);
      }
    }
    dirty_transforms_.clear();

    for (const EntityId e : dirty_lights_)
    {
      if (!entity_manager_.is_alive(e) || !entity_manager_.has_component<LightComponent>(e))
      {
        continue;
      }
      const auto& comp            = entity_manager_.component_ref<LightComponent>(e);
      const auto& world_transform = entity_manager_.world_transform_ref(e);
      const GPULightInstance gpu_light = {
        .radiation_type  = to_underlying(comp.type),
        .position        = world_transform.col(3).xyz(),
        .direction       = world_transform.col(2).xyz(),
        .intensity       = comp.color * comp.intensity,
        .cos_outer_angle = math::cos(comp.outer_angle),
        .cos_inner_angle = math::cos(comp.inner_angle),
      };

      if (render_lights_.contains(e))
      {
        render_scene->update_light(render_lights_[e], gpu_light);
      } else
      {
        const RenderLightId light_id = render_scene->create_light(gpu_light);
        render_lights_.insert(e, light_id);
      }
    }
    dirty_lights_.clear();

    if (
      !render_camera_.is_null() && entity_manager_.is_alive(render_camera_) &&
      entity_manager_.has_component<CameraComponent>(render_camera_))
    {
      const auto& cam = entity_manager_.component_ref<CameraComponent>(render_camera_);
      render_scene->set_camera(RenderCameraDesc{
        .world_transform = entity_manager_.world_transform_ref(render_camera_),
        .fovy            = cam.fovy,
        .near_z          = cam.near_z,
        .far_z           = cam.far_z,
        .aspect_ratio    = cam.aspect_ratio,
      });
    }
  }
}
