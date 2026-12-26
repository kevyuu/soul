#include "widgets.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string_view>

#include <imgui/imgui_internal.h>

namespace soul::app::widgets
{
  namespace
  {
    using Triple = std::array<float, 3>;

    auto rgb_from_hsv(const Triple& hsv) -> Triple
    {
      Triple rgb;
      ImGui::ColorConvertHSVtoRGB(hsv[0], hsv[1], hsv[2], rgb[0], rgb[1], rgb[2]);
      return rgb;
    }

    auto tint(const Triple& rgb) -> ImU32
    {
      return ImGui::GetColorU32(ImVec4(rgb[0], rgb[1], rgb[2], 1));
    }

    auto hex_text(const Triple& rgb) -> std::array<char, 16>
    {
      const auto byte = [](float c)
      {
        return unsigned(std::clamp(c, 0.f, 1.f) * 255.f + .5f);
      };
      std::array<char, 16> text{};
      std::snprintf(
        text.data(), text.size(), "#%02X%02X%02X", byte(rgb[0]), byte(rgb[1]), byte(rgb[2]));
      return text;
    }

    void hex_input(Triple& rgb)
    {
      auto text = hex_text(rgb);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::InputText("##hex",
                           text.data(),
                           text.size(),
                           ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsUppercase))
      {
        std::string_view digits(text.data());
        if (digits.starts_with('#'))
        {
          digits.remove_prefix(1);
        }
        unsigned value    = 0;
        const char* end   = digits.data() + digits.size();
        const auto result = std::from_chars(digits.data(), end, value, 16);
        if (digits.size() == 6 && result.ec == std::errc{} && result.ptr == end)
        {
          rgb = {float(value >> 16) / 255.f,
                 float((value >> 8) & 255) / 255.f,
                 float(value & 255) / 255.f};
        }
      }
      ImGui::SetItemTooltip("Enter or paste #RRGGBB");
    }

    void gradient(
      ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 from, ImU32 to, ImDrawFlags corners)
    {
      const int first = draw->VtxBuffer.Size;
      draw->AddRectFilled(min, max, from, ImGui::GetStyle().FrameRounding, corners);
      ImGui::ShadeVertsLinearColorGradientKeepAlpha(
        draw, first, draw->VtxBuffer.Size, min, {max.x, min.y}, from, to);
    }

    void marker(ImDrawList* draw, ImVec2 center, float radius, ImU32 fill)
    {
      draw->AddCircleFilled(center, radius + 1.5f, IM_COL32(0, 0, 0, 145));
      draw->AddCircleFilled(center, radius, IM_COL32_WHITE);
      draw->AddCircleFilled(center, radius - 2.f, fill);
    }

    auto spectrum(Triple& hsv) -> bool
    {
      const auto before = hsv;
      const float width = std::max(2.f, ImGui::GetContentRegionAvail().x);
      const float em    = ImGui::GetFontSize();
      const ImVec2 size(width, std::floor(width * .57f));
      const auto pos = ImGui::GetCursorScreenPos();
      auto* draw     = ImGui::GetWindowDrawList();
      ImGui::InvisibleButton("##saturation-value", size);
      if (ImGui::IsItemActive())
      {
        const auto delta = ImGui::GetMousePos() - pos;
        hsv[1]           = std::clamp(delta.x / size.x, 0.f, 1.f);
        hsv[2]           = 1 - std::clamp(delta.y / size.y, 0.f, 1.f);
      }

      const auto bar = ImGui::GetCursorScreenPos();
      ImGui::InvisibleButton("##hue", {width, em});
      if (ImGui::IsItemActive())
      {
        hsv[0] = std::clamp((ImGui::GetMousePos().x - bar.x) / width, 0.f, 1.f);
      }
      const auto pure = tint(rgb_from_hsv({hsv[0], 1, 1}));
      gradient(draw, pos, pos + size, IM_COL32_WHITE, pure, ImDrawFlags_RoundCornersAll);
      const int first = draw->VtxBuffer.Size;
      draw->AddRectFilled(pos, pos + size, IM_COL32_BLACK, ImGui::GetStyle().FrameRounding);
      for (int i = first; i < draw->VtxBuffer.Size; ++i)
      {
        auto& vertex  = draw->VtxBuffer[i];
        const float y = std::clamp((vertex.pos.y - pos.y) / size.y, 0.f, 1.f);
        vertex.col    = ImU32(y * (vertex.col >> IM_COL32_A_SHIFT)) << IM_COL32_A_SHIFT;
      }
      const ImVec2 cursor = pos + ImVec2(std::clamp(hsv[1], 0.f, 1.f) * width,
                                         (1 - std::clamp(hsv[2], 0.f, 1.f)) * size.y);
      marker(draw, cursor, em * .37f, tint(rgb_from_hsv(hsv)));

      for (int i = 0; i < 6; ++i)
      {
        const auto corners = i == 0   ? ImDrawFlags_RoundCornersLeft
                             : i == 5 ? ImDrawFlags_RoundCornersRight
                                      : ImDrawFlags_RoundCornersNone;
        gradient(draw,
                 bar + ImVec2(width * i / 6, em * .2f),
                 bar + ImVec2(width * (i + 1) / 6, em * .8f),
                 tint(rgb_from_hsv({i / 6.f, 1, 1})),
                 tint(rgb_from_hsv({(i + 1) / 6.f, 1, 1})),
                 corners);
      }
      marker(draw, bar + ImVec2(hsv[0] * width, em * .5f), em * .42f, pure);
      return before != hsv;
    }

