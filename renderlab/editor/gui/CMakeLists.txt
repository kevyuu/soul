cmake_minimum_required(VERSION 3.21)
project(renderlab_gui LANGUAGES CXX)

set(root "${CMAKE_CURRENT_SOURCE_DIR}/../../..")
set(imgui "${root}/dependencies/imgui")

add_library(gallery_imgui STATIC
    ${imgui}/imgui.cpp ${imgui}/imgui_draw.cpp ${imgui}/imgui_widgets.cpp ${imgui}/imgui_tables.cpp)
target_include_directories(gallery_imgui PUBLIC ${root}/dependencies ${imgui})
target_compile_features(gallery_imgui PUBLIC cxx_std_23)
target_compile_definitions(gallery_imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS NOMINMAX)

add_library(renderlab_gui STATIC tools.cpp widgets.cpp controls.cpp color_field.cpp coordinates.cpp scene_tree.cpp workspace.cpp gizmo.cpp viewport.cpp)
target_include_directories(renderlab_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(renderlab_gui PUBLIC gallery_imgui)

if(WIN32)
  add_executable(renderlab_gallery WIN32 gallery/main.cpp gallery/gallery.cpp
      ${imgui}/backends/imgui_impl_dx11.cpp ${imgui}/backends/imgui_impl_win32.cpp)
  target_include_directories(renderlab_gallery PRIVATE ${root}/soul/src)
  target_link_libraries(renderlab_gallery PRIVATE renderlab_gui d3d11 dxgi d3dcompiler)
endif()

enable_testing()
add_executable(gui_tests tests.cpp)
target_link_libraries(gui_tests PRIVATE renderlab_gui)
add_test(NAME gui_tests COMMAND gui_tests)
