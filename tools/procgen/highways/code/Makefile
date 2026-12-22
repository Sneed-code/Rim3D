CXX ?= g++
RIM3D_PUBLIC = /home/user/rim3d/game/Plugins/ColonySim/Source/ColonySim/Public
RIM3D_TP = /home/user/rim3d/game/Plugins/ColonySim/ThirdParty

CXXFLAGS_BASE = -std=c++20 -O2 -fno-rtti -Wall -Wextra -Wpedantic -Werror -Wshadow \
                -I. -I$(RIM3D_PUBLIC) -I$(RIM3D_TP)
CXXFLAGS = $(CXXFLAGS_BASE) -fno-exceptions
TEST_CXXFLAGS = $(CXXFLAGS_BASE)

BUILD_DIR = build

.PHONY: all clean test

all: $(BUILD_DIR)/highway_cli $(BUILD_DIR)/tests

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/HighwayGen.o: HighwayGen.cpp HighwayGen.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/HighwayMesh.o: HighwayMesh.cpp HighwayMesh.h HighwayGen.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/highway_cli.o: highway_cli.cpp HighwayMesh.h HighwayGen.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/tests.o: tests.cpp HighwayMesh.h HighwayGen.h | $(BUILD_DIR)
	$(CXX) $(TEST_CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/highway_cli: $(BUILD_DIR)/highway_cli.o $(BUILD_DIR)/HighwayGen.o $(BUILD_DIR)/HighwayMesh.o
	$(CXX) $^ -o $@

$(BUILD_DIR)/tests: $(BUILD_DIR)/tests.o $(BUILD_DIR)/HighwayGen.o $(BUILD_DIR)/HighwayMesh.o
	$(CXX) $^ -o $@

test: $(BUILD_DIR)/tests
	$(BUILD_DIR)/tests

clean:
	rm -rf $(BUILD_DIR)
