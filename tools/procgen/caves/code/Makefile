CXX := g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -O2
INCLUDES := -I. -I/home/user/rim3d/game/Plugins/ColonySim/ThirdParty -I/home/user/rim3d/game/Plugins/ColonySim/Source/ColonySim/Public

.PHONY: all test clean

all: cavegen_cli cavegen_tests

CaveGen.o: CaveGen.cpp CaveGen.h
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c CaveGen.cpp -o CaveGen.o

cavegen_cli: CaveGen.o cavegen_cli.cpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) CaveGen.o cavegen_cli.cpp -o cavegen_cli

cavegen_tests: CaveGen.o tests.cpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) -DDOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS CaveGen.o tests.cpp -o cavegen_tests

test: cavegen_tests
	./cavegen_tests

clean:
	rm -f CaveGen.o cavegen_cli cavegen_tests
