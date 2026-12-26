#pragma once

#include <chrono>
#include <deque>
#include <span>
#include <string>
#include <vector>

namespace soul::app::widgets
{
  struct Command
  {
    std::string key, title, group;
  };

  class Palette
  {
    friend struct ToolRenderer;
    char query_[128]{};
    int cursor_ = 0;
    std::deque<std::string> recent_;

  public:
    auto results(std::span<const Command> actions, const char* query) const -> std::vector<int>;
  };

  class Activity
  {
    friend struct ToolRenderer;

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
      std::chrono::steady_clock::time_point expires;
    };

    bool open = false;
    void notify(std::string title, std::string detail, Kind kind = Kind::INFO);
    void start(std::string name, std::string heading = "Working");
    void finish(std::string message, Kind kind, bool retry);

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
    std::string heading_;
    bool busy_  = false;
    bool retry_ = false;
  };

  struct ImageView
  {
    struct Point
    {
      float x, y;
    };

    Point origin{}, probe{.5f, .5f};
    float zoom = 1, split = .5f;
    bool pinned = false;
    auto uv(Point point) const -> Point;
    void zoom_at(Point point, float factor);
    void pan(Point delta);
  };
}
