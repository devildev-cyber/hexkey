cmake_minimum_required(VERSION 3.22)
project(hexkey VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(HEXKEY_STRICT "Treat warnings as errors" OFF)
option(HEXKEY_SANITIZE "Find memory errors and undefined behaviour while running" OFF)

add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor)
if(HEXKEY_STRICT)
  add_compile_options(-Werror)
endif()
if(HEXKEY_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(hexkey_core STATIC
  drawing/manual.cpp
  drawing/page.cpp
  drawing/scene.cpp
  geometry/box.cpp
  geometry/design.cpp
  geometry/expression.cpp
  geometry/json.cpp
  planner/planner.cpp
  planner/report.cpp)
target_include_directories(hexkey_core PUBLIC ${PROJECT_SOURCE_DIR})

add_executable(hexkey-core cli/main.cpp)
target_link_libraries(hexkey-core PRIVATE hexkey_core)

add_executable(hexkey-tests
  tests/cpp/design_test.cpp
  tests/cpp/drawing_test.cpp
  tests/cpp/geometry_test.cpp
  tests/cpp/main.cpp
  tests/cpp/planner_test.cpp
  tests/cpp/support.cpp)
target_compile_definitions(hexkey-tests PRIVATE HEXKEY_SOURCE="${PROJECT_SOURCE_DIR}")
target_link_libraries(hexkey-tests PRIVATE hexkey_core)

add_executable(hexkey-random tests/cpp/random_main.cpp tests/cpp/support.cpp)
target_link_libraries(hexkey-random PRIVATE hexkey_core)
