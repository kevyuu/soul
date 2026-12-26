#pragma once

#include <deque>
#include <span>
#include <string>
#include <vector>
#include <imgui/imgui.h>

namespace renderlab::gui
{
  struct Command
  {
    std::string key, title, group;
  };

  class Palette
  {
    char query_[128]{};
    int cursor_ = 0;
    std::deque<std::string> recent_;

  public:
    auto results(std::span<const Command> actions, const char* query) const -> std::vector<int>;
    auto draw(bool open, std::span<const Command> actions) -> int;
  };

  void item_help(ImStrv heading, ImStrv detail, ImStrv shortcut = "");

  class Activity
  {
  public:
    enum class Kind
    {
      INFO,
      SUCCESS,
      WARNING,
      ERROR_MESSAGE
    };
    enum class Action
    {
      NONE,
      CANCEL,
      RETRY
    };

    struct Notice
    {
      std::string title, detail;
      Kind kind;
      double expires;
    };

    bool open = false;
    void notify(std::string title, std::string detail, Kind kind = Kind::INFO);
    void start(std::string name);
    void finish(std::string message, Kind kind, bool retry);
    auto draw(const char* status, float progress, bool cancellable) -> Action;

    auto busy() const -> bool
    {
      return busy_;
    }

    auto history() const -> const std::deque<Notice>&
    {
      return notices_;
    }

  private:
    std::deque<Notice> notices_;
    std::string task_;
    bool busy_  = false;
    bool retry_ = false;
  };

  struct ImageView
  {
    ImVec2 origin{}, probe{.5f, .5f};
    float zoom = 1, split = .5f;
    bool pinned = false;
    auto uv(ImVec2 point) const -> ImVec2;
    void zoom_at(ImVec2 point, float factor);
    void pan(ImVec2 delta);
    void interact(bool compare);
  };
}
