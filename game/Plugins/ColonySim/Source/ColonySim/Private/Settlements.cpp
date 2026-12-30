// A settlement on its map (W6, docs/design/settlements.md): when a caravan first walks onto a settlement's tile, its
// map gets the faction's base (walled rooms round a yard, furniture, a wall round it for industrial factions) and its
// people (TradeSystem::startSettlement): a trader to deal with, guards and villagers, or defenders if the faction is
// the colony's enemy. Built once; the map keeps it like anything else on it.
#include "ColonySim/CityLife.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farmland.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/InteriorGen.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainRules.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Windows.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

std::vector<std::string> settlementTexts(const Def& def, const std::string& path) {
    std::vector<std::string> out;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        out.push_back(def.textAt(path.c_str(), i));
    }
    return out;
}

// The size of a def's footprint facing North (its `size`, 1 by 1 without one).
void settlementSize(const Def& def, int& sx, int& sy) {
    sx = std::max(1, static_cast<int>(def.numberAt("size", 0, 1.0)));
    sy = std::max(1, static_cast<int>(def.numberAt("size", 1, 1.0)));
}

}  // namespace

SettlementRules SettlementRules::read(const DefDatabase& defs) {
    SettlementRules r;
    const Def* rules = defs.find("Rules", "SettlementRules");
    if (rules == nullptr) {
        return r;
    }
    r.baseSizeMin = std::clamp(static_cast<int>(rules->integer("baseSize.0", r.baseSizeMin)), 12, 200);
    r.baseSizeMax = std::clamp(static_cast<int>(rules->integer("baseSize.1", r.baseSizeMax)), r.baseSizeMin, 200);
    r.residentsMin = std::clamp(static_cast<int>(rules->integer("residents.0", r.residentsMin)), 1, 100);
    r.residentsMax = std::clamp(static_cast<int>(rules->integer("residents.1", r.residentsMax)), r.residentsMin, 100);
    r.blocks = std::clamp(static_cast<int>(rules->integer("blocks", r.blocks)), 1, 7);
    r.roomChance = static_cast<float>(rules->number("roomChance", r.roomChance));
    for (const std::string& tech : rules->keys("wallStuff")) {
        r.wallStuff[tech] = settlementTexts(*rules, "wallStuff." + tech);
    }
    for (const std::string& tech : rules->keys("furnitureStuff")) {
        r.furnitureStuff[tech] = settlementTexts(*rules, "furnitureStuff." + tech);
    }
    r.perimeterTechLevels = settlementTexts(*rules, "perimeterTechLevels");
    for (size_t i = 0; i < rules->count("rooms"); ++i) {
        const std::string at = "rooms." + std::to_string(i);
        Room room;
        room.kind = rules->text((at + ".kind").c_str());
        room.weight = std::max(0.0f, static_cast<float>(rules->number((at + ".weight").c_str(), 1.0)));
        room.beds = rules->flag((at + ".beds").c_str());
        room.things = settlementTexts(*rules, at + ".things");
        r.rooms.push_back(std::move(room));
    }
    for (size_t i = 0; i < rules->count("houses"); ++i) {
        const std::string at = "houses." + std::to_string(i);
        House house;
        house.type = rules->text((at + ".type").c_str());
        house.weight = std::max(0.0f, static_cast<float>(rules->number((at + ".weight").c_str(), 1.0)));
        r.houses.push_back(std::move(house));
    }
    for (const std::string& prop : rules->keys("houseStandIns")) {
        r.houseStandIns[prop] = rules->text(("houseStandIns." + prop).c_str());
    }
    r.yard = settlementTexts(*rules, "yard");
    return r;
}

