#pragma once

#include "gpu/type.h"

struct NVSDK_NGX_Parameter;
struct NVSDK_NGX_Handle;

namespace soul::gpu
{
  namespace impl
  {
    class RenderCompiler;
  }

  enum class DlssMode : u8
  {
    OFF,
    DLAA,
    QUALITY,
    BALANCED,
    PERFORMANCE,
  };

  struct DlssInputs
  {
    TextureID color;
    TextureID depth;
    TextureID motion;
    TextureID output;
    vec2f32 jitter_pixels;
    usize frame;
  };

  class Dlss
  {
  public:
    explicit Dlss(NotNull<System*> system);
    ~Dlss();
    Dlss(const Dlss&)                    = delete;
    auto operator=(const Dlss&) -> Dlss& = delete;

    auto prepare(vec2u32 display) -> vec2u32;

    auto active() const -> b8
    {
      return mode_ != DlssMode::OFF;
    }

    auto available() const -> b8
    {
      return available_;
    }

    auto requested_mode() const -> DlssMode
    {
      return requested_;
    }

    void request(DlssMode mode)
    {
      requested_ = mode;
    }

  private:
    friend class impl::RenderCompiler;
    void release_feature();

    NotNull<System*> system_;
    NVSDK_NGX_Parameter* params_ = nullptr;
    NVSDK_NGX_Handle* handle_    = nullptr;
    DlssMode requested_          = DlssMode::OFF;
    DlssMode mode_               = DlssMode::OFF;
    vec2u32 display_             = {};
    vec2u32 render_              = {};
    usize last_frame_            = 0;
    b8 initialized_              = false;
    b8 available_                = false;
  };
}
