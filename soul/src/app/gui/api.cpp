#include "app/gui.h"
#include "coordinates.h"
#include "scene_tree.h"
#include "viewport.h"

#include <algorithm>
#include <cstring>

namespace soul::app
{
  namespace
  {
    auto widget_choice(const Gui::Choice& choice) -> widgets::Choice
    {
      const auto texture = choice.texture.is_null() ? GuiTextureID{} : GuiTextureID(choice.texture);
      const auto& c      = choice.tint;
      return {choice.label, texture, ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, 1)), choice.sphere};
    }
  }

  Gui::SceneTree::SceneTree() : state_(std::make_unique<widgets::SceneTree>()) {}

  Gui::SceneTree::~SceneTree() = default;

  Gui::Viewport::Viewport() : tools_(std::make_unique<widgets::ViewportTools>()) {}

  Gui::Viewport::~Viewport() = default;

  void Gui::Viewport::reset()
  {
    *tools_ = {};
  }

  void Gui::viewport_options(Viewport& state)
  {
    auto& tools = *state.tools_;
    property("Translucent panels"_str, &tools.style.transparent);
    property("Dim inactive icons"_str, &tools.style.transparent_icons);
    property("Show gizmo"_str, &tools.show_gizmo);
  }

  void Gui::apply_theme()
  {
    widgets::apply_theme();
  }

  void Gui::dock_workspace(StringView id, const Workspace& windows, b8 reset)
  {
    widgets::dock_workspace(ImGui::GetID(id), windows, reset);
  }

  auto Gui::section(StringView label, StringView glyph, SectionState initial) -> b8
  {
    return widgets::section(label, glyph, initial);
  }

  auto Gui::property_label(StringView label, f32 min_field_em) -> f32
  {
    return widgets::property_label(label, min_field_em);
  }

  void Gui::property_text(StringView label, StringView value)
  {
    widgets::property_text(label, value);
  }

  auto Gui::property(StringView label, NotNull<b8*> value) -> b8
  {
    return widgets::property(label, *value);
  }

  auto Gui::property(StringView label, NotNull<i32*> value) -> b8
  {
    return widgets::property(label, *value);
  }

  auto Gui::property(StringView label, NotNull<f32*> value) -> b8
  {
    return widgets::property(label, *value);
  }

  auto Gui::property(StringView label, NotNull<vec3i32*> value) -> b8
  {
    return widgets::property(label, value->data);
  }

  auto Gui::property(StringView label, NotNull<vec3f32*> value) -> b8
  {
    return widgets::property(label, value->data);
  }

  auto Gui::slider(StringView label, NotNull<i32*> value, i32 low, i32 high) -> b8
  {
    return widgets::property_range(label, *value, low, high);
  }

  auto Gui::slider(StringView label, NotNull<f32*> value, f32 low, f32 high, CompStr format) -> b8
  {
    return widgets::property_range(label, *value, low, high, format.c_str());
  }

  auto Gui::color_field(StringView label, NotNull<vec3f32*> rgb) -> b8
  {
    return widgets::color_field(label, rgb->data);
  }

  auto Gui::direction(StringView label, NotNull<vec3f32*> value) -> b8
  {
    return coordinates(label, value, CoordinateKind::DIRECTION);
  }

  auto Gui::icon_button(StringView glyph, f32 side) -> b8
  {
    return widgets::icon_button(glyph, side);
  }

  auto Gui::segments(StringView id, std::span<const char* const> labels, NotNull<i32*> selected)
    -> b8
  {
    return widgets::segments(id, labels, *selected, ImGui::GetContentRegionAvail().x);
  }

  void Gui::timing_bars(std::span<const PassTiming> passes)
  {
    widgets::timing_bars(passes);
  }

  auto Gui::pie_menu(StringView id, std::span<const PieItem> items) -> i32
  {
    return widgets::pie_menu(id, items);
  }

  auto Gui::dropdown(StringView label,
                     NotNull<i32*> selected,
                     std::span<const CompStr> names,
                     f32 min_field_em) -> b8
  {
    return widgets::dropdown(label, *selected, names, min_field_em);
  }

  auto Gui::begin_dropdown(StringView label, StringView preview, f32 min_field_em) -> b8
  {
    return widgets::begin_dropdown(label, preview, min_field_em);
  }

  auto Gui::begin_dropdown(StringView label, const Choice& preview, f32 min_field_em) -> b8
  {
    const auto item = widget_choice(preview);
    return widgets::begin_dropdown(label, item.label, min_field_em, &item);
  }

  auto Gui::dropdown_option(StringView label, b8 selected) -> b8
  {
    return widgets::dropdown_option(label, selected);
  }

  void Gui::end_dropdown()
  {
    widgets::end_dropdown();
  }

  auto Gui::search_results(SearchPicker& picker,
                           std::span<const Choice> choices,
                           NotNull<i32*> selected) -> b8
  {
    std::vector<widgets::Choice> items;
    items.reserve(choices.size());
    for (const auto& choice : choices)
    {
      items.push_back(widget_choice(choice));
    }
    return widgets::search_results(picker, items, *selected);
  }

  auto Gui::search_picker(StringView label,
                          SearchPicker& picker,
                          std::span<const Choice> choices,
                          NotNull<i32*> selected) -> b8
  {
    const auto& current =
      *selected >= 0 && size_t(*selected) < choices.size() ? choices[*selected] : Choice{""_str};
    if (!begin_dropdown(label, current))
    {
      return false;
    }
    const bool changed = search_results(picker, choices, selected);
    end_dropdown();
    return changed;
  }

  auto Gui::coordinates(StringView label, NotNull<vec3f32*> xyz, CoordinateKind kind) -> b8
  {
    return widgets::coordinates(label, xyz->data, kind);
  }

  auto Gui::direction_sphere(StringView id, NotNull<vec3f32*> direction) -> b8
  {
    return widgets::direction_sphere(id, direction->data);
  }

  auto Gui::transform_input(StringView id, NotNull<mat4f32*> matrix) -> b8
  {
    return widgets::transform_input(id, std::span<float, 16>(matrix->data(), 16));
  }

  auto Gui::light_direction_input(StringView label, NotNull<mat4f32*> world) -> b8
  {
    return widgets::light_direction_input(label, std::span<float, 16>(world->data(), 16));
  }

  auto Gui::scene_tree(StringView id,
                       SceneTree& tree,
                       std::span<const SceneRow> rows,
                       i32 selected,
                       b8 editable) -> TreeAction
  {
    return tree.state_->draw(id, rows, selected, editable);
  }

  void Gui::reveal_selection(SceneTree& tree)
  {
    tree.state_->reveal();
  }

  auto Gui::begin_viewport(StringView label) -> b8
  {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    const bool visible = ImGui::Begin(
      label, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    return visible;
  }

  auto Gui::viewport_tools(
    Viewport& state,
    vec2f32 origin,
    vec2f32 size,
    vec2f32 resolution,
    const mat4f32& view_projection,
    mat4f32* world,
    u64 object_id,
    std::span<const ViewportIcon> icons) -> ViewportInput
  {
    auto& tools         = *state.tools_;
    const bool navigate = tools.draw(origin, size, resolution);
    const auto vp       = std::span<const float, 16>(view_projection.data(), 16);
    const int icon      = tools.draw_icons(origin, size, vp, icons, navigate);
    bool changed        = false;
    if (tools.show_gizmo && world)
    {
      push_id(object_id);
      changed = tools.gizmo.draw(
        "Transform",
        origin,
        size,
        vp,
        std::span<float, 16>(world->data(), 16),
        tools.tool,
        tools.settings);
      pop_id();
    } else
    {
      tools.gizmo = {};
    }
    const bool available = navigate && !tools.gizmo.active();
    const bool pick =
      available && !ImGui::IsAnyItemActive() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
      !ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDown(ImGuiMouseButton_Right);
    return {
      .navigate        = available,
      .flying_backward = tools.flying_backward(),
      .transformed     = changed,
      .gizmo_active    = tools.gizmo.active(),
      .pick            = pick,
      .hovered_icon    = icon,
    };
  }

  auto Gui::command_palette_requested() const -> b8
  {
    const auto& io = ImGui::GetIO();
    return io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_P, false) &&
           !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
  }

  auto Gui::command_palette_open() const -> b8
  {
    return ImGui::IsPopupOpen("Quick commands");
  }

  auto Gui::command_palette(Palette& palette, b8 open, std::span<const Command> commands) -> i32
  {
    return widgets::ToolRenderer::command_palette(palette, open, commands);
  }

  auto Gui::activity_panel(Activity& activity, const char* status, f32 progress, b8 cancellable)
    -> Activity::Action
  {
    return widgets::ToolRenderer::activity_panel(activity, status, progress, cancellable);
  }

  void Gui::image_interaction(ImageView& view, b8 compare)
  {
    widgets::ToolRenderer::image_interaction(view, compare);
  }

  void Gui::item_help(StringView heading, StringView detail, StringView shortcut)
  {
    widgets::item_help(heading, detail, shortcut);
  }

  auto Gui::texture_drop(const char* type, gpu::TextureID preview, NotNull<u64*> key) -> b8
  {
    if (!preview.is_null() && ImGui::BeginDragDropSource())
    {
      ImGui::SetDragDropPayload(type, key.get(), sizeof(u64));
      ImGui::Image(GuiTextureID(preview), {72, 72});
      ImGui::EndDragDropSource();
    }
    bool accepted = false;
    if (ImGui::BeginDragDropTarget())
    {
      if (const auto* payload = ImGui::AcceptDragDropPayload(type);
          payload && payload->DataSize == sizeof(u64))
      {
        std::memcpy(key.get(), payload->Data, sizeof(u64));
        accepted = true;
      }
      ImGui::EndDragDropTarget();
    }
    return accepted;
  }
}
