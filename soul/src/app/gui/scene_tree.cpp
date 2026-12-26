#include "scene_tree.h"
#include "tools.h"

#include <algorithm>
#include <cctype>

#include <imgui/imgui_internal.h>

#include "widgets.h"

namespace soul::app::widgets
{
  namespace
  {
    auto matches(std::string_view name, std::string_view query) -> bool
    {
      return query.empty() || std::search(name.begin(),
                                          name.end(),
                                          query.begin(),
                                          query.end(),
                                          [](unsigned char a, unsigned char b)
                                          {
                                            return std::tolower(a) == std::tolower(b);
                                          }) != name.end();
    }

    auto button(const char* glyph, const char* hint, float size) -> bool
    {
      ImGui::PushStyleColor(ImGuiCol_Button, 0u);
      ImGui::PushStyleColor(ImGuiCol_Text, color::MUTED);
      const bool clicked = icon_button(glyph, size);
      ImGui::PopStyleColor(2);
      ImGui::SetItemTooltip("%s", hint);
      return clicked;
    }

    struct Icon
    {
      const char* glyph;
      ImU32 tint;
    };

    auto icon(NodeKind kind, bool open) -> Icon
    {
      switch (kind)
      {
      case NodeKind::SCENE: return {"\xee\xa5\xba", color::TEXT};
      case NodeKind::MESH: return {"\xee\xa7\xbe", IM_COL32(255, 171, 99, 255)};
      case NodeKind::LIGHT: return {"\xee\x83\xb0", IM_COL32(255, 218, 112, 255)};
      case NodeKind::CAMERA: return {"\xee\x81\x8b", IM_COL32(107, 210, 188, 255)};
      case NodeKind::GROUP: return {open ? "\xee\x8b\x88" : "\xee\x8b\x87", color::AXIS[2]};
      }
      return {};
    }

    struct DraggedEntity
    {
      ImGuiID tree;
      std::uint64_t key;
    };

    auto drop_target(std::span<const SceneRow> rows, int target, ImGuiID tree) -> int
    {
      if (!ImGui::BeginDragDropTarget())
      {
        return -1;
      }
      int result          = -1;
      const auto* payload = ImGui::GetDragDropPayload();
      if (payload && payload->IsDataType("SoulSceneRow") &&
          payload->DataSize == sizeof(DraggedEntity))
      {
        const auto& source = *static_cast<const DraggedEntity*>(payload->Data);
        const auto it      = std::ranges::find(rows, source.key, &SceneRow::key);
        if (source.tree == tree && it != rows.end() && it->parent >= 0 && it->parent != target)
        {
          const int index = int(it - rows.begin());
          int ancestor    = target;
          while (ancestor >= 0 && ancestor != index)
          {
            ancestor = rows[ancestor].parent;
          }
          if (ancestor < 0 && ImGui::AcceptDragDropPayload("SoulSceneRow"))
          {
            result = index;
          }
        }
      }
      ImGui::EndDragDropTarget();
      return result;
    }
  }

  void SceneTree::begin_rename(const SceneRow& row)
  {
    editing_    = row.key;
    focus_name_ = true;
    name_.assign(row.name.begin(), row.name.end());
    name_.resize(name_.size() + 256, 0);
  }

