#include "app/gui.h"
#include "editor/store.h"
#include "inspect.shared.hlsl"
#include "utils/util.h"
#include "workbench.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace renderlab::gui
{
  namespace
  {
    using Node   = gpu::TextureNodeID;
    using Format = gpu::TextureFormat;

    struct Output
    {
      std::string name;
      Node node;
      gpu::RGTextureDesc desc;
      const char* format;
    };

    auto format_name(Format format) -> const char*
    {
      switch (format)
      {
      case Format::R8: return "R8";
      case Format::R16F: return "R16F";
      case Format::R32F: return "R32F";
      case Format::R32UI: return "R32UI";
      case Format::RG16F: return "RG16F";
      case Format::RG32F: return "RG32F";
      case Format::RGBA8: return "RGBA8";
      case Format::RGBA16F: return "RGBA16F";
      case Format::RGBA32F: return "RGBA32F";
      case Format::DEPTH32F: return "D32F";
      default: return nullptr;
      }
    }

    auto outputs(gpu::RenderGraph& graph, gpu::System& system, Node viewport) -> std::vector<Output>
    {
      std::set<Node> sampled{viewport}, overwritten;
      for (const auto& pass : graph.get_pass_nodes())
      {
        for (const auto& read : pass->get_texture_read_accesses())
        {
          if (read.usage == gpu::ShaderTextureReadUsage::UNIFORM)
          {
            sampled.insert(read.node_id);
          }
        }
        for (const auto& write : pass->get_texture_write_accesses())
        {
          overwritten.insert(write.input_node_id);
        }
        for (const auto& dst : pass->get_destination_textures())
        {
          overwritten.insert(dst.input_node_id);
        }
        const auto& target = pass->get_render_target();
        for (const auto& att : target.color_attachments)
        {
          overwritten.insert(att.desc.node_id);
        }
        for (const auto& att : target.resolve_attachments)
        {
          overwritten.insert(att.desc.node_id);
        }
        overwritten.insert(target.depth_stencil_attachment.desc.node_id);
      }
      std::vector<Output> list;
      std::map<std::string, int> counts;
      auto add = [&](std::string label, Node node)
      {
        if (!node.is_valid() || !sampled.contains(node) || overwritten.contains(node))
        {
          return;
        }
        const auto desc   = graph.get_texture_desc(node, system);
        const auto format = format_name(desc.format);
        if (!format || desc.sample_count != gpu::TextureSampleCount::COUNT_1)
        {
          return;
        }
        if (
          desc.type != gpu::TextureType::D2 &&
          (desc.type != gpu::TextureType::D2_ARRAY || desc.format == Format::R32UI))
        {
          return;
        }
        const int n = ++counts[label];
        if (n > 1)
        {
          label += " (" + std::to_string(n) + ")";
        }
        list.push_back({std::move(label), node, desc, format});
        sampled.erase(node);
      };
      add("Viewport output", viewport);
      for (const auto& pass : graph.get_pass_nodes())
      {
        const auto name = pass->name_view();
        const std::string title(name.data(), name.size());
        const auto& target               = pass->get_render_target();
        int index                        = 0;
        constexpr const char* channels[] = {
          "Albedo + metallic", "Normal + roughness", "Motion + curvature", "Mesh ID", "Emissive"};
        for (const auto& att : target.color_attachments)
        {
          add(
            title == "GBuffer Generate Pass" && index < 5
              ? std::string("GBuffer / ") + channels[index]
              : title + " / Color " + std::to_string(index),
            att.out_node_id);
          ++index;
        }
        add(title + " / Depth", target.depth_stencil_attachment.out_node_id);
        for (const auto& att : target.resolve_attachments)
        {
          add(title + " / Resolve", att.out_node_id);
        }
        for (const auto& write : pass->get_texture_write_accesses())
        {
          add(title, write.output_node_id);
        }
        for (const auto& dst : pass->get_destination_textures())
        {
          add(title, dst.output_node_id);
        }
      }
      return list;
    }

    auto source(const Output& output, int mip, int layer) -> InspectSource
    {
      const auto& d = output.desc;
      u32 flags     = d.type == gpu::TextureType::D2_ARRAY ? INSPECT_ARRAY : 0;
      if (d.format == Format::R32UI)
      {
        flags |= INSPECT_UINT;
      }
      if (d.format == Format::DEPTH32F)
      {
        flags |= INSPECT_DEPTH | INSPECT_MONO;
      }
      if (d.format == Format::R8 || d.format == Format::R16F || d.format == Format::R32F)
      {
        flags |= INSPECT_MONO;
      }
      return {
        .width  = std::max(1u, d.extent.x >> mip),
        .height = std::max(1u, d.extent.y >> mip),
        .mip    = u32(mip),
        .layer  = u32(layer),
        .flags  = flags};
    }

    void bind_source(InspectSource& src, gpu::SampledImageHandle handle)
    {
      switch (src.flags & (INSPECT_UINT | INSPECT_ARRAY))
      {
      case INSPECT_UINT: src.uint_texture = handle; break;
      case INSPECT_ARRAY: src.array_texture = handle; break;
      default: src.texture = handle; break;
      }
    }

    struct Views
    {
      Node a, b, preview, readout;
    };

    auto inspect(gpu::RenderGraph& graph, gpu::ProgramID program, Node a, Node b, InspectPC pc)
      -> Views
    {
      const auto preview = graph.create_texture(
        "Editor preview"_str,
        gpu::RGTextureDesc::create_d2(Format::RGBA8, 1, {pc.width, pc.height}));
      const u32 rows     = pc.split < 1.f ? 2u : 1u;
      const auto readout = graph.create_texture(
        "Editor pixel"_str,
        gpu::RGTextureDesc::create_d2(Format::RGBA8, 1, {READOUT_WIDTH, READOUT_HEIGHT * rows}));
      const auto& pass = graph.add_compute_pass<Views>(
        "Inspect textures"_str,
        [&](auto& p, auto& builder)
        {
          p.a       = builder.add_srv(a);
          p.b       = a == b ? p.a : builder.add_srv(b);
          p.preview = builder.add_uav(preview);
          p.readout = builder.add_uav(readout);
        },
        [pc, program, rows](const auto& p, auto& registry, auto& commands)
        {
          auto push = pc;
          bind_source(push.a, registry.get_srv_handle(p.a));
          bind_source(push.b, registry.get_srv_handle(p.b));
          push.preview                             = registry.get_uav_handle(p.preview);
          push.readout                             = registry.get_uav_handle(p.readout);
          const gpu::ComputePipelineStateDesc desc = {.program_id = program};
          commands.template push<gpu::RenderCommandDispatch>(
            {.pipeline_state_id  = registry.get_pipeline_state(desc),
             .push_constant_data = &push,
             .push_constant_size = sizeof(push),
             .group_count        = vec3u32{
               (std::max(pc.width, u32(READOUT_WIDTH)) + 7) / 8,
               (std::max(pc.height, rows * READOUT_HEIGHT) + 7) / 8,
               1}});
        });
      return pass.get_parameter();
    }
  }

  TextureViewer::~TextureViewer()
  {
    if (system_)
    {
      system_->destroy_program(program_);
    }
  }

  void TextureViewer::draw(EditorStore& store, app::Gui& gui, gpu::RenderGraph& graph)
  {
    if (!open)
    {
      return;
    }
    if (!gui.begin_tool_window("Texture viewer"_str, &open, {740, 640}))
    {
      gui.end_window();
      return;
    }
    const auto system = store.asset_registry_cref().get_gpu_system();
    const auto list =
      store.ready() ? outputs(graph, *system, store.get_render_output()) : std::vector<Output>{};
    if (list.empty())
    {
      gui.text_disabled("Waiting for a rendered frame"_str);
      gui.end_window();
      return;
    }
    if (!system_)
    {
      program_ = util::create_compute_program(system, "editor/gui/inspect.hlsl"_str);
      system_  = &*system;
    }
    std::vector<app::Gui::Choice> choices;
    for (const auto& entry : list)
    {
      choices.push_back({StringView(entry.name.c_str())});
    }
    auto select = [&](Source& src, const char* label, int fallback)
    {
      int current = fallback;
      for (int i = 0; i < int(list.size()); ++i)
      {
        if (src.name == list[i].name)
        {
          current = i;
        }
      }
      gui.push_id(StringView(label));
      if (gui.search_picker(StringView(label), src.picker, choices, &current))
      {
        src.mip = src.layer = 0;
      }
      const auto& entry = list[current];
      src.name          = entry.name;
      const int levels = int(entry.desc.mip_levels), layers = int(entry.desc.layer_count);
      src.mip   = std::clamp(src.mip, 0, std::max(0, levels - 1));
      src.layer = std::clamp(src.layer, 0, std::max(0, layers - 1));
      if (levels > 1)
      {
        gui.slider("Mip"_str, &src.mip, 0, levels - 1);
      }
      if (layers > 1)
      {
        gui.slider("Layer"_str, &src.layer, 0, layers - 1);
      }
      gui.pop_id();
      return current;
    };

    gui.begin_disabled(list.size() < 2);
    gui.checkbox("Compare A/B"_str, &compare);
    gui.end_disabled();
    const bool dual = compare && list.size() > 1;
    if (dual)
    {
      gui.same_line();
      if (gui.button("Swap"_str))
      {
        std::swap(a_, b_);
      }
    }
    gui.same_line();
    if (gui.button("Fit"_str))
    {
      view_ = app::Gui::ImageView{};
    }
    gui.item_help("Fit image"_str, "Reset zoom, pan, the divider and the pinned pixel."_str);
    gui.same_line();
    gui.text_disabled(String::Format("{:.0f}%", view_.zoom * 100).cview());
    const auto& a = list[select(a_, "Source A", 0)];
    const auto& b = dual ? list[select(b_, "Source B", &a == &list[0] ? 1 : 0)] : a;
    constexpr const char* labels[] = {"RGB", "R", "G", "B", "A"};
    gui.segments("Channels"_str, labels, &channel_);
    gui.slider("Exposure"_str, &exposure_, -12.f, 16.f, "%.1f EV"_str);
    const auto av      = gui.get_content_region_avail();
    const auto sa      = source(a, a_.mip, a_.layer);
    const auto sb      = dual ? source(b, b_.mip, b_.layer) : sa;
    const float footer = gui.get_text_line_height_with_spacing() *
                           (dual ? (av.x > gui.get_font_size() * 36 ? 4 : 5) : 3) +
                         16;
    const float scale  = std::min(av.x / sa.width, (av.y - footer) / sa.height);
    if (scale <= 0)
    {
      gui.text_disabled("Enlarge this panel to inspect the image."_str);
      gui.end_window();
      return;
    }
    const u32 w = std::max(1u, u32(sa.width * scale)), h = std::max(1u, u32(sa.height * scale));
    const float split  = dual ? view_.split : 1.f;
    const InspectPC pc = {
      sa,
      sb,
      {},
      {},
      w,
      h,
      view_.origin.x,
      view_.origin.y,
      1 / view_.zoom,
      split,
      view_.probe.x,
      view_.probe.y,
      std::exp2(exposure_),
      u32(channel_)};
    const auto images = inspect(graph, program_, a.node, b.node, pc);
    gui.set_cursor_pos_x(gui.get_cursor_pos().x + (av.x - w) * .5f);
    gui.image(images.preview, {float(w), float(h)});
    if (gui.begin_item_popup("image commands"_str))
    {
      if (gui.menu_item("Reset view"_str))
      {
        view_ = app::Gui::ImageView{};
      }
      if (gui.menu_item("Reset exposure"_str))
      {
        exposure_ = 0;
      }
      if (dual && gui.menu_item("Center divider"_str))
      {
        view_.split = .5f;
      }
      if (dual && gui.menu_item("Swap A and B"_str))
      {
        std::swap(a_, b_);
      }
      gui.end_popup();
    }
    gui.image_interaction(view_, dual);
    const auto describe = [&](const char* side, const InspectSource& src, const Output& output)
    {
      gui.text(String::Format("{}  {} x {}  {}  ({}, {})",
                              side,
                              src.width,
                              src.height,
                              output.format,
                              std::min(u32(pc.probe_x * src.width), src.width - 1),
                              std::min(u32(pc.probe_y * src.height), src.height - 1))
                 .cview());
      if (src.flags & INSPECT_DEPTH)
      {
        gui.item_help("Depth"_str,
                      "RGB displays 1 minus depth. R and the readout show raw depth."_str);
      } else if (src.flags & INSPECT_UINT)
      {
        gui.item_help("Unsigned integer"_str,
                      "The preview uses ID colors. The readout shows the stored integer."_str);
      } else
      {
        gui.item_help("Raw RGBA"_str,
                      "Red, green, blue and alpha before channel isolation and exposure."_str);
      }
    };
    describe("A", sa, a);
    if (dual)
    {
      if (av.x > gui.get_font_size() * 36)
      {
        gui.same_line(0, 20);
      }
      describe("B", sb, b);
    }
    const float strip = std::min(av.x, float(READOUT_WIDTH));
    gui.image(images.readout, {strip, strip * READOUT_HEIGHT * (dual ? 2 : 1) / READOUT_WIDTH});
    gui.text_disabled(String::Format("{}  /  {}   Wheel to zoom   Middle-drag to pan",
                                     dual ? "Raw A / B" : "Raw",
                                     view_.pinned ? "Pinned" : "Click to pin")
                        .cview());
    gui.end_window();
  }
}
