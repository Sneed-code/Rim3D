#pragma once

// Private to Towns.cpp and TownsData.cpp: what the town brain reads from the Things, Recipes and Plants defs.

#include "ColonySim/Defs.h"
#include "ColonySim/Towns.h"

#include <map>
#include <string>
#include <vector>

namespace colony {

struct TownItemInfo {
    double nutrition = 0.0;
    double marketValue = 0.0;
    double mass = 1.0;
    int eatRank = -1;  // -1 not food; higher is eaten first
    std::string preferability;
    std::vector<std::string> categories;
    bool known = false;
};

struct TownBrain::Items {
    const DefDatabase* defs = nullptr;
    mutable std::map<std::string, TownItemInfo> cache;
    const TownItemInfo& get(const std::string& thing) const;
    bool inCategory(const std::string& thing, const std::vector<std::string>& categories) const;
};

struct TownIngredient {
    std::vector<std::string> items;
    std::vector<std::string> categories;
    int count = 0;
    double nutrition = 0.0;
};

struct TownRecipe {
    double work = 0.0;
    TownSkill skill = TownSkill::Crafting;
    std::vector<TownIngredient> ingredients;
    std::map<std::string, int> products;
    bool known = false;
};

struct TownPlantInfo {
    double growDays = 1.0;
    double sowWork = 0.0;
    double harvestWork = 0.0;
    int yield = 0;
    std::string product;
    bool known = false;
};

struct TownBrain::Recipes {
    const DefDatabase* defs = nullptr;
    mutable std::map<std::string, TownRecipe> cache;
    mutable std::map<std::string, TownPlantInfo> plants;
    const TownRecipe& get(const std::string& recipe) const;
    const TownPlantInfo& plant(const std::string& plantDef) const;
};

}  // namespace colony
