#pragma once

#include "camera_controller.h"
#include "editor/selection_outline.h"
#include "editor/viewport_picker.h"

#include "app/gui.h"

#include "core/not_null.h"
#include "core/path.h"

#include "render_node.h"

#include <vector>

using namespace soul;

namespace soul::app
{
  class Gui;
};

namespace renderlab
{
  class EditorStore;

  class ViewportPanel
  {
  private:
    NotNull<EditorStore*> store_;
    app::Gui::Viewport tools_;
    ViewportPicker picker_;
    SelectionOutline outline_;
    std::vector<app::Gui::ViewportIcon> icons_;
    std::vector<EntityId> icon_entities_;

    OrbitCameraController::Config orbit_config_ = {
      .zoom_speed  = 1.0f,
      .orbit_speed = 1.0f,
      .up_axis     = vec3f32(0, 1, 0),
    };

    FlightCameraController::Config flight_config_ = {
      .zoom_speed = 1.0f,
      .pan_speed  = 2.5f,
      .up_axis    = vec3f32(0, 1, 0),
    };

    MapCameraController::Config map_config_ = {
      .zoom_speed = 1.0f,
      .pan_speed  = 2.0f,
    };

  public:
    static constexpr CompStr LABEL = "Viewport"_str;

    explicit ViewportPanel(NotNull<EditorStore*> store);

    void render(NotNull<soul::app::Gui*> gui, gpu::RenderGraph& graph);
  };
} // namespace renderlab