  auto SceneTree::toolbar(std::span<const SceneRow> rows,
                          int selected,
                          bool editable,
                          TreeAction& action) -> bool
  {
    const float h       = ImGui::GetFrameHeight();
    const bool can_edit = editable && selected >= 0 && rows[selected].parent >= 0;
    const bool focused =
      ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::IsAnyItemActive();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {3, 4});
    const float controls = (h + 3) * (editable ? 4 : 3);
    const bool wrap      = width < controls + 6 * ImGui::GetFontSize();
    const bool clear     = search_[0] != 0;
    ImGui::SetNextItemWidth(std::max(1.f, width - (wrap ? 0 : controls) - (clear ? h + 3 : 0)));
    if (focused && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_F))
    {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::InputTextWithHint("##query",
                             "\xee\xa2\xb6   Search scene",
                             search_,
                             sizeof(search_),
                             ImGuiInputTextFlags_EscapeClearsAll);
    if (clear)
    {
      ImGui::SameLine();
      if (button("\xee\x97\x8d", "Clear search", h))
      {
        search_[0] = 0;
      }
    }
    if (!wrap)
    {
      ImGui::SameLine();
    }
    ImGui::PushStyleColor(ImGuiCol_Button, filter_ ? color::BLUE : 0u);
    if (icon_button(filter_ ? icon(*filter_, false).glyph : "\xee\x85\x92", h))
    {
      ImGui::OpenPopup("Type");
    }
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Filter by type");
    if (ImGui::BeginPopup("Type"))
    {
      if (ImGui::MenuItem("All types", {}, !filter_))
      {
        filter_.reset();
      }
      const auto option = [&](NodeKind kind, const char* name)
      {
        if (ImGui::MenuItem(name, {}, filter_ == kind))
        {
          filter_ = kind;
        }
      };
      option(NodeKind::MESH, "Meshes");
      option(NodeKind::LIGHT, "Lights");
      option(NodeKind::CAMERA, "Cameras");
      option(NodeKind::GROUP, "Groups");
      ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(selected < 0);
    if (button("\xee\x8e\xb4", "Reveal selection and clear filters", h))
    {
      reveal_next_ = true;
    }
    ImGui::EndDisabled();
    if (reveal_next_)
    {
      search_[0] = 0;
      filter_.reset();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(search_[0] != 0 || filter_.has_value());
    const bool collapse = button("\xee\x97\x96", "Collapse branches", h);
    ImGui::EndDisabled();
    if (editable)
    {
      ImGui::SameLine();
      ImGui::BeginDisabled(!can_edit);
      if (button("\xee\xa4\xae", "Delete selected entity and children", h) ||
          (can_edit && focused && ImGui::IsKeyPressed(ImGuiKey_Delete)))
      {
        ImGui::OpenPopup("Delete entity?");
      }
      ImGui::EndDisabled();
      if (can_edit && focused && ImGui::IsKeyPressed(ImGuiKey_F2))
      {
        begin_rename(rows[selected]);
        reveal_next_ = true;
        search_[0]   = 0;
        filter_.reset();
      }
      if (ImGui::BeginPopupModal("Delete entity?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
      {
        if (can_edit)
        {
          ImGui::Text("Delete %.*s and its children?",
                      int(rows[selected].name.size()),
                      rows[selected].name.data());
          if (ImGui::Button("Delete"))
          {
            action = {TreeAction::REMOVE, selected};
            ImGui::CloseCurrentPopup();
          }
          ImGui::SameLine();
        }
        if (!can_edit || ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
          ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
      }
    }
    ImGui::PopStyleVar();
    ImGui::Separator();
    return collapse;
  }

  auto SceneTree::prepare(std::span<const SceneRow> rows, int selected, bool collapse) -> int
  {
    const int count   = int(rows.size());
    const bool reveal = reveal_next_ && selected >= 0;
    reveal_next_      = false;
    const std::string_view query(search_);
    const bool filtered = !query.empty() || filter_.has_value();
    state_.resize(rows.size());
    shown_.clear();
    auto* storage      = ImGui::GetStateStorage();
    const ImGuiID seed = ImGui::GetID("open");
    const auto open_id = [&](int i)
    {
      return ImHashData(&rows[i].key, sizeof(rows[i].key), seed);
    };
    if (reveal)
    {
      for (int i = rows[selected].parent; i >= 0; i = rows[i].parent)
      {
        storage->SetBool(open_id(i), true);
      }
    }
    for (int i = 0; i < count; ++i)
    {
      const auto& row = rows[i];
      IM_ASSERT(row.parent >= -1 && row.parent < i);
      const bool match = (!filter_ || row.kind == filter_) && matches(row.name, query);
      const int depth  = row.parent < 0 ? 0 : state_[row.parent].depth + 1;
      state_[i]        = {open_id(i), depth, match, match, false, false};
    }
    for (int i = count - 1; i >= 0; --i)
    {
      if (state_[i].included && rows[i].parent >= 0)
      {
        state_[rows[i].parent].included = true;
      }
    }
    int focus_row = -1;
    for (int i = 0; i < count; ++i)
    {
      auto& state      = state_[i];
      const int parent = rows[i].parent;
      state.shown = state.included && (parent < 0 || (state_[parent].shown && state_[parent].open));
      const bool branch = i + 1 < count && rows[i + 1].parent == i;
      if (branch && collapse)
      {
        storage->SetBool(state.open_id, parent < 0);
      }
      state.open = branch && (filtered || storage->GetBool(state.open_id, parent < 0));
      if (state.shown)
      {
        if (i == selected && reveal)
        {
          focus_row = int(shown_.size());
        }
        shown_.push_back(i);
      }
    }

    return focus_row;
  }

  void SceneTree::draw_row(std::span<const SceneRow> rows,
                           int n,
                           int selected,
                           bool editable,
                           ImGuiID tree_id,
                           ImGuiStorage& storage,
                           TreeAction& action)
  {
    const bool filtered = search_[0] || filter_.has_value();
    const int count     = int(rows.size());
    const float line    = ImGui::GetFontSize() + 8;
    const float step    = ImGui::GetFontSize();
    auto* draw          = ImGui::GetWindowDrawList();
    const int i         = shown_[n];
    const auto& row     = rows[i];
    const auto& state   = state_[i];
    const bool branch   = n + 1 < int(shown_.size()) && rows[shown_[n + 1]].parent == i;
    const bool arrow    = !filtered ? i + 1 < count && rows[i + 1].parent == i : branch;

    const ImVec2 origin   = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    const float end       = origin.x + available - (row.visible.has_value() ? line : 0);
    const float inset     = std::min(step * state.depth, std::max(0.f, available - 7 * step));
    const float x         = origin.x + inset;
    const bool active     = i == selected;
    if (editable && editing_ == row.key)
    {

      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + inset + step);
      ImGui::SetNextItemWidth(std::max(1.f, available - inset - step));
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {5, 4});
      if (focus_name_)
      {
        ImGui::SetKeyboardFocusHere();
      }
      focus_name_ = false;
      if (ImGui::InputText("##name",
                           name_.data(),
                           name_.size(),
                           ImGuiInputTextFlags_EnterReturnsTrue |
                             ImGuiInputTextFlags_AutoSelectAll))
      {
        const std::string_view name(name_.data());
        if (name.find_first_not_of(" \t") != std::string_view::npos && name != row.name)
        {
          action = {TreeAction::RENAME, i, -1, name};
        }
        editing_.reset();
      } else if (ImGui::IsItemDeactivated() || ImGui::IsKeyPressed(ImGuiKey_Escape))
      {
        editing_.reset();
      }
      ImGui::PopStyleVar();
      return;
    }
    ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(42, 75, 132, 255));
    const bool clicked = ImGui::Selectable("##row",
                                           active,
                                           ImGuiSelectableFlags_AllowDoubleClick,
                                           {std::max(1.f, end - origin.x), line});
    ImGui::PopStyleColor();
    const bool hovered  = ImGui::IsItemHovered();
    const bool on_arrow = ImGui::IsMouseHoveringRect({x, origin.y}, {x + step, origin.y + line});
    if (clicked)
    {
      if (arrow && !filtered && (on_arrow || ImGui::IsMouseDoubleClicked(0)))
      {
        storage.SetBool(state.open_id, !state.open);
      } else
      {
        action = {TreeAction::SELECT, i};
      }
    }

    if (active && row.visible.has_value())
    {
      draw->AddRectFilled({end, origin.y},
                          {end + line, origin.y + line},
                          ImGui::GetColorU32(IM_COL32(42, 75, 132, 255)));
    }
    if (editable)
    {
      if (row.parent >= 0)
      {
        if (ImGui::BeginPopupContextItem("commands"))
        {
          if (ImGui::MenuItem("Select", nullptr, active))
          {
            action = {TreeAction::SELECT, i};
          }
          if (ImGui::MenuItem("Copy name"))
          {
            ImGui::SetClipboardText(std::string(row.name).c_str());
          }
          if (row.visible && ImGui::MenuItem(*row.visible ? "Hide mesh" : "Show mesh"))
          {
            action = {TreeAction::VISIBILITY, i};
          }
          if (arrow && !filtered && ImGui::MenuItem(state.open ? "Collapse" : "Expand"))
          {
            storage.SetBool(state.open_id, !state.open);
          }
          ImGui::Separator();
          if (row.parent > 0 && ImGui::MenuItem("Move to root"))
          {
            action = {TreeAction::REPARENT, i, 0};
          }
          if (ImGui::MenuItem("Rename", active ? "F2" : nullptr))
          {
            begin_rename(row);
          }
          ImGui::EndPopup();
        }
        if (ImGui::BeginDragDropSource())
        {
          const DraggedEntity source{tree_id, row.key};
          ImGui::SetDragDropPayload("SoulSceneRow", &source, sizeof(source));
          ImGui::Text("Move %.*s", int(row.name.size()), row.name.data());
          ImGui::EndDragDropSource();
        }
      }
      if (const int source = drop_target(rows, i, tree_id); source >= 0)
      {
        action       = {TreeAction::REPARENT, source, i};
        reveal_next_ = true;
      }
    }
    for (float guide = origin.x + step * .5f; guide < x; guide += step)
    {
      draw->AddLine({guide, origin.y}, {guide, origin.y + line}, ImGui::GetColorU32(color::LINE));
    }
    if (arrow)
    {
      draw->AddText({x, origin.y + 4},
                    ImGui::GetColorU32(hovered && on_arrow ? color::TEXT : color::MUTED),
                    state.open ? "\xee\x8c\x93" : "\xee\x8c\x95");
    }
    const auto badge = icon(row.kind, state.open);
    const bool dim   = (!state.match || !row.visible.value_or(true)) && !active;
    draw->AddText(
      {x + step + 2, origin.y + 4}, ImGui::GetColorU32(badge.tint, dim ? .55f : 1.f), badge.glyph);
    const ImVec2 text_pos = {x + 2 * step + 8, origin.y + 4};
    const ImStrv label    = row.name.empty()
                              ? ImStrv("Unnamed")
                              : ImStrv(row.name.data(), row.name.data() + row.name.size());
    const auto text_size  = ImGui::CalcTextSize(label);
    ImGui::PushStyleColor(ImGuiCol_Text, dim ? color::MUTED : color::TEXT);
    if (end - 4 > text_pos.x)
    {
      ImGui::RenderTextEllipsis(
        draw, text_pos, {end - 4, origin.y + line}, end - 4, end - 4, label, &text_size);
    }
    ImGui::PopStyleColor();
    if (hovered)
    {
      constexpr const char* kinds[] = {"Scene", "Group", "Mesh", "Light", "Camera"};
      std::string detail            = kinds[int(row.kind)];
      if (row.visible)
      {
        detail += *row.visible ? "  /  Visible" : "  /  Hidden";
      }
      if (editable && row.parent >= 0)
      {
        detail += "\nDrag to reparent or right-click for actions.";
      }
      item_help(label, detail.c_str(), active && editable && row.parent >= 0 ? "F2" : "");
    }
    if (row.visible.has_value())
    {
      ImGui::SameLine(0, 0);
      if (button(*row.visible ? "\xee\xa3\xb4###visible" : "\xee\xa3\xb5###visible",
                 *row.visible ? "Hide mesh" : "Show mesh",
                 line))
      {
        action = {TreeAction::VISIBILITY, i};
      }
    }
  }

  auto SceneTree::draw(ImStrv id, std::span<const SceneRow> rows, int selected, bool editable)
    -> TreeAction
  {
    const auto tree_id = ImGui::GetID(id);
    ImGui::PushID(id);
    TreeAction action;
    const int count = static_cast<int>(rows.size());
    if (selected >= count)
    {
      selected = -1;
    }
    const bool collapse = toolbar(rows, selected, editable, action);
    const int focus_row = prepare(rows, selected, collapse);
    auto& storage       = *ImGui::GetStateStorage();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    bool drew_input = false;
    if (ImGui::BeginChild("rows", {0, 0}))
    {
      if (shown_.empty())
      {
        ImGui::TextDisabled((filter_ || search_[0]) ? "No matching entities" : "Empty scene");
      }
      const float line = ImGui::GetFontSize() + 8;

      ImGuiListClipper clipper;
      clipper.Begin(int(shown_.size()), line);
      if (focus_row >= 0)
      {
        clipper.IncludeItemByIndex(focus_row);
        ImGui::SetScrollY(std::max(0.f, (focus_row + .5f) * line - ImGui::GetWindowHeight() * .5f));
      }
      while (clipper.Step())
      {
        for (int n = clipper.DisplayStart; n < clipper.DisplayEnd; ++n)
        {
          const auto key = rows[shown_[n]].key;
          ImGui::PushID(reinterpret_cast<const void*>(key));
          drew_input |= editing_ == key;
          draw_row(rows, n, selected, editable, tree_id, storage, action);
          ImGui::PopID();
        }
      }
    }
    if (!drew_input && !focus_name_)
    {
      editing_.reset();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopID();
    return action;
  }
}
