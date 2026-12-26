#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include <string_view>

#include <imgui/imgui.h>

namespace renderlab::gui
{
  enum class NodeKind
  {
    SCENE,
    GROUP,
    MESH,
    LIGHT,
    CAMERA
  };

  struct SceneRow
  {
    std::uint64_t key;
    int parent;
    std::string_view name;
    NodeKind kind;
    std::optional<bool> visible = {};
  };

  struct TreeAction
  {
    enum Type
    {
      NONE,
      SELECT,
      VISIBILITY,
      REMOVE,
      RENAME,
      REPARENT
    };

    Type type             = NONE;
    int row               = -1;
    int parent            = -1;
    std::string_view name = {};
  };

  class SceneTree
  {
    struct State
    {
      ImGuiID open_id;
      int depth;
      bool match;
      bool included;
      bool open;
      bool shown;
    };

    char search_[128] = {};
    std::optional<NodeKind> filter_;
    std::optional<std::uint64_t> editing_;
    std::vector<char> name_;
    bool focus_name_  = false;
    bool reveal_next_ = false;
    std::vector<State> state_;
    std::vector<int> shown_;

    auto prepare(std::span<const SceneRow> rows, int selected, bool collapse) -> int;
    void draw_row(
      std::span<const SceneRow> rows,
      int n,
      int selected,
      bool editable,
      ImGuiID tree_id,
      ImGuiStorage& storage,
      TreeAction& action);
    void begin_rename(const SceneRow& row);
    auto toolbar(std::span<const SceneRow> rows, int selected, bool editable, TreeAction& action)
      -> bool;

  public:
    void reveal() { reveal_next_ = true; }
    auto draw(ImStrv id, std::span<const SceneRow> rows, int selected, bool editable = true)
      -> TreeAction;
  };
}
