include(FetchContent)

# Pin the compiler independently of the Vulkan SDK. For offline builds, point
# FETCHCONTENT_SOURCE_DIR_SLANG_SDK at the unpacked release archive.
set(SLANG_VERSION 2026.24.2)
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(slang_platform windows-x86_64.zip)
  set(slang_sha256 fb138ece3d9d67ecd34006a19cd08e60e089e3bbe2fab6949f6ae7f09bada757)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  set(slang_platform linux-x86_64.tar.gz)
  set(slang_sha256 3f44ec49175057f46ec4391d632c0ee32088e44c84b621694f744684cf39bafc)
else()
  message(FATAL_ERROR "Provide an x64 Windows or Linux build environment for Slang")
endif()

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
  slang_sdk
  URL "https://github.com/shader-slang/slang/releases/download/v${SLANG_VERSION}/slang-${SLANG_VERSION}-${slang_platform}"
  URL_HASH SHA256=${slang_sha256})
FetchContent_MakeAvailable(slang_sdk)
find_package(slang ${SLANG_VERSION} EXACT CONFIG REQUIRED
             PATHS "${slang_sdk_SOURCE_DIR}/cmake" "${slang_sdk_SOURCE_DIR}/lib/cmake/slang"
             NO_DEFAULT_PATH)

function(executable_add_slang_dependencies target_name)
  configure_file("${PROJECT_SOURCE_DIR}/soul/shaders/soul.slangh"
                 "${CMAKE_CURRENT_BINARY_DIR}/shaders/soul.slangh" COPYONLY)
  configure_file("${PROJECT_SOURCE_DIR}/soul/shaders/gui.shared.hlsl"
                 "${CMAKE_CURRENT_BINARY_DIR}/shaders/gui.shared.hlsl" COPYONLY)
  if(WIN32)
    add_custom_command(
      TARGET ${target_name} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:slang::slang> $<TARGET_FILE:slang::slang-glslang>
              $<TARGET_FILE_DIR:${target_name}>
      VERBATIM)
  endif()
endfunction()
