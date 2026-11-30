// GlyphForge - a pure-terminal, monochrome 2D RPG engine.
// Build with C++23: g++ -std=c++23 src/main.cpp src/core/*.cpp src/game/*.cpp
// src/ui/*.cpp -o glyphforge.exe -lwinmm
#include "app.hpp"

int main(int argc, char** argv) {
    return gf::app::run(argc, argv);
}
