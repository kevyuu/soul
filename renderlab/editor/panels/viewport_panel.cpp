#include "editor/panels/viewport_panel.h"
#include "app/input_state.h"
#include "camera_controller.h"
#include "core/matrix.h"
#include "core/type.h"
#include "editor/store.h"

#include "app/gui.h"
#include "gpu/render_graph.h"
#include "type.shared.hlsl"
#include <imgui/imgui.h>

#include <algorithm>

namespace renderlab
{
  ViewportPanel::ViewportPanel(NotNull<EditorStore*> store) : store_(store) {}

  void ViewportPanel::on_gui_render(NotNull<app::Gui*> gui)
  {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    const bool visible = ImGui::Begin(
      LABEL.c_str(), nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const auto available  = ImGui::GetContentRegionAvail();
    const auto resolution = store_->render_scene_cref().get_viewport();
    if (
      visible && store_->ready() && available.x > 0 && available.y > 0 && resolution.x &&
      resolution.y)
    {
      const auto origin       = ImGui::GetCursorScreenPos();
      const auto fit          = std::min(available.x / resolution.x, available.y / resolution.y);
      const ImVec2 image_size = {resolution.x * fit, resolution.y * fit};
      const auto image_pos    = origin + (available - image_size) * .5f;
      const auto output       = store_->get_render_output();
      if (output.is_valid())
      {
        ImGui::SetCursorScreenPos(image_pos);
        gui->image(output, {image_size.x, image_size.y});
      }

      const bool navigate =
        tools_.draw(image_pos, image_size, {f32(resolution.x), f32(resolution.y)});
      auto selected = store_->get_selected_entity();
      if (tools_.show_gizmo && output.is_valid() && !selected.is_null())
      {
        ImGui::PushID(reinterpret_cast<const void*>(selected.to_underlying()));
        const auto camera = store_->render_scene_cref().get_render_camera_data();
        auto world        = store_->world_cref().world_transform_cref(selected);
        if (
          tools_.gizmo.draw(
            "Transform",
            image_pos,
            image_size,
            std::span<const float, 16>(camera.proj_view_mat_no_jitter.data(), 16),
            std::span<float, 16>(world.data(), 16),
            tools_.tool,
            tools_.settings))
        {
          store_->set_world_transform(selected, world);
        }
        ImGui::PopID();
      } else
      {
        tools_.gizmo = {};
      }

      const auto camera_id = store_->world_cref().render_camera_entity_id();

      const auto delta_time = gui->get_delta_time();
      if (navigate && !tools_.gizmo.active() && store_->world_cref().is_alive(camera_id))
      {
        const auto camera_model_mat = store_->world_cref().world_transform_cref(camera_id);
        const auto mouse_uv_delta   = gui->get_mouse_delta() / vec2f32(image_size.x, image_size.y);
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

          if (gui->is_mouse_dragging(app::MouseButton::MIDDLE))
          {
            camera_controller.orbit(mouse_uv_delta);
          } else if (gui->get_mouse_wheel_delta() != 0.0f)
          {
            camera_controller.zoom(gui->get_mouse_wheel_delta());
          }
          store_->set_world_transform(camera_id, camera_controller.get_model_matrix());

        } else if (
          gui->is_key_down(app::KeyboardKey::LEFT_SHIFT) ||
          gui->is_key_down(app::KeyboardKey::RIGHT_SHIFT))
        {
          auto camera_controller = MapCameraController(map_config_, camera_model_mat);
          if (gui->is_mouse_dragging(app::MouseButton::MIDDLE))
          {
            camera_controller.pan(mouse_uv_delta);
          } else if (gui->get_mouse_wheel_delta() != 0.0f)
          {
            camera_controller.zoom(gui->get_mouse_wheel_delta());
          }
          if (gui->is_key_down(app::KeyboardKey::W))
          {
            camera_controller.pan(vec2f32(0, 0.3f) * delta_time);
          } else if (gui->is_key_down(app::KeyboardKey::S))
          {
            camera_controller.pan(vec2f32(0, -0.3f) * delta_time);
          } else if (gui->is_key_down(app::KeyboardKey::A))
          {
            camera_controller.pan(vec2f32(0.3f, 0) * delta_time);
          } else if (gui->is_key_down(app::KeyboardKey::D))
          {
            camera_controller.pan(vec2f32(-0.3f, 0) * delta_time);
          }
          store_->set_world_transform(camera_id, camera_controller.get_model_matrix());
        } else
        {
          auto camera_controller = FlightCameraController(flight_config_, camera_model_mat);
          if (gui->is_mouse_dragging(app::MouseButton::MIDDLE))
          {
            camera_controller.pan(mouse_uv_delta);
          }
          camera_controller.zoom(gui->get_mouse_wheel_delta());
          if (gui->is_key_down(app::KeyboardKey::W))
          {
            camera_controller.zoom(1.0f * delta_time);
          } else if (tools_.flying_backward())
          {
            camera_controller.zoom(-1.0f * delta_time);
          }
          store_->set_world_transform(camera_id, camera_controller.get_model_matrix());
        }
      }

      if (navigate && !tools_.gizmo.active() && gui->is_key_pressed(soul::app::KeyboardKey::T))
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
    ImGui::End();
  }
} // namespace renderlab
