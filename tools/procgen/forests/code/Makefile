CXX := g++
RIM3D_PUB := /home/user/rim3d/game/Plugins/ColonySim/Source/ColonySim/Public
RIM3D_3P  := /home/user/rim3d/game/Plugins/ColonySim/ThirdParty

CXXFLAGS := -std=c++20 -O3 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti \
            -I. -I$(RIM3D_PUB) -I$(RIM3D_3P)

.PHONY: all test clean

all: forest_cli forest_tests

ForestGen.o: ForestGen.cpp ForestGen.h
	$(CXX) $(CXXFLAGS) -c ForestGen.cpp -o ForestGen.o

forest_cli: ForestGen.o forest_cli.cpp
	$(CXX) $(CXXFLAGS) forest_cli.cpp ForestGen.o -o forest_cli

forest_tests: ForestGen.o tests.cpp
	$(CXX) $(CXXFLAGS) tests.cpp ForestGen.o -o forest_tests

test: forest_tests
	./forest_tests

clean:
	rm -f ForestGen.o forest_cli forest_tests
