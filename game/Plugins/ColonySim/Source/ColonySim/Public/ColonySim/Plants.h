#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace colony {

class TerrainDress;
class OuterLand;

class Map;

// Growth and age are whole numbers so the layer hashes and saves the same on every platform.
inline constexpr uint32_t kPlantFullGrowth = 1000000;  // growth in millionths: 1,000,000 is fully grown

// The way a tree falls (docs/design/structure-damage.md "Falling trees"): the unit vector of (dx, dy), from what felled
// it to its trunk; +x when the two are on top of each other.
inline void fallDirection(float dx, float dy, float& x, float& y) {
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length < 1.0e-4f) {
        x = 1.0f;
        y = 0.0f;
        return;
    }
    x = dx / length;
    y = dy / length;
}

// One plant as saved: the cell's index in the map, its def and how far it has come.
struct PlantRecord {
    int cell = 0;
    DefId def;
    uint32_t growth = 0;    // millionths, 0 to kPlantFullGrowth
    uint32_t ageHours = 0;  // game hours since it sprouted
    uint32_t damage = 0;    // hit points lost to blows, shots and blasts (docs/design/structure-damage.md)
};

// A tree of a floating top that isn't as the map was made: its number in SkyRocks::trees() and the hit points it lost,
// or -1 once it is gone.
struct SkyTreeRecord {
    int tree = 0;
    int damage = 0;
};

// What may come up by itself in a cell (Plants::setSprouting): nothing, no trees, or anything wild.
enum class PlantSprout : uint8_t { Nothing, Low, All };

// The plant layer: at most one plant per cell, kept as flat arrays (type, growth, age) because a
// 1 km map holds hundreds of thousands of them (docs/design/plants.md). Plants are not things.
//
// Made from the Things defs of category Plant and the biome def: map generation scatters wild
// plants by fertility, and growHour() grows them. Jobs that cut or harvest plants (C3) and
// buildings that clear them (C4) change the layer through place(), remove() and setGrowth().
// A map's plants as the seed made them and time grew them, and what differs from that (docs/design/joined-world.md "Saves").
struct PlantChanges {
    static constexpr int kSlices = 60;
    uint64_t origin = 0;             // the layer's hash as the seed made it
    std::vector<uint32_t> hours;     // for each sixtieth of the cells: hours lived since
    std::vector<uint32_t> growing;   // and how many of them were growing hours
    std::vector<PlantRecord> plants;  // cells that went their own way and have a plant
    std::vector<uint32_t> bare;      // and those that are bare
};

class COLONY_API Plants {
public:
    // Fills the layer for a new map. With no plant defs, no terrain defs or no biome of this name
    // the layer is empty. `seed` makes generation repeatable; growth uses no randomness.
    Plants(const Map& map, const DefDatabase& defs, uint64_t seed, const std::string& biome, const TerrainDress* dress = nullptr);

    // Fertility of the ground in a cell (1.0 is plain soil; 0 where nothing can grow).
    float fertility(CellPos c) const;

    bool has(CellPos c) const { return c.level == kTopLevel ? topTree(c) != nullptr : kind_[indexOf(c)] != 0; }
    // The plant's def, or an invalid DefId if the cell has none.
    DefId defAt(CellPos c) const;
    // 0 to 1; 0 if the cell has no plant.
    float growth(CellPos c) const { return static_cast<float>(growthPpm(c)) / static_cast<float>(kPlantFullGrowth); }
    uint32_t growthPpm(CellPos c) const { return c.level == kTopLevel ? (has(c) ? kPlantFullGrowth : 0) : growth_[indexOf(c)]; }
    uint32_t ageHours(CellPos c) const { return c.level == kTopLevel ? 0 : age_[indexOf(c)]; }
    bool mature(CellPos c) const { return has(c) && growthPpm(c) >= kPlantFullGrowth; }
    // Hours a plant of this def lives (grow days times its lifespan factor, in game hours).
    uint32_t lifespanHours(DefId def) const;

