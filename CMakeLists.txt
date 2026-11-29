cmake_minimum_required(VERSION 3.20)
project(Orderbook LANGUAGES CXX)

# Use C++20, and fail if the compiler can't provide it
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Write compile_commands.json (helps editors like VS Code understand the code)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Core library: the order book itself
add_library(orderbook_lib src/order_book.cpp)
target_include_directories(orderbook_lib PUBLIC include)
target_compile_options(orderbook_lib PRIVATE -Wall -Wextra -Wpedantic)

# Main program
add_executable(orderbook src/main.cpp)
target_link_libraries(orderbook PRIVATE orderbook_lib)

# ---- Tests (GoogleTest downloaded automatically at configure time) ----
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(unit_tests tests/test_basic.cpp tests/test_order_book.cpp)
target_link_libraries(unit_tests PRIVATE orderbook_lib GTest::gtest_main)

# Benchmark program
add_executable(bench bench/bench_main.cpp)
target_link_libraries(bench PRIVATE orderbook_lib)

# Market simulation
add_executable(sim sim/sim_main.cpp)
target_link_libraries(sim PRIVATE orderbook_lib)

include(GoogleTest)
gtest_discover_tests(unit_tests)