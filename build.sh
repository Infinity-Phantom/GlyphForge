#!/bin/sh
# Build GlyphForge with a C++23 compiler. No third-party dependencies.
set -eu
cd "$(dirname "$0")"

CXX="${CXX:-g++}"
CXXFLAGS="${CXXFLAGS:--O2 -Wall -Wextra -Wpedantic}"
ENGINE_SOURCES="src/engine/*.cpp"

mkdir -p build

echo "==> Building build/glyphforge with $CXX"
# shellcheck disable=SC2086
$CXX -std=c++23 $CXXFLAGS -Isrc -Isrc/engine -o build/glyphforge \
    src/main.cpp $ENGINE_SOURCES

echo "==> Building build/gf_tests"
# shellcheck disable=SC2086
$CXX -std=c++23 $CXXFLAGS -g -Isrc -Isrc/engine -o build/gf_tests \
    tests/test_engine.cpp $ENGINE_SOURCES

echo "==> Validating demo content"
./build/glyphforge --validate --game games/demo

echo "==> Running tests"
./build/gf_tests

echo
echo "Build complete: build/glyphforge"
echo "Run: ./build/glyphforge"
