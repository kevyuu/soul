#include "editor/store.h"

#include "app/gui.h"
#include "core/compiler.h"
#include "core/matrix.h"
#include "hybrid_render_pipeline.h"
#include "render_pipeline.h"
#include "type.h"
#include "type.shared.hlsl"

namespace renderlab
{
  EditorStore::EditorStore(
    NotNull<World*> world,
    NotNull<AssetRegistry*> asset_registry,
    NotNull<RenderScene*> render_scene)
      : world_(world),
        asset_registry_(asset_registry),
        render_scene_(render_scene),
        render_pipeline_(HybridRenderPipeline::Create(render_scene)),
        active_entity_id_(EntityId::Null())
  {
  }

  void EditorStore::import(const Path& path, bool startup)
  {
    if (importer_)
    {
      return;
    }
    import_path_ = path.clone();
    startup_     = startup;
    retry_       = false;
    message_.clear();
    importer_ = std::make_unique<GLTFImporter>(import_path_, world_, asset_registry_, !ready_);
  }

  auto EditorStore::update_import() -> bool
  {
    if (!importer_ || !importer_->poll())
    {
      return false;
    }
    retry_ = importer_->error() != nullptr;
    if (retry_)
    {
      message_ = String::From(importer_->error());
    } else
    {
      ready_ = true;
      if (importer_->warnings())
      {
        message_ = String::Format(
          "Used fallback images for {} missing or unreadable textures.", importer_->warnings());
      }
    }
    importer_.reset();
    return startup_ && !retry_;
  }

  void EditorStore::render_import(NotNull<app::Gui*> gui)
  {
    if (!gui->is_popup_open("Scene import"_str))
    {
      if (!importer_ && message_.size() == 0)
      {
        return;
      }
      gui->open_popup("Scene import"_str);
    }
    if (!gui->begin_popup_modal(
          "Scene import"_str, nullptr, {app::Gui::WindowFlag::ALWAYS_AUTO_RESIZE}))
    {
      return;
    }
    gui->push_text_wrap_pos(440);
    gui->text(StringView(import_path_.string().c_str()));
    if (importer_)
    {
      gui->text(importer_->status().cview());
      gui->progress_bar(importer_->progress(), {430, 0});
      if (!importer_->error() && gui->button("Cancel"_str))
      {
        importer_->cancel();
      }
    } else if (message_.size() == 0)
    {
      gui->progress_bar(1.f, {430, 0});
      gui->close_current_popup();
    } else
    {
      gui->text(message_.cview());
      if (retry_)
      {
        if (gui->button("Retry"_str))
        {
          import(import_path_, startup_);
        }
        gui->same_line();
      }
      if (gui->button("Dismiss"_str))
      {
        message_.clear();
        gui->close_current_popup();
      }
    }
    gui->pop_text_wrap_pos();
    gui->end_popup();
  }

  void EditorStore::set_world_transform(EntityId entity_id, const mat4f32& world_transform)
  {
    world_->set_world_transform(entity_id, world_transform);
  }

  void EditorStore::set_local_transform(EntityId entity_id, const mat4f32& local_transform)
  {
    world_->set_local_transform(entity_id, local_transform);
  }

  auto EditorStore::active_render_pipeline_ref() -> RenderPipeline&
  {
    return render_pipeline_;
  }

  auto EditorStore::active_render_pipeline_ref() const -> const RenderPipeline&
  {
    return render_pipeline_;
  }

  auto EditorStore::get_render_output() const -> gpu::TextureNodeID
  {
    return render_pipeline_.get_output();
  }

  void EditorStore::select_entity(EntityId entity_id)
  {
    active_entity_id_ = entity_id;
  }

  auto EditorStore::get_selected_entity() const -> EntityId
  {
    if (!world_->is_alive(active_entity_id_))
    {
      return EntityId::Null();
    }
    return active_entity_id_;
  }

  void EditorStore::create_entity()
  {
    const EntityId parent =
      world_->is_alive(active_entity_id_) ? active_entity_id_ : world_->root_entity_id();
    active_entity_id_ = world_->create_entity(EntityDesc{
      .name             = "Entity"_str,
      .local_transform  = mat4f32::Identity(),
      .parent_entity_id = parent,
    });
  }

