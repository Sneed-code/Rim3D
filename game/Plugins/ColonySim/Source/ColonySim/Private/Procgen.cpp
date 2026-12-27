#include "ColonySim/Procgen.h"

#include "ColonySim/CaveGen.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/ForestGen.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Loot.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

constexpr int kProcgenMinMap = 192;  // the same line the terrain rules draw: smaller maps are the old test maps
constexpr uint64_t kProcgenCaveSalt = 0x4341564553ULL;
constexpr uint64_t kProcgenRuinSalt = 0x72756E73ULL;
constexpr uint64_t kProcgenForestSalt = 0x464F52455354ULL;

PlantAttach procgenAttach(forest::AttachMode mode) {
    switch (mode) {
        case forest::AttachMode::TrunkBase: return PlantAttach::TrunkBase;
        case forest::AttachMode::TrunkSide: return PlantAttach::TrunkSide;
        case forest::AttachMode::CanopyHang: return PlantAttach::CanopyHang;
        case forest::AttachMode::LogTop: return PlantAttach::LogTop;
        case forest::AttachMode::Ground: break;
    }
    return PlantAttach::Ground;
}

uint8_t procgenByte(float share) {
    return static_cast<uint8_t>(std::lround(std::clamp(share, 0.0f, 1.0f) * 255.0f));
}

// The generators' terrain lists start with the ground kinds of Terrain in another order, so they are matched by name.
forest::TerrainKind procgenForestTerrain(Terrain t) {
    switch (t) {
        case Terrain::Water: return forest::TerrainKind::Water;
        case Terrain::Sand: return forest::TerrainKind::Sand;
        case Terrain::Soil: return forest::TerrainKind::Soil;
        case Terrain::Rock: return forest::TerrainKind::Rock;
        case Terrain::RoughStone: return forest::TerrainKind::RoughStone;
        case Terrain::ShallowWater: return forest::TerrainKind::ShallowWater;
        case Terrain::Marsh: return forest::TerrainKind::Marsh;
        case Terrain::Mud: return forest::TerrainKind::Mud;
        case Terrain::Air:
        case Terrain::UpperFloor: break;
    }
    return forest::TerrainKind::Rock;
}

Rot4 procgenRotation(float yawDeg) {
    const int turns = static_cast<int>(std::lround(yawDeg / 90.0f));
    return static_cast<Rot4>(((turns % 4) + 4) % 4);
}

}  // namespace

bool Procgen::shapeLand(Map& map, Mineables& mineables, Plants& plants, TerrainDress& terrain, const std::string& biome) {
    if (std::min(map.width(), map.height()) < kProcgenMinMap) {
        return false;
    }
    dress_.start(map.width(), map.height());
    carveCaves(map, mineables, terrain);
    planRuins(map);
    terrain.refresh(map);  // the rock kit's pieces and the ground cover, on the land as it is now
    growForest(map, plants, terrain, biome);
    return true;
}

void Procgen::placeSolids(Map& map, Mineables& mineables) const {
    for (const Solid& s : solids_) {
        map.setStandingSolid(map.cellAt(s.cell), s.radius);
        if (s.column) {
            mineables.placeColumn(map.cellAt(s.cell), defs_);
        }
    }
    if (!solids_.empty()) {
        refreshTrunkSteps(map, 0, 0, map.width() - 1, map.height() - 1);
    }
}

// ---- Ruins ----------------------------------------------------------------------------------------------------------

