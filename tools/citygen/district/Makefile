SIM=../../../game/Plugins/ColonySim
OUT?=build
CXXFLAGS=-std=c++20 -O2 -fno-rtti -fno-exceptions -Wall -Wextra -Wpedantic -Wshadow -Werror -I$(SIM)/Source/ColonySim/Public -isystem $(SIM)/ThirdParty -isystem $(SIM)/ThirdParty/nlohmann -I.
OBJ=$(OUT)/District.o $(OUT)/Lots.o $(OUT)/Facades.o $(OUT)/Dress.o $(OUT)/Ringway.o
all: $(OUT)/district $(OUT)/tests
	$(OUT)/tests
$(OUT)/%.o: %.cpp District.h Lots.h Emit.h
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/district: $(OUT)/district_cli.o $(OBJ)
	$(CXX) $^ -o $@
$(OUT)/tests: $(OUT)/DistrictTests.o $(OBJ)
	$(CXX) $^ -o $@
$(OUT)/DistrictTests.o: DistrictTests.cpp District.h
	@mkdir -p $(OUT)
	$(CXX) $(filter-out -fno-exceptions -fno-rtti,$(CXXFLAGS)) -c $< -o $@