    // Puts a plant in an empty cell with fertility above 0 and no upper floor over it. Returns false otherwise (or for a def
    // that is not a plant). `growth` is clamped to 0..1.
    bool place(CellPos c, DefId def, float growth = 0.0f);
    void remove(CellPos c);
    // True if an upper floor on any level covers the ground cell's column. Nothing grows there (no
    // light): place() refuses, and growHour() kills what is left; laying a floor clears it at once.
    bool underUpperFloor(CellPos c) const;
    // Sets the growth of the plant in the cell (e.g. a harvested berry bush goes back to
    // `plant.harvestAfterGrowth`). Does nothing if the cell has no plant.
    void setGrowth(CellPos c, float growth);

    // One game hour has passed, and it began at `hourOfDay` (0..23): every plant gets an hour
    // older, plants past their lifespan die, and in the growing hours the rest grow by
    // 1 / (growDays x 24) of full growth times their fertility rate.
    void growHour(int hourOfDay, int64_t hour = 0) { growHourSlice(hourOfDay, 0, 1, hour); }
    // growHour for one of `slices` equal runs of the cells, in order (`slice` 0 to slices - 1). The sim does a
    // sixtieth of the map in each second of the next hour's first minute, so no one step walks the whole map
    // (task G3: on 1 km that was a 14 ms step, docs/design/sim-cost.md).
    // `hour` counts the hours of the game, for the chance of what sprouts.
    void growHourSlice(int hourOfDay, int slice, int slices, int64_t hour = 0);
    // Whether plants grow in the hour that begins at `hourOfDay` (0..23), and the data's growth multiplier.
    bool growsAtHour(int hourOfDay) const { return hourOfDay >= growStartHour_ && hourOfDay < growEndHour_; }
    double growthTuning() const { return growthTuning_; }
    // Scales a plant's growth in a cell (by the cell's index) by a factor of 0 to 1; farming uses it for
    // the light and temperature of sown crops. Not saved: whoever installs it does so again on loading.
    void setGrowthModifier(std::function<double(size_t)> modifier) { modifier_ = std::move(modifier); }
    // Plants in a cell for which this says true grow in every hour, not only the growing hours (a crop under a
    // sun lamp). Not saved.
    void setGrowsAnytime(std::function<bool(size_t)> anytime) { anytime_ = std::move(anytime); }
    // A cell whose fertility is not the ground's: a plant pot or hydroponics basin gives its own. The function
    // takes the cell's index and returns the fertility, or a negative number for none. Not saved.
    void setFertilityOverride(std::function<float(size_t)> override) { fertilityOverride_ = std::move(override); }
    // Whether a floor is laid on a cell: nothing grows up through one indoors (a plant standing there from before goes with
    // the hour; ruins under the open sky keep their weeds, and a basin on a floor is a building).
    void setFloored(std::function<bool(size_t)> floored) { floored_ = std::move(floored); }

    // Wild plants come back (docs/design/plants.md "Growing back"): in every hour of growing light, a cell the biome would
    // have a plant in and that has none may sprout one. `allow` says what may come up in a cell (by its index): Nothing,
    // Low (no trees) or All. Not saved; without one nothing sprouts.
    void setSprouting(std::function<PlantSprout(size_t)> allow) { sprouting_ = std::move(allow); }

    // Hit points (docs/design/structure-damage.md): a plant has its def's `stats.maxHitPoints` (RimWorld's: 85 for grass,
    // 200 for a tree) and loses them to melee blows, shots and blasts. 0 for an empty cell.
    int maxHitPoints(CellPos c) const;
    int hitPoints(CellPos c) const;
    // Takes `amount` hit points off the plant in the cell; at 0 it dies and the cell is empty. True if it died.
    bool damage(CellPos c, int amount);
    bool isTree(CellPos c) const;
    // A tree's trunk as a standing cylinder: where it stands (the spot Unreal draws the plant at), its radius
    // (the def's `visual.stem.radius` scaled by growth) and height. False for an empty cell or a plant that isn't a tree.
    bool trunkOf(CellPos c, float& x, float& y, float& radius, float& height) const;
    // Where in its cell a plant is drawn: the cell's centre moved up to 0.35 m each way by a hash of the cell's index.
    // Unreal draws the plant here (TerrainSubsystem), so the sim's trunk and the drawn tree are in the same place.
    static void stemPoint(int cellIndex, int x, int y, float& px, float& py);
    // Keeps the map's trunk layer (Map::setTrunk) in step with the trees from now on: every tree's trunk is written now and
    // again whenever a plant appears, grows, is hurt to death or goes. Null stops it. The sim attaches its own map.
    void attachTrunks(Map* map);
    // The largest RimWorld `pathCost` among the tree defs, in its ticks (42 for every tree); 0 with no trees.
    double treePathCostTicks() const { return treePathCost_; }

