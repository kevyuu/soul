set(SHADER_SOURCES shaders/texture_3d_sample.hlsl)
list(APPEND SHADER_SOURCES ../common/shaders/texture.shared.hlsl)

create_shaders_target(texture_3d_shaders "${SHADER_SOURCES}")

add_executable(texture_3d_sample "texture_3d_sample.cpp")
target_link_libraries(texture_3d_sample PRIVATE sample_common)
add_dependencies(texture_3d_sample texture_3d_shaders)
executable_add_slang_dependencies(texture_3d_sample)
