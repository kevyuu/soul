#include "entity_property_panel.h"

#include "core/flag_map.h"
#include "ecs.h"
#include "editor/gui/coordinates.h"
#include "editor/gui/widgets.h"
#include "editor/store.h"

#include "app/gui.h"
#include "app/icons.h"
#include "type.shared.hlsl"

#include <imgui/imgui.h>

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
        gui::property_text("Name", store_->world_cref().entity_name(active_entity_id));
        const auto* entity = reinterpret_cast<const void*>(active_entity_id.to_underlying());
        if (gui::section("Local Transform", gui::section_icon::LOCAL))
        {
          ImGui::PushID(entity);
          auto local = store_->world_cref().local_transform_cref(active_entity_id);
          if (gui::transform_input("local", std::span<float, 16>(local.data(), 16)))
          {
            store_->set_local_transform(active_entity_id, local);
          }
          ImGui::PopID();
        }
        if (gui::section("World Transform", gui::section_icon::WORLD))
        {
          ImGui::PushID(entity);
          auto world = store_->world_cref().world_transform_cref(active_entity_id);
          if (gui::transform_input("world", std::span<float, 16>(world.data(), 16)))
          {
            store_->set_world_transform(active_entity_id, world);
          }
          ImGui::PopID();
        }

        const MaybeNull<const RenderableComponent*> renderable_opt =
          store_->world_cref().try_get_renderable(active_entity_id);
        if (renderable_opt.is_some())
        {
          if (gui::section("Renderable", gui::section_icon::MESH))
          {
            const auto& comp = *renderable_opt.some_ref();
            b8 visible       = comp.visible;
            if (gui::property("Visible", visible))
            {
              store_->set_renderable_visible(active_entity_id, visible);
            }
            if (store_->asset_registry_cref().is_valid_mesh(comp.mesh_id))
            {
              gui::property_text(
                "Mesh", store_->asset_registry_cref().mesh_cref(comp.mesh_id).name.cview());
            }
            if (gui->button("Remove Renderable"_str))
            {
              store_->remove_renderable(active_entity_id);
            }
          }
          if (
            store_->world_cref().try_get_renderable(active_entity_id).is_some() &&
            store_->asset_registry_cref().is_valid_mesh(renderable_opt.some_ref()->mesh_id) &&
            gui::section("Materials", gui::section_icon::MATERIAL))
          {
            materials_.draw(*store_, active_entity_id);
          }
        }

        const MaybeNull<const LightComponent*> light_comp_opt =
          store_->world_cref().try_get_light(active_entity_id);
        if (light_comp_opt.is_some())
        {
          if (gui::section("Light", gui::section_icon::LIGHT))
          {
            LightComponent light_component = *light_comp_opt.some_ref();
            static constexpr FlagMap<LightRadiationType, CompStr> light_radiation_label = {
              "Point"_str,
              "Directional"_str,
              "Spot"_str,
            };
            b8 is_light_component_change = false;
            if (
              gui::begin_dropdown(
                "Light Type", light_radiation_label[light_component.type].c_str()))
            {
              for (const auto light_type : FlagIter<LightRadiationType>())
              {
                const b8 is_selected = (light_component.type == light_type);
                if (gui::dropdown_option(light_radiation_label[light_type].c_str(), is_selected))
                {
                  is_light_component_change = true;
                  light_component.type      = light_type;
                }
              }
              gui::end_dropdown();
            }

            if (
              light_component.type == LightRadiationType::DIRECTIONAL ||
              light_component.type == LightRadiationType::SPOT)
            {
              ImGui::PushID(entity);
              auto world = store_->world_cref().world_transform_cref(active_entity_id);
              if (gui::light_direction_input("Direction", std::span<float, 16>(world.data(), 16)))
              {
                store_->set_world_transform(active_entity_id, world);
              }
              ImGui::PopID();
            }

            ImGui::PushID(entity);
            is_light_component_change |= gui::color_field("Color", light_component.color.data);
            is_light_component_change |= gui::property("Intensity", light_component.intensity);

            if (light_component.type == LightRadiationType::SPOT)
            {
              is_light_component_change |=
                gui::property("Outer Angle", light_component.outer_angle);
              is_light_component_change |=
                gui::property("Inner Angle", light_component.inner_angle);
            }

            ImGui::PopID();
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