    // The trees standing on the floating tops (docs/design/sky-rocks.md): made with the rocks, full grown, never growing
    // back. The queries above, `damage` and `remove` go for them too, on Map::kSkyLevel, by any cell the trunk covers.
    // `woods` says which plant def each SkyTree::kind counts as. Call it once the map has its rocks.
    void attachTopTrees(Map* map, const std::vector<DefId>& woods);
    // Every cell the tree's foot covers, the one it is marked and cut by first; empty with no tree of a top there.
    std::vector<CellPos> topTreeCells(CellPos c) const;
    // Whether tree number `tree` of SkyRocks::trees() still stands; goes up with topTreeChanges.
    bool topTreeStands(int tree) const { return static_cast<size_t>(tree) < topTrees_.size() && !topTrees_[static_cast<size_t>(tree)].gone; }
    uint64_t topTreeChanges() const { return topTreeChanges_; }
    std::vector<SkyTreeRecord> topTreeRecords() const;
    // False, with every tree standing, if a record is not of a tree of this map.
    bool restoreTopTrees(const std::vector<SkyTreeRecord>& records);

    size_t count() const { return count_; }
    size_t countOf(DefId def) const;
    // Fingerprint of the layer; kept up to date as plants change, so asking costs nothing.
    uint64_t hash() const { return hash_ ^ static_cast<uint64_t>(count_) ^ topHash_; }

    // A tile of the joined world (docs/design/joined-world.md): its trees are the ones the land it was cut out of has there
    // (OuterLand::treeAt, drawn from afar), in place of its own. Before attachTrunks.
    void followLand(const OuterLand& land, int landX, int landY);

    // For saves: every plant in cell order, and a way to put them back.
    std::vector<PlantRecord> records() const;
    // Replaces the layer. Returns false (leaving it empty) if a record is off the map, repeated
    // or names something that is not a plant.
    bool restore(const std::vector<PlantRecord>& records);

    // The layer is now as the seed makes it: from here on it is known which cells go their own way.
    void beginNatural();
    // Only what differs from the seed's plants grown on by themselves. False if that isn't known (an older save, or hours
    // grown in other slices than sixtieths): save records() then.
    bool changes(PlantChanges& out) const;
    // The other way: on a layer fresh from the seed. False as restore; `sameLand` tells whether the seed still makes the
    // same plants (if not, the untouched cells have the new ones).
    bool restoreChanges(const PlantChanges& in, bool& sameLand);
    // Trees that stand no more, or were hurt, by anything but age.
    size_t treesTouched() const { return treesTouched_; }

private:
    struct Kind {
        DefId def;
        double growthPerHour = 0.0;  // millionths per growing hour at fertility rate 1
        float fertilityMin = 0.0f;
        float fertilitySensitivity = 0.0f;
        uint32_t lifespanHours = 0;
        int habitat = -1;
        double commonality = 0.0;  // weight in the biome's wild plants; 0 if absent
        bool isTree = false;
        int maxHitPoints = 85;      // stats.maxHitPoints (RimWorld's plant default)
        float trunkRadius = 0.25f;  // visual.stem.radius (trees)
        float trunkHeight = 3.0f;   // visual.stem.height (trees)
    };

    static constexpr int kTopLevel = 4;  // Map::kSkyLevel
    struct TopTree {
        DefId def;
        float x = 0.0f, y = 0.0f, radius = 0.0f, height = 0.0f;
        int damage = 0;
        bool gone = false;
    };
    const TopTree* topTree(CellPos c) const;
    void setTopTree(int tree, int damage);  // -1: gone

