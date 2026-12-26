get_filename_component(renderlab "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(GLOB_RECURSE sources RELATIVE "${renderlab}"
     "${renderlab}/*.cpp" "${renderlab}/*.h" "${renderlab}/*.hpp" "${renderlab}/*.inl")
list(FILTER sources EXCLUDE REGEX "(^|/)(out|build|CMakeFiles)/")
foreach(source IN LISTS sources)
  file(STRINGS "${renderlab}/${source}" direct_calls
       REGEX "([Ii]m[Gg]ui|IMGUI_|IM_COL|Im(Strv|Vec[24]|TextureID|DrawList|U32)|app/gui/|app::widgets::)")
  if(direct_calls)
    message(FATAL_ERROR "Use app::Gui in ${source}. Found ${direct_calls}")
  endif()
endforeach()
