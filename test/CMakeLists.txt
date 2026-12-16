# The host tests, a CMake project of their own: python test/run_tests.py builds
# and runs them. The CMakeLists.txt at the top of the repository is the one for
# your application, and has nothing of the tests.
cmake_minimum_required(VERSION 3.16)
project(ws28xx_tests LANGUAGES C)
enable_testing()

# ws28xx as the tests build it. The stub main.h stands in for your project's.
add_library(ws28xx STATIC ../src/ws28xx.c)
target_include_directories(ws28xx PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/stub)
target_compile_features(ws28xx PUBLIC c_std_11)

# Unity is vendored in test/unity. It is third party code, so it is built as its
# own target and is deliberately left out of this project's -Werror.
add_library(unity STATIC unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)

# ws28xx has no settings, so one build covers it all. The test file has a timer
# and a DMA of its own, which keep the time each frame takes.
add_executable(test_ws28xx test_ws28xx.c)
target_link_libraries(test_ws28xx PRIVATE ws28xx unity)
target_include_directories(test_ws28xx PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stub)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(WS28XX_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wundef)
    target_compile_options(ws28xx PRIVATE ${WS28XX_WARNINGS})
    target_compile_options(test_ws28xx PRIVATE ${WS28XX_WARNINGS})
endif()

add_test(NAME ws28xx COMMAND test_ws28xx)
