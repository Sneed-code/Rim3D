CXX ?= g++
SIM_INC = /home/user/rim3d/game/Plugins/ColonySim/Source/ColonySim/Public
TP_INC = /home/user/rim3d/game/Plugins/ColonySim/ThirdParty

CXXFLAGS = -std=c++20 -O2 -fno-exceptions -fno-rtti \
           -Wall -Wextra -Wpedantic -Werror -Wshadow \
           -DJSON_NOEXCEPTION \
           -I. -I$(SIM_INC) -I$(TP_INC)

TEST_CXXFLAGS = -std=c++20 -O2 -fno-rtti \
                -Wall -Wextra -Wpedantic -Werror -Wshadow \
                -DJSON_NOEXCEPTION -DDOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS \
                -I. -I$(SIM_INC) -I$(TP_INC)

.PHONY: all clean test

all: ruin_cli ruin_tests

RuinGen.o: RuinGen.cpp RuinGen.h
	$(CXX) $(CXXFLAGS) -c RuinGen.cpp -o RuinGen.o

ruin_cli: RuinGen.o ruin_cli.cpp
	$(CXX) $(CXXFLAGS) RuinGen.o ruin_cli.cpp -o ruin_cli

ruin_tests: RuinGen.o tests.cpp
	$(CXX) $(CXXFLAGS) -DDOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS RuinGen.o tests.cpp -o ruin_tests

test: ruin_tests
	./ruin_tests

clean:
	rm -f RuinGen.o ruin_cli ruin_tests
