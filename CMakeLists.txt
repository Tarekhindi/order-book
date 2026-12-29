cmake_minimum_required(VERSION 3.16)
project(order_book LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(OB_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

add_library(orderbook src/OrderBook.cpp)
target_include_directories(orderbook PUBLIC include)
target_compile_options(orderbook PUBLIC -Wall -Wextra -Wpedantic -Werror)
if(OB_SANITIZE)
  target_compile_options(orderbook PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(orderbook PUBLIC -fsanitize=address,undefined)
endif()

add_executable(ob app/main.cpp)
target_link_libraries(ob PRIVATE orderbook)

add_executable(ob_bench bench/benchmark.cpp)
target_link_libraries(ob_bench PRIVATE orderbook)

enable_testing()
add_executable(ob_tests tests/test_orderbook.cpp)
target_link_libraries(ob_tests PRIVATE orderbook)
add_test(NAME unit_tests COMMAND ob_tests)
