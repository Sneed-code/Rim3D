CXX := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -fno-exceptions -fno-rtti
INCLUDES := -I. -I/home/user/rim3d/game/Plugins/ColonySim/Source/ColonySim/Public -isystem /home/user/rim3d/game/Plugins/ColonySim/ThirdParty

.PHONY: all test clean

all: partkit_cli partkit_tests

PartKit.o: PartKit.cpp PartKit.h
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c PartKit.cpp -o PartKit.o

partkit_cli: PartKit.o partkit_cli.cpp PartKit.h
	$(CXX) $(CXXFLAGS) $(INCLUDES) partkit_cli.cpp PartKit.o -o partkit_cli

partkit_tests: PartKit.o tests.cpp PartKit.h
	$(CXX) $(CXXFLAGS) $(INCLUDES) tests.cpp PartKit.o -o partkit_tests

test: partkit_tests
	./partkit_tests

clean:
	rm -f PartKit.o partkit_cli partkit_tests
