# GlyphForge build (C++23, g++). On Windows use build.ps1 / build.bat.
CXX ?= g++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Isrc

ifeq ($(OS),Windows_NT)
LDLIBS += -lwinmm
endif

APP_SOURCE := src/app.cpp
LIB_SOURCES := $(wildcard src/core/*.cpp src/game/*.cpp src/ui/*.cpp)
TEST_SOURCES := $(wildcard tests/test_*.cpp) tests/framework.cpp tests/main.cpp

.PHONY: all tests run clean

all: build/glyphforge

build:
ifeq ($(OS),Windows_NT)
	@if not exist build mkdir build
else
	@mkdir -p build
endif

build/glyphforge: build src/main.cpp $(APP_SOURCE) $(LIB_SOURCES)
	$(CXX) $(CXXFLAGS) $(filter-out build,$^) -o $@ $(LDLIBS)

build/glyphforge_tests: build $(LIB_SOURCES) tests/framework.cpp tests/main.cpp $(filter-out tests/framework.cpp tests/main.cpp,$(TEST_SOURCES))
	$(CXX) $(CXXFLAGS) $(LIB_SOURCES) tests/framework.cpp tests/main.cpp $(filter-out tests/framework.cpp tests/main.cpp,$(TEST_SOURCES)) -o $@ $(LDLIBS)

tests: build/glyphforge_tests
	./build/glyphforge_tests

run: build/glyphforge
	./build/glyphforge

clean:
	rm -rf build
