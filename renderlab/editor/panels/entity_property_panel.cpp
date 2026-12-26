#include "entity_property_panel.h"

#include "core/flag_map.h"
#include "ecs.h"
#include "editor/store.h"

#include "app/gui.h"
#include "app/icons.h"
#include "type.shared.hlsl"


namespace renderlab
{
  EntityPropertyPanel::EntityPropertyPanel(NotNull<EditorStore*> store) : store_(store) {}

  void EntityPropertyPanel::on_gui_render(NotNull<app::Gui*> gui)
  {
    if (gui->begin_window(LABEL, vec2f32(1400, 1040), vec2f32(20, 40)))
    {
      gui->button(ICON_MD_SEARCH);
      auto active_entity_id = store_->get_selected_entity();
      if (!active_entity_id.is_null() && store_->world_cref().is_alive(active_entity_id))
      {
        gui->property_text("Name"_str, store_->world_cref().entity_name(active_entity_id));
        const auto entity = active_entity_id.to_underlying();
        if (gui->section("Local Transform"_str, ICON_MD_OPEN_WITH))
        {
          gui->push_id(entity);
          auto local = store_->world_cref().local_transform_cref(active_entity_id);
          if (gui->transform_input("local"_str, &local))
          {
            store_->set_local_transform(active_entity_id, local);
          }
          gui->pop_id();
        }
        if (gui->section("World Transform"_str, ICON_MD_PUBLIC))
        {
          gui->push_id(entity);
          auto world = store_->world_cref().world_transform_cref(active_entity_id);
          if (gui->transform_input("world"_str, &world))
          {
            store_->set_world_transform(active_entity_id, world);
          }
          gui->pop_id();
        }

        const MaybeNull<const RenderableComponent*> renderable_opt =
          store_->world_cref().try_get_renderable(active_entity_id);
        if (renderable_opt.is_some())
        {
          if (gui->section("Renderable"_str, ICON_MD_VIEW_IN_AR))
          {
            const auto& comp = *renderable_opt.some_ref();
            b8 visible       = comp.visible;
            if (gui->property("Visible"_str, &visible))
            {
              store_->set_renderable_visible(active_entity_id, visible);
            }
            if (store_->asset_registry_cref().is_valid_mesh(comp.mesh_id))
            {
              gui->property_text(
                "Mesh"_str, store_->asset_registry_cref().mesh_cref(comp.mesh_id).name.cview());
            }
            if (gui->button("Remove Renderable"_str))
            {
              store_->remove_renderable(active_entity_id);
            }
          }
          if (store_->world_cref().try_get_renderable(active_entity_id).is_some() &&
              store_->asset_registry_cref().is_valid_mesh(renderable_opt.some_ref()->mesh_id) &&
              gui->section("Materials"_str, ICON_MD_PALETTE))
          {
            materials_.draw(*gui, *store_, active_entity_id);
          }
        }

        const MaybeNull<const LightComponent*> light_comp_opt =
          store_->world_cref().try_get_light(active_entity_id);
        if (light_comp_opt.is_some())
        {
          if (gui->section("Light"_str, ICON_MD_LIGHTBULB))
          {
            LightComponent light_component = *light_comp_opt.some_ref();
            static constexpr FlagMap<LightRadiationType, CompStr> light_radiation_label = {
              "Point"_str,
              "Directional"_str,
              "Spot"_str,
            };
            b8 is_light_component_change = false;
            if (gui->begin_dropdown("Light Type"_str, light_radiation_label[light_component.type]))
            {
              for (const auto light_type : FlagIter<LightRadiationType>())
              {
                const b8 is_selected = (light_component.type == light_type);
                if (gui->dropdown_option(light_radiation_label[light_type], is_selected))
                {
                  is_light_component_change = true;
                  light_component.type      = light_type;
                }
              }
              gui->end_dropdown();
            }

            if (
              light_component.type == LightRadiationType::DIRECTIONAL ||
              light_component.type == LightRadiationType::SPOT)
            {
              gui->push_id(entity);
              auto world = store_->world_cref().world_transform_cref(active_entity_id);
              if (gui->light_direction_input("Direction"_str, &world))
              {
                store_->set_world_transform(active_entity_id, world);
              }
              gui->pop_id();
            }

            gui->push_id(entity);
            is_light_component_change |= gui->color_field("Color"_str, &light_component.color);
            is_light_component_change |= gui->property("Intensity"_str, &light_component.intensity);

            if (light_component.type == LightRadiationType::SPOT)
            {
              is_light_component_change |=
                gui->property("Outer Angle"_str, &light_component.outer_angle);
              is_light_component_change |=
                gui->property("Inner Angle"_str, &light_component.inner_angle);
            }

            gui->pop_id();
            if (is_light_component_change)
            {
              store_->set_light_component(active_entity_id, light_component);
            }
          }
        }
      }
    }
    gui->end_window();
  }
} // namespace renderlab
