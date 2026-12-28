#include "app/gui/coordinates.h"
#include "app/gui/scene_tree.h"
#include "app/gui/tools.h"
#include "app/gui/viewport.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <imgui/imgui_internal.h>

using namespace soul::app::widgets;

namespace
{
  void check(bool condition, const char* message)
  {
    if (!condition)
    {
      std::fprintf(stderr, "FAILED: %s\n", message);
      std::exit(1);
    }
  }

  constexpr std::array<float, 16> IDENTITY = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

  void frame(auto draw)
  {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({800, 600});
    ImGui::Begin("Test", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
    draw();
    ImGui::End();
    ImGui::Render();
  }

  void test_slider()
  {
    float value     = 0;
    const auto draw = [&]
    {
      slider("Exposure##first", value, -5, 5);
      check(ImGui::GetItemRectSize().y == ImGui::GetFrameHeight(), "slider fits one property row");
    };
    auto& io = ImGui::GetIO();
    frame(draw);
    io.AddMousePosEvent(754, 23);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    io.AddInputCharactersUTF8("-3.25");
    frame(draw);
    check(value == -3.25f, "manual input");
    io.AddInputCharactersUTF8("9");
    frame(draw);
    check(value < -3.25f, "typed precision");
    io.AddMousePosEvent(400, 23);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    check(value > -3 && value < 3, "track between label and numeric field");
    io.AddMousePosEvent(785, 23);
    frame(draw);
    check(value == 5, "track upper bound");
    io.AddMousePosEvent(1, 23);
    frame(draw);
    check(value == -5, "track lower bound");
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    io.AddMousePosEvent(754, 23);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    io.AddInputCharactersUTF8("99");
    frame(draw);
    check(value == 5, "manual clamping");
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame(draw);
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame(draw);
  }

  void test_properties()
  {
    float ao = .01f, reflection = .1f;
    int radius = 2, iterations = 4;
    float feedback  = .25f;
    bool enabled    = false;
    float step[]    = {1, 2, 3};
    int count[]     = {8, 12, 16};
    int step_edits  = 0;
    int count_edits = 0;
    auto& io        = ImGui::GetIO();
    const auto draw = [&]
    {
      ImGui::PushItemWidth(-250);
      ImGui::PushID("Rtao");
      property("Alpha", ao);
      const float x = ImGui::GetItemRectMin().x;
      check(x > 100 && ImGui::GetItemRectMax().x == 786,
            "left labels reserve space and fill the remaining width");
      ImGui::PopID();
      ImGui::PushID("Reflection");
      property("Alpha", reflection);
      check(ImGui::GetItemRectMin().x == x, "aligned field column");
      property("Filter Radius", radius);
      property_range("Filter Iterations", iterations, 1, 5);
      property_range("Feedback", feedback, 0.f, 1.f);
      property("Enable", enabled);
      step_edits += property("Grid Step", step);
      count_edits += property("Probe Count", count);
      ImGui::PopID();
      ImGui::PopItemWidth();
    };
    const auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
    };
    const auto type = [&](float x, float y, const char* text)
    {
      click(x, y);
      io.AddInputCharactersUTF8(text);
      frame(draw);
      io.AddKeyEvent(ImGuiKey_Enter, true);
      frame(draw);
      io.AddKeyEvent(ImGuiKey_Enter, false);
      frame(draw);
    };
    frame(draw);
    type(250, 53, "0.625");
    check(ao == .01f && reflection == .625f, "identical property names use separate node IDs");
    type(250, 53, "2+3*4/2");
    check(reflection == 8, "arithmetic precedes assignment");
    type(250, 53, "2/0");
    check(reflection == 8, "reject division by zero");
    type(250, 53, "1/3");
    check(std::abs(reflection - 1.f / 3) < 1e-6f, "fractional input");
    click(154, 53);
    check(reflection == .1f && ao == .01f, "reset restores only this field");
    io.AddMousePosEvent(300, 53);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMousePosEvent(325, 53);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    check(std::abs(reflection - .35f) < .0001f, "scrub numeric field");
    io.AddKeyEvent(ImGuiMod_Shift, true);
    frame(draw);
    io.AddMousePosEvent(300, 53);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMousePosEvent(325, 53);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frame(draw);
    check(std::abs(reflection - .375f) < .0001f, "repeat drag with Shift precision");
    click(775, 83);
    check(radius == 3, "integer increment");
    click(746, 83);
    check(radius == 2, "integer decrement");
    click(174, 113);
    check(iterations == 1, "integer range slider");
    type(765, 113, "8");
    check(iterations == 5, "clamp typed integer range");
    type(750, 143, "0.75");
    check(feedback == .75f, "typed floating range");
    click(181, 173);
    check(enabled, "property checkbox");
    click(30, 173);
    check(!enabled, "property label toggles checkbox");
    type(460, 203, "1/4");
    check(step_edits == 1 && step[0] == 1 && step[1] == .25f && step[2] == 3,
          "vector property edits only the requested float component");
    type(720, 233, "13/2");
    check(count_edits == 0 && count[2] == 16, "integer vector rejects fractions");
    type(720, 233, "7*3");
    check(count_edits == 1 && count[0] == 8 && count[1] == 12 && count[2] == 21,
          "integer vector accepts whole expressions");
    click(390, 203);
    check(step_edits == 2 && step[1] == 2 && count[2] == 21,
          "axis reset restores the original component independently");
    frame(
      [&]
      {
        ImGui::BeginChild("Narrow properties", {150, 200});
        const auto start = ImGui::GetCursorScreenPos();
        property("Trace Normal Bias", ao);
        check(ImGui::GetItemRectMin().x == start.x && ImGui::GetItemRectMin().y > start.y,
              "stack narrow property without clipping its label");
        property("Probe Count", count);
        check(ImGui::GetItemRectSize().y > 3 * ImGui::GetFrameHeight(),
              "narrow vector property stacks all three components below its label");
        ImGui::EndChild();
      });
  }

