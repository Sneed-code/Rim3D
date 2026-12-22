# The generator itself lives in the game's sim plugin; this folder keeps its command line tool and tests.
ROOT := $(abspath ../../../..)
SIM := $(ROOT)/game/Plugins/ColonySim/Source/ColonySim
GEN := $(SIM)/Private
HDR := $(SIM)/Public/ColonySim
CXX ?= g++
SIM_INC = $(ROOT)/game/Plugins/ColonySim/Source/ColonySim/Public
TP_INC = $(ROOT)/game/Plugins/ColonySim/ThirdParty

CXXFLAGS = -std=c++20 -O2 -fno-exceptions -fno-rtti \
           -Wall -Wextra -Wpedantic -Werror -Wshadow \
           -DJSON_NOEXCEPTION \
           -I. -I$(SIM_INC) -I$(TP_INC)

TEST_CXXFLAGS = -std=c++20 -O2 -fno-rtti \
                -Wall -Wextra -Wpedantic -Werror -Wshadow \
                -DJSON_NOEXCEPTION -DDOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS \
                -I. -I$(SIM_INC) -I$(TP_INC)

.PHONY: all clean test

all: ruin_cli

RuinGen.o: $(GEN)/RuinGen.cpp $(HDR)/RuinGen.h
	$(CXX) $(CXXFLAGS) -c $(GEN)/RuinGen.cpp -o RuinGen.o

ruin_cli: RuinGen.o ruin_cli.cpp
	$(CXX) $(CXXFLAGS) RuinGen.o ruin_cli.cpp -o ruin_cli

clean:
	rm -f RuinGen.o ruin_cli
