#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace colony {

class StateHasher;
class World;

// How many wild animals of each kind live in the country round the colony (docs/design/wildlife.md). The animals nobody sees
// are only numbers: heads of each kind on each world tile near the colony. Once a day they breed, are hunted by the
// predators among them and drift to the neighbouring tiles. The animals on a map are part of its tile's heads: one that
// dies there is gone from the tile, and herds walk in and out so that the map holds its share of them. So a kind can be
// hunted out, and comes back slowly from what is left and from the country round it.
//
// The numbers are whole thousandths of a head, worked out with + - * / and sqrt only, so that every platform has the same.
struct WildTile {
    int tile = -1;                // the world tile; -1 in a game without a world
    std::vector<int64_t> milli;   // by kind: thousandths of a head, those on the map included
    std::vector<int32_t> on;      // by kind: heads on the tile's map now, as last counted
    std::vector<int64_t> before;  // by kind: `milli` some days ago, for the trend
    bool counted = false;         // its map has been counted once (`on` means something)
};

struct WildSaved {
    std::vector<std::string> kinds;  // defNames, in the order of the lists of each tile
    std::vector<WildTile> tiles;     // by tile
    std::vector<uint8_t> told;       // by kind: the WildLevel the player last heard of (home tile)
    int64_t day = -1;                // the last day worked out
    int64_t trendDay = -1;           // when `before` was taken
};

// How a kind is doing on a tile, against what the country carries when nobody hunts there.
enum class WildLevel : uint8_t { Gone, NearlyGone, Thin, Steady, Plenty };
COLONY_API const char* wildLevelName(WildLevel level);

struct WildRules {
    float rangeArea = 4000000.0f;   // square metres of country one tile stands for: its map's herds come from here
    int tilesAround = 2;            // rings of tiles round the colony that are kept
    float growth = 0.045f;          // young a head a day of a kind of body size 1; smaller kinds breed faster, by its square root
    float predatorGrowth = 0.03f;
    float killWaste = 1.6f;         // prey killed for each one needed (what others steal and what rots)
    float fewest = 3.0f;            // heads on a tile at which no more young are born: they don't find each other
    float driftHerd = 0.03f;        // share of the difference with a neighbouring tile that evens out in a day, herd animals
    float drift = 0.01f;            // and those that keep to one place
    int herdFrom = 4;               // a kind whose herds may have this many moves with the seasons
    float coldSeason = 0.5f;        // how many of them a tile holds in a season below freezing
    float dryAtWater = 1.3f;        // the dry season of the tropics: tiles with a river or a shore ...
    float dryInland = 0.7f;         // ... and those without
    float wetAtWater = 0.9f;        // and the wet season
    float wetInland = 1.1f;
    float birthSeason[4] = {1.35f, 1.15f, 0.85f, 0.65f};  // when the young come, spring first; averages 1
    float predatorsDare = 1.5f;     // body sizes of prey a predator takes, against its own
    float stayDays = 9.0f;          // game days a herd stays on a 1 km map, on average
    int newsMin = 8;                // no news of a kind of which fewer heads than this are natural here
};

// What one kind is, for the numbers.
struct WildKindFacts {
    DefId def;
    double bodySize = 1.0;
    double herd = 1.0;       // average size of a group
    int herdMax = 1;
    bool predator = false;
    double foodPerDay = 0.0;
    double meatNutrition = 0.0;  // of one grown animal
};

struct WildRow {  // for the Wildlife tab
    DefId def;
    WildLevel level = WildLevel::Steady;
    int trend = 0;       // -1 fewer than some days ago, 1 more
    int onMap = 0;
    double heads = 0.0;  // on the whole tile
    double share = 1.0;  // of what is natural here
};

class COLONY_API WildlifeSystem {
public:
    // `world` may be null; `tile` is this map's. `percent` as SimSettings::wildAnimals (0: no wild animals, and nothing here).
    WildlifeSystem(const DefDatabase& defs, const World* world, int tile, const std::string& biome, int percent);

    // Another map's animals belong to the same country: from now on this one asks the colony's.
    void setOwner(WildlifeSystem* owner) { owner_ = owner; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    bool active() const { return percent_ > 0 && !facts_.empty(); }
    const WildRules& rules() const { return rules_; }
    int kindIndex(DefId def) const;  // -1: not a wild animal
    const std::vector<WildKindFacts>& kinds() const { return facts_; }

    // ---- What the map's animals tell and ask (AnimalSystem). `map` is the tile the asking map is of.
    // Heads of the kind a map of `area` square metres should have on it now, on average.
    double expected(int kind, double area, int season);
    // Whole heads of the tile that are not on its map now.
    int beyond(int kind);
    // Share of what is natural here, 1 as nature has it.
    double share(int kind);
    // One walked off the map (-1), or came in or was born on it (+1): it was one of the tile's already.
    void moved(int kind, int heads);
    // What is on the map now, counted once an hour. Any that are missing died or were tamed; any too many came from far.
    void count(const std::vector<int>& onMap);
    // The map of another tile was dropped: its animals live on as numbers.
    void mapDropped(int tile);
    // Chance that a grown female of the kind has young today.
    double birthChance(int kind, int season) const;

    // Works out the days up to `day`; the season of each comes from it. The colony's own map calls it once an hour.
    void step(int64_t day);

    std::vector<WildRow> rows() const;  // of this map's tile, the commonest first
    // For tests and tools: heads on a tile, and setting them.
    double heads(int tile, int kind);
    void setHeads(int tile, int kind, double heads);
    double naturalHeads(int tile, int kind);
    int tile() const { return tile_; }
    static WildLevel levelOf(double share);

    const WildSaved& saved() const { return state_; }
    bool restore(WildSaved state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    struct Nature {               // of one biome: what lives on a tile of it when nobody hunts there
        std::vector<double> heads;
        std::vector<double> room;  // what prey would grow to without predators
        std::vector<double> eaten;  // share of each prey kind the predators take a day
        bool tropical = false;     // has a wet and a dry season
        double seasonMean[4] = {15.0, 15.0, 15.0, 15.0};
    };

    WildlifeSystem& home() { return owner_ != nullptr ? *owner_ : *this; }
    const WildlifeSystem& home() const { return owner_ != nullptr ? *owner_ : *this; }
    const Nature& nature(int tile);
    const std::string& biomeOf(int tile) const;
    WildTile& at(int tile);
    const WildTile* find(int tile) const;
    bool eats(size_t predator, size_t prey) const;
    double seasonFactor(int tile, int kind, int season);
    bool nearWater(int tile) const;
    void day(int64_t day);
    void breed(WildTile& t, int season);
    void drift(int season);
    void tell(int64_t day);
    void news(int kind, const char* message, double amount);

    const DefDatabase& defs_;
    const World* world_ = nullptr;
    int tile_ = -1;
    std::string biome_;
    int percent_ = 0;
    WildRules rules_;
    float areaPerDensity_ = 10000.0f;
    std::vector<WildKindFacts> facts_;
    std::vector<int> kindOfDef_;
    std::map<std::string, Nature> natures_;  // by biome, made when asked for
    WildlifeSystem* owner_ = nullptr;
    std::vector<Event>* events_ = nullptr;
    WildSaved state_;
};

}  // namespace colony
