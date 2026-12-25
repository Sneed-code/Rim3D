CXXFLAGS=-std=c++20 -O2 -fno-rtti -fno-exceptions -Wall -Wextra -Wpedantic -Wshadow -Werror -Ibuild/include -Ireference/repo
common=build/CityGen.o build/Pieces.o build/ShopRow.o
all: build/city build/tests
build/include/ColonySim:
	mkdir -p build/include
	ln -s ../../reference/repo $@
build/ShopRow.o: reference/repo/ShopRow.cpp | build/include/ColonySim
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/%.o: code/%.cpp code/CityGen.h | build/include/ColonySim
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/city: build/city_cli.o $(common)
	$(CXX) $^ -o $@
build/tests: build/tests.o $(common)
	$(CXX) $^ -o $@
