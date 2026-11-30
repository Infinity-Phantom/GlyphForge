cmake_minimum_required(VERSION 3.22)
project(GlyphForge VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB_RECURSE GF_LIBRARY_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp"
)

add_executable(glyphforge src/main.cpp src/app.cpp ${GF_LIBRARY_SOURCES})
target_include_directories(glyphforge PRIVATE src)
target_compile_options(glyphforge PRIVATE -Wall -Wextra -Wno-missing-field-initializers)

if(WIN32)
    target_link_libraries(glyphforge PRIVATE winmm)
    enable_language(RC)
    target_sources(glyphforge PRIVATE src/resources/glyphforge.rc)
    set_source_files_properties(src/resources/glyphforge.rc PROPERTIES
        COMPILE_FLAGS "-I${CMAKE_CURRENT_SOURCE_DIR}/assets")
endif()

file(GLOB GF_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
)
list(REMOVE_ITEM GF_TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/tests/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/tests/framework.cpp")

add_executable(glyphforge_tests tests/main.cpp tests/framework.cpp
    ${GF_TEST_SOURCES} ${GF_LIBRARY_SOURCES})
target_include_directories(glyphforge_tests PRIVATE src)
target_include_directories(glyphforge_tests PRIVATE tests)
target_compile_options(glyphforge_tests PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
if(WIN32)
    target_link_libraries(glyphforge_tests PRIVATE winmm)
endif()

enable_testing()
add_test(NAME glyphforge_tests COMMAND glyphforge_tests)
