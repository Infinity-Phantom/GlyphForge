CXX ?= g++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Isrc -Isrc/engine
LDFLAGS ?=

BUILD_DIR := build
ENGINE_SOURCES := $(wildcard src/engine/*.cpp)
ENGINE_HEADERS := $(wildcard src/engine/*.hpp)
APP := $(BUILD_DIR)/glyphforge
TESTS := $(BUILD_DIR)/gf_tests

.PHONY: all test validate run clean

all: $(APP) $(TESTS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(APP): src/main.cpp $(ENGINE_SOURCES) $(ENGINE_HEADERS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -o $@ src/main.cpp $(ENGINE_SOURCES) $(LDFLAGS)

$(TESTS): tests/test_engine.cpp $(ENGINE_SOURCES) $(ENGINE_HEADERS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -g $(CPPFLAGS) -o $@ tests/test_engine.cpp $(ENGINE_SOURCES) $(LDFLAGS)

test: $(TESTS)
	./$(TESTS)

validate: $(APP)
	./$(APP) --validate --game games/demo

run: $(APP)
	./$(APP)

clean:
	rm -rf $(BUILD_DIR)