void Procgen::planRuins(Map& map) {
    const Def* def = defs_.find("Rules", "RuinRules");
    const Def* props = defs_.find("Rules", "RuinProps");
    if (def == nullptr || props == nullptr) {
        return;
    }
    ruins::RuinRules rules;
    if (!ruins::loadRulesFromText(def->json(), std::string(), props->json(), rules, nullptr) ||
        std::min(map.width(), map.height()) < rules.minMapSize_) {
        return;
    }
    ruins::TerrainGrid grid;
    grid.width_ = map.width();
    grid.height_ = map.height();
    const size_t cells = static_cast<size_t>(map.width()) * static_cast<size_t>(map.height());
    grid.heights_.resize(cells);
    grid.moisture_.resize(cells);
    grid.waterMask_.assign(cells, 0);
    grid.roadMask_.assign(cells, 0);
    grid.cliffMask_.assign(cells, 0);
    for (size_t i = 0; i < cells; ++i) {
        const CellPos c = map.cellAt(static_cast<int>(i));
        const Terrain t = map.terrain(c);
        grid.heights_[i] = map.groundHeight(c);
        grid.moisture_[i] = static_cast<float>(map.runoff(c)) / 255.0f;
        grid.waterMask_[i] = t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh ? 1 : 0;
        const bool nest = map.lair().clearsGround(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);  // the insect lair's hole
        grid.cliffMask_[i] = t == Terrain::Rock || map.roof(c) != Roof::None || nest || map.onRailway(c) || map.onHighway(c) ? 1 : 0;
        // No ruin where the map's plan keeps the ground free.
        grid.roadMask_[i] = map.plan() != nullptr && map.plan()->keepClear(static_cast<float>(c.x), static_cast<float>(c.y)) ? 1 : 0;
    }
    plan_ = ruins::generateMapRuins(grid, rules, splitMix64(seed_ ^ kProcgenRuinSalt));

    for (const ruins::RuinSite& site : plan_.sites_) {
        ++counts_.ruinSites;
        // Crash gouges, craters and trenches are part of the land itself.
        for (const ruins::TrenchCarve& carve : site.carves_) {
            const CellPos c{carve.cellX_, carve.cellY_, 0};
            if (map.onGround(c)) {
                map.setGroundHeight(c, map.groundHeight(c) + carve.deltaZ_);
            }
        }
        std::vector<int> wallCells;
        for (const ruins::PlacedWall& w : site.walls_) {
            if (map.inBounds(CellPos{w.cellX_, w.cellY_, 0})) {
                wallCells.push_back(map.index(CellPos{w.cellX_, w.cellY_, 0}));
            }
        }
        std::sort(wallCells.begin(), wallCells.end());
        for (const ruins::PlacedProp& p : site.props_) {
            const CellPos c{static_cast<int>(std::floor(p.x_)), static_cast<int>(std::floor(p.y_)), 0};
            if (p.propIndex_ < 0 || !map.inBounds(c)) {
                continue;
            }
            ProcPiece piece;
            piece.kind = dress_.kind(p.propKind_, rules.props_[static_cast<size_t>(p.propIndex_)].meshPath_);
            piece.moss = procgenByte(p.moss_);
            piece.wet = procgenByte(p.wet_);
            piece.weather = procgenByte(std::max(p.soot_, p.rust_));
            piece.x = p.x_;
            piece.y = p.y_;
            piece.z = p.z_;
            piece.yawDeg = p.yawDeg_;
            piece.leanDeg = p.pitchDeg_;
            piece.rollDeg = p.rollDeg_;
            piece.sx = p.sx_;
            piece.sy = p.sy_;
            piece.sz = p.sz_;
            const int cell = map.index(c);
            if (p.wallAttached_ && std::binary_search(wallCells.begin(), wallCells.end(), cell)) {
                piece.hold = ProcPiece::Hold::Building;
                piece.holder = cell;
            } else if (p.blocksWalk_) {
                piece.hold = ProcPiece::Hold::Fixed;
                const ruins::PropDef& kind = rules.props_[static_cast<size_t>(p.propIndex_)];
                const float reach = 0.5f * std::min(kind.sizeX_ * p.sx_, kind.sizeY_ * p.sy_);
                solids_.push_back(Solid{cell, std::clamp(reach, 0.15f, 0.45f)});
            }
            dress_.add(piece);
        }
    }
}

