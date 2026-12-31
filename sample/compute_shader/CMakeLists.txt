set(SHADER_SOURCES shaders/compute_type.hlsl shaders/compute_shader_sample.hlsl)
list(APPEND SHADER_SOURCES ../common/shaders/texture.shared.hlsl)

create_shaders_target(compute_shader_sample_shaders "${SHADER_SOURCES}")

add_executable(compute_shader_sample "compute_shader_sample.cpp")
target_link_libraries(compute_shader_sample PRIVATE sample_common)
add_dependencies(compute_shader_sample compute_shader_sample_shaders)
executable_add_slang_dependencies(compute_shader_sample)
