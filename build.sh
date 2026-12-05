#!/bin/sh
# Builds GlyphForge with g++ and C++23.
# Usage: ./build.sh          build the engine
#        ./build.sh tests    build and run the test suite
set -e
CXX=${CXX:-g++}
FLAGS="-std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Isrc ${EXTRA_FLAGS:-}"
LIBS=""
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) LIBS="-lwinmm" ;;
esac
mkdir -p build

if [ "$1" = "tests" ]; then
    $CXX $FLAGS src/core/*.cpp src/game/*.cpp src/ui/*.cpp \
        tests/main.cpp tests/framework.cpp tests/test_*.cpp \
        -o build/glyphforge_tests $LIBS
    ./build/glyphforge_tests
else
    $CXX $FLAGS src/main.cpp src/app.cpp src/core/*.cpp src/game/*.cpp src/ui/*.cpp \
        -o build/glyphforge $LIBS
    echo "Built build/glyphforge"
fi
