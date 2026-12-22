# The generator itself lives in the game's sim plugin; this folder keeps its command line tool and tests.
ROOT := $(abspath ../../../..)
SIM := $(ROOT)/game/Plugins/ColonySim/Source/ColonySim
GEN := $(SIM)/Private
HDR := $(SIM)/Public/ColonySim
CXX := g++
SIM_INC := $(ROOT)/game/Plugins/ColonySim/Source/ColonySim/Public
TP_INC := $(ROOT)/game/Plugins/ColonySim/ThirdParty
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -DJSON_NOEXCEPTION -I. -I$(SIM_INC) -I$(TP_INC)

all: interior_cli

InteriorGen.o: $(GEN)/InteriorGen.cpp $(HDR)/InteriorGen.h
	$(CXX) $(CXXFLAGS) -c $(GEN)/InteriorGen.cpp -o InteriorGen.o

interior_cli: InteriorGen.o interior_cli.cpp
	$(CXX) $(CXXFLAGS) InteriorGen.o interior_cli.cpp -o interior_cli

clean:
	rm -f InteriorGen.o interior_cli

.PHONY: all clean