CellPos Sim::openSquare(int sizeX, int sizeY, int margin) const {
    const int w = map_.width();
    const int h = map_.height();
    std::vector<int> open(static_cast<size_t>((w + 1) * (h + 1)), 0);  // prefix sums of buildable cells
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{x, y, 0};
            const int here = map_.onRailway(c) || map_.onHighway(c) ? -4 : map_.groundWalkable(c) && !mineables_->has(c) && map_.buildingAt(c) == kNoEntity ? 1 : 0;
            open[static_cast<size_t>((y + 1) * (w + 1) + x + 1)] = here + open[static_cast<size_t>(y * (w + 1) + x + 1)] +
                                                                    open[static_cast<size_t>((y + 1) * (w + 1) + x)] -
                                                                    open[static_cast<size_t>(y * (w + 1) + x)];
        }
    }
    const auto openIn = [&](int x0, int y0) {
        const auto at = [&](int x, int y) { return open[static_cast<size_t>(y * (w + 1) + x)]; };
        return at(x0 + sizeX, y0 + sizeY) - at(x0, y0 + sizeY) - at(x0 + sizeX, y0) + at(x0, y0);
    };
    int bx = (w - sizeX) / 2;
    int by = (h - sizeY) / 2;
    int bestOpen = std::numeric_limits<int>::min();
    int64_t bestDist = 0;
    for (int y0 = margin; y0 + sizeY <= h - margin; y0 += 2) {
        for (int x0 = margin; x0 + sizeX <= w - margin; x0 += 2) {
            const int n = openIn(x0, y0);
            const int64_t dx = 2 * x0 + sizeX - w;
            const int64_t dy = 2 * y0 + sizeY - h;
            const int64_t dist = dx * dx + dy * dy;
            if (n > bestOpen || (n == bestOpen && dist < bestDist)) {
                bestOpen = n;
                bestDist = dist;
                bx = x0;
                by = y0;
            }
        }
    }
    return CellPos{bx, by, 0};
}

