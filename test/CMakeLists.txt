add_executable(test_meta test_meta.cpp util.cpp)
target_link_libraries(test_meta PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_core_util test_util.cpp util.cpp)
target_link_libraries(test_core_util PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_array test_array.cpp util.cpp)
target_link_libraries(test_array PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_vector test_vector.cpp util.cpp)
target_link_libraries(test_vector PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_option test_option.cpp util.cpp)
target_link_libraries(test_option PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_maybe_null test_maybe_null.cpp util.cpp)
target_link_libraries(test_maybe_null PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_result test_result.cpp util.cpp)
target_link_libraries(test_result PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_not_null test_not_null.cpp util.cpp)
target_link_libraries(test_not_null PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_intrusive_list test_intrusive_list.cpp util.cpp)
target_link_libraries(test_intrusive_list PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_flag_set "test_flag_set.cpp" util.cpp)
target_link_libraries(test_flag_set PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_bit_vector test_bit_vector.cpp util.cpp)
target_link_libraries(test_bit_vector PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_bitset "test_bitset.cpp" util.cpp)
target_link_libraries(test_bitset PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_sbo_vector "test_sbo_vector.cpp" util.cpp)
target_link_libraries(test_sbo_vector PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_string test_string.cpp util.cpp)
target_link_libraries(test_string PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_variant test_variant.cpp util.cpp)
target_link_libraries(test_variant PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_tuple test_tuple.cpp util.cpp)
target_link_libraries(test_tuple PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_hash test_hash.cpp util.cpp)
target_link_libraries(test_hash PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_robin_table test_robin_table.cpp util.cpp)
target_link_libraries(test_robin_table PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_btree_map test_btree_map.cpp default_allocator.cpp util.cpp)
target_link_libraries(test_btree_map PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_comp_str test_comp_str.cpp util.cpp)
target_link_libraries(test_comp_str PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_deque test_deque.cpp util.cpp)
target_link_libraries(test_deque PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_soa_vector test_soa_vector.cpp util.cpp)
target_link_libraries(test_soa_vector PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_chunked_sparse_pool test_chunked_sparse_pool.cpp util.cpp)
target_link_libraries(test_chunked_sparse_pool PRIVATE GTest::gtest GTest::gtest_main soul)

add_executable(test_sparse_pool test_sparse_pool.cpp util.cpp)
target_link_libraries(test_sparse_pool PRIVATE GTest::gtest GTest::gtest_main soul)

add_test(gtest_meta test_meta)
add_test(gtest_core_util test_core_util)
add_test(gtest_array test_array)
add_test(gtest_vector test_vector)
add_test(gtest_option test_option)
add_test(gtest_maybe_null test_maybe_null)
add_test(gtest_result test_result)
add_test(gtest_not_null test_not_null)
add_test(gtest_intrusive_list test_intrusive_list)
add_test(gtest_flag_set test_flag_set)
add_test(gtest_bit_vector test_bit_vector)
add_test(gtest_bitset test_bitset)
add_test(gtest_sbo_vector test_sbo_vector)
add_test(gtest_string test_string)
add_test(gtest_variant test_variant)
add_test(gtest_tuple test_tuple)
add_test(gtest_hash test_hash)
add_test(gtest_robin_table test_robin_table)
add_test(gtest_btree_map test_btree_map)
add_test(gtest_comp_str test_comp_str)
add_test(gtest_deque test_deque)
add_test(gtest_soa_vector test_soa_vector)
add_test(gtest_chunked_sparse_pool test_chunked_sparse_pool)
add_test(gtest_sparse_pool test_sparse_pool)

add_executable(test_gui test_gui.cpp)
executable_add_slang_dependencies(test_gui)
target_link_libraries(test_gui PRIVATE soul_app)
target_compile_definitions(test_gui PRIVATE IMGUI_USER_CONFIG="app/impl/soul_imconfig.h"
                                            IMGUI_DEFINE_MATH_OPERATORS)
add_test(NAME test_gui COMMAND test_gui)
add_test(NAME renderlab_gui_boundary COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_gui_api.cmake)

add_executable(test_load_batch test_load_batch.cpp ../renderlab/asset/asset_system.cpp)
target_include_directories(test_load_batch PRIVATE ../renderlab)
target_link_libraries(test_load_batch PRIVATE GTest::gtest_main soul_app)
add_test(NAME test_load_batch COMMAND test_load_batch)
set_tests_properties(test_load_batch PROPERTIES TIMEOUT 30)

add_executable(test_scene_representation test_scene_representation.cpp util.cpp)
target_include_directories(test_scene_representation PRIVATE ../renderlab)
target_link_libraries(test_scene_representation PRIVATE GTest::gtest GTest::gtest_main soul)
add_test(NAME test_scene_representation COMMAND test_scene_representation)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # ELF links pull in references to the application allocator even for these
  # suites that don't provide their own implementation.
  foreach(target test_core_util test_maybe_null test_flag_set test_bitset test_hash test_comp_str)
    target_sources(${target} PRIVATE default_allocator.cpp)
  endforeach()
endif()

add_executable(test_shader_compiler test_shader_compiler.cpp default_allocator.cpp util.cpp)
target_link_libraries(test_shader_compiler PRIVATE GTest::gtest_main soul slang::slang)
target_include_directories(test_shader_compiler PRIVATE ../renderlab)
executable_add_slang_dependencies(test_shader_compiler)
add_dependencies(test_shader_compiler renderlab_shaders)
add_test(NAME test_shader_compiler COMMAND test_shader_compiler
         WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/renderlab/shaders")