    auto channels(Triple& values, bool hsv) -> bool
    {
      const float width =
        std::floor((ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3);
      const float chip              = ImGui::GetFrameHeight() * .82f;
      const auto before             = values;
      auto& io                      = ImGui::GetIO();
      const bool click_to_type      = io.ConfigDragClickToInputText;
      io.ConfigDragClickToInputText = true;
      for (int i = 0; i < 3; ++i)
      {
        if (i)
        {
          ImGui::SameLine();
        }
        ImGui::PushID(i);
        const auto pos     = ImGui::GetCursorScreenPos();
        const float scale  = hsv ? (i == 0 ? 360.f : 100.f) : 1.f;
        const char* format = hsv ? (i == 0 ? "%.1f\xc2\xb0" : "%.1f%%") : "%.3f";
        float v            = values[i] * scale;
        auto* draw         = ImGui::GetWindowDrawList();
        draw->AddRectFilled(pos,
                            pos + ImVec2(width, ImGui::GetFrameHeight()),
                            ImGui::GetColorU32(color::SURFACE),
                            ImGui::GetStyle().FrameRounding);
        const char* letters = hsv ? "HSV" : "RGB";
        draw->AddText(pos + ImVec2(7, ImGui::GetStyle().FramePadding.y),
                      ImGui::GetColorU32(hsv ? color::MUTED : color::AXIS[i]),
                      ImStrv(letters + i, letters + i + 1));
        ImGui::Dummy({chip, ImGui::GetFrameHeight()});
        ImGui::SameLine(0, 0);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, 0u);
        ImGui::SetNextItemWidth(std::max(1.f, width - chip));
        if (ImGui::DragFloat(
              "##channel", &v, scale / 255.f, 0, scale, format, ImGuiSliderFlags_AlwaysClamp) &&
            std::isfinite(v))
        {
          values[i] = v / scale;
        }
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Drag to adjust or click to type");
        ImGui::PopID();
      }
      io.ConfigDragClickToInputText = click_to_type;
      return before != values;
    }

