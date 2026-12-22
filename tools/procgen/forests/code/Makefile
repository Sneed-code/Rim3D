# The generator itself lives in the game's sim plugin; this folder keeps its command line tool and tests.
ROOT := $(abspath ../../../..)
SIM := $(ROOT)/game/Plugins/ColonySim/Source/ColonySim
GEN := $(SIM)/Private
HDR := $(SIM)/Public/ColonySim
CXX := g++
RIM3D_PUB := $(ROOT)/game/Plugins/ColonySim/Source/ColonySim/Public
RIM3D_3P  := $(ROOT)/game/Plugins/ColonySim/ThirdParty

CXXFLAGS := -std=c++20 -O3 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti \
            -I. -I$(RIM3D_PUB) -I$(RIM3D_3P)

.PHONY: all clean

all: forest_cli

ForestGen.o: $(GEN)/ForestGen.cpp $(HDR)/ForestGen.h
	$(CXX) $(CXXFLAGS) -c $(GEN)/ForestGen.cpp -o ForestGen.o

forest_cli: ForestGen.o forest_cli.cpp
	$(CXX) $(CXXFLAGS) forest_cli.cpp ForestGen.o -o forest_cli

clean:
	rm -f ForestGen.o forest_cli