bool Sim::buildSettlement(std::string& error) {
    if (world_ == nullptr || !settings_.world.visit) {
        error = "only another map has a settlement";
        return false;
    }
    const int tile = settings_.world.startTile;
    if (city_ && !raiseCityPresets(error)) {
        return false;
    }
    // The city's other districts are no towns of the world's own: the same people live there.
    const int cityHome = city_ ? cityTile(*world_, *defs_) : -1;
    if (city_ && cityHome >= 0 && cityHome != tile && world_->tile(tile).settlement == kNoSettlement && !settlementRazed(tile) &&
        world_->tile(cityHome).settlement != kNoSettlement && !settlementRazed(cityHome)) {
        uint32_t stay = 0;
        const std::string whose = world_->settlements()[static_cast<size_t>(world_->tile(cityHome).settlement)].faction;
        return trade_->startSettlement(whose, city_->arrival, TradeSystem::kCrowdRangeM, CityRules::read(*defs_).people, stay, error, cityLife_->rules().workers);
    }
    if (tile < 0 || tile >= world_->tileCount() || world_->tile(tile).settlement == kNoSettlement || settlementRazed(tile)) {
        return true;  // no settlement here (or the colony razed it): nothing to build
    }
    const WorldSettlement& home = world_->settlements()[static_cast<size_t>(world_->tile(tile).settlement)];
    const Def* faction = defs_->find("Factions", home.faction);
    if (faction == nullptr) {
        error = "no Factions def '" + home.faction + "'";
        return false;
    }
    if (city_) {  // the town stands already; only its people come, to the crowd places round the square
        uint32_t stay = 0;
        if (!trade_->startSettlement(home.faction, city_->arrival, TradeSystem::kCrowdRangeM, CityRules::read(*defs_).people, stay, error, cityLife_->rules().workers)) {
            return false;
        }
        uint32_t market = 0;
        return !city_->hasMarket || trade_->startSlaveMarket(home.faction, market, error);
    }
    // One of the world's towns (towns step 4, docs/design/town-ai.md): its layout, on the most open ground.
    if (const std::string layoutName = townLayoutOf(world_->tile(tile).settlement); !layoutName.empty()) {
        if (const Def* layout = defs_->find("TownLayouts", layoutName)) {
            const int lx = static_cast<int>(layout->numberAt("size", 0, 0.0));
            const int ly = static_cast<int>(layout->numberAt("size", 1, 0.0));
            const int edge = 8;  // cells kept free at the map's edge, where caravans walk on
            if (lx > 0 && ly > 0 && lx + 2 * edge <= map_.width() && ly + 2 * edge <= map_.height()) {
                uint32_t town = 0;
                const uint64_t townSeed = splitMix64(settings_.world.seed ^ 0x746F776E5F6D6170ULL ^ (static_cast<uint64_t>(tile) << 20));
                return stampTown(layout->json(), home.faction, townSquare(lx, ly, edge), townSeed, town, error);
            }
        }
        // A map too small for the town: the faction's ordinary base.
    }
    // A clan, a pirate gang, the Concord: a town of its own kind, planned by its style (docs/design/faction-towns.md).
    if (const TownPlan plan = townPlanOf(world_->tile(tile).settlement); plan.size > 0) {
        uint32_t town = 0;
        const uint64_t townSeed = splitMix64(settings_.world.seed ^ 0x746F776E5F6D6170ULL ^ (static_cast<uint64_t>(tile) << 20));
        const CellPos at = plan.island > 0.0f ? islandCorner(plan.size) : townSquare(plan.size, plan.size, 8);
        if (at.x < 0) {
            error = "there is no island over this map for the town";
            return false;
        }
        return stampTown(plan.layout, home.faction, at, townSeed, town, error);
    }
    const SettlementRules rules = SettlementRules::read(*defs_);
    // The base's own stream, from the world and the tile: the same settlement is always laid out the same way.
    Rng rng(splitMix64(settings_.world.seed ^ 0x736574746C656D65ULL ^ (static_cast<uint64_t>(tile) << 20)), 11);
    entt::registry& reg = things_->registry();
    const int w = map_.width();
    const int h = map_.height();

    // ---- Where: the most open square, nearest the middle -----------------------------------------------------------
    int size = rules.baseSizeMin + static_cast<int>(rng.below(static_cast<uint32_t>(rules.baseSizeMax - rules.baseSizeMin + 1)));
    const int margin = 8;  // cells kept free at the map's edge, where caravans walk on
    // Survivors are like the colony, each at its own level: a few huts or a walled place (docs/design/factions.md).
    std::string tech = faction->text("techLevel", "Industrial");
    int residentsMin = rules.residentsMin;
    int residentsMax = rules.residentsMax;
    if (const size_t levels = faction->count("settlementTech"); levels > 0) {
        Rng level(splitMix64(settings_.world.seed ^ 0x7375727669766F72ULL ^ (static_cast<uint64_t>(tile) << 20)), 17);
        const size_t pick = level.below(static_cast<uint32_t>(levels));
        tech = faction->textAt("settlementTech", pick);
        const int low = static_cast<int>(faction->numberAt("settlementSize", 0, size));
        const int high = std::max(low, static_cast<int>(faction->numberAt("settlementSize", 1, low)));
        size = low + static_cast<int>(level.below(static_cast<uint32_t>(high - low + 1)));
        const int fewest = static_cast<int>(faction->numberAt("settlementPeople", 0, residentsMin));
        const int most = std::max(fewest, static_cast<int>(faction->numberAt("settlementPeople", 1, residentsMax)));
        residentsMin = residentsMax = high == low ? most : fewest + (most - fewest) * (size - low) / (high - low);  // a bigger place has more people
    }
    size = std::min(size, std::min(w, h) - 2 * margin);
    if (size < 12) {
        error = "the map is too small for a settlement";
        return false;
    }
    const CellPos corner = townSquare(size, size, margin);
    const int bx = corner.x;
    const int by = corner.y;
    for (int y = by; y < by + size; ++y) {
        for (int x = bx; x < bx + size; ++x) {
            plants_->remove(CellPos{x, y, 0});  // the base is cleared ground
        }
    }

    // ---- What of: a stuff its tech level allows ---------------------------------------------------------------------
    const DefId wallDef = defs_->idOf("Things", "Wall");
    const auto pickStuff = [&](const std::map<std::string, std::vector<std::string>>& table, DefId forDef) {
        std::vector<DefId> fits;
        const auto it = table.find(tech);
        if (it != table.end()) {
            for (const std::string& name : it->second) {
                const DefId stuff = defs_->idOf("Things", name);
                if (stuff.valid() && (!forDef.valid() || construction_->stuffFits(forDef, stuff))) {
                    fits.push_back(stuff);
                }
            }
        }
        if (fits.empty()) {
            fits.push_back(defs_->idOf("Things", "WoodLog"));
        }
        return fits[rng.below(static_cast<uint32_t>(fits.size()))];
    };
    const DefId wallStuff = pickStuff(rules.wallStuff, wallDef);
    const DefId furnitureStuff = pickStuff(rules.furnitureStuff, DefId{});

    // Builds a thing at once, as if colonists had brought everything and done the work; kNoEntity if it can't stand there.
    const auto build = [&](const std::string& defName, DefId stuff, CellPos cell, Rot4 rot = Rot4::North) -> Entity {
        const DefId def = defs_->idOf("Things", defName);
        if (!def.valid() || !construction_->buildable(def)) {
            return kNoEntity;
        }
        DefId use = stuff;
        if (!construction_->stuffFits(def, use)) {
            use = DefId{};
            if (!construction_->stuffFits(def, use)) {
                use = defs_->idOf("Things", "WoodLog");
                if (!construction_->stuffFits(def, use)) {
                    return kNoEntity;
                }
            }
        }
        std::string why;
        const Entity site = construction_->placeBlueprint(def, use, cell, rot, why);
        if (site == kNoEntity) {
            return kNoEntity;
        }
        for (const Construction::Cost& cost : construction_->costOf(def, use)) {
            construction_->deliver(site, cost.item, cost.count);
        }
        const Entity built = construction_->complete(site);
        if (built != kNoEntity) {
            if (Fuel* fuel = reg.try_get<Fuel>(built)) {
                fuel->amount = readFuelSpec(*defs_, defs_->get(def)).capacity;  // its people keep it lit
            }
        }
        return built;
    };
    // Whether a def's footprint at `cell` stays inside `inside` and off the `keep` cells.
    const auto fitsIn = [&](const std::string& defName, CellPos cell, const CellRect& inside, const std::vector<CellPos>& keep) {
        const Def* def = defs_->find("Things", defName);
        if (def == nullptr) {
            return false;
        }
        int sx = 1;
        int sy = 1;
        settlementSize(*def, sx, sy);
        const CellRect rect{cell.x, cell.y, sx, sy, 0};
        if (rect.minX < inside.minX || rect.minY < inside.minY || rect.minX + sx > inside.minX + inside.sizeX ||
            rect.minY + sy > inside.minY + inside.sizeY) {
            return false;
        }
        return std::none_of(keep.begin(), keep.end(), [&](const CellPos& k) { return rect.contains(k); });
    };
    // Puts a thing at the first cell of `inside` (row by row from its low corner) where it fits.
    const auto furnish = [&](const std::string& defName, const CellRect& inside, const std::vector<CellPos>& keep) {
        for (int y = inside.minY; y < inside.minY + inside.sizeY; ++y) {
            for (int x = inside.minX; x < inside.minX + inside.sizeX; ++x) {
                const CellPos c{x, y, 0};
                if (fitsIn(defName, c, inside, keep) && build(defName, furnitureStuff, c) != kNoEntity) {
                    return;
                }
            }
        }
    };

    // ---- The wall round it (industrial and spacer factions), a gap in the middle of each side -------------------------
    const bool perimeter = std::find(rules.perimeterTechLevels.begin(), rules.perimeterTechLevels.end(), tech) != rules.perimeterTechLevels.end();
    if (perimeter) {
        const int mid = size / 2;
        for (int i = 0; i < size; ++i) {
            if (std::abs(i - mid) <= 1) {
                continue;  // the gates
            }
            const CellPos sides[4] = {{bx + i, by, 0}, {bx + i, by + size - 1, 0}, {bx, by + i, 0}, {bx + size - 1, by + i, 0}};
            for (const CellPos& c : sides) {
                if (map_.buildingAt(c) == kNoEntity) {
                    build("Wall", wallStuff, c);
                }
            }
        }
    }

    // ---- The rooms, blocks x blocks round the yard ------------------------------------------------------------------------
    const int inner = size - 4;
    const int block = inner / rules.blocks;
    const int middle = rules.blocks / 2;
    float roomWeights = 0.0f;
    for (const SettlementRules::Room& room : rules.rooms) {
        roomWeights += room.weight;
    }

    // ---- Houses with real rooms (docs/design/procgen.md): walled-in factions with a 3 x 3 base get four long houses round
    // the yard, two blocks each, planned by the interior generator (kitchens, bedrooms, workshops, bars). -----------------
    interiors::RuleDatabase houseRules;
    float houseWeights = 0.0f;
    for (const SettlementRules::House& house : rules.houses) {
        houseWeights += house.weight;
    }
    if (perimeter && rules.blocks == 3 && block >= 10 && houseWeights > 0.0f) {
        const Def* rooms = defs_->find("Rules", "InteriorRules");
        const Def* props = defs_->find("Rules", "InteriorProps");
        if (rooms != nullptr && props != nullptr) {
            houseRules.loadFromText(rooms->json(), props->json(), "");
        }
    }
    const auto buildHouse = [&](const CellRect& plot, interiors::FacadeSide front, int which) {
        interiors::FootprintSpec spec;
        spec.seed = splitMix64((static_cast<uint64_t>(rng.next()) << 8) ^ static_cast<uint64_t>(which));
        spec.width = plot.sizeX;
        spec.depth = plot.sizeY;
        spec.frontSide = front;
        spec.wealth = tech == "Spacer" ? interiors::WealthTier::Rich : interiors::WealthTier::Middle;
        spec.state = interiors::BuildingState::LivedIn;
        // The first house always has beds; the others by weight.
        spec.buildingType = "barracks";
        if (which > 0) {
            float pick = rng.unit() * houseWeights;
            for (const SettlementRules::House& house : rules.houses) {
                spec.buildingType = house.type;
                if (pick < house.weight) {
                    break;
                }
                pick -= house.weight;
            }
        }
        const interiors::InteriorPlan plan = interiors::generateInterior(houseRules, spec);
        if (!plan.valid || plan.levels.empty()) {
            return false;
        }
        const interiors::LevelGrid& grid = plan.levels.front();
        const auto cellOf = [&](int x, int y) { return CellPos{plot.minX + x, plot.minY + y, 0}; };
        // Floors first: nothing stands on them yet.
        for (int y = 0; y < grid.depth; ++y) {
            for (int x = 0; x < grid.width; ++x) {
                const int roomId = grid.roomIds[static_cast<size_t>(y * grid.width + x)];
                if (roomId < 0) {
                    continue;
                }
                for (const interiors::RoomRecord& room : plan.rooms) {
                    if (room.id == roomId) {
                        const DefId floor = defs_->idOf("Terrain", room.floorDef);
                        if (floor.valid()) {
                            floors_->set(cellOf(x, y), floor);
                        }
                        break;
                    }
                }
            }
        }
        for (int y = 0; y < grid.depth; ++y) {
            for (int x = 0; x < grid.width; ++x) {
                const interiors::CellKind kind = grid.cells[static_cast<size_t>(y * grid.width + x)];
                const CellPos c = cellOf(x, y);
                if (map_.buildingAt(c) != kNoEntity) {
                    continue;
                }
                if (kind == interiors::CellKind::OuterWall || kind == interiors::CellKind::InnerWall || kind == interiors::CellKind::Window) {
                    build("Wall", wallStuff, c);
                    if (kind == interiors::CellKind::Window) {
                        windows_->add(c);
                    }
                } else if (kind == interiors::CellKind::Door) {
                    const bool archway = std::any_of(plan.openings.begin(), plan.openings.end(), [&](const interiors::OpeningRecord& o) {
                        return o.level == 0 && o.x == x && o.y == y && o.isArch;
                    });
                    if (!archway) {
                        build("Door", wallStuff, c);
                    }
                }
            }
        }
        for (const interiors::PlacedPiece& piece : plan.pieces) {
            const bool stands = piece.mount == interiors::MountMode::Floor || piece.mount == interiors::MountMode::Rug;
            if (piece.level != 0 || !stands) {
                continue;  // clutter, wall and ceiling fittings have no thing in the sim
            }
            // A bunk or a shop shelf has no thing of its own yet: the nearest one the game has stands in for it.
            const auto standIn = rules.houseStandIns.find(piece.propId);
            const std::string thing = standIn != rules.houseStandIns.end() ? standIn->second : piece.defName;
            const Def* def = defs_->find("Things", thing);
            if (def == nullptr) {
                continue;
            }
            int sx = 1;
            int sy = 1;
            settlementSize(*def, sx, sy);
            // Yaw 0 looks to -Y, counter-clockwise: South, East, North, West.
            constexpr Rot4 kFacing[4] = {Rot4::South, Rot4::East, Rot4::North, Rot4::West};
            const int turn = ((static_cast<int>(std::lround(piece.yawDeg / 90.0f)) % 4) + 4) % 4;
            if (turn % 2 == 1) {
                std::swap(sx, sy);
            }
            if (sx != piece.footprintW || sy != piece.footprintD) {
                continue;
            }
            build(thing, furnitureStuff, cellOf(piece.cellX, piece.cellY), kFacing[turn]);
        }
        return true;
    };
    bool housed = false;
    if (houseRules.loaded) {
        // A pinwheel: each house lies along one side and looks onto the yard or the lane beside it.
        const int lo = 3;
        const int longSide = 2 * block - 2;
        const int shortSide = std::max(9, block - 2);  // under 9 the generator has no room for a second row of rooms
        const int second = 2 + block + 1;
        const int last = 2 + 2 * block + 1;
        const CellRect plots[4] = {{bx + lo, by + lo, longSide, shortSide, 0},
                                   {bx + last, by + lo, shortSide, longSide, 0},
                                   {bx + second, by + last, longSide, shortSide, 0},
                                   {bx + lo, by + second, shortSide, longSide, 0}};
        const interiors::FacadeSide fronts[4] = {interiors::FacadeSide::North, interiors::FacadeSide::West, interiors::FacadeSide::South,
                                                 interiors::FacadeSide::East};
        for (int i = 0; i < 4; ++i) {
            housed = buildHouse(plots[i], fronts[i], i) || housed;
        }
    }
    for (int gy = 0; gy < rules.blocks && !housed; ++gy) {
        for (int gx = 0; gx < rules.blocks; ++gx) {
            if ((gx == middle && gy == middle) || block < 5 || rules.rooms.empty() || roomWeights <= 0.0f || rng.unit() >= rules.roomChance) {
                continue;
            }
            float pick = rng.unit() * roomWeights;
            const SettlementRules::Room* kind = &rules.rooms.back();
            for (const SettlementRules::Room& room : rules.rooms) {
                if (pick < room.weight) {
                    kind = &room;
                    break;
                }
                pick -= room.weight;
            }
            // The room is its block less a lane of one cell all round; the walls are its edge.
            const CellRect room{bx + 2 + gx * block + 1, by + 2 + gy * block + 1, block - 2, block - 2, 0};
            const CellRect inside{room.minX + 1, room.minY + 1, room.sizeX - 2, room.sizeY - 2, 0};
            // The door faces the yard (a corner room picks one of its two sides toward it).
            const int sx = gx < middle ? 1 : gx > middle ? -1 : 0;
            const int sy = gy < middle ? 1 : gy > middle ? -1 : 0;
            const bool alongX = sx != 0 && (sy == 0 || rng.below(2) == 0);
            CellPos door;
            CellPos doorInside;
            if (alongX) {
                door = CellPos{sx > 0 ? room.minX + room.sizeX - 1 : room.minX, room.minY + room.sizeY / 2, 0};
                doorInside = CellPos{door.x - sx, door.y, 0};
            } else {
                const int dir = sy != 0 ? sy : 1;
                door = CellPos{room.minX + room.sizeX / 2, dir > 0 ? room.minY + room.sizeY - 1 : room.minY, 0};
                doorInside = CellPos{door.x, door.y - dir, 0};
            }
            for (int y = room.minY; y < room.minY + room.sizeY; ++y) {
                for (int x = room.minX; x < room.minX + room.sizeX; ++x) {
                    const CellPos c{x, y, 0};
                    if (inside.contains(c) || map_.buildingAt(c) != kNoEntity) {
                        continue;
                    }
                    build(c.x == door.x && c.y == door.y ? "Door" : "Wall", wallStuff, c);
                }
            }
            const std::vector<CellPos> keep{doorInside};
            if (kind->beds) {
                // Beds side by side along the low and high walls, a cell apart.
                for (const int row : {inside.minY, inside.minY + inside.sizeY - 2}) {
                    for (int x = inside.minX; x < inside.minX + inside.sizeX; x += 2) {
                        const CellPos c{x, row, 0};
                        if (fitsIn("Bed", c, inside, keep)) {
                            build("Bed", furnitureStuff, c);
                        }
                    }
                    if (inside.sizeY < 4) {
                        break;
                    }
                }
            }
            for (const std::string& thing : kind->things) {
                furnish(thing, inside, keep);
            }
        }
    }

    // ---- The yard: the trader's spot in the middle, a campfire beside it ---------------------------------------------------
    const CellPos spot{bx + size / 2, by + size / 2, 0};
    const CellRect yard{bx + 2 + middle * block, by + 2 + middle * block, block, block, 0};
    std::vector<CellPos> keep{spot};
    for (const std::string& thing : rules.yard) {
        bool placed = false;
        for (int r = 2; r <= block / 2 && !placed; ++r) {
            for (const CellPos c : {CellPos{spot.x + r, spot.y, 0}, CellPos{spot.x - r, spot.y, 0}, CellPos{spot.x, spot.y + r, 0},
                                    CellPos{spot.x, spot.y - r, 0}}) {
                if (fitsIn(thing, c, yard, keep) && build(thing, furnitureStuff, c) != kNoEntity) {
                    keep.push_back(c);
                    placed = true;
                    break;
                }
            }
        }
    }

    // ---- Its people ----------------------------------------------------------------------------------------------------
    // Crop fields round the base (docs/design/coast-farms.md): sown at a growth each, some fenced, a harvested stack
    // by some gates.
    const float temperature = world_->tile(tile).temperature;
    const auto good = [&](CellPos c) {
        return map_.terrain(c) == Terrain::Soil && map_.groundWalkable(c) && map_.buildingAt(c) == kNoEntity && !mineables_->has(c) &&
               !floors_->at(c).valid() && plants_->fertility(c) >= 0.7f;  // not on the roads
    };
    const auto known = [&](const std::string& plant) {
        const Def* def = defs_->find("Things", plant);
        return def != nullptr && def->has("plant");
    };
    const CellRect baseRect{bx, by, size, size, 0};
    for (const FarmField& field : planFarmFields(map_, baseRect, *terrainRules_, temperature, rng.next(), good, known)) {
        const DefId plant = field.plant.empty() ? DefId{} : defs_->idOf("Things", field.plant);
        for (int y = field.rect.minY; y < field.rect.minY + field.rect.sizeY; ++y) {
            for (int x = field.rect.minX; x < field.rect.minX + field.rect.sizeX; ++x) {
                const CellPos c{x, y, 0};
                if (!good(c)) {
                    continue;
                }
                plants_->remove(c);
                if (plant.valid()) {
                    plants_->place(c, plant, field.growth);
                }
            }
        }
        if (field.fence) {
            const CellRect& r = field.rect;
            for (int y = r.minY - 1; y <= r.minY + r.sizeY; ++y) {
                for (int x = r.minX - 1; x <= r.minX + r.sizeX; ++x) {
                    const CellPos c{x, y, 0};
                    if (r.contains(c) || !map_.inBounds(c) || !map_.groundWalkable(c) || map_.buildingAt(c) != kNoEntity ||
                        floors_->at(c).valid()) {
                        continue;
                    }
                    plants_->remove(c);
                    build(c.x == field.gate.x && c.y == field.gate.y ? "FenceGate" : "Fence", furnitureStuff, c);
                }
            }
        }
        if (field.stack && map_.inBounds(field.stackCell) && map_.walkable(field.stackCell) && map_.buildingAt(field.stackCell) == kNoEntity) {
            const Def* def = defs_->find("Things", field.plant);
            const std::string crop = def != nullptr ? def->text("plant.harvestedThingDef") : std::string();
            const int count = def != nullptr ? static_cast<int>(def->number("plant.harvestYield", 0.0)) : 0;
            if (!crop.empty() && count > 0 && defs_->find("Things", crop) != nullptr) {
                things_->spawn(crop, field.stackCell, count);
            }
        }
    }

    const int residents =
        residentsMin + static_cast<int>(rng.below(static_cast<uint32_t>(residentsMax - residentsMin + 1)));
    CellPos middleCell = spot;
    if (!map_.walkable(middleCell)) {
        for (int r = 1; r < size / 2 && !map_.walkable(middleCell); ++r) {
            for (const CellPos c : {CellPos{spot.x + r, spot.y, 0}, CellPos{spot.x - r, spot.y, 0}, CellPos{spot.x, spot.y + r, 0},
                                    CellPos{spot.x, spot.y - r, 0}}) {
                if (map_.walkable(c)) {
                    middleCell = c;
                    break;
                }
            }
        }
    }
    uint32_t visit = 0;
    std::string why;
    // A faction with nobody to send (the old crews) leaves its base empty.
    trade_->startSettlement(home.faction, middleCell, size / 2, residents, visit, why);
    return true;
}

}  // namespace colony
