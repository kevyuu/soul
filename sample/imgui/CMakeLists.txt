create_shaders_target(imgui_shaders "../common/shaders/texture.shared.hlsl")

add_executable(imgui_sample imgui_sample.cpp)
add_dependencies(imgui_sample imgui_shaders)
target_link_libraries(imgui_sample PRIVATE sample_common)
executable_add_slang_dependencies(imgui_sample)
