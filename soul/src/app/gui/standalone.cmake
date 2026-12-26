set(root "${CMAKE_CURRENT_LIST_DIR}/../../../..")
set(imgui "${root}/dependencies/imgui")

add_library(gallery_imgui STATIC
    ${imgui}/imgui.cpp ${imgui}/imgui_draw.cpp ${imgui}/imgui_widgets.cpp ${imgui}/imgui_tables.cpp)
target_include_directories(gallery_imgui PUBLIC ${root}/dependencies ${imgui})
target_compile_features(gallery_imgui PUBLIC cxx_std_23)
target_compile_definitions(gallery_imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS NOMINMAX)

include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)
add_library(soul_gui STATIC ${SOUL_GUI_SOURCES})
target_include_directories(soul_gui PUBLIC ${CMAKE_CURRENT_LIST_DIR} ${root}/soul/src)
target_link_libraries(soul_gui PUBLIC gallery_imgui)

if(WIN32)
  add_executable(renderlab_gallery WIN32 ${CMAKE_CURRENT_LIST_DIR}/gallery/main.cpp ${CMAKE_CURRENT_LIST_DIR}/gallery/gallery.cpp
      ${imgui}/backends/imgui_impl_dx11.cpp ${imgui}/backends/imgui_impl_win32.cpp)
  target_link_libraries(renderlab_gallery PRIVATE soul_gui d3d11 dxgi d3dcompiler)
endif()

enable_testing()
add_executable(gui_tests ${CMAKE_CURRENT_LIST_DIR}/tests.cpp)
target_link_libraries(gui_tests PRIVATE soul_gui)
add_test(NAME gui_tests COMMAND gui_tests)
