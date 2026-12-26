#pragma once

#include "scene/world.h"

namespace renderlab
{
  class Demo
  {
  public:
    Demo()                               = default;
    Demo(const Demo&)                    = default;
    Demo(Demo&&)                         = default;
    auto operator=(const Demo&) -> Demo& = default;
    auto operator=(Demo&&) -> Demo&      = default;
    virtual ~Demo()                      = default;

    virtual auto asset_path() const -> Path             = 0;
    virtual void configure_scene(NotNull<World*> world) = 0;
  };
} // namespace renderlab
