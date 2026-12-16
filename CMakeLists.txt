cmake_minimum_required(VERSION 3.16)

# For a CMake project that does not use libnima. In your CMakeLists.txt:
#
#   add_subdirectory(osal)
#   add_subdirectory(ws28xx)
#   target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::ws28xx)
#
# INTERFACE on purpose, the same kind of target libnima writes: ws28xx.c is
# compiled as part of your own target, so it finds main.h and the HAL with your
# include paths and defines. The host tests are a project of their own, in test/.

add_library(ws28xx_lib INTERFACE)
add_library(nimaltd::ws28xx ALIAS ws28xx_lib)

target_sources(ws28xx_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/ws28xx.c)
target_include_directories(ws28xx_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(ws28xx_lib INTERFACE c_std_11)

# ws28xx_show() waits through osal. Add it to the build as well, with
# add_subdirectory(osal), before or after this one.
target_link_libraries(ws28xx_lib INTERFACE nimaltd::osal)
