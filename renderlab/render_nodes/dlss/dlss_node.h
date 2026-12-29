#pragma once

#include "gpu/dlss.h"
#include "render_node.h"

namespace renderlab
{
  class DlssNode final : public RenderNode
  {
  public:
    static constexpr auto COLOR_INPUT  = "color"_str;
    static constexpr auto DEPTH_INPUT  = "depth"_str;
    static constexpr auto MOTION_INPUT = "motion_curve"_str;
    static constexpr auto OUTPUT       = "output"_str;
    static constexpr auto INPUT_FIELDS = Array{
      RenderNodeField::Texture2D(COLOR_INPUT),
      RenderNodeField::Texture2D(DEPTH_INPUT),
      RenderNodeField::Texture2D(MOTION_INPUT),
    };
    static constexpr auto OUTPUT_FIELDS = Array{RenderNodeField::Texture2D(OUTPUT)};

    DlssNode(NotNull<gpu::System*> system, gpu::Dlss& dlss);
    ~DlssNode() override;

    auto get_input_fields() const -> Span<const RenderNodeField*> override
    {
      return INPUT_FIELDS.cspan();
    }

    auto get_output_fields() const -> Span<const RenderNodeField*> override
    {
      return OUTPUT_FIELDS.cspan();
    }

    auto submit_pass(
      const RenderScene& scene,
      const RenderConstant& constant,
      const RenderData& inputs,
      NotNull<gpu::RenderGraph*> graph) -> RenderData override;
    auto has_gui_settings() const -> bool override { return false; }
    void on_gui_render(NotNull<app::Gui*>) override {}

    auto get_gui_label() const -> CompStr override
    {
      return "DLSS / DLAA"_str;
    }

  private:
    NotNull<gpu::System*> system_;
    gpu::Dlss& dlss_;
    gpu::ProgramID motion_program_;
    gpu::ProgramID fallback_program_;
  };
}
