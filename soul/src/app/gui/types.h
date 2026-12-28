#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace soul::app::widgets
{
  class SceneTree;
  struct ViewportTools;

  struct SearchState
  {
    char query[128]{};
    int cursor = 0;
  };

  enum class SectionState
  {
    COLLAPSED,
    EXPANDED,
    EMPTY
  };

  struct PieItem
  {
    const char* label;
    const char* glyph = "";
    bool enabled      = true;
  };

  enum class NodeKind
  {
    SCENE,
    GROUP,
    MESH,
    LIGHT,
    CAMERA
  };

  struct ViewportIcon
  {
    NodeKind kind;
    float x, y, z;
    bool selected = false;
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

  enum class CoordinateKind
  {
    POSITION,
    ROTATION_DEGREES,
    SCALE,
    DIRECTION
  };

  struct PassTiming
  {
    std::string_view name;
    float milliseconds;
  };

  struct Workspace
  {
    std::span<const char* const> viewports;
    std::span<const char* const> hierarchy;
    std::span<const char* const> inspectors;
  };
}