void Procgen::buildRuins(Map& map, Things& things, Plants& plants, Floors& floors, UpperFloors& upper, LootSystem& loot) {
    entt::registry& reg = things.registry();
    const auto clearFor = [&](CellPos c) {
        const CellPos ground{c.x, c.y, 0};
        if (c.level == 0 && plants.has(ground)) {
            plants.remove(ground);
        }
    };
    // A road goes round nothing and through everything: it was laid after the place fell.
    const auto onRoad = [&](int x, int y) { return floors.at(CellPos{x, y, 0}).valid(); };
    for (const ruins::RuinSite& site : plan_.sites_) {
        std::vector<int> roads;  // cells that were road before this ruin's own floors go down
        for (int y = site.originY_ - 1; y <= site.originY_ + site.height_; ++y) {
            for (int x = site.originX_ - 1; x <= site.originX_ + site.width_; ++x) {
                if (map.inBounds(CellPos{x, y, 0}) && onRoad(x, y)) {
                    roads.push_back(map.index(CellPos{x, y, 0}));
                }
            }
        }
        const auto free = [&](int x, int y) {
            const CellPos c{x, y, 0};
            return map.inBounds(c) && !std::binary_search(roads.begin(), roads.end(), map.index(c));
        };
        int storeys = 1;
        for (const ruins::PlacedWall& w : site.walls_) {
            storeys = std::max(storeys, w.storey_ + 1);
        }
        for (int storey = 0; storey < storeys; ++storey) {
            for (const ruins::PlacedFloor& f : site.floors_) {
                if (f.storey_ != storey || !free(f.cellX_, f.cellY_)) {
                    continue;
                }
                const CellPos c{f.cellX_, f.cellY_, storey};
                if (storey == 0) {
                    const DefId def = defs_.idOf("Terrain", f.floorDef_);
                    if (f.intact_ && def.valid() && map.buildingAt(c) == kNoEntity && floors.set(c, def)) {
                        clearFor(c);
                        ++counts_.ruinFloors;
                    }
                } else if (upper.lay(c)) {
                    ++counts_.ruinFloors;
                }
            }
            for (const ruins::PlacedWall& w : site.walls_) {
                const CellPos c{w.cellX_, w.cellY_, storey};
                if (w.storey_ != storey || !free(w.cellX_, w.cellY_) || map.buildingAt(c) != kNoEntity) {
                    continue;
                }
                const Entity wall = things.spawn(w.defName_, c);
                if (wall == kNoEntity) {
                    continue;
                }
                clearFor(c);
                reg.emplace_or_replace<Unowned>(wall);  // ruins are nobody's
                if (const DefId stuff = defs_.idOf("Things", w.stuffDef_); stuff.valid() && w.defName_ != "AncientWall") {
                    reg.emplace_or_replace<BuiltOf>(wall, BuiltOf{stuff});
                }
                if (HitPoints* hp = reg.try_get<HitPoints>(wall)) {
                    hp->max = std::max(1, w.maxHp_);
                    hp->current = std::clamp(w.hp_, 1, hp->max);
                    for (const ruins::WallHoleSeed& h : w.holeSeeds_) {
                        Holes::note(reg, wall, h.x_, h.y_, h.z_, h.hpBefore_, h.damage_, static_cast<HoleKind>(h.kind_));
                    }
                }
                ++counts_.ruinWalls;
            }
        }
        for (const ruins::PlacedThing& t : site.things_) {
            const DefId def = defs_.idOf("Things", t.defName_);
            const CellPos c{t.cellX_, t.cellY_, t.storey_};
            if (!def.valid() || !free(t.cellX_, t.cellY_)) {
                continue;
            }
            if (defs_.get(def).text("category") == "Plant") {
                if (t.storey_ == 0 && !plants.has(c) && map.buildingAt(c) == kNoEntity && plants.place(c, def, 0.8f)) {
                    ++counts_.ruinThings;
                }
                continue;
            }
            bool blocked = false;
            for (int y = c.y; y < c.y + t.sizeY_; ++y) {
                for (int x = c.x; x < c.x + t.sizeX_; ++x) {
                    blocked = blocked || !free(x, y) || map.buildingAt(CellPos{x, y, c.level}) != kNoEntity;
                }
            }
            if (blocked) {
                continue;
            }
            const Entity thing = things.spawn(def, c, 1, procgenRotation(t.yawDeg_));
            if (thing == kNoEntity) {
                continue;
            }
            for (int y = c.y; y < c.y + t.sizeY_; ++y) {
                for (int x = c.x; x < c.x + t.sizeX_; ++x) {
                    clearFor(CellPos{x, y, c.level});
                }
            }
            reg.emplace_or_replace<Unowned>(thing);
            if (const DefId stuff = defs_.idOf("Things", t.stuffDef_); stuff.valid()) {
                reg.emplace_or_replace<BuiltOf>(thing, BuiltOf{stuff});
            }
            if (HitPoints* hp = reg.try_get<HitPoints>(thing)) {
                hp->max = std::max(1, t.maxHp_);
                hp->current = std::clamp(t.hp_, 1, hp->max);
            }
            ++counts_.ruinThings;
        }
        std::vector<CellPos> roofed;
        for (const ruins::PlacedRoof& r : site.roofs_) {
            if (free(r.cellX_, r.cellY_)) {
                roofed.push_back(CellPos{r.cellX_, r.cellY_, r.storey_});
            }
        }
        upper.rooms().addThinRoofs(roofed);
        int salt = 0;
        for (const ruins::LootHook& hook : site.lootHooks_) {
            const std::string table = loot.hasTable(hook.lootTable_) ? hook.lootTable_ : std::string("RuinStash");
            Rng rng = loot.rngFor(site.seed_ ^ static_cast<uint64_t>(++salt), 0);
            for (const Entity item : loot.drop(loot.roll(table, hook.pointsHint_, rng), CellPos{hook.cellX_, hook.cellY_, 0})) {
                things.registry().emplace_or_replace<Forbidden>(item);  // as in RimWorld: nobody walks off for it until told
            }
        }
    }
}

