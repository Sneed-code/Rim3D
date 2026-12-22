#pragma once
#include "ColonySim/Api.h"
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
namespace colony::citygen {
using Json = nlohmann::json;
struct COLONY_API City {
    Json layout_, rules_, edits_;
    bool load(const std::string &folder = "data/cities");
    Json tile(const std::string &name, std::uint64_t seed) const;
    Json dress(const std::string &name,
               std::uint64_t seed,
               const std::string &assetsFolder = "data/streets",
               int hour = 20) const;
    Json snapshot(const std::string &scope, std::uint64_t seed) const;
};
COLONY_API Json dressTile(const Json &tile,
                          std::uint64_t seed,
                          const std::string &assetsFolder = "data/streets",
                          int hour = 20);
COLONY_API Json pieces(const Json &tile, const std::string &block, const Json &damage = Json::object());
COLONY_API bool hit(Json &pieces, Json &damage, const std::string &id, int index, int amount);
COLONY_API int windowShare(const Json &plot, int hour, int level);
COLONY_API Json readFile(const std::string &path);
COLONY_API bool writeFile(const std::string &path, const Json &data);
} // namespace colony::citygen
