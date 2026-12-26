# The generator itself lives in the game's sim plugin; this folder keeps its command line tool and tests.
ROOT := $(abspath ../../../..)
SIM := $(ROOT)/game/Plugins/ColonySim/Source/ColonySim
GEN := $(SIM)/Private
HDR := $(SIM)/Public/ColonySim
CXX := g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -O2
INCLUDES := -I. -I$(ROOT)/game/Plugins/ColonySim/ThirdParty -I$(ROOT)/game/Plugins/ColonySim/Source/ColonySim/Public

.PHONY: all clean

all: cavegen_cli

CaveGen.o: $(GEN)/CaveGen.cpp $(HDR)/CaveGen.h
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $(GEN)/CaveGen.cpp -o CaveGen.o

cavegen_cli: CaveGen.o cavegen_cli.cpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) CaveGen.o cavegen_cli.cpp -o cavegen_cli

clean:
	rm -f CaveGen.o cavegen_cli