// ---- Caves and mines --------------------------------------------------------------------------------------------------

void Procgen::carveCaves(Map& map, Mineables& mineables, const TerrainDress& terrain) {
    const Def* def = defs_.find("Rules", "CaveRules");
    const Def* props = defs_.find("Rules", "CaveProps");
    caves::CaveRules rules;
    if (def == nullptr || props == nullptr || mineables.count() == 0 ||
        !caves::loadCaveRulesFromText(def->json(), props->json(), rules, nullptr)) {
        return;
    }
    const int w = map.width();
    const int h = map.height();
    const size_t cells = static_cast<size_t>(w) * static_cast<size_t>(h);
    caves::CaveMapInput in;
    in.width_ = w;
    in.height_ = h;
    in.seed_ = splitMix64(seed_ ^ kProcgenCaveSalt);
    if (!std::isnan(map.waterTable())) {
        in.waterTable_ = map.waterTable();
    }
    in.terrain_.resize(cells);
    in.roof_.resize(cells);
    in.groundHeight_.resize(cells);
    in.rockHeight_.resize(cells);
    in.riverMask_.assign(cells, 0);
    in.coastalMask_.assign(cells, 0);
    in.oreKind_.assign(cells, caves::OreKind::None);
    in.rockKind_.assign(cells, caves::RockKind::Granite);
    const std::pair<const char*, caves::OreKind> ores[] = {
        {"Ore_Steel", caves::OreKind::Steel}, {"Ore_Copper", caves::OreKind::Copper}, {"Ore_Silver", caves::OreKind::Silver},
        {"Ore_Components", caves::OreKind::Components}, {"Ore_Gold", caves::OreKind::Gold}, {"Ore_Jade", caves::OreKind::Jade},
        {"Ore_Plasteel", caves::OreKind::Plasteel}, {"Ore_Uranium", caves::OreKind::Uranium}};
    const std::pair<const char*, caves::RockKind> rocks[] = {
        {"Rock_Granite", caves::RockKind::Granite}, {"Rock_Limestone", caves::RockKind::Limestone},
        {"Rock_Sandstone", caves::RockKind::Sandstone}, {"Rock_Slate", caves::RockKind::Slate}, {"Rock_Marble", caves::RockKind::Marble}};
    std::vector<caves::OreKind> oreOf(defs_.size(), caves::OreKind::None);
    std::vector<caves::RockKind> rockOf(defs_.size(), caves::RockKind::Granite);
    for (const auto& [name, kind] : ores) {
        if (const DefId id = defs_.idOf("Things", name); id.valid()) {
            oreOf[id.value] = kind;
        }
    }
    for (const auto& [name, kind] : rocks) {
        if (const DefId id = defs_.idOf("Things", name); id.valid()) {
            rockOf[id.value] = kind;
        }
    }
    for (size_t i = 0; i < cells; ++i) {
        const CellPos c = map.cellAt(static_cast<int>(i));
        in.terrain_[i] = static_cast<caves::CellTerrain>(map.terrain(c));
        in.roof_[i] = static_cast<caves::CellRoof>(map.roof(c));
        in.groundHeight_[i] = map.groundHeight(c);
        in.rockHeight_[i] = map.rockHeight(c);
        in.riverMask_[i] = map.flowing(c) ? 1 : 0;
        if (const DefId id = mineables.defAt(c); id.valid()) {
            in.oreKind_[i] = oreOf[id.value];
            in.rockKind_[i] = rockOf[id.value];
        }
    }
    for (const Waterfall& fall : map.waterfalls()) {
        caves::WaterfallZone zone;
        zone.lipX_ = fall.x;
        zone.lipY_ = fall.y;
        zone.poolX_ = fall.poolX;
        zone.poolY_ = fall.poolY;
        zone.poolRadiusM_ = fall.poolRadiusM;
        in.waterfalls_.push_back(zone);
    }
    const caves::CaveOutput out = caves::generate(in, rules);
    for (size_t i = 0; i < cells; ++i) {
        if (out.cellZone_[i] == caves::CaveZone::None) {
            continue;
        }
        const CellPos c = map.cellAt(static_cast<int>(i));
        if (mineables.has(c)) {
            mineables.hit(c, mineables.hitPoints(c));  // gone the way mining takes it, roof and all
            ++counts_.caveCells;
        }
        map.setTerrain(c, static_cast<Terrain>(out.terrain_[i]));
        if (out.groundHeight_[i] != in.groundHeight_[i]) {
            map.setGroundHeight(c, out.groundHeight_[i]);
        }
        if (out.roof_[i] != caves::CellRoof::Thick && map.roof(c) == Roof::Thick) {
            map.setThickRoof(c, false);  // daylight: a cenote, a skylight, a quarry
        }
    }
    // What the caves and mines already have; the rest of what is dug out gets its rock by DugRock's rule.
    std::vector<uint8_t> has(cells, 0);
    for (size_t i = 0; i < cells; ++i) {
        const caves::CaveZone z = out.cellZone_[i];
        has[i] = z == caves::CaveZone::NaturalTunnel || z == caves::CaveZone::Chamber || z == caves::CaveZone::RiverCave || z == caves::CaveZone::SeaCave ? DugRockHas::kCave : uint8_t{0};
    }
    for (const caves::CaveChunk& chunk : out.chunks_) {
        for (const caves::CavePiece& p : chunk.pieces_) {
            const caves::PropDef& kind = rules.props_[p.kind_];
            ProcPiece piece;
            piece.kind = dress_.kind(kind.kind_, kind.meshPath_);
            piece.flags = p.flags_;
            piece.moss = p.moss_;
            piece.wet = p.wet_;
            piece.weather = p.weather_;
            piece.tint = p.tint_;
            piece.x = p.x_;
            piece.y = p.y_;
            piece.z = p.z_;
            piece.yawDeg = p.yawDeg_;
            const CellPos own{static_cast<int>(std::floor(p.x_)), static_cast<int>(std::floor(p.y_)), 0};
            if (map.inBounds(own)) {
                has[static_cast<size_t>(map.index(own))] |= kind.kind_.rfind("Mine_Timber", 0) == 0 ? DugRockHas::kTimber
                                                            : kind.kind_.rfind("Mine_Rail", 0) == 0   ? DugRockHas::kRail
                                                                                                     : uint8_t{0};
            }
            const bool stone = kind.kind_.rfind("Cave_", 0) == 0;
            piece.hold = p.blocksWalk_ ? (stone ? ProcPiece::Hold::Column : ProcPiece::Hold::Fixed)
                         : map.inBounds(own) && map.roof(own) != Roof::None ? ProcPiece::Hold::Cave
                                                                            : ProcPiece::Hold::Ground;
            if (kind.group_ == "cave_ceiling") {
                piece.hold = ProcPiece::Hold::Ceiling;
            }
            if (kind.kind_.rfind("Cave_Wall", 0) == 0 || kind.kind_.rfind("Cliff_", 0) == 0) {
                // The rock behind it: its back is its +y.
                const float turn = p.yawDeg_ * 0.0174533f;
                for (const float back : {0.0f, 0.5f, 1.0f, 1.5f}) {
                    const CellPos behind{static_cast<int>(std::floor(p.x_ - std::sin(turn) * back)), static_cast<int>(std::floor(p.y_ + std::cos(turn) * back)), 0};
                    if (map.inBounds(behind) && map.terrain(behind) == Terrain::Rock) {
                        piece.hold = ProcPiece::Hold::Rock;
                        piece.holder = map.index(behind);
                        break;
                    }
                }
            }
            piece.leanDeg = p.leanDeg_;
            // A cave piece says how big it is in metres; what is drawn wants how many times its model's own size.
            piece.sx = p.sx_ / std::max(0.01f, kind.sizeX_);
            piece.sy = p.sy_ / std::max(0.01f, kind.sizeY_);
            piece.sz = p.sz_ / std::max(0.01f, kind.sizeZ_);
            dress_.add(piece);
            const CellPos c{static_cast<int>(std::floor(p.x_)), static_cast<int>(std::floor(p.y_)), 0};
            if (p.blocksWalk_ && map.inBounds(c)) {
                const float reach = 0.5f * std::min(p.sx_, p.sy_);
                solids_.push_back(Solid{map.index(c), std::clamp(reach, 0.15f, 0.45f), kind.kind_.rfind("Cave_", 0) == 0});
            }
        }
    }
    dress_.setDugRock(readDugRock(*def, *props), std::move(has), seed_, &terrain);
    for (const caves::HiveSpot& spot : out.hiveSpots_) {
        hives_.emplace_back(spot.cellX_, spot.cellY_);
    }
}

