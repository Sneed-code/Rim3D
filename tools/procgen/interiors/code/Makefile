CXX := g++
SIM_INC := /home/user/rim3d/game/Plugins/ColonySim/Source/ColonySim/Public
TP_INC := /home/user/rim3d/game/Plugins/ColonySim/ThirdParty
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror -Wshadow -fno-exceptions -fno-rtti -DJSON_NOEXCEPTION -I. -I$(SIM_INC) -I$(TP_INC)

all: interior_cli interior_tests

InteriorGen.o: InteriorGen.cpp InteriorGen.h
	$(CXX) $(CXXFLAGS) -c InteriorGen.cpp -o InteriorGen.o

interior_cli: InteriorGen.o interior_cli.cpp
	$(CXX) $(CXXFLAGS) InteriorGen.o interior_cli.cpp -o interior_cli

interior_tests: InteriorGen.o tests.cpp
	$(CXX) $(CXXFLAGS) InteriorGen.o tests.cpp -o interior_tests

test: interior_tests
	./interior_tests

clean:
	rm -f InteriorGen.o interior_cli interior_tests

.PHONY: all test clean
