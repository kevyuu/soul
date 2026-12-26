cmake_minimum_required(VERSION 3.21)
project(renderlab_gui LANGUAGES CXX)
include(${CMAKE_CURRENT_LIST_DIR}/../../../soul/src/app/gui/standalone.cmake)
add_test(NAME renderlab_gui_boundary
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_LIST_DIR}/check_gui_api.cmake)
