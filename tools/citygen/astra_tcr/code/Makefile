CXXFLAGS_BASE=-std=c++20 -O2 -fno-rtti -Wall -Wextra -Wpedantic -Wshadow -Werror -Ibuild/include -Ireference/repo -Ireference/repo/ThirdParty
CXXFLAGS=$(CXXFLAGS_BASE) -fno-exceptions
TEST_CXXFLAGS=$(CXXFLAGS_BASE)
common=build/CityGen.o build/Pieces.o build/ShopRow.o build/StreetDress.o
all: build/city build/tests build/street_dress_tests
build/include/ColonySim:
	mkdir -p build/include
	ln -s ../../reference/repo $@
build/ShopRow.o: reference/repo/ShopRow.cpp | build/include/ColonySim
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/StreetDress.o: code/StreetDress.cpp code/StreetDress.h | build/include/ColonySim
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/StreetDressTests.o: code/StreetDressTests.cpp code/StreetDress.h code/CityGen.h | build/include/ColonySim
	$(CXX) $(TEST_CXXFLAGS) -c $< -o $@
build/%.o: code/%.cpp code/CityGen.h code/StreetDress.h | build/include/ColonySim
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/city: build/city_cli.o $(common)
	$(CXX) $^ -o $@
build/tests: build/tests.o $(common)
	$(CXX) $^ -o $@
build/street_dress_tests: build/StreetDressTests.o $(common)
	$(CXX) $^ -o $@
