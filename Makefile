# GlyphForge build (C++23, g++). On Windows use build.ps1 / build.bat.
CXX ?= g++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Isrc

ifeq ($(OS),Windows_NT)
LDLIBS += -lwinmm
endif

LIB_SOURCES := $(wildcard src/core/*.cpp src/game/*.cpp src/ui/*.cpp)
TEST_SOURCES := $(wildcard tests/test_*.cpp) tests/framework.cpp tests/main.cpp

.PHONY: all tests run clean

all: build/glyphforge

build/glyphforge: src/main.cpp $(LIB_SOURCES)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

build/glyphforge_tests: $(LIB_SOURCES) tests/framework.cpp tests/main.cpp $(filter-out tests/framework.cpp tests/main.cpp,$(TEST_SOURCES))
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(LIB_SOURCES) tests/framework.cpp tests/main.cpp $(filter-out tests/framework.cpp tests/main.cpp,$(TEST_SOURCES)) -o $@ $(LDLIBS)

tests: build/glyphforge_tests
	./build/glyphforge_tests

run: build/glyphforge
	./build/glyphforge

clean:
	rm -rf build
