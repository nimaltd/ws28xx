# The host tests, a CMake project of their own: python test/run_tests.py builds
# and runs them. The CMakeLists.txt at the top of the repository is the one for
# your application, and has nothing of the tests.
cmake_minimum_required(VERSION 3.16)
project(ws28_tests LANGUAGES C)
enable_testing()

# ws28 as the tests build it. The stub main.h stands in for your project's, and
# the osal in fake/ for the real one. ws28 reaches the RTOS only through
# osal_pause(), which the test file makes a sleep to the next tick, as with an
# RTOS, or nothing, as bare metal, so there is no build per RTOS: those are
# osal's tests to run.
add_library(ws28 STATIC ../src/ws28.c)
target_include_directories(ws28 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/stub
    ${CMAKE_CURRENT_SOURCE_DIR}/fake)
target_compile_features(ws28 PUBLIC c_std_11)

# Unity is vendored in test/unity. It is third party code, so it is built as its
# own target and is deliberately left out of this project's -Werror.
add_library(unity STATIC unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)

set(WS28_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wundef -Wformat -Wformat-security)

# The test file has a timer and a DMA of its own, which keep the time each frame
# takes. With ws28_config.h exactly as it ships:
add_executable(test_ws28 test_ws28.c)
target_link_libraries(test_ws28 PRIVATE ws28 unity)
target_include_directories(test_ws28 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stub)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ws28 PRIVATE ${WS28_WARNINGS})
    target_compile_options(test_ws28 PRIVATE ${WS28_WARNINGS})
endif()

add_test(NAME ws28 COMMAND test_ws28)

# One build of the suite, with the settings given. Defining WS28_CONFIG_H, the
# include guard of ws28_config.h, skips the shipped file, and the build then
# gives every setting itself. The definitions are PUBLIC so the test file is
# built with the same settings as the library it tests.
function(ws28_suite name)
    add_library(ws28_${name} STATIC ${CMAKE_CURRENT_SOURCE_DIR}/../src/ws28.c)
    target_include_directories(ws28_${name} PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}/stub
        ${CMAKE_CURRENT_SOURCE_DIR}/fake)
    target_compile_definitions(ws28_${name} PUBLIC WS28_CONFIG_H ${ARGN})
    target_compile_features(ws28_${name} PUBLIC c_std_11)

    add_executable(test_ws28_${name} test_ws28.c)
    target_link_libraries(test_ws28_${name} PRIVATE ws28_${name} unity)
    target_include_directories(test_ws28_${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stub)

    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(ws28_${name} PRIVATE ${WS28_WARNINGS})
        target_compile_options(test_ws28_${name} PRIVATE ${WS28_WARNINGS})
    endif()

    add_test(NAME ws28_${name} COMMAND test_ws28_${name})
endfunction()

# The times ws28_config.h ships.
set(WS28_TIMES
    WS28_BIT_NS=1250U
    WS28_ZERO_NS=300U
    WS28_ONE_NS=700U
    WS28_RESET_US=280U)

# The other two kinds of DMA: the one with a FIFO of the F2, F4, F7 and H7, which takes
# a half word for each bit, and the GPDMA of the H5, U5 and H7RS.
ws28_suite(fifo WS28_ORDER=WS28_ORDER_GRB ${WS28_TIMES} STUB_FIFO)
ws28_suite(gpdma WS28_ORDER=WS28_ORDER_GRB ${WS28_TIMES} STUB_GPDMA)

# Every other order.
foreach(order RGB BRG BGR RBG GBR)
    string(TOLOWER ${order} lower)
    ws28_suite(${lower} WS28_ORDER=WS28_ORDER_${order} ${WS28_TIMES})
endforeach()

# A WS2811 wired for its slow speed: a bit twice as long, and the short reset.
ws28_suite(slow
    WS28_ORDER=WS28_ORDER_RGB
    WS28_BIT_NS=2500U
    WS28_ZERO_NS=500U
    WS28_ONE_NS=1200U
    WS28_RESET_US=50U)

# Times that slow clocks cannot keep apart: a 0 that rounds to no count, a 1 as
# long as a 0, and a 1 as long as the bit. 48 MHz, which most tests use, still
# keeps them apart.
ws28_suite(short_zero WS28_ORDER=WS28_ORDER_GRB
    WS28_BIT_NS=1250U WS28_ZERO_NS=50U WS28_ONE_NS=700U WS28_RESET_US=280U)
ws28_suite(close WS28_ORDER=WS28_ORDER_GRB
    WS28_BIT_NS=1250U WS28_ZERO_NS=300U WS28_ONE_NS=310U WS28_RESET_US=280U)
ws28_suite(long_one WS28_ORDER=WS28_ORDER_GRB
    WS28_BIT_NS=1250U WS28_ZERO_NS=300U WS28_ONE_NS=1230U WS28_RESET_US=280U)