  void EditorStore::create_renderable_entity(MeshAssetId mesh_id)
  {
    const EntityId parent =
      world_->is_alive(active_entity_id_) ? active_entity_id_ : world_->root_entity_id();
    const StringView mesh_name =
      asset_registry_->is_valid_mesh(mesh_id) ? asset_registry_->mesh_cref(mesh_id).name.cview()
                                              : "Renderable"_str;
    const EntityId id = world_->create_entity(EntityDesc{
      .name             = mesh_name,
      .local_transform  = mat4f32::Identity(),
      .parent_entity_id = parent,
    });
    RenderableComponent comp;
    comp.mesh_id = mesh_id;
    world_->add_renderable(id, comp);
    active_entity_id_ = id;
  }

  void EditorStore::destroy_entity(EntityId entity_id)
  {
    if (entity_id == active_entity_id_)
    {
      active_entity_id_ = EntityId::Null();
    }
    world_->destroy_entity(entity_id);
  }

  void EditorStore::rename_entity(EntityId entity_id, StringView name)
  {
    world_->set_entity_name(entity_id, name);
  }

  void EditorStore::reparent_entity(EntityId entity_id, EntityId parent)
  {
    world_->reparent_entity(entity_id, parent);
    select_entity(entity_id);
  }

  void EditorStore::set_renderable_mesh(EntityId entity_id, MeshAssetId mesh_id)
  {
    world_->set_renderable_mesh(entity_id, mesh_id);
  }

  void EditorStore::set_material_override(EntityId entity, u32 slot, MaterialAssetId material)
  {
    world_->set_renderable_material_override(entity, slot, material);
  }

  void EditorStore::set_local_material(EntityId entity, u32 slot, const MaterialAssetDesc& material)
  {
    const auto id = asset_registry_->create_material(material);
    set_material_override(entity, slot, id);
    asset_registry_->release_material(id);
  }

  void EditorStore::set_renderable_visible(EntityId entity_id, b8 visible)
  {
    world_->set_renderable_visible(entity_id, visible);
  }

  void EditorStore::remove_renderable(EntityId entity_id)
  {
    world_->remove_renderable(entity_id);
  }

  void EditorStore::create_light_entity(LightRadiationType radiation_type)
  {
    const EntityId parent =
      world_->is_alive(active_entity_id_) ? active_entity_id_ : world_->root_entity_id();
    const auto entity_id = world_->create_entity(EntityDesc{
      .name             = "Light"_str,
      .local_transform  = mat4f32::Identity(),
      .parent_entity_id = parent,
    });
    const auto light_component = [&]()
    {
      switch (radiation_type)
      {
      case LightRadiationType::POINT:
        return LightComponent::Point({1.0_f32, 1.0_f32, 1.0_f32}, 100.0_f32);
      case LightRadiationType::SPOT:
        return LightComponent::Spot({1.0_f32, 1.0_f32, 1.0_f32}, 100.0_f32, 45.0_f32, 60.0_f32);
      case LightRadiationType::DIRECTIONAL:
        return LightComponent::Directional({1.0_f32, 1.0_f32, 1.0_f32}, 100.0_f32);
      case LightRadiationType::COUNT: unreachable(); return LightComponent{};
      }
    }();
    world_->add_light(entity_id, light_component);
    active_entity_id_ = entity_id;
  }

  void EditorStore::set_light_component(EntityId entity_id, const LightComponent& light_comp)
  {
    world_->set_light(entity_id, light_comp);
  }

  auto EditorStore::get_env_map_setting() -> EnvMapSetting
  {
    return render_scene_->get_env_map_setting();
  }

  void EditorStore::set_env_map_setting(const EnvMapSetting& env_map_setting)
  {
    render_scene_->set_env_map_setting(env_map_setting);
  }

  auto EditorStore::get_render_setting() -> RenderSetting
  {
    return render_scene_->get_render_setting();
  }

  void EditorStore::set_render_setting(const RenderSetting& render_setting)
  {
    render_scene_->set_render_setting(render_setting);
  }
} // namespace renderlab
