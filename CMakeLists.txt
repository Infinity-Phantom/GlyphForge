cmake_minimum_required(VERSION 3.20)
project(GlyphForge VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_library(glyphforge_core STATIC
    src/engine/utf8.cpp
    src/engine/json.cpp
    src/engine/canvas.cpp
    src/engine/terminal.cpp
    src/engine/content.cpp
    src/engine/game.cpp
    src/engine/game_ui.cpp
)
target_include_directories(glyphforge_core PUBLIC src)
if(MSVC)
    target_compile_options(glyphforge_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(glyphforge_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(glyphforge src/main.cpp)
target_link_libraries(glyphforge PRIVATE glyphforge_core)

enable_testing()
add_executable(gf_tests tests/test_engine.cpp)
target_link_libraries(gf_tests PRIVATE glyphforge_core)
add_test(NAME gf_tests COMMAND gf_tests)
set_tests_properties(gf_tests PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# Keep generated binaries and saves together in the build directory.
set_target_properties(glyphforge PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set_target_properties(gf_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
