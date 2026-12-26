cmake_minimum_required(VERSION 3.20)
project(limit_order_book LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)
include_directories(include)

add_executable(lob_benchmark src/main.cpp)
target_compile_options(lob_benchmark PRIVATE -O3 -march=native)

# Profile-guided optimisation, driven by pgo.sh
set(LOB_PGO "" CACHE STRING "empty, generate or use")
if(LOB_PGO STREQUAL "generate")
  target_compile_options(lob_benchmark PRIVATE -fprofile-generate=${CMAKE_BINARY_DIR}/profile)
  target_link_options(lob_benchmark PRIVATE -fprofile-generate=${CMAKE_BINARY_DIR}/profile)
elseif(LOB_PGO STREQUAL "use")
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(PROFILE ${CMAKE_BINARY_DIR}/profile/merged.profdata)
  else()
    set(PROFILE ${CMAKE_BINARY_DIR}/profile)
  endif()
  target_compile_options(lob_benchmark PRIVATE -fprofile-use=${PROFILE})
  target_link_options(lob_benchmark PRIVATE -fprofile-use=${PROFILE})
endif()

enable_testing()
find_package(GTest REQUIRED)

set(SAN -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all)
add_executable(run_tests tests/test_order_book.cpp)
target_compile_options(run_tests PRIVATE ${SAN})
target_link_options(run_tests PRIVATE ${SAN})
target_link_libraries(run_tests PRIVATE GTest::gtest_main)
add_test(NAME order_book COMMAND run_tests)

add_executable(no_alloc_test tests/test_no_alloc.cpp)
add_test(NAME no_alloc COMMAND no_alloc_test)
