set(SHADER_SOURCES
    ../common/shaders/obj_vertex.shared.hlsl
    ../common/shaders/rt_type.hlsl
    ../common/shaders/wavefront_material.hlsl
    shaders/rt_basic_type.hlsl
    shaders/rt_basic_sample.hlsl)
list(APPEND SHADER_SOURCES ../common/shaders/texture.shared.hlsl)

create_shaders_target(rt_basic_shaders "${SHADER_SOURCES}")

add_executable(rt_basic_sample "rt_basic_sample.cpp")
target_link_libraries(rt_basic_sample PRIVATE sample_common)
add_dependencies(rt_basic_sample rt_basic_shaders)
executable_add_slang_dependencies(rt_basic_sample)