    void picker(ImStrv label, Triple& rgb)
    {
      auto& state                   = *ImGui::GetStateStorage();
      const ImGuiID original_keys[] = {
        ImGui::GetID("red"), ImGui::GetID("green"), ImGui::GetID("blue")};
      Triple original;
      for (int i = 0; i < 3; ++i)
      {
        if (ImGui::IsWindowAppearing())
        {
          state.SetFloat(original_keys[i], rgb[i]);
        }
        original[i] = state.GetFloat(original_keys[i]);
      }
      const float h     = ImGui::GetFrameHeight();
      const float width = ImGui::GetContentRegionAvail().x;
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(ImStrv(label.Begin, ImGui::FindRenderedTextEnd(label)));
      const float swatch_width = h * 1.35f;
      const float arrow_width  = ImGui::GetFontSize();
      ImGui::SameLine(ImGui::GetStyle().WindowPadding.x + width - 2 * swatch_width - arrow_width -
                      8);
      constexpr auto flags =
        ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder;
      const auto swatch = [&](const char* id, const Triple& c)
      {
        return ImGui::ColorButton(id, {c[0], c[1], c[2], 1}, flags, {swatch_width, h});
      };
      if (swatch("##original", original))
      {
        rgb = original;
      }
      ImGui::SetItemTooltip("Restore original color");
      ImGui::SameLine(0, 4);
      ImGui::TextDisabled("\xee\xa5\x81");
      ImGui::SameLine(0, 4);
      if (swatch("##current", rgb))
      {
        ImGui::SetClipboardText(hex_text(rgb).data());
      }
      ImGui::SetItemTooltip("Copy current hex color");

      Triple hsv;
      ImGui::ColorConvertRGBtoHSV(rgb[0], rgb[1], rgb[2], hsv[0], hsv[1], hsv[2]);
      const auto hue        = ImGui::GetID("saved hue");
      const auto saturation = ImGui::GetID("saved saturation");
      if (hsv[1] == 0 || (hsv[0] == 0 && state.GetFloat(hue) == 1))
      {
        hsv[0] = state.GetFloat(hue);
      }
      if (hsv[2] == 0)
      {
        hsv[1] = state.GetFloat(saturation);
      }
      if (spectrum(hsv))
      {
        rgb = rgb_from_hsv(hsv);
      }

      const auto mode     = ImGui::GetID("mode");
      int choice          = state.GetInt(mode);
      const char* modes[] = {"RGB", "HSV"};
      if (segments("channels", modes, choice, h * 3.84f + 3))
      {
        state.SetInt(mode, choice);
      }
      const bool use_hsv = choice == 1;
      ImGui::SameLine();
      hex_input(rgb);
      if (use_hsv)
      {
        if (channels(hsv, true))
        {
          rgb = rgb_from_hsv(hsv);
        }
      } else
      {
        channels(rgb, false);
      }
      state.SetFloat(hue, hsv[0]);
      state.SetFloat(saturation, hsv[1]);
      ImGui::SetKeyOwner(ImGuiKey_Escape, ImGui::GetID("cancel"));
      if (ImGui::IsKeyPressed(ImGuiKey_Escape))
      {
        rgb = original;
        ImGui::CloseCurrentPopup();
      }
    }
  }

  auto color_field(ImStrv label, std::span<float, 3> value) -> bool
  {
    const Triple before = {value[0], value[1], value[2]};
    auto rgb            = before;
    ImGui::PushID(label);
    const float width = property_label(label);
    const float h     = ImGui::GetFrameHeight();
    const auto pos    = ImGui::GetCursorScreenPos();
    if (ImGui::Button("##swatch", {width, h}))
    {
      ImGui::OpenPopup("picker");
    }
    const auto text          = hex_text(rgb);
    const float text_width   = ImGui::CalcTextSize(text.data()).x;
    const float swatch_width = std::min(std::max(1.f, width - 8.f),
                                        std::clamp(width - text_width - h - 16, h * .8f, h * 2.5f));
    auto* draw               = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos + ImVec2(4, 4), pos + ImVec2(swatch_width + 4, h - 4), tint(rgb), 3);
    if (width >= swatch_width + text_width + h + 10)
    {
      draw->AddText(pos + ImVec2(swatch_width + 11, ImGui::GetStyle().FramePadding.y),
                    ImGui::GetColorU32(color::TEXT),
                    text.data());
    }
    if (width >= swatch_width + h + 8)
    {
      draw_field_chevron(
        draw, pos + ImVec2(width, h), ImGui::IsPopupOpen("picker"), ImGui::IsItemHovered());
    }
    if (ImGui::BeginDragDropSource())
    {
      ImGui::SetDragDropPayload(IMGUI_PAYLOAD_TYPE_COLOR_3F, rgb.data(), 3 * sizeof(float));
      ImGui::TextUnformatted(text.data());
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget())
    {
      if (const auto* payload = ImGui::AcceptDragDropPayload(IMGUI_PAYLOAD_TYPE_COLOR_3F))
      {
        std::copy_n(static_cast<const float*>(payload->Data), 3, rgb.begin());
      }
      ImGui::EndDragDropTarget();
    }
    if (ImGui::IsPopupOpen("picker"))
    {
      const auto* viewport    = ImGui::GetWindowViewport();
      const float popup_width = std::min(ImGui::GetFontSize() * 17.f, viewport->WorkSize.x - 12);
      ImGui::SetNextWindowSize({popup_width, 0});
      const float left = ImGui::GetWindowPos().x - popup_width - 8;
      if (left >= viewport->WorkPos.x)
      {
        ImGui::SetNextWindowPos(
          {left,
           std::clamp(pos.y - h,
                      viewport->WorkPos.y,
                      viewport->WorkPos.y +
                        std::max(0.f, viewport->WorkSize.y - popup_width - 72))},
          ImGuiCond_Appearing);
      }
      const auto id = ImGui::GetID("picker");
      if (ImGui::BeginPopup("picker"))
      {
        ImGui::PushID(id);
        picker(label, rgb);
        ImGui::PopID();
        ImGui::EndPopup();
      }
    }
    ImGui::PopID();
    if (before == rgb)
    {
      return false;
    }
    std::copy(rgb.begin(), rgb.end(), value.begin());
    return true;
  }
}
