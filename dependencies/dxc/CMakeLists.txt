if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_path(DXC_INCLUDE_DIR dxcapi.h HINTS "${DXC_ROOT}" "$ENV{VULKAN_SDK}" PATH_SUFFIXES include/dxc REQUIRED)
  find_library(DXC_LIBRARY dxcompiler HINTS "${DXC_ROOT}" "$ENV{VULKAN_SDK}" PATH_SUFFIXES lib REQUIRED)
  add_library(dxc SHARED IMPORTED GLOBAL)
  set_target_properties(dxc PROPERTIES IMPORTED_LOCATION "${DXC_LIBRARY}"
                        INTERFACE_INCLUDE_DIRECTORIES "${DXC_INCLUDE_DIR}")
  function(executable_add_dxc_dependencies target_name)
    # Linux executables use the build RPATH.
  endfunction()
  return()
endif()

add_library(
  dxc
  SHARED
  IMPORTED
  GLOBAL)
target_include_directories(dxc INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
# The bundled DXC can emit invalid SPIR-V for shaders containing texture objects.
file(TO_CMAKE_PATH "$ENV{VULKAN_SDK}" vulkan_sdk)
if(vulkan_sdk AND EXISTS "${vulkan_sdk}/Lib/dxcompiler.lib" AND EXISTS "${vulkan_sdk}/Bin/dxcompiler.dll")
  set_target_properties(dxc PROPERTIES
    IMPORTED_IMPLIB "${vulkan_sdk}/Lib/dxcompiler.lib"
    IMPORTED_LOCATION "${vulkan_sdk}/Bin/dxcompiler.dll")
else()
  set_target_properties(dxc PROPERTIES
    IMPORTED_IMPLIB "${CMAKE_CURRENT_SOURCE_DIR}/bin/windows-x64/release/dxcompiler.lib"
    IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/bin/windows-x64/release/dxcompiler.dll")
endif()

function(executable_add_dxc_dependencies target_name)
  add_custom_command(
    TARGET ${target_name}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:dxc>
            $<TARGET_FILE_DIR:${target_name}>)
endfunction()
