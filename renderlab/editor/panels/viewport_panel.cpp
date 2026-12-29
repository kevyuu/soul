#include "editor/panels/viewport_panel.h"
#include "app/input_state.h"
#include "camera_controller.h"
#include "core/matrix.h"
#include "core/type.h"
#include "editor/store.h"

#include "app/gui.h"
#include "gpu/render_graph.h"
#include "type.shared.hlsl"

#include <algorithm>

namespace renderlab
{
  ViewportPanel::ViewportPanel(NotNull<EditorStore*> store)
      : store_(store),
        picker_(store->render_scene_cref().get_gpu_system()),
        outline_(store->render_scene_cref().get_gpu_system())
  {
  }

  void ViewportPanel::render(NotNull<app::Gui*> gui, gpu::RenderGraph& graph)
  {
    picker_.resolve(*store_);
    const bool visible    = gui->begin_viewport(LABEL);
    const auto available  = gui->get_content_region_avail();
    const auto resolution = store_->render_scene_cref().get_display_size();
    if (
      visible && store_->ready() && available.x > 0 && available.y > 0 && resolution.x &&
      resolution.y)
    {
      const auto origin        = gui->get_cursor_screen_pos();
      const auto fit           = std::min(available.x / resolution.x, available.y / resolution.y);
      const vec2f32 image_size = {resolution.x * fit, resolution.y * fit};
      const auto image_pos     = origin + (available - image_size) * .5f;
      const auto output        = store_->get_render_output();
      auto selected           = store_->get_selected_entity();
      const auto& scene_world = store_->world_cref();
      const auto camera_id    = scene_world.render_camera_entity_id();
      icons_.clear();
      icon_entities_.clear();
      if (output.is_valid())
      {
        gui->set_cursor_screen_pos(image_pos);
        gui->image(output, image_size);
        const auto instance = scene_world.render_instance_id(selected);
        const auto renderable = scene_world.try_get_renderable(selected);
        if (!instance.is_null() && renderable.is_some() && renderable.some_ref()->visible)
        {
          const vec2u32 display_size = {
            std::max(1u, u32(image_size.x + .5f)), std::max(1u, u32(image_size.y + .5f))};
          const auto overlay = outline_.submit(
            graph, store_->render_scene_cref(), instance,
            store_->active_render_pipeline_ref().scene_depth(), display_size);
          gui->set_cursor_screen_pos(image_pos);
          gui->image(overlay, image_size);
        }

        const auto add_icon = [&](EntityId entity, app::Gui::NodeKind kind)
        {
          const auto position = scene_world.world_transform_cref(entity).col(3);
          icons_.push_back({kind, position.x, position.y, position.z, entity == selected});
          icon_entities_.push_back(entity);
        };
        scene_world.for_each_component<LightComponent>(
          [&](const LightComponent&, EntityId entity)
          {
            add_icon(entity, app::Gui::NodeKind::LIGHT);
          });
        scene_world.for_each_component<CameraComponent>(
          [&](const CameraComponent&, EntityId entity)
          {
            if (entity != camera_id)
            {
              add_icon(entity, app::Gui::NodeKind::CAMERA);
            }
          });
      }
      const bool manipulate =
        output.is_valid() && !selected.is_null() && store_->world_cref().is_alive(selected);
      auto world = manipulate ? store_->world_cref().world_transform_cref(selected) : mat4f32{};
      const auto camera = store_->render_scene_cref().get_render_camera_data();
      const auto input  = gui->viewport_tools(
        tools_,
        image_pos,
        image_size,
        {f32(resolution.x), f32(resolution.y)},
        camera.proj_view_mat_no_jitter,
        manipulate ? &world : nullptr,
        selected.to_underlying(),
        icons_);
      if (input.gizmo_active)
      {
        picker_.cancel();
      }
      if (input.transformed)
      {
        store_->set_world_transform(selected, world);
      } else if (input.pick && output.is_valid())
      {
        if (input.hovered_icon >= 0)
        {
          store_->select_entity(icon_entities_[input.hovered_icon]);
        } else
        {
          const auto uv = (gui->get_mouse_pos() - image_pos) / image_size;
          const auto pixel = vec2u32(
            std::min(u32(uv.x * resolution.x), resolution.x - 1),
            std::min(u32(uv.y * resolution.y), resolution.y - 1));
          picker_.submit(*store_, graph, pixel);
        }
      }

      const auto delta_time = gui->get_delta_time();
      if (input.navigate && store_->world_cref().is_alive(camera_id))
      {
        const auto camera_model_mat = store_->world_cref().world_transform_cref(camera_id);
        const auto mouse_uv_delta   = gui->get_mouse_delta() / vec2f32(image_size.x, image_size.y);
        const auto wheel            = gui->get_mouse_wheel_delta();
        const bool dragging = gui->is_mouse_dragging(app::MouseButton::MIDDLE) &&
                              any(mouse_uv_delta != vec2f32(0, 0));
        const bool mouse_moved_camera = dragging || wheel != 0.0f;
        if (
          gui->is_key_down(app::KeyboardKey::LEFT_ALT) ||
          gui->is_key_down(app::KeyboardKey::RIGHT_ALT))
        {
          const auto selected_entity_id = store_->get_selected_entity();
          const auto target             = [&]()
          {
            if (selected_entity_id.is_null())
            {
              return vec3f32(0, 0, 0);
            } else
            {
              const auto selected_entity_mat =
                store_->world_cref().world_transform_cref(selected_entity_id);
              return selected_entity_mat.col(3).xyz();
            }
          }();

          auto camera_controller = OrbitCameraController(orbit_config_, camera_model_mat, target);

          if (dragging)
          {
            camera_controller.orbit(mouse_uv_delta);
          } else if (wheel != 0.0f)
          {
            camera_controller.zoom(wheel);
          }
          if (mouse_moved_camera)
          {
            store_->set_world_transform(camera_id, camera_controller.get_model_matrix());
          }

        } else if (
          gui->is_key_down(app::KeyboardKey::LEFT_SHIFT) ||
          gui->is_key_down(app::KeyboardKey::RIGHT_SHIFT))
        {
          auto camera_controller = MapCameraController(map_config_, camera_model_mat);
          if (dragging)
          {
            camera_controller.pan(mouse_uv_delta);
          } else if (wheel != 0.0f)
          {
            camera_controller.zoom(wheel);
          }
          vec2f32 pan(0, 0);
          if (gui->is_key_down(app::KeyboardKey::W))
          {
            pan.y = 0.3f;
          } else if (gui->is_key_down(app::KeyboardKey::S))
          {
            pan.y = -0.3f;
          } else if (gui->is_key_down(app::KeyboardKey::A))
          {
            pan.x = 0.3f;
          } else if (gui->is_key_down(app::KeyboardKey::D))
          {
            pan.x = -0.3f;
          }
          if (mouse_moved_camera || any(pan != vec2f32(0, 0)))
          {
            camera_controller.pan(pan * delta_time);
            store_->set_world_transform(camera_id, camera_controller.get_model_matrix());
          }
        } else
        {
          auto camera_controller = FlightCameraController(flight_config_, camera_model_mat);
          if (dragging)
          {
            camera_controller.pan(mouse_uv_delta);
          }
          auto zoom = wheel;
          if (gui->is_key_down(app::KeyboardKey::W))
          {
            zoom += delta_time;
          } else if (input.flying_backward)
          {
            zoom -= delta_time;
          }
          if (zoom != 0.0f)
          {
            camera_controller.zoom(zoom);
          }
          if (dragging || zoom != 0.0f)
          {
            store_->set_world_transform(camera_id, camera_controller.get_model_matrix());
          }
        }
      }

      if (input.navigate && gui->is_key_pressed(soul::app::KeyboardKey::T))
      {
        gui->open_popup("Add Entity"_str);
      }
      if (gui->begin_popup("Add Entity"_str))
      {
        gui->separator_text("Add Entity"_str);
        if (gui->menu_item("Empty"_str))
        {
          store_->create_entity();
        }
        if (gui->begin_menu("Light"_str))
        {
          if (gui->menu_item("Point"_str))
          {
            store_->create_light_entity(LightRadiationType::POINT);
          }
          if (gui->menu_item("Spot"_str))
          {
            store_->create_light_entity(LightRadiationType::SPOT);
          }
          if (gui->menu_item("Directional"_str))
          {
            store_->create_light_entity(LightRadiationType::DIRECTIONAL);
          }
          gui->end_menu();
        }
        gui->end_popup();
      }
    }
    gui->end_window();
  }
} // namespace renderlab
