cmake_minimum_required(VERSION 3.16)

# For a CMake project that does not use libnima. In your CMakeLists.txt:
#
#   add_subdirectory(osal)
#   add_subdirectory(ws28)
#   target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::ws28)
#
# INTERFACE on purpose, the same kind of target libnima writes: ws28.c is
# compiled as part of your own target, so it finds main.h and the HAL with your
# include paths and defines. The host tests are a project of their own, in test/.

add_library(ws28_lib INTERFACE)
add_library(nimaltd::ws28 ALIAS ws28_lib)

target_sources(ws28_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/ws28.c)
target_include_directories(ws28_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(ws28_lib INTERFACE c_std_11)

# ws28_show() waits through osal. Add it to the build as well, with
# add_subdirectory(osal), before or after this one.
target_link_libraries(ws28_lib INTERFACE nimaltd::osal)