  void test_dropdown_and_empty_header()
  {
    auto& io         = ImGui::GetIO();
    const auto flags = io.ConfigFlags;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    constexpr std::string_view choices[]      = {"Point", "Directional", "Spot"};
    std::span<const std::string_view> options = choices;
    int selected                              = 0;
    bool disabled                             = false;
    bool indexed                              = false;
    int edits                                 = 0;
    ImVec2 second;
    const auto draw = [&]
    {
      check(!section("Tone Map", section_icon::LAYERS, SectionState::EMPTY),
            "empty header stays closed");
      check(!ImGui::IsItemActive() && !ImGui::IsItemFocused(), "empty header cannot take focus");
      ImGui::BeginDisabled(disabled);
      if (indexed)
      {
        edits += dropdown("Light Type", selected, options);
      } else if (begin_dropdown("Light Type", choices[selected].data()))
      {
        for (int i = 0; i < 3; ++i)
        {
          if (dropdown_option(choices[i].data(), selected == i))
          {
            selected = i;
          }
          if (i == 1)
          {
            second = (ImGui::GetItemRectMin() + ImGui::GetItemRectMax()) * .5f;
          }
        }
        end_dropdown();
      }
      ImGui::EndDisabled();
    };
    auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
      frame(draw);
    };
    const auto key = [&](ImGuiKey k)
    {
      io.AddKeyEvent(k, true);
      frame(draw);
      io.AddKeyEvent(k, false);
      frame(draw);
    };
    auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
    frame(draw);
    click(752, 25);
    click(50, 60);
    check(popups.empty(), "property label is outside dropdown");
    click(770, 60);
    check(!popups.empty(), "chevron opens dropdown");
    click(second.x, second.y);
    check(popups.empty() && selected == 1, "dropdown commits a mouse selection");
    indexed = true;
    click(250, 60);
    key(ImGuiKey_Escape);
    check(popups.empty() && selected == 1, "Escape dismisses without changes");
    click(250, 60);
    key(ImGuiKey_DownArrow);
    key(ImGuiKey_Enter);
    check(popups.empty() && selected == 2 && edits == 1, "keyboard starts at the selected option");
    selected = -1;
    click(250, 60);
    click(second.x, second.y);
    check(selected == 1 && edits == 2, "indexed dropdown accepts an unset selection");
    click(250, 60);
    click(second.x, second.y);
    check(popups.empty() && edits == 2, "reselecting the current option reports no change");
    disabled = true;
    click(770, 60);
    check(popups.empty(), "disabled dropdown cannot open");
    disabled = false;
    options  = {};
    click(770, 60);
    check(popups.empty() && selected == 1 && edits == 2, "empty dropdown preserves selection");
    io.ConfigFlags = flags;
  }

  void test_inspector_controls()
  {
    auto& io         = ImGui::GetIO();
    const auto flags = io.ConfigFlags;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    SearchPicker search;
    const Choice options[]         = {{"Brick"}, {"Oak"}, {"Oak dark"}, {"Glass"}};
    int selected                   = 0;
    std::array<float, 3> direction = {0, 0, 1};
    const auto draw                = [&]
    {
      search.draw("Material", options, selected);
      direction_sphere("sun", direction);
      const PassTiming times[] = {{"Zero", 0}, {"Missing", -1}, {"Shadow", 2.f}};
      timing_bars(times);
      timing_bars({});
    };
    auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
      frame(draw);
    };
    auto key = [&](ImGuiKey k)
    {
      io.AddKeyEvent(k, true);
      frame(draw);
      io.AddKeyEvent(k, false);
      frame(draw);
    };
    auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
    frame(draw);
    click(260, 23);
    io.AddInputCharactersUTF8("oAk");
    frame(draw);
    key(ImGuiKey_DownArrow);
    key(ImGuiKey_Enter);
    check(popups.empty() && selected == 2, "filter and choose second match via keyboard");
    click(260, 23);
    check(search.query[0] == 0, "new search clears filter");
    io.AddInputCharactersUTF8("zzzz");
    frame(draw);
    key(ImGuiKey_Enter);
    check(selected == 2, "no match leaves selection alone");
    key(ImGuiKey_Escape);
    frame(draw);
    check(popups.empty(), "escape closes search");
    click(85, 85);
    check(direction[0] > .5f && direction[1] > 0 && direction[2] > 0, "aim towards upper right");
    click(200, 66);
    check(direction[2] < 0, "choose rear hemisphere");
    click(15, 44);
    check(std::abs(std::hypot(direction[0], direction[1], direction[2]) - 1) < 1e-5, "rim clamp");
    io.ConfigFlags = flags;
  }

  void test_sections_and_color()
  {
    auto& io         = ImGui::GetIO();
    const auto flags = io.ConfigFlags;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    std::array<float, 3> rgb = {.12345f, .5f, .9f};
    const auto original      = rgb;
    bool local = false, world = false;
    const auto draw = [&]
    {
      local = section("Transform##local", section_icon::LOCAL, SectionState::EXPANDED);
      world = section("Transform##world", section_icon::WORLD);
      color_field("Color", rgb);
    };
    auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
      frame(draw);
    };
    auto key = [&](ImGuiKey k)
    {
      io.AddKeyEvent(k, true);
      frame(draw);
      io.AddKeyEvent(k, false);
      frame(draw);
    };
    auto type = [&](const char* text)
    {
      io.AddInputCharactersUTF8(text);
      frame(draw);
      key(ImGuiKey_Enter);
    };
    frame(draw);
    check(local && !world, "section defaults");
    click(768, 60);
    check(local && world, "chevron toggles only its section");
    click(130, 25);
    check(!local && world, "header label toggles independently");
    auto& popups    = ImGui::GetCurrentContext()->OpenPopupStack;
    const auto open = [&]()
    {
      click(266, 91);
      check(!popups.empty(), "swatch opens picker");
      return popups.back().Window->Pos;
    };
    auto p = open();
    check(rgb == original, "opening color field preserves float precision");
    click(p.x + 148, p.y + 190);
    type("#0080ff");
    check(rgb[0] == 0 && std::abs(rgb[1] - 128.f / 255.f) < 1e-6f && rgb[2] == 1, "hex paste");
    click(p.x + 141, p.y + 23);
    check(rgb == original, "restore original swatch");
    click(p.x + 50, p.y + 220);
    type("0.75");
    check(rgb[0] == .75f && rgb[1] == original[1] && rgb[2] == original[2], "manual red channel");
    key(ImGuiKey_Escape);
    check(rgb == original && popups.empty(),
          "Escape cancels live changes with keyboard navigation");
    rgb = {0, 0, 0};
    p   = open();
    click(p.x + 78, p.y + 165);
    click(p.x + 205, p.y + 43);
    check(rgb[1] > .97f && rgb[0] < .05f && rgb[2] < .05f,
          "retain selected hue when leaving black");
    click(p.x + 82, p.y + 190);
    click(p.x + 50, p.y + 220);
    type("240");
    check(rgb[2] > .97f && rgb[0] < .05f && rgb[1] < .05f, "HSV hue is in degrees");
    const auto committed = rgb;
    click(20, 480);
    check(popups.empty() && rgb == committed, "click outside accepts color");
    io.ConfigFlags = flags;
  }

  void test_coordinates()
  {
    auto& io                  = ImGui::GetIO();
    auto model                = IDENTITY;
    model[1]                  = .5f;
    model[7]                  = 3;
    auto light                = IDENTITY;
    light[3]                  = 4;
    light[10]                 = 2;
    float unit_y              = 0;
    std::array<float, 3> unit = {0, .6f, .8f};
    const auto draw           = [&]
    {
      transform_input("local", model);
      light_direction_input("Direction", light);
      unit_y = ImGui::GetCursorScreenPos().y + ImGui::GetFrameHeight() * .5f;
      coordinates("Unit", unit, CoordinateKind::DIRECTION);
    };
    auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
    };
    auto type = [&](float x, float y, const char* value)
    {
      click(x, y);
      frame(draw);
      io.AddInputCharactersUTF8(value);
      frame(draw);
      io.AddKeyEvent(ImGuiKey_Enter, true);
      frame(draw);
      io.AddKeyEvent(ImGuiKey_Enter, false);
      frame(draw);
    };
    auto near = [](float a, float b)
    {
      return std::abs(a - b) < .0001f;
    };
    const auto original = model;
    frame(draw);
    check(model == original, "opening a sheared transform leaves it untouched");
    type(200, 23, "-2.1925");
    check(near(model[3], -2.1925f) && model[7] == 3 && model[1] == .5f,
          "typed position preserves shear and other axes");
    click(110, 23);
    check(model == original, "X chip resets X only");
    click(770, 23);
    check(model[7] == 0, "reset row");
    type(400, 53, "90");
    check(near(model[8], -1) && near(model[2], 1) && near(model[9], -.5f),
          "Y degrees preserve shear");
    type(400, 53, "120");
    check(near(model[0], -.5f) && near(model[2], .8660254f), "rotation through a pole");
    click(330, 53);
    check(near(model[0], 1) && near(model[10], 1), "rotation retains user axis above 90 degrees");
    model     = IDENTITY;
    model[5]  = 2;
    model[10] = 3;
    click(64, 83);
    type(400, 83, "4");
    check(model[0] == 2 && model[5] == 4 && model[10] == 6, "linked scale maintains ratios");
    click(330, 83);
    check(model[0] == 2 && model[5] == 1 && model[10] == 6, "axis reset overrides link");
    click(64, 83);
    type(400, 83, "-3");
    check(model[5] == -3 && model[0] == 2, "unlinked negative scale");
    click(330, 83);
    check(model[5] == 1 && model[0] == 2, "reset signed scale");
    type(400, 83, "0");
    check(model[5] == 1, "reject singular scale");
    click(110, 113);
    check(near(light[2], 2) && near(light[10], 0) && light[3] == 4,
          "aim positive X with scale and translation");
    click(770, 113);
    check(near(light[2], -2) && near(light[10], 0), "reverse direction");
    type(200, unit_y, "0.6");
    check(near(unit[0], .6f) && near(unit[1], .48f) && near(unit[2], .64f),
          "unit direction keeps edited component");
    type(200, unit_y, "4");
    check(unit[0] == 1 && unit[1] == 0 && unit[2] == 0, "direction clamp");
    type(200, unit_y, "0");
    check(unit[0] == 0 && unit[1] == 1, "unit direction remains defined leaving pole");
    io.AddMousePosEvent(200, 23);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMousePosEvent(240, 23);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    check(model[3] > .3f && model[7] == 0, "drag position without activating text input");
    check(!io.ConfigDragClickToInputText, "restore host input settings");
  }

  void test_coordinate_layout()
  {
    for (float width : {290.f, 170.f})
    {
      auto model      = IDENTITY;
      model[11]       = 5;
      const auto draw = [&]
      {
        ImGui::BeginChild("Narrow", {width, 560});
        const float available = ImGui::GetContentRegionAvail().x;
        transform_input("world", model);
        check(ImGui::GetItemRectSize().x <= available + 1, "transform stays in its dock");
        ImGui::EndChild();
      };
      frame(draw);
      frame(draw);
      auto& io = ImGui::GetIO();
      io.AddMousePosEvent(width > 200 ? 220.f : 24.f, width > 200 ? 45.f : 105.f);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
      check(model == IDENTITY, "Z reset remains reachable at both dock widths");
    }
  }

  void test_scene_tree()
  {
    SceneTree tree;
    const SceneRow rows[] = {
      {0, -1, "Scene", NodeKind::SCENE},
      {1, 0, "Set", NodeKind::GROUP},
      {2, 1, "Bench", NodeKind::MESH, true},
      {3, 0, "Bench", NodeKind::MESH, false},
      {4, 0, "Key light", NodeKind::LIGHT},
    };
    auto& io     = ImGui::GetIO();
    int selected = 2;
    TreeAction result;
    auto tick = [&]()
    {
      frame(
        [&]
        {
          auto action = tree.draw("test tree", rows, selected);
          if (action.type != TreeAction::NONE)
          {
            result = action;
          }
          if (action.type == TreeAction::SELECT)
          {
            selected = action.row;
          }
        });
    };
    auto click = [&](float x, float y)
    {
      result = {};
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      tick();
      io.AddMouseButtonEvent(0, false);
      tick();
    };
    auto key = [&](ImGuiKey k)
    {
      io.AddKeyEvent(k, true);
      tick();
      io.AddKeyEvent(k, false);
      tick();
    };
    auto drag = [&](float from, float to)
    {
      result = {};
      io.AddMousePosEvent(102, from);
      io.AddMouseButtonEvent(0, true);
      tick();
      io.AddMousePosEvent(147, to);
      tick();
      tick();
      io.AddMouseButtonEvent(0, false);
      tick();
      tick();
    };
    tick();
    tick();
    click(773, 98);
    check(result.type == TreeAction::VISIBILITY && result.row == 3 && selected == 2,
          "visibility independent of selection");
    click(100, 23);
    io.AddInputCharactersUTF8("bEN");
    tick();
    click(773, 98);
    check(result.type == TreeAction::VISIBILITY && result.row == 2,
          "search opens ancestor and distinguishes duplicate names");
    click(670, 23);
    click(773, 98);
    check(result.row == 3, "clearing search restores collapsed branches");
    click(722, 23);
    tick();
    click(773, 98);
    check(result.row == 2, "reveal opens selected path");
    click(100, 98);
    key(ImGuiKey_F2);
    tick();
    io.AddInputCharactersUTF8("New bench");
    tick();
    key(ImGuiKey_Enter);
    check(result.type == TreeAction::RENAME && result.row == 2 && result.name == "New bench",
          "inline rename commits with Enter");
    tick();
    drag(77, 98);
    check(result.type != TreeAction::REPARENT, "reject a parent dropped on its descendant");
    drag(119, 77);
    check(result.type == TreeAction::REPARENT && result.row == 3 && result.parent == 1,
          "reparent by stable entity key");
    drag(98, 56);
    check(result.type == TreeAction::REPARENT && result.row == 2 && result.parent == 0,
          "drop onto scene root");
    click(697, 23);
    tick();
    auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
    check(!popups.empty(), "type menu opens");
    const auto menu = popups.back().Window->Pos;
    click(menu.x + 30, menu.y + 54);
    tick();
    click(100, 77);
    check(result.type == TreeAction::SELECT && selected == 4, "lights filter keeps scene root");
    click(722, 23);
    tick();
    click(100, 77);
    check(selected == 1, "reveal clears type filter");
    result = {};
    key(ImGuiKey_F2);
    tick();
    io.AddInputCharactersUTF8("Discard");
    tick();
    key(ImGuiKey_Escape);
    check(result.type == TreeAction::NONE, "escape cancels inline rename");
    key(ImGuiKey_Delete);
    check(!popups.empty() && result.type == TreeAction::NONE, "delete requires confirmation");
    key(ImGuiKey_Escape);
    tick();
    check(popups.empty() && result.type == TreeAction::NONE, "cancel deletion");
    click(100, 56);
    key(ImGuiKey_Delete);
    check(popups.empty(), "protect scene root");
  }

  void test_viewport()
  {
    ViewportTools tools;
    const auto draw = [&]
    {
      tools.draw({0, 0}, {800, 600}, {1920, 1080});
    };
    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(400, 300);
    frame(draw);
    io.AddMouseButtonEvent(1, true);
    frame(draw);
    io.AddMousePosEvent(455, 268);
    frame(draw);
    io.AddMouseButtonEvent(1, false);
    frame(draw);
    check(tools.tool == Tool::ROTATE, "right drag selects rotate");
    io.AddKeyEvent(ImGuiKey_S, true);
    frame(draw);
    io.AddKeyEvent(ImGuiKey_S, false);
    frame(draw);
    check(tools.tool == Tool::SCALE, "tap S");
    io.AddKeyEvent(ImGuiKey_G, true);
    frame(draw);
    io.AddKeyEvent(ImGuiKey_G, false);
    io.AddKeyEvent(ImGuiKey_S, true);
    for (int i = 0; i < 18; ++i)
    {
      frame(draw);
    }
    check(tools.flying_backward(), "hold S starts backward flight");
    io.AddKeyEvent(ImGuiKey_S, false);
    frame(draw);
    check(tools.tool == Tool::MOVE, "hold S leaves the current tool alone");
    for (float x : {736.f, 769.f})
    {
      io.AddMousePosEvent(x, 31);
      frame(draw);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
      check(!tools.style.transparent, "panel opacity");
    }
    check(tools.style.transparent_icons, "icon opacity");

    const auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      frame(draw);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
    };
    click(30, 110);
    check(tools.tool == Tool::ROTATE, "rotate on vertical rail");
    click(30, 141);
    check(tools.tool == Tool::SCALE, "scale on vertical rail");
    click(30, 78);
    check(tools.tool == Tool::MOVE, "move on vertical rail");
    click(140, 31);
    check(tools.settings.snapping, "magnet enables snapping");
    click(194, 31);
    frame(draw);
    click(160, 122);
    check(tools.settings.move_step == .1f && tools.settings.rotation_degrees == 15,
          "move increment is independent of rotation");
    click(60, 31);
    frame(draw);
    click(50, 96);
    check(tools.settings.local, "select local orientation");
  }

  void test_viewport_icons()
  {
    ViewportTools tools;
    const ViewportIcon icons[] = {
      {NodeKind::LIGHT, .5f, -.5f, .2f},
      {NodeKind::CAMERA, .5f, -.5f, .8f},
      {NodeKind::LIGHT, .5f, -.5f, -.1f},
      {NodeKind::CAMERA, .5f, -.5f, 1.1f},
      {NodeKind::CAMERA, -.5f, .5f, .5f},
    };
    auto& io = ImGui::GetIO();
    auto hit = [&](float x, float y, bool interactive = true)
    {
      io.AddMousePosEvent(x, y);
      int hovered = -1;
      frame(
        [&]
        {
          hovered = tools.draw_icons({100, 80}, {400, 300}, IDENTITY, icons, interactive);
        });
      return hovered;
    };
    check(hit(400, 155) == 0, "closest icon wins in offset viewport");
    check(tools.projected_icons.size() == 3, "near and far clipping");
    check(hit(200, 305) == 4, "camera icon uses the displayed image extent");
    check(hit(200, 305, false) == -1, "overlay or drag blocks icon picking");
    check(hit(300, 230) == -1, "empty pixels fall through to scene picking");
    tools.show_gizmo = false;
    check(hit(400, 155) == -1, "hidden icons do not intercept clicks");
  }

  void test_pie()
  {
    auto& io              = ImGui::GetIO();
    const PieItem items[] = {{"North"}, {"East", "", false}, {"South"}, {"West"}};
    int choice            = -1;
    const auto draw       = [&]
    {
      if (ImGui::IsMouseClicked(1))
      {
        ImGui::OpenPopup("Pie");
      }
      choice = pie_menu("Pie", items);
    };
    for (int expected : {0, -1, 2, 3})
    {
      io.AddMousePosEvent(400, 300);
      io.AddMouseButtonEvent(1, true);
      frame(draw);
      io.AddMouseButtonEvent(1, false);
      frame(draw);
      check(choice == -1, "right click waits for a selection");
      const float x = expected == -1 ? 460.f : expected == 3 ? 340.f : 400.f;
      const float y = expected == 0 ? 240.f : expected == 2 ? 360.f : 300.f;
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      check(choice == expected, "clockwise pie choices and disabled slice");
      io.AddMouseButtonEvent(0, false);
      frame(draw);
    }
  }

  void test_gizmo()
  {
    Gizmo gizmo;
    auto world = IDENTITY;
    auto vp    = IDENTITY;
    vp[5]      = -1;
    auto& io   = ImGui::GetIO();
    for (auto mode : {Tool::MOVE, Tool::SCALE, Tool::ROTATE})
    {
      world           = IDENTITY;
      const auto draw = [&]
      {
        gizmo.draw("object", {0, 0}, {800, 600}, vp, world, mode);
      };
      const bool rotating = mode == Tool::ROTATE;
      io.AddMousePosEvent(rotating ? 444.f : 440.f, rotating ? 267.f : 300.f);
      frame(draw);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      check(gizmo.active(), "handle captured");
      io.AddMousePosEvent(480, rotating ? 296.f : 300.f);
      frame(draw);
      if (rotating)
      {
        check(std::abs(world[1]) > .1f &&
                std::abs(world[0] * world[0] + world[1] * world[1] - 1) < .001f,
              "rotation preserves scale");
      } else if (mode == Tool::MOVE)
      {
        check(std::abs(world[3] - .1f) < .001f, "translated X");
      } else
      {
        check(world[0] > 1.5f && world[5] == 1, "local scale");
      }
      io.AddKeyEvent(ImGuiKey_Escape, true);
      frame(draw);
      check(world == IDENTITY && !gizmo.active(), "escape restores original");
      io.AddKeyEvent(ImGuiKey_Escape, false);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
    }
    vp[12]          = .5f;
    const auto draw = [&]
    {
      gizmo.draw("offset", {100, 80}, {400, 300}, vp, world, Tool::MOVE);
    };
    io.AddMousePosEvent(330, 230);
    frame(draw);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMousePosEvent(370, 230);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    check(!gizmo.active() && std::abs(world[3] - 40.f / 180.f) < .001f,
          "perspective drag and release");
  }

  void test_precision()
  {
    Gizmo gizmo;
    GizmoSettings settings{.snapping = true};
    auto world      = IDENTITY;
    auto vp         = IDENTITY;
    auto& io        = ImGui::GetIO();
    const auto drag = [&](Tool tool, ImVec2 from, ImVec2 to)
    {
      const auto draw = [&]
      {
        gizmo.draw("precision", {0, 0}, {800, 600}, vp, world, tool, settings);
      };
      io.AddMousePosEvent(from.x, from.y);
      frame(draw);
      io.AddMouseButtonEvent(0, true);
      frame(draw);
      check(gizmo.active(), "precision handle captured");
      io.AddMousePosEvent(to.x, to.y);
      frame(draw);
      io.AddMouseButtonEvent(0, false);
      frame(draw);
      check(!gizmo.active(), "precision handle released");
    };

    for (int i = 0; i < 3; ++i)
    {
      const int j = (i + 1) % 3;
      const int k = (i + 2) % 3;
      vp          = {};
      vp[j]       = 1;
      vp[4 + k]   = -1;
      vp[11]      = .5f;
      vp[15]      = 1;
      world       = IDENTITY;
      drag(Tool::MOVE, {422, 278}, {505, 151});
      check(world[4 * j + 3] == .25f && world[4 * k + 3] == .5f && world[4 * i + 3] == 0,
            "plane snaps both components, leaving the third fixed");
    }
    world  = IDENTITY;
    vp[12] = .5f;
    vp[13] = .25f;
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    drag(Tool::MOVE, {422, 278}, {502, 248});
    check(std::abs(world[3] - .2f / .875f) < .0001f && std::abs(world[7] - .1f / .875f) < .0001f,
          "Ctrl overrides snapping on a perspective plane");
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    vp[12] = vp[13] = 0;

    const std::array<float, 16> turned = {0, -3, 0, 0, 2, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 1};
    world                              = turned;
    drag(Tool::SCALE, {400, 300}, {431, 300});
    check(world[1] == -4.5f && world[4] == 3 && world[10] == 6 && world[15] == 1,
          "uniform snapping preserves proportions and orientation");
    world          = turned;
    settings.local = true;
    drag(Tool::MOVE, {400, 260}, {400, 198});
    check(world[3] == 0 && world[7] == .25f, "local X movement follows the rotated basis");
    world                     = IDENTITY;
    settings.rotation_degrees = 45;
    drag(Tool::ROTATE, {444, 267}, {462, 297});
    check(std::abs(world[0] - std::sqrt(.5f)) < .001f && world[1] > .7f, "snapped rotation");
  }

  void test_tools()
  {
    auto& io = ImGui::GetIO();
    Palette palette;
    const Command items[] = {{"viewer", "Texture viewer", "Inspect"},
                             {"compare", "Compare outputs", "Inspect"},
                             {"scene", "Scene Hierarchy", "Window"}};
    check(palette.results(items, "tXV") == std::vector<int>{0}, "fuzzy command search");
    check(palette.results(items, "zzz").empty(), "unmatched command");
    bool open     = true;
    int chosen    = -1;
    auto commands = [&]
    {
      const int result = ToolRenderer::command_palette(palette, open, items);
      open             = false;
      if (result >= 0)
      {
        chosen = result;
      }
    };
    frame(commands);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_DownArrow, true);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_DownArrow, false);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame(commands);
    check(chosen == 1, "down and enter run the second command");
    check(palette.results(items, "").front() == 1, "recent command first");
    open = true;
    frame(commands);
    frame(commands);
    io.AddInputCharactersUTF8("shr");
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame(commands);
    check(chosen == 2, "typed query updates selection");
    open   = true;
    chosen = -1;
    frame(commands);
    frame(commands);
    io.AddInputCharactersUTF8("scene");
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Escape, true);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Escape, false);
    frame(commands);
    check(chosen == -1 && ImGui::GetCurrentContext()->OpenPopupStack.empty(),
          "escape cancels filtered commands");
    open = true;
    frame(commands);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Tab, true);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Tab, false);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame(commands);
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame(commands);
    check(chosen == 1, "Tab navigates the recent command list");
    Activity activity;
    activity.start("scene.glb", "Loading assets");
    check(activity.busy() && !activity.open, "progress is independent of activity history");
    bool editor_clicked = false;
    int cancels         = 0;
    const auto loading  = [&]
    {
      editor_clicked |= ImGui::Button("Editor", {100, 38});
      const auto action = ToolRenderer::activity_panel(
        activity, cancels ? "Cancelling..." : "Parsing", .5f, cancels == 0);
      if (action == Activity::Action::CANCEL)
      {
        ++cancels;
      }
    };
    const auto click = [&](float x, float y)
    {
      io.AddMousePosEvent(x, y);
      io.AddMouseButtonEvent(0, true);
      frame(loading);
      io.AddMouseButtonEvent(0, false);
      frame(loading);
    };
    frame(loading);
    frame(loading);
    frame(loading);
    const auto* modal = ImGui::GetTopMostPopupModal();
    check(modal && !modal->HasCloseButton && (modal->Flags & ImGuiWindowFlags_NoTitleBar) &&
            (modal->Flags & ImGuiWindowFlags_NoMove),
          "loading has no title bar, close button or dragging");
    check(std::abs(modal->Pos.x + modal->Size.x * .5f - io.DisplaySize.x * .5f) < 2 &&
            std::abs(modal->Pos.y + modal->Size.y * .5f - io.DisplaySize.y * .5f) < 2,
          "loading is centered");
    click(35, 25);
    io.AddKeyEvent(ImGuiKey_Escape, true);
    frame(loading);
    io.AddKeyEvent(ImGuiKey_Escape, false);
    frame(loading);
    check(!editor_clicked && !cancels && ImGui::GetTopMostPopupModal() == modal,
          "outside clicks and Escape cannot dismiss loading or interact with the editor");
    click(modal->Pos.x + modal->Size.x - 45, modal->Pos.y + modal->Size.y - 25);
    click(modal->Pos.x + modal->Size.x - 45, modal->Pos.y + modal->Size.y - 25);
    check(cancels == 1 && activity.busy() && ImGui::GetTopMostPopupModal() == modal,
          "cancel stays modal and cannot repeat while the importer stops");
    activity.finish("Failed", Activity::Kind::ERROR_MESSAGE, true);
    check(!activity.busy() && activity.open && activity.history().front().detail == "scene.glb",
          "failed import remains visible");
    frame(loading);
    check(!ImGui::GetTopMostPopupModal() && !modal->Active,
          "failed import releases the editor without drawing an empty popup");
    activity.start("scene.glb");
    cancels = 0;
    frame(loading);
    check(ImGui::GetTopMostPopupModal(), "retry blocks the editor again");
    activity.finish("Imported", Activity::Kind::SUCCESS, false);
    frame(loading);
    frame(loading);
    click(35, 25);
    check(editor_clicked && !activity.open && !activity.busy() && !ImGui::GetTopMostPopupModal(),
          "successful retry releases the editor");
    for (int i = 0; i < 40; ++i)
    {
      activity.notify("Task", std::to_string(i));
    }
    check(activity.history().size() == 32 && activity.history().front().detail == "39",
          "bounded activity history");
    frame(
      [&]
      {
        ToolRenderer::activity_panel(activity, "", 0, false);
      });
    ImageView image;
    image.zoom_at({.25f, .75f}, 4);
    auto fixed = image.uv({.25f, .75f});
    check(fixed.x == .25f && fixed.y == .75f, "zoom anchors the cursor");
    image.pan({2, -2});
    check(image.origin.x == 0 && image.origin.y == .75f, "pan stays inside texture");
    image.zoom_at({0, 0}, .01f);
    check(image.zoom == 1 && image.origin.y == 0, "zoom out restores fit");
    auto draw = [&]
    {
      ImGui::SetCursorScreenPos({100, 100});
      ImGui::Dummy({400, 200});
      const auto cursor = ImGui::GetCursorScreenPos();
      ToolRenderer::image_interaction(image, true);
      check(ImGui::GetCursorScreenPos() == cursor, "divider leaves the image layout unchanged");
    };
    frame(draw);
    io.AddMousePosEvent(200, 150);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    check(image.pinned && image.probe.x == .25f && image.probe.y == .25f, "click pins raw pixel");
    io.AddMousePosEvent(300, 200);
    io.AddMouseButtonEvent(0, true);
    frame(draw);
    io.AddMousePosEvent(400, 200);
    frame(draw);
    io.AddMouseButtonEvent(0, false);
    frame(draw);
    check(image.split == .75f && image.pinned && image.probe.x == .25f,
          "dragging divider preserves pin");
  }

  void test_docks()
  {
    const char* view[]       = {"Scene"};
    const char* tree[]       = {"Tree"};
    const char* properties[] = {"Inspector", "Settings"};
    for (int i = 0; i < 8; ++i)
    {
      auto& io = ImGui::GetIO();
      if (i == 5)
      {
        io.AddMousePosEvent(783, 11);
        io.AddMouseButtonEvent(0, true);
      }
      if (i == 6)
      {
        io.AddMouseButtonEvent(0, false);
      }
      ImGui::NewFrame();
      dock_workspace(ImGui::GetID("Workspace"), {view, tree, properties}, i == 2);
      ImGuiID nodes[4];
      int n = 0;
      for (const auto* name : {"Scene", "Tree", "Inspector", "Settings"})
      {
        ImGui::Begin(name);
        nodes[n++] = ImGui::GetWindowDockID();
        ImGui::End();
      }
      check(nodes[0] && nodes[0] != nodes[1] && nodes[1] != nodes[2] && nodes[2] == nodes[3],
            "dock layout");
      if (i == 7)
      {
        check(!ImGui::GetCurrentContext()->OpenPopupStack.empty(), "dock icon opens native menu");
      }
      ImGui::Render();
    }
  }
}

auto main() -> int
{
  ImGui::CreateContext();
  auto& io       = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {800, 600};
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  unsigned char* pixels;
  int width, height;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
  apply_theme();
  test_slider();
  test_properties();
  test_dropdown_and_empty_header();
  test_inspector_controls();
  test_sections_and_color();
  test_coordinates();
  test_coordinate_layout();
  test_scene_tree();
  test_viewport();
  test_viewport_icons();
  test_pie();
  test_gizmo();
  test_precision();
  test_tools();
  test_docks();
  ImGui::DestroyContext();
}
