#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

#include <imgui/backends/imgui_impl_dx11.h>
#include <imgui/backends/imgui_impl_win32.h>
#include <imgui/imgui.h>

#include "app/impl/material_icon.embed.h"
#include "app/impl/roboto_regular.embed.h"
#include "widgets.h"

using Microsoft::WRL::ComPtr;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
void draw_gallery();

namespace
{
  auto CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) -> LRESULT
  {
    if (ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam))
    {
      return 1;
    }
    if (message == WM_DESTROY)
    {
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
  }

  void load_fonts(ImFontAtlas* fonts)
  {
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    fonts->AddFontFromMemoryTTF(
      const_cast<uint8_t*>(g_RobotoRegular), sizeof(g_RobotoRegular), 18, &config);
    config.MergeMode              = true;
    config.PixelSnapH             = true;
    config.GlyphOffset            = {0, 3};
    static const ImWchar ranges[] = {0xe000, 0xf8ff, 0};
    fonts->AddFontFromMemoryTTF(
      const_cast<uint8_t*>(g_MaterialIcons_Regular_ttf),
      sizeof(g_MaterialIcons_Regular_ttf),
      18,
      &config,
      ranges);
  }
}

auto WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) -> int
{
  ImGui_ImplWin32_EnableDpiAwareness();
  WNDCLASSW cls     = {};
  cls.hInstance     = instance;
  cls.lpszClassName = L"RenderLabGallery";
  cls.lpfnWndProc   = window_proc;
  RegisterClassW(&cls);
  HWND window = CreateWindowW(
    cls.lpszClassName,
    L"RenderLab  |  UI kit",
    WS_OVERLAPPEDWINDOW,
    CW_USEDEFAULT,
    CW_USEDEFAULT,
    1360,
    840,
    nullptr,
    nullptr,
    instance,
    nullptr);
  if (!window)
  {
    return 1;
  }

  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<IDXGISwapChain> swap;
  DXGI_SWAP_CHAIN_DESC desc = {};
  desc.BufferCount          = 2;
  desc.BufferDesc.Format    = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.BufferUsage          = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.OutputWindow         = window;
  desc.SampleDesc.Count     = 1;
  desc.Windowed             = true;
  for (auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
  {
    if (
      SUCCEEDED(D3D11CreateDeviceAndSwapChain(
        nullptr,
        driver,
        nullptr,
        0,
        nullptr,
        0,
        D3D11_SDK_VERSION,
        &desc,
        &swap,
        &device,
        nullptr,
        &context)))
    {
      break;
    }
  }
  if (!swap)
  {
    return 1;
  }
  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
  io.IniFilename = nullptr;
  load_fonts(io.Fonts);
  renderlab::gui::apply_theme();
  ImGui_ImplWin32_Init(window);
  ImGui_ImplDX11_Init(device.Get(), context.Get());
  ShowWindow(window, show);

  ComPtr<ID3D11RenderTargetView> target;
  RECT last   = {};
  MSG message = {};
  while (message.message != WM_QUIT)
  {
    if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
    {
      TranslateMessage(&message);
      DispatchMessageW(&message);
      continue;
    }
    RECT rect;
    GetClientRect(window, &rect);
    if (!rect.right || !rect.bottom || IsIconic(window))
    {
      WaitMessage();
      continue;
    }
    if (!EqualRect(&rect, &last))
    {
      context->OMSetRenderTargets(0, nullptr, nullptr);
      target.Reset();
      ComPtr<ID3D11Texture2D> buffer;
      if (
        FAILED(swap->ResizeBuffers(0, rect.right, rect.bottom, DXGI_FORMAT_UNKNOWN, 0)) ||
        FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&buffer))) ||
        FAILED(device->CreateRenderTargetView(buffer.Get(), nullptr, &target)))
      {
        return 1;
      }
      last = rect;
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    draw_gallery();
    ImGui::Render();
    const float clear[] = {.05f, .05f, .06f, 1};
    context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    context->ClearRenderTargetView(target.Get(), clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    if (FAILED(swap->Present(1, 0)))
    {
      return 1;
    }
  }
  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  return 0;
}