    size_t indexOf(CellPos c) const;
    float fertilityAtIndex(size_t i) const;
    int kindOfDef(DefId def) const;
    uint64_t cellHash(size_t i) const;
    // Changes a cell. The damage stays with a plant that keeps its kind and goes with it otherwise.
    void set(size_t i, uint16_t kind, uint32_t growth, uint32_t age);
    void setDamage(size_t i, uint16_t damage);
    // Some hours of life with nothing but the soil acting on it. False if the plant dies of age.
    bool naturalHours(size_t i, uint32_t hours, uint32_t growing, uint32_t& growth, uint32_t& age) const;
    void touch(size_t i) {
        if (natural_ && !growing_) {
            touched_[i] = true;
        }
    }
    float trunkRadiusAt(size_t i) const;  // 0 for no plant or a plant that isn't a tree
    void syncTrunk(size_t i);
    // The biome's `forestPatches` (ours): the share of the map that is open ground, and the tree weight in
    // open ground and in the dense forest. Without it trees swing smoothly between 0.2 and 1.8 times.
    struct ForestPatches {
        bool set = false;
        double openShare = 0.5;
        double openTrees = 0.1;
        double denseTrees = 1.6;
        float cellMetres = 48.0f;
    };
    void generate(uint64_t seed, double density, const ForestPatches& patches);
    // How much heavier (or lighter) trees weigh in the cell than the biome's list says: forest and open ground.
    double forestAt(int x, int y) const;
    // The weight of each kind in the cell; returns their sum.
    double wildWeights(int x, int y, float fertility, double forest, std::vector<double>& weight) const;
    void sprout(size_t i, int64_t hour);

    const Map& map_;
    Map* trunks_ = nullptr;  // the same map, written to (attachTrunks)
    bool bulkTrunks_ = false;  // writing many trunks at once: the steps between them are worked out after
    double treePathCost_ = 0.0;
    Map* tops_ = nullptr;
    std::vector<TopTree> topTrees_;
    std::map<int, int> topCells_;  // cell index to tree
    uint64_t topTreeChanges_ = 0;
    std::vector<Kind> kinds_;
    std::vector<int> kindOfDef_;  // by DefId.value: index into kinds_, or -1
    double growthTuning_ = 1.0;
    int growStartHour_ = 6;
    int growEndHour_ = 19;
    std::vector<float> fertility_;
    std::vector<uint16_t> kind_;  // 0: no plant, otherwise index into kinds_ plus 1
    std::vector<uint32_t> growth_;
    std::vector<uint32_t> age_;
    std::vector<uint16_t> damage_;  // hit points lost, 0 for most
    size_t count_ = 0;
    uint64_t hash_ = 0;
    uint64_t topHash_ = 0;  // 0 while every tree of the tops is whole
    // beginNatural: which cells no longer follow the seed, and how long each sixtieth of the rest has lived.
    bool natural_ = false;
    bool growing_ = false;  // in growHourSlice, which decides for itself what is natural
    uint64_t origin_ = 0;
    size_t treesTouched_ = 0;
    std::vector<bool> touched_;
    std::vector<uint32_t> hours_;
    std::vector<uint32_t> growingHours_;
    std::function<double(size_t)> modifier_;
    std::function<bool(size_t)> anytime_;
    std::function<float(size_t)> fertilityOverride_;
    // Growing back.
    std::function<PlantSprout(size_t)> sprouting_;
    uint64_t seed_ = 0;
    double density_ = 0.0;         // the biome's plantDensity; 0: nothing sprouts
    ForestPatches patches_;
    float openBelow_ = 0.0f;       // the forest noise below which ground is open
    const TerrainDress* dress_ = nullptr;
    double regrowHours_ = 24.0;    // PlantRules `regrowHours`: how long a bare cell waits for grass, on average
    double shortestLife_ = 0.0;    // hours the shortest-lived wild kind lives
    mutable std::vector<double> sproutWeight_;
    std::function<bool(size_t)> floored_;
};

}  // namespace colony