void Procgen::placeHives(Map& map, Things& things) {
    for (const auto& [x, y] : hives_) {
        const CellPos c{x, y, 0};
        const Entity hive = map.inBounds(c) && map.buildingAt(c) == kNoEntity ? things.spawn("Hive", c) : kNoEntity;
        if (hive != kNoEntity) {
            things.registry().emplace_or_replace<Unowned>(hive);  // not home: colonists have no business there
            ++counts_.hives;
        }
    }
}

// ---- The forest -------------------------------------------------------------------------------------------------------

void Procgen::growForest(Map& map, Plants& plants, const TerrainDress& terrain, const std::string& biome) {
    const Def* def = defs_.find("Rules", "ForestRules");
    const Def* props = defs_.find("Rules", "ForestProps");
    bool grows = false;
    for (size_t i = 0; def != nullptr && i < def->count("biomes"); ++i) {
        grows = grows || def->textAt("biomes", i) == biome;
    }
    forest::ForestRules rules;
    std::string error;
    if (!grows || props == nullptr || !forest::loadForestRulesFromText(def->json(), props->json(), rules, error)) {
        return;
    }
    std::vector<DefId> plantDefs;
    for (const forest::PlantSpec& spec : rules.plantSpecs) {
        plantDefs.push_back(defs_.idOf("Things", spec.defName));
        if (!plantDefs.back().valid()) {
            return;  // test data without the jungle's plants: the old scatter stays
        }
    }
    const size_t cells = static_cast<size_t>(map.width()) * static_cast<size_t>(map.height());
    forest::ForestMapInput in;
    in.width = map.width();
    in.height = map.height();
    in.seed = splitMix64(seed_ ^ kProcgenForestSalt);
    in.biome = biome;
    in.terrain.resize(cells);
    in.elevation.resize(cells);
    in.runoff.resize(cells);
    in.fertility.resize(cells);
    in.cover.resize(cells);
    in.brackishMask.assign(cells, 0);
    in.pathMask.assign(cells, 0);
    in.footprintMask.assign(cells, 0);
    for (size_t i = 0; i < cells; ++i) {
        const CellPos c = map.cellAt(static_cast<int>(i));
        const CellCover cover = terrain.cover(c);
        in.terrain[i] = procgenForestTerrain(map.terrain(c));
        in.elevation[i] = map.groundHeight(c);
        in.runoff[i] = map.runoff(c);
        in.fertility[i] = plants.fertility(c);
        in.cover[i] = forest::ForestCover{cover.bareRock, cover.scree, cover.moss, cover.fern, cover.grass, cover.wet};
        // No jungle under a mountain or in a cave or on the railway.
        const bool nest = map.lair().clearsGround(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
        in.footprintMask[i] = map.roof(c) != Roof::None || nest || map.onRailway(c) || map.onHighway(c) ? 1 : 0;
    }
    if (map.plan() != nullptr) {
        in.open.resize(cells);
        for (size_t i = 0; i < cells; ++i) {
            const CellPos c = map.cellAt(static_cast<int>(i));
            in.open[i] = static_cast<int8_t>(std::lround(100.0f * map.plan()->openAt(static_cast<float>(c.x), static_cast<float>(c.y))));
        }
    }
    const auto keepClear = [&](int x, int y) {
        if (map.inBounds(CellPos{x, y, 0})) {
            in.footprintMask[static_cast<size_t>(map.index(CellPos{x, y, 0}))] = 1;
        }
    };
    for (const ruins::RuinSite& site : plan_.sites_) {
        for (const ruins::PlacedWall& w : site.walls_) {
            keepClear(w.cellX_, w.cellY_);
        }
        for (const ruins::PlacedFloor& f : site.floors_) {
            keepClear(f.cellX_, f.cellY_);
        }
        for (const ruins::PlacedThing& t : site.things_) {
            for (int y = 0; y < t.sizeY_; ++y) {
                for (int x = 0; x < t.sizeX_; ++x) {
                    keepClear(t.cellX_ + x, t.cellY_ + y);
                }
            }
        }
    }
    for (const Solid& s : solids_) {
        in.footprintMask[static_cast<size_t>(s.cell)] = 1;
    }
    const forest::ForestResult out = forest::generateForest(in, rules);

    std::vector<PlantRecord> records;
    std::vector<uint8_t> taken(cells, 0);
    records.reserve(out.simPlants.size());
    for (const forest::SimPlantInstance& p : out.simPlants) {
        const CellPos c{p.cellX, p.cellY, 0};
        if (!map.inBounds(c) || taken[static_cast<size_t>(map.index(c))] != 0) {
            continue;
        }
        if (p.isTree && !in.open.empty()) {
            // A planned clearing keeps a tree here and there; the lair's and the ship's own ground none.
            const size_t cell = static_cast<size_t>(map.index(c));
            const uint64_t roll = splitMix64(in.seed ^ (0x6F70656EULL + static_cast<uint64_t>(cell))) % 100;
            const PlanArea* landing = map.plan()->area("landing");
            const bool kept = map.plan()->keepClear(static_cast<float>(c.x), static_cast<float>(c.y)) &&
                              (landing == nullptr || std::fabs(static_cast<float>(c.x) - landing->x) > 1.5f * landing->rx ||
                               std::fabs(static_cast<float>(c.y) - landing->y) > 1.5f * landing->ry);
            if (kept || static_cast<int>(roll) < std::min<int>(in.open[cell], 94)) {
                continue;
            }
        }
        taken[static_cast<size_t>(map.index(c))] = 1;
        PlantRecord r;
        r.cell = map.index(c);
        r.def = plantDefs[p.plantId];
        r.growth = static_cast<uint32_t>(std::lround(std::clamp(static_cast<double>(p.growth), 0.0, 1.0) * kPlantFullGrowth));
        r.ageHours = std::min(p.ageHours, plants.lifespanHours(r.def) * 7 / 10);  // none dies of age in the first days
        records.push_back(r);
        ++counts_.forestPlants;
        counts_.forestTrees += p.isTree ? 1 : 0;
    }
    std::sort(records.begin(), records.end(), [](const PlantRecord& a, const PlantRecord& b) { return a.cell < b.cell; });
    if (!plants.restore(records)) {
        return;
    }
    for (const forest::ForestChunk& chunk : out.chunks) {
        for (const forest::ForestPiece& p : chunk.pieces) {
            const forest::PropMeta& meta = rules.propCatalog[p.kind];
            ProcPiece piece;
            piece.kind = dress_.kind(meta.kind, meta.meshPath);
            piece.draw = static_cast<uint8_t>(static_cast<int>(p.group) + 1);
            piece.attach = procgenAttach(p.attach);
            piece.flags = p.flags;
            piece.moss = p.moss;
            piece.wet = p.wet;
            piece.weather = p.weather;
            piece.tint = p.tint;
            piece.x = p.x;
            piece.y = p.y;
            piece.z = p.z;
            piece.yawDeg = p.yawDeg;
            piece.leanDeg = p.leanDeg;
            piece.sx = p.sx;
            piece.sy = p.sy;
            piece.sz = p.sz;
            if (p.parentTree >= 0 && static_cast<size_t>(p.parentTree) < out.simPlants.size()) {
                // The game draws each tree at its own spot in the cell and at its own size, not the generator's: what grows on
                // the trunk moves with it, out to its bark and up or down with its height.
                const forest::SimPlantInstance& tree = out.simPlants[static_cast<size_t>(p.parentTree)];
                const CellPos c{tree.cellX, tree.cellY, 0};
                float tx = 0.0f;
                float ty = 0.0f;
                float radius = 0.0f;
                float height = 0.0f;
                if (!plants.trunkOf(c, tx, ty, radius, height)) {
                    continue;
                }
                const float wide = tree.trunkRadius > 0.01f ? std::clamp(radius / tree.trunkRadius, 0.2f, 2.0f) : 1.0f;
                const float tall = tree.trunkHeight > 0.1f ? std::clamp(height / tree.trunkHeight, 0.1f, 2.0f) : 1.0f;
                piece.hold = ProcPiece::Hold::Tree;
                piece.holder = map.index(c);
                piece.x = tx + (p.x - tree.x) * wide;
                piece.y = ty + (p.y - tree.y) * wide;
                piece.z = tree.z + (p.z - tree.z) * tall;
                if (p.attach == forest::AttachMode::CanopyHang) {
                    piece.sz *= tall;
                    piece.reach = meta.sizeZ * piece.sz;
                } else if (p.attach == forest::AttachMode::TrunkBase) {
                    piece.sx *= wide;
                    piece.sy *= wide;
                    piece.sz *= wide;
                }
            }
            dress_.add(piece);
        }
    }
}

}  // namespace colony
