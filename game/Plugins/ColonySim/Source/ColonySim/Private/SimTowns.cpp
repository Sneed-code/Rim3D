// Towns on a map (towns step 2 and the town people's wiring, docs/design/town-ai.md): Sim::stampTown lays a town layout
// out on the map and makes its people; Sim::stepTowns runs the town brain and walks the pawns to their plans.
#include "ColonySim/Bills.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/TownRooms.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/World.h"
#include "ColonySim/Husbandry.h"

#include "ColonySim/Animals.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/TransportPods.h"
#include "TownWallGoods.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// The sim builds without exceptions, so the JSON library must not throw (see Replay.cpp).
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {
constexpr float kSimTownOverWaterM = 0.5f;  // how far a town's ground stays above the rivers and lakes beside it

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using SimTownJson = nlohmann::json;

uint64_t simTownBits(Entity e) { return static_cast<uint64_t>(static_cast<std::underlying_type_t<Entity>>(e)); }
Entity simTownEntity(uint64_t bits) { return static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(bits)); }

int simTownNum(const SimTownJson& j, size_t i) {
    return i < j.size() && j[i].is_number() ? static_cast<int>(j[i].get<double>()) : 0;
}

int simTownField(const SimTownJson& j, const char* key, int fallback) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? static_cast<int>(it->get<double>()) : fallback;
}

std::string simTownText(const SimTownJson& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// A site's rect on the map.
CellRect simTownRect(const Town& t, const TownSite& s) { return CellRect{t.mapX + s.x, t.mapY + s.y, s.w, s.h, t.mapLevel}; }

bool simTownIsBuilding(TownSiteKind kind) {
    return kind != TownSiteKind::Field && kind != TownSiteKind::Square && kind != TownSiteKind::Yard &&
           kind != TownSiteKind::Tower;
}

// Work tab priorities of a town worker: its role's, the ones every worker has, and its planned task's work at 1.
void simTownSetPriorities(entt::registry& reg, const DefDatabase& defs, const TownRules& rules, const TownResident& r, Entity e,
                          const std::string& taskWork) {
    WorkSettings* settings = reg.try_get<WorkSettings>(e);
    if (settings == nullptr) {
        return;
    }
    const auto role = rules.roleWork.find(townRoleName(r.role));
    for (WorkPriority& p : settings->entries) {
        if (p.disabled || !p.workType.valid()) continue;
        const std::string& name = defs.get(p.workType).defName();
        int priority = 0;
        if (const auto always = rules.alwaysWork.find(name); always != rules.alwaysWork.end()) priority = always->second;
        if (role != rules.roleWork.end()) {
            if (const auto work = role->second.find(name); work != role->second.end()) priority = work->second;
        }
        if (!taskWork.empty() && name == taskWork) priority = 1;
        p.priority = static_cast<uint8_t>(priority);
    }
}

// A town worker's own bed: one the town owns in their home, given to them if they have none there yet.
void simTownGiveBed(entt::registry& reg, JobSystem& jobs, const Town& t, const TownResident& r, Entity e) {
    const TownSite* home = t.site(r.bed);
    if (home == nullptr) {
        return;
    }
    const CellRect hr = simTownRect(t, *home);
    Entity free = kNoEntity;
    for (const auto [b, bed, owned, pos] : reg.view<const Bed, const TownOwned, const Position>().each()) {
        if (owned.town != t.id || !townOver(hr, cellOf(pos))) continue;
        if (std::find(bed.owners.begin(), bed.owners.end(), e) != bed.owners.end()) return;
        if (free == kNoEntity && bed.owners.empty()) free = b;
    }
    if (free != kNoEntity) {
        std::string why;
        jobs.assignBed(free, e, why);
    }
}

// A styled town's guns wake when it fights the colony and fall silent when it doesn't any more.
void simTownGuns(entt::registry& reg, const Town& t) {
    if (t.style.empty()) {
        return;
    }
    for (const Entity e : reg.view<Rigged, const TownOwned, const Turret>()) {
        if (reg.get<TownOwned>(e).town == t.id) {
            reg.get<Rigged>(e).source = t.hostile ? e : kNoEntity;
        }
    }
}

}  // namespace

bool Sim::stampTown(const std::string& layoutText, const std::string& faction, CellPos origin, uint64_t seed, uint32_t& townId,
                    std::string& error) {
    if (defs_ == nullptr || things_ == nullptr || defs_->find("Factions", faction) == nullptr) {
        error = "no Factions def '" + faction + "'";
        return false;
    }
    const SimTownJson layout = SimTownJson::parse(layoutText, nullptr, false);
    if (layout.is_discarded() || !layout.is_object()) {
        error = "the town layout is not JSON";
        return false;
    }
    const auto sizeIt = layout.find("size");
    const int sizeX = sizeIt != layout.end() && sizeIt->is_array() ? simTownNum(*sizeIt, 0) : 0;
    const int sizeY = sizeIt != layout.end() && sizeIt->is_array() ? simTownNum(*sizeIt, 1) : 0;
    if (sizeX <= 0 || sizeY <= 0 || origin.x < 1 || origin.y < 1 || origin.x + sizeX + 1 > map_.width() ||
        origin.y + sizeY + 1 > map_.height()) {
        error = "the town does not fit on the map there";
        return false;
    }
    if (!towns_) {
        towns_ = std::make_unique<TownBrain>(defs_);
    }
    TownSpec spec = towns_->specFromLayout(layoutText, seed, error);
    if (!error.empty()) {
        return false;
    }
    spec.faction = faction;
    const TownRules& rules = towns_->rules();
    entt::registry& reg = things_->registry();
    std::vector<Entity> built;

    // A town planned by a style (TownGen.h) says what it is built of; a traced one is built of the rules' plain stuffs.
    const std::string style = simTownText(layout, "style");
    const std::string styleText = style.empty() ? std::string() : townStyleJson(*defs_, style);
    const SimTownJson look = styleText.empty() ? SimTownJson::object() : SimTownJson::parse(styleText, nullptr, false);
    const bool styled = look.is_object() && !look.empty();
    const uint64_t styleSeed = std::strtoull(simTownText(layout, "seed").c_str(), nullptr, 10);
    const auto stuffOf = [&](const char* key, const std::string& plain) {
        const std::string own = simTownText(look, key);
        return defs_->idOf("Things", own.empty() ? plain : own);
    };
    const DefId wallStuff = defs_->idOf("Things", rules.wallStuff);
    const DefId furnitureStuff = stuffOf("furnitureStuff", rules.furnitureStuff);
    const DefId doorStuff = stuffOf("doorStuff", rules.wallStuff);
    const DefId bedStuff = stuffOf("bedStuff", rules.furnitureStuff);
    const std::string bedDef = simTownText(look, "bed").empty() ? std::string("Bed") : simTownText(look, "bed");
    // The town wall's rectangle in the layout: the whole of a traced one, the one its plan gives a styled one.
    CellRect ring{0, 0, sizeX, sizeY, 0};
    std::string ringDef = "Wall";
    if (const auto wall = layout.find("wall"); styled && wall != layout.end() && wall->is_object()) {
        ringDef = simTownText(*wall, "def");
        if (const auto rect = wall->find("rect"); rect != wall->end() && rect->is_array() && rect->size() == 4) {
            ring = CellRect{simTownNum(*rect, 0), simTownNum(*rect, 1), simTownNum(*rect, 2), simTownNum(*rect, 3), 0};
        }
    }
    // Builds a thing at once, as if its builders had brought everything and done the work.
    const auto build = [&](const std::string& defName, DefId stuff, CellPos cell, Rot4 rot = Rot4::North) -> Entity {
        const DefId def = defs_->idOf("Things", defName);
        if (!def.valid()) {
            return kNoEntity;
        }
        if (styled && !construction_->buildable(def)) {
            // Its people's own work (a palisade, a totem): nobody else builds it, so it just stands there.
            const Def& own = defs_->get(def);
            const CellRect under = footprintRect(cell, std::max(1, static_cast<int>(own.numberAt("size", 0, 1.0))),
                                                 std::max(1, static_cast<int>(own.numberAt("size", 1, 1.0))), rot);
            for (int y = 0; y < under.sizeY; ++y) {
                for (int x = 0; x < under.sizeX; ++x) {
                    const CellPos c{cell.x + x, cell.y + y, cell.level};
                    if (!map_.inBounds(c) || !map_.groundWalkable(c) || map_.buildingAt(c) != kNoEntity) return kNoEntity;
                }
            }
            const Entity made = things_->spawn(def, cell, 1, rot);
            if (made != kNoEntity) {
                if (const int hp = construction_->maxHitPoints(def, DefId{}); hp > 0) {
                    reg.emplace_or_replace<HitPoints>(made, HitPoints{hp, hp});
                }
                built.push_back(made);
            }
            return made;
        }
        if (!construction_->buildable(def)) {
            return kNoEntity;
        }
        DefId use = stuff;
        if (!use.valid() || !construction_->stuffFits(def, use)) {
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
        const Entity done = construction_->complete(site);
        if (done != kNoEntity) {
            if (Fuel* fuel = reg.try_get<Fuel>(done)) {
                fuel->amount = readFuelSpec(*defs_, defs_->get(def)).capacity;  // its people keep it lit
            }
            built.push_back(done);
        }
        return done;
    };

    // ---- Clear the ground ---------------------------------------------------------------------------------------------
    if (styled) {
        clearForTown(layout.dump(), origin);
    } else {
        for (int y = origin.y - 1; y <= origin.y + sizeY; ++y) {
            for (int x = origin.x - 1; x <= origin.x + sizeX; ++x) {
                plants_->remove(CellPos{x, y, origin.level});
            }
        }
    }

    // ---- Roads and the square -----------------------------------------------------------------------------------------
    const auto floorOf = [&](const std::string& name) {
        const DefId def = defs_->idOf("Terrain", name);
        return def.valid() && floors_->isFloorDef(def) ? def : DefId{};
    };
    if (const auto roads = layout.find("roads"); roads != layout.end() && roads->is_array()) {
        for (const SimTownJson& road : *roads) {
            if (!road.is_object()) continue;
            const std::string kind = simTownText(road, "kind");
            DefId floor;
            if (auto it = rules.roadFloors.find(kind); it != rules.roadFloors.end()) {
                for (const std::string& name : it->second) {
                    if (!floor.valid()) floor = floorOf(name);
                }
            }
            const auto points = road.find("points");
            if (!floor.valid() || points == road.end() || !points->is_array()) continue;
            const int half = (simTownField(road, "width", 6) + 2 * simTownField(road, "pavement", 0)) / 2;
            for (size_t i = 1; i < points->size(); ++i) {
                const SimTownJson& a = (*points)[i - 1];
                const SimTownJson& b = (*points)[i];
                if (!a.is_array() || !b.is_array()) continue;
                const int ax = simTownNum(a, 0), ay = simTownNum(a, 1), bx = simTownNum(b, 0), by = simTownNum(b, 1);
                const int steps = std::max(std::abs(bx - ax), std::abs(by - ay));
                for (int k = 0; k <= steps; ++k) {
                    const int cx = ax + (steps == 0 ? 0 : (bx - ax) * k / steps);
                    const int cy = ay + (steps == 0 ? 0 : (by - ay) * k / steps);
                    for (int dy = -half; dy < half; ++dy) {
                        for (int dx = -half; dx < half; ++dx) {
                            const int lx = cx + dx, ly = cy + dy;
                            if (lx < 0 || ly < 0 || lx >= sizeX || ly >= sizeY) continue;
                            floors_->set(CellPos{origin.x + lx, origin.y + ly, origin.level}, floor);
                        }
                    }
                }
            }
        }
    }
    const DefId squareFloor = styled ? DefId{} : floorOf(rules.squareFloor);
    const auto lay = [&](CellPos c, const std::string& name, const std::string& of) {
        const DefId floor = floorOf(name);
        if (!floor.valid() || !map_.inBounds(c) || !map_.groundWalkable(c)) return;
        const Def& def = defs_->get(floor);
        const bool wants = def.count("stuffCategories") > 0 || def.has("costStuffCount");
        floors_->set(c, floor, wants ? defs_->idOf("Things", of.empty() ? std::string("BlocksGranite") : of) : DefId{});
    };
    if (styled) {
        const std::string laneFloor = simTownText(look, "laneFloor"), openFloor = simTownText(look, "squareFloor"), openStuff = simTownText(look, "squareStuff");
        for (const char* list : {"paths", "squareCells"}) {
            const auto cells = layout.find(list);
            if (cells == layout.end() || !cells->is_array()) continue;
            const bool lane = list[0] == 'p';
            for (const SimTownJson& c : *cells) {
                lay(CellPos{origin.x + simTownNum(c, 0), origin.y + simTownNum(c, 1), origin.level}, lane ? laneFloor : openFloor, openStuff);
            }
        }
    }

    // ---- The town wall, open at the gatehouse -------------------------------------------------------------------------
    std::vector<CellRect> gates;
    std::string gatePlot;
    if (const auto wall = layout.find("wall"); wall != layout.end() && wall->is_object()) {
        if (const auto g = wall->find("gates"); g != wall->end() && g->is_array() && !g->empty() && (*g)[0].is_object()) {
            gatePlot = simTownText((*g)[0], "plot");
        }
        for (const TownSite& s : spec.sites) {
            if (s.plot == gatePlot) {
                gates.push_back(CellRect{origin.x + s.x, origin.y + s.y, s.w, s.h, origin.level});
            }
        }
        const int x0 = origin.x + ring.minX, y0 = origin.y + ring.minY;
        const int x1 = x0 + ring.sizeX - 1, y1 = y0 + ring.sizeY - 1;
        for (int i = x0; i <= x1 && !ringDef.empty(); ++i) {
            for (const CellPos c : {CellPos{i, y0, origin.level}, CellPos{i, y1, origin.level}}) {
                if (std::none_of(gates.begin(), gates.end(), [&](const CellRect& r) { return r.contains(c); })) {
                    build(ringDef, wallStuff, c);
                }
            }
        }
        for (int i = y0 + 1; i < y1 && !ringDef.empty(); ++i) {
            for (const CellPos c : {CellPos{x0, i, origin.level}, CellPos{x1, i, origin.level}}) {
                if (std::none_of(gates.begin(), gates.end(), [&](const CellRect& r) { return r.contains(c); })) {
                    build(ringDef, wallStuff, c);
                }
            }
        }
    }

    // ---- Plots: stand-in buildings (walls, a front door, beds and furniture) until the preset blueprints land ------------
    const auto fits = [&](const std::string& defName, CellPos cell, const CellRect& inside, const std::vector<CellPos>& keep) {
        const Def* def = defs_->find("Things", defName);
        if (def == nullptr) return false;
        const int sx = std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0)));
        const int sy = std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0)));
        const CellRect r{cell.x, cell.y, sx, sy, origin.level};
        if (r.minX < inside.minX || r.minY < inside.minY || r.minX + sx > inside.minX + inside.sizeX ||
            r.minY + sy > inside.minY + inside.sizeY) {
            return false;
        }
        for (int y = r.minY; y < r.minY + sy; ++y) {
            for (int x = r.minX; x < r.minX + sx; ++x) {
                const CellPos c{x, y, origin.level};
                if (map_.buildingAt(c) != kNoEntity ||
                    std::any_of(keep.begin(), keep.end(), [&](const CellPos& k) { return k.x == c.x && k.y == c.y; })) {
                    return false;
                }
            }
        }
        return true;
    };
    const auto furnish = [&](const std::string& defName, const CellRect& inside, const std::vector<CellPos>& keep, int step) {
        for (int y = inside.minY; y < inside.minY + inside.sizeY; y += step) {
            for (int x = inside.minX; x < inside.minX + inside.sizeX; x += 1) {
                const CellPos c{x, y, origin.level};
                if (fits(defName, c, inside, keep) && build(defName, furnitureStuff, c) != kNoEntity) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto styleOf = [&](const char* table, const char* plain, const std::string& kind) {
        const auto t = look.find(table);
        const std::string own = t != look.end() && t->is_object() ? simTownText(*t, kind.c_str()) : std::string();
        return own.empty() ? simTownText(look, plain) : own;
    };
    // A pre-made blueprint put up whole on its plot (the hospital, the aircraft hangar), its front to the plot's facing: every
    // storey's floors first, then what stands on them. False if there is none, or the plot is another size.
    const auto raisePremade = [&](const std::string& name, const TownSite& s) {
        if (name.empty() || defs_->dataRoot().empty() || origin.level != 0) {
            return false;
        }
        std::ifstream file(defs_->dataRoot() + "/blueprints/" + name + ".json", std::ios::binary);
        std::ostringstream text;
        text << file.rdbuf();
        SavedBlueprint plan;
        std::string why;
        if (!file || !blueprintFromJson(text.str(), plan, why)) {
            return false;
        }
        const char front = s.facing.empty() ? 'S' : s.facing[0];  // a blueprint is drawn with its front to the north
        plan = turnBlueprint(plan, front == 'E' ? 1 : front == 'S' ? 2 : front == 'W' ? 3 : 0);
        if (plan.sizeX != s.w || plan.sizeY != s.h) {
            return false;
        }
        for (int level = 0; level < Map::kLevels; ++level) {
            for (const bool storeyFloors : {true, false}) {
                for (const BlueprintPart& part : plan.parts) {
                    if (part.level != level) {
                        continue;
                    }
                    const CellPos at{origin.x + s.x + part.x, origin.y + s.y + part.y, origin.level + level};
                    if (part.floor) {
                        if (storeyFloors) {
                            lay(at, part.def, part.stuff);
                        }
                        continue;
                    }
                    const DefId def = defs_->idOf("Things", part.def);
                    if (!def.valid() || defs_->get(def).flag("building.upperFloor") != storeyFloors) {
                        continue;
                    }
                    if (storeyFloors) {
                        if (upperFloors_->lay(at)) {
                            map_.setUpperFloorStyle(at, def);
                        }
                        continue;
                    }
                    const DefId of = part.stuff.empty() ? DefId{} : defs_->idOf("Things", part.stuff);
                    const Entity made = things_->spawn(def, at, 1, part.rot);
                    if (made == kNoEntity) {
                        continue;
                    }
                    if (of.valid()) {
                        reg.emplace_or_replace<BuiltOf>(made, BuiltOf{of});
                    }
                    if (const int hp = construction_->maxHitPoints(def, of); hp > 0) {
                        reg.emplace_or_replace<HitPoints>(made, HitPoints{hp, hp});
                    }
                    built.push_back(made);
                }
                rooms_->update();
            }
        }
        return true;
    };
    // The next storey of a house whose ground floor stands: a floor from wall to wall but for the hole over the stairs, the
    // floor's covering, and walls on the walls and the door.
    const auto raiseStorey = [&](const CellRect& r, int level, const std::string& wall, const std::string& covering) {
        rooms_->update();  // what stands now holds the floor
        const std::string of = simTownText(look, "floorStuff");
        const DefId def = defs_->idOf("Things", wall);
        const DefId stuff = def.valid() && construction_->stuffFits(def, wallStuff) ? wallStuff : def.valid() && construction_->stuffFits(def, DefId{}) ? DefId{} : defs_->idOf("Things", "WoodLog");
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, level};
                if (x > r.minX && y > r.minY && x < r.minX + r.sizeX - 1 && y < r.minY + r.sizeY - 1) {
                    if (upperFloors_->lay(c) && !covering.empty()) lay(c, covering, of);
                    continue;
                }
                if (!def.valid() || map_.buildingAt(c) != kNoEntity) continue;
                const Entity made = things_->spawn(def, c);
                if (made == kNoEntity) continue;
                const DefId own = construction_->buildable(def) ? stuff : DefId{};
                if (own.valid()) reg.emplace_or_replace<BuiltOf>(made, BuiltOf{own});
                if (const int hp = construction_->maxHitPoints(def, own); hp > 0) reg.emplace_or_replace<HitPoints>(made, HitPoints{hp, hp});
                built.push_back(made);
            }
        }
        rooms_->update();
    };
    std::vector<CellPos> shedRoofs;
    for (const TownSite& s : spec.sites) {
        const CellRect r{origin.x + s.x, origin.y + s.y, s.w, s.h, origin.level};
        if (s.kind == TownSiteKind::Field) {
            const DefId plant = defs_->idOf("Things", s.plant);
            for (int y = 0; y < s.h && plant.valid(); ++y) {
                // Rows sown a few days apart, as the brain's plantings.
                const float growth = static_cast<float>((s.h - 1 - y) % 8) / 7.0f;
                for (int x = 0; x < s.w; ++x) {
                    plants_->place(CellPos{r.minX + x, r.minY + y, origin.level}, plant, growth);
                }
            }
            if (plant.valid()) {
                // A growing zone, so the town's farmers sow and harvest it with the colony's own jobs (towns step 3).
                std::string why;
                farming_->createZone(r, plant, why);
            }
            continue;
        }
        if (s.kind == TownSiteKind::Square && squareFloor.valid() && s.plot == "square") {
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    floors_->set(CellPos{x, y, origin.level}, squareFloor);
                }
            }
            continue;
        }
        const auto known = rules.presets.find(s.preset);
        const bool open = known != rules.presets.end() && known->second.open;
        if (!open && (!simTownIsBuilding(s.kind) || s.w < 4 || s.h < 4)) {
            continue;
        }
        const std::string purpose = townPurposeOf(s.preset);
        if (known != rules.presets.end() && raisePremade(known->second.blueprint, s)) {
            continue;
        }
        if (open) {
            // On posts, which stand among the plan's things: only its floor, and its roof once they are up.
            const std::string floor = styled ? styleOf("floorOf", "floor", "Shed") : std::string();
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    if (!floor.empty()) lay(CellPos{x, y, origin.level}, floor, simTownText(look, "floorStuff"));
                    shedRoofs.push_back(CellPos{x, y, origin.level});
                }
            }
            continue;
        }
        const std::string plotWall = styled ? townWallOf(styleText, townSiteKindName(s.kind), styleSeed, s.plot, purpose) : std::string("Wall");
        const std::string plotDoor = styled ? townDoorOf(styleText, townSiteKindName(s.kind), purpose) : std::string("Door");
        // The front door in the middle of the facing side (the gatehouse has one at the back too, into the town).
        std::vector<CellPos> doors;
        const auto doorOn = [&](char side) {
            switch (side) {
                case 'S': doors.push_back(CellPos{r.minX + r.sizeX / 2, r.minY, origin.level}); break;
                case 'N': doors.push_back(CellPos{r.minX + r.sizeX / 2, r.minY + r.sizeY - 1, origin.level}); break;
                case 'W': doors.push_back(CellPos{r.minX, r.minY + r.sizeY / 2, origin.level}); break;
                default: doors.push_back(CellPos{r.minX + r.sizeX - 1, r.minY + r.sizeY / 2, origin.level}); break;
            }
        };
        doorOn(s.facing.empty() ? 'S' : s.facing[0]);
        if (s.plot == gatePlot) {
            doorOn(s.facing == "N" ? 'S' : 'N');
        }
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, origin.level};
                const bool edge = x == r.minX || y == r.minY || x == r.minX + r.sizeX - 1 || y == r.minY + r.sizeY - 1;
                if (!edge || map_.buildingAt(c) != kNoEntity) continue;
                const bool door = std::any_of(doors.begin(), doors.end(), [&](const CellPos& d) { return d.x == x && d.y == y; });
                build(door ? plotDoor : plotWall, door ? doorStuff : wallStuff, c);
            }
        }
        if (const std::string floor = styled ? styleOf("floorOf", "floor", townSiteKindName(s.kind)) : std::string(); !floor.empty()) {
            const std::string of = simTownText(look, "floorStuff");
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    lay(CellPos{x, y, origin.level}, floor, of);
                }
            }
        }
        const CellRect inside{r.minX + 1, r.minY + 1, r.sizeX - 2, r.sizeY - 2, origin.level};
        std::vector<CellPos> keep;
        for (const CellPos& d : doors) {
            // The cells just inside each door stay free.
            for (const CellPos c : {CellPos{d.x + 1, d.y, origin.level}, CellPos{d.x - 1, d.y, origin.level}, CellPos{d.x, d.y + 1, origin.level}, CellPos{d.x, d.y - 1, origin.level}}) {
                if (inside.contains(c)) keep.push_back(c);
            }
        }
        int bedsLeft = 0;
        if (auto p = rules.presets.find(s.preset); p != rules.presets.end()) {
            bedsLeft = p->second.beds;
        }
        if (styled) {
            const int floors = origin.level < Map::kLevels ? std::min(townStoreysOf(styleText, purpose), Map::kLevels - origin.level) : 1;
            const std::vector<TownRoomPiece> pieces = furnishTownRoom(*defs_, TownRoomAsk{style, townSiteKindName(s.kind), s.plot, styleSeed, r, doors, bedsLeft, purpose, floors});
            const std::string boards = simTownText(look, "floorUp");
            for (int f = 0; f < floors; ++f) {
                if (f > 0) raiseStorey(r, origin.level + f, plotWall, boards);
                for (const TownRoomPiece& p : pieces) {
                    if (p.cell.level == f) build(p.thing, p.thing == bedDef ? bedStuff : furnitureStuff, CellPos{p.cell.x, p.cell.y, origin.level + f}, p.rot);
                }
            }
            continue;
        }
        // Beds in rows two cells apart, so there is a walkway between.
        for (int y = inside.minY; y < inside.minY + inside.sizeY && bedsLeft > 0; y += 3) {
            for (int x = inside.minX; x < inside.minX + inside.sizeX && bedsLeft > 0; x += 2) {
                const CellPos c{x, y, origin.level};
                if (fits(bedDef, c, inside, keep) && build(bedDef, bedStuff, c) != kNoEntity) {
                    --bedsLeft;
                }
            }
        }
        if (auto f = rules.furnish.find(townSiteKindName(s.kind)); f != rules.furnish.end()) {
            for (const std::string& thing : f->second) {
                furnish(thing, inside, keep, 1);
            }
        }
    }

    // ---- What stands about in a styled town -----------------------------------------------------------------------------
    if (const auto list = layout.find("things"); styled && list != layout.end() && list->is_array()) {
        const FactionId side = raids_->factionId(faction);
        for (const SimTownJson& t : *list) {
            const auto at = t.is_object() ? t.find("at") : t.end();
            if (!t.is_object() || at == t.end() || !at->is_array()) continue;
            const std::string of = simTownText(t, "stuff");
            const Entity made = build(simTownText(t, "thing"), of.empty() ? furnitureStuff : defs_->idOf("Things", of),
                                      CellPos{origin.x + simTownNum(*at, 0), origin.y + simTownNum(*at, 1), origin.level},
                                      static_cast<Rot4>(std::clamp(simTownField(t, "rot", 0), 0, 3)));
            if (made != kNoEntity && t.value("turret", false)) {
                // The town's gun, silent until the town fights the colony (stepTowns).
                reg.emplace_or_replace<Rigged>(made, Rigged{side, kNoEntity, 1.0f, true});
            }
        }
    }

    // ---- The brain's town ---------------------------------------------------------------------------------------------
    townId = towns_->addTown(spec, time_.seconds);
    Town& town = *towns_->town(townId);
    town.onMap = true;
    town.mapX = origin.x;
    town.mapY = origin.y;
    town.mapLevel = origin.level;
    town.mapW = sizeX;
    town.mapH = sizeY;
    if (styled) {
        town.style = style;
        town.styleSeed = styleSeed;
        if (!ringDef.empty() || origin.level != 0) {  // an island town has no wall, its ground is dressed up to where one would stand
            town.wallX = ring.minX;
            town.wallY = ring.minY;
            town.wallW = ring.sizeX;
            town.wallH = ring.sizeY;
        }
    }
    for (const Entity e : built) {
        reg.emplace_or_replace<TownOwned>(e, TownOwned{townId});
        towns_->claim(townId, simTownBits(e));
    }
    // Its beasts, in their fenced yards. The town feeds them; to the colony they are somebody's (Animals.cpp, Husbandry.cpp).
    if (const auto beasts = layout.find("animals"); beasts != layout.end() && beasts->is_array()) {
        for (const SimTownJson& b : *beasts) {
            const auto at = b.find("at");
            const DefId def = defs_->idOf("Things", simTownText(b, "kind"));
            if (at == b.end() || !def.valid()) continue;
            const CellPos cell{origin.x + simTownNum(*at, 0), origin.y + simTownNum(*at, 1), origin.level};
            if (!map_.walkable(cell) || map_.buildingAt(cell) != kNoEntity) continue;
            const Entity beast = things_->spawn(def, cell);
            if (beast == kNoEntity || !reg.all_of<Animal>(beast)) continue;
            reg.emplace_or_replace<TownOwned>(beast, TownOwned{townId});
            towns_->claim(townId, simTownBits(beast));
            husbandry_->careFor(beast)->name = "Owned by the town";
        }
    }
    for (TownResident& r : town.residents) {
        r.background = true;  // the brain works out their economy; the pawns walk the plan
    }

    // ---- Its people ---------------------------------------------------------------------------------------------------
    CellPos middle{origin.x + sizeX / 2, origin.y + sizeY / 2, origin.level};
    for (const TownSite& s : town.sites) {
        if (s.kind == TownSiteKind::Square) {
            middle = CellPos{origin.x + s.x + s.w / 2, origin.y + s.y + s.h / 2, origin.level};
            break;
        }
    }
    for (int k = 0; k < 20 && !map_.walkable(middle); ++k) {
        ++middle.x;
    }
    uint32_t visit = 0;
    std::string why;
    if (town.alive() > 0 && trade_->startSettlement(faction, middle, std::max(sizeX, sizeY) / 2, town.alive(), visit, why)) {
        town.visit = visit;
        trade_->townControl(visit);
        const Visit* v = trade_->find(visit);
        std::vector<Entity> people = v->members;
        // The visit's trader is the town's trader.
        if (v->trader != kNoEntity) {
            for (TownResident& r : town.residents) {
                if (r.role == TownRole::Trader) {
                    r.pawn = simTownBits(v->trader);
                    people.erase(std::remove(people.begin(), people.end(), v->trader), people.end());
                    break;
                }
            }
        }
        size_t next = 0;
        for (TownResident& r : town.residents) {
            if (r.pawn == 0 && next < people.size()) {
                r.pawn = simTownBits(people[next++]);
            }
        }
    }
    rooms_->addThinRoofs(shedRoofs);
    rooms_->roofAllNow();  // the town comes built: its rooms are roofed, not left for colonists to roof
    // Residents of a working role take real jobs (towns step 3); the rest stay brain-run.
    std::vector<uint32_t> workers;
    for (const TownResident& r : town.residents) {
        if (r.pawn != 0 && rules.roleWork.count(townRoleName(r.role)) != 0) {
            workers.push_back(r.id);
        }
    }
    // The town of an enemy goes about its day until it sees the colony (SimTownLife.cpp); then everyone in it is one of its
    // defenders, the workers too.
    const bool war = trade_->hostile(faction);
    town.hostile = war;
    for (const uint32_t resident : workers) {
        townMakeWorker(townId, resident);
        const TownResident* r = town.resident(resident);
        const Entity e = r != nullptr ? simTownEntity(r->pawn) : kNoEntity;
        if (war && reg.valid(e)) {
            reg.remove<Visitor>(e);  // nobody's guest: the colony may shoot at them
        }
    }
    simTownGuns(reg, town);
    // Whatever its people build with, they have some of it: a hole in a wall need not wait for a trader.
    for (const auto& [thing, n] : townWallGoods(reg, *construction_, *defs_, townLife_->rules(), townId)) {
        const auto& have = towns_->town(townId)->stock;
        const auto it = have.find(thing);
        const int more = n - (it != have.end() ? it->second : 0);
        if (more > 0) towns_->addStock(townId, thing, more);
    }
    // The stores are real goods in the warehouse.
    townStockToMap(townId, towns_->town(townId)->stock);
    towns_->setLive(townId, true, time_.seconds);
    townLife_->changed();
    townPlacePeople(*towns_->town(townId));
    townOffer(townId);  // the trader sells the town's spare goods from the start
    townBills(townId);
    townAreas();
    if (settings_.world.visit) {
        townHoldPoints(townId);  // only a settlement's own map can be assaulted
    }
    return true;
}

// Makes the ground ready for a styled town: rock is dug out and the land levelled where it builds, and what grows there is
// cut. A clan leaves the forest standing right up to its huts (`clear` metres), a garrison leaves nothing inside its wall.
void Sim::clearForTown(const std::string& layoutText, CellPos origin) {
    const SimTownJson layout = SimTownJson::parse(layoutText, nullptr, false);
    const auto size = layout.find("size");
    const int w = simTownNum(*size, 0), h = simTownNum(*size, 1);
    const SimTownJson look = SimTownJson::parse(townStyleJson(*defs_, simTownText(layout, "style")), nullptr, false);
    const int reach = std::min(simTownField(look, "clear", 60), std::max(w, h));
    std::vector<uint8_t> own(static_cast<size_t>(w * h), 0);  // 1: something is built or trodden here
    const auto mark = [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < w && y < h) own[static_cast<size_t>(y * w + x)] = 1;
    };
    const auto markRect = [&](const SimTownJson& r) {
        for (int y = 0; r.is_array() && y < simTownNum(r, 3); ++y) {
            for (int x = 0; x < simTownNum(r, 2); ++x) mark(simTownNum(r, 0) + x, simTownNum(r, 1) + y);
        }
    };
    for (const char* list : {"plots", "zones"}) {
        if (const auto all = layout.find(list); all != layout.end() && all->is_array()) {
            for (const SimTownJson& e : *all) {
                if (const auto r = e.find("rect"); r != e.end()) markRect(*r);
            }
        }
    }
    for (const char* list : {"paths", "things"}) {
        if (const auto all = layout.find(list); all != layout.end() && all->is_array()) {
            for (const SimTownJson& e : *all) {
                if (e.is_array()) {
                    mark(simTownNum(e, 0), simTownNum(e, 1));
                } else if (const auto at = e.find("at"); at != e.end()) {
                    for (int d = 0; d < 9; ++d) mark(simTownNum(*at, 0) + d % 3, simTownNum(*at, 1) + d / 3);
                }
            }
        }
    }
    if (const auto wall = layout.find("wall"); wall != layout.end() && !simTownText(*wall, "def").empty()) {
        const SimTownJson& r = (*wall)["rect"];
        const int x0 = simTownNum(r, 0), y0 = simTownNum(r, 1), x1 = x0 + simTownNum(r, 2) - 1, y1 = y0 + simTownNum(r, 3) - 1;
        for (int x = x0; x <= x1; ++x) {
            mark(x, y0);
            mark(x, y1);
        }
        for (int y = y0; y <= y1; ++y) {
            mark(x0, y);
            mark(x1, y);
        }
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{origin.x + x, origin.y + y, origin.level};
            const bool here = own[static_cast<size_t>(y * w + x)] != 0;
            if (here && mineables_->has(c)) {
                mineables_->hit(c, mineables_->hitPoints(c));
            }
            bool near = here || reach >= std::max(w, h);
            for (int dy = -reach; dy <= reach && !near; ++dy) {
                for (int dx = -reach; dx <= reach && !near; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    near = nx >= 0 && ny >= 0 && nx < w && ny < h && dx * dx + dy * dy <= reach * reach && own[static_cast<size_t>(ny * w + nx)] != 0;
                }
            }
            if (near) {
                plants_->remove(c);
            }
        }
    }
    if (const auto wall = layout.find("wall"); origin.level == 0 && wall != layout.end()) {  // an island is flat already
        const SimTownJson& r = (*wall)["rect"];
        map_.levelGround(CellRect{origin.x + simTownNum(r, 0), origin.y + simTownNum(r, 1), simTownNum(r, 2), simTownNum(r, 3), 0},
                         map_.waterTable() + kSimTownOverWaterM);  // or the river beside it fills the whole town (NaN without one)
    }
}

// The town's posts for the defenders' commander (docs/design/assault.md): the gatehouse and the wall towers are the outer
// line, the town hall the keep. The inner ring stays the commander's own (cover beside the town's buildings).
void Sim::townHoldPoints(uint32_t townId) {
    const Town* t = towns_ ? towns_->town(townId) : nullptr;
    if (t == nullptr) {
        return;
    }
    std::vector<CellPos> taken;
    const auto add = [&](CellPos want, int line) {
        const CellPos at = assaultSpot(want, 3);
        if (map_.walkable(at) && std::find(taken.begin(), taken.end(), at) == taken.end()) {
            taken.push_back(at);
            addAssaultHoldPoint(at, line);
        }
    };
    for (const TownSite& s : t->sites) {
        const CellRect r = simTownRect(*t, s);
        const CellPos mid{r.minX + r.sizeX / 2, r.minY + r.sizeY / 2, r.level};
        if (s.kind == TownSiteKind::Gate) {
            add(CellPos{r.minX, mid.y, r.level}, 0);
            add(CellPos{r.minX + r.sizeX - 1, mid.y, r.level}, 0);
        } else if (s.kind == TownSiteKind::Tower) {
            add(mid, 0);
        } else if (s.kind == TownSiteKind::Seat) {
            const int dx = std::max(1, r.sizeX / 4);
            const int dy = std::max(1, r.sizeY / 4);
            add(mid, 2);
            add(CellPos{mid.x - dx, mid.y - dy, r.level}, 2);
            add(CellPos{mid.x + dx, mid.y - dy, r.level}, 2);
            add(CellPos{mid.x - dx, mid.y + dy, r.level}, 2);
            add(CellPos{mid.x + dx, mid.y + dy, r.level}, 2);
        }
    }
}

void Sim::stepTowns() {
    if (!towns_) {
        return;
    }
    entt::registry& reg = things_->registry();
    const TownRules& rules = towns_->rules();
    const int64_t now = time_.seconds;
    if (!time_.tick) {
        return;  // a long day's step that doesn't move the calendar: this second was done already
    }
    const bool check = now % rules.hostileCheckSeconds == 0;
    const bool hourly = now % kSecondsPerHour == 0;

    for (const Town& tc : towns_->towns()) {
        if (!tc.onMap || tc.ruined) continue;
        const uint32_t id = tc.id;
        if (tc.hostile && !trade_->hostile(tc.faction)) {
            // Peace with the colony: down arms at once, and back to the hour's plan.
            towns_->reportPeace(id);
            for (TownResident& r : towns_->town(id)->residents) {
                r.shownSite = ~0u;  // no site: the plan counts as new
            }
            simTownGuns(reg, *towns_->town(id));
        }
        // The colony turned the faction hostile (a resident killed, goodwill gone): the town fights it (T6).
        if (!tc.hostile && trade_->hostile(tc.faction)) {
            towns_->reportAttackByColony(id);
            simTownGuns(reg, *towns_->town(id));
        }
        if (tc.hostile && tc.alarm == TownAlarm::Calm && now % townLife_->rules().sightSeconds == 0) {
            townLooksOut(*towns_->town(id));
        }
        if (!check) continue;
        // Deaths on the map (T8).
        for (const TownResident& r : tc.residents) {
            if (!r.alive || r.pawn == 0) continue;
            const Entity e = simTownEntity(r.pawn);
            const Health* h = reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
            if (!reg.valid(e) || !things_->spawned(e) || (h != nullptr && h->dead)) {
                towns_->reportDeath(id, r.id);
            }
        }
        const Town& t = *towns_->town(id);
        simTownGuns(reg, t);
        if (assault_.phase == AssaultPhase::UnderAttack && assault_.visit == t.visit && t.visit != 0) {
            towns_->reportHostiles(id, 1);  // no standing down while the colony is at the walls
        }
        // Hostiles inside the town, or just outside its wall (T6).
        const FactionId own = raids_->factionId(t.faction);
        int sizeX = 0, sizeY = 0;
        for (const TownSite& s : t.sites) {
            sizeX = std::max(sizeX, s.x + s.w);
            sizeY = std::max(sizeY, s.y + s.h);
        }
        const CellRect near{t.mapX - 15, t.mapY - 15, sizeX + 30, sizeY + 30, t.mapLevel};
        int seen = 0;
        for (const auto [e, side, pos] : reg.view<const Faction, const Position>().each()) {
            if (side.id == own || side.id == kPlayerFaction) continue;  // the colony: townLooksOut
            if (reg.any_of<Visitor, Prisoner, Animal>(e)) continue;
            const Health* h = reg.try_get<Health>(e);
            if (h != nullptr && h->incapacitated()) continue;
            if (near.contains(CellPos{static_cast<int>(pos.x), static_cast<int>(pos.y), Map::footLevel(pos.level)})) ++seen;
        }
        towns_->reportHostiles(id, seen);
        townRebuild(*towns_->town(id));
    }

    if (check) {
        townAreas();  // a town gone to war with the colony may be looted
    }
    // Before the hour is worked out: the stores are what really lies in the town, and the brain's people are as their
    // pawns are (towns step 3).
    std::map<uint32_t, std::map<std::string, int>> onMapStock;
    if (hourly) {
        for (const Town& tc : towns_->towns()) {
            if (!tc.onMap || tc.ruined) continue;
            Town& t = *towns_->town(tc.id);
            onMapStock[t.id] = townMapStock(t.id);
            t.stock = onMapStock[t.id];
            for (TownResident& r : t.residents) {
                const Entity e = simTownEntity(r.pawn);
                if (!r.alive || r.pawn == 0 || r.background || !reg.valid(e)) continue;
                if (const Needs* needs = reg.try_get<Needs>(e)) {
                    r.food = needs->food;
                    r.rest = needs->rest;
                }
                if (const Joy* joy = reg.try_get<Joy>(e)) {
                    r.joy = joy->level;
                }
            }
        }
    }

    towns_->advance(now);

    // Newcomers get a pawn (T8).
    for (const TownEvent& e : towns_->takeEvents()) {
        Town* t = towns_->town(e.town);
        if (t == nullptr || !t->onMap || e.kind != TownEventKind::ResidentArrived || t->visit == 0) continue;
        TownResident* r = t->resident(e.resident);
        if (r == nullptr) continue;
        r->background = true;
        CellPos at{t->mapX + 1, t->mapY + 1, t->mapLevel};
        for (const TownSite& s : t->sites) {
            if (s.kind == TownSiteKind::Gate) {
                at = CellPos{t->mapX + s.x + s.w / 2, t->mapY + s.y + s.h + 1, t->mapLevel};
            }
        }
        std::string why;
        const Entity pawn = trade_->addSettlementMember(t->visit, r->role == TownRole::Guard, at, why);
        if (pawn != kNoEntity) {
            r->pawn = simTownBits(pawn);
            if (rules.roleWork.count(townRoleName(r->role)) != 0) {
                townMakeWorker(t->id, r->id);
            }
        }
    }

    std::vector<uint32_t> ids;
    for (const Town& tc : towns_->towns()) ids.push_back(tc.id);
    for (const uint32_t townId : ids) {
        Town& t = *towns_->town(townId);
        if (!t.onMap || t.ruined) continue;
        // T5: what the player bought from or sold to the trader comes out of or goes into the town's stores, and the
        // trader's stock is the town's spare goods again.
        if (now % kSecondsPerHour == 0 && t.visit != 0) {
            if (const Visit* v = trade_->find(t.visit)) {
                std::map<std::string, int> current;
                for (const TradeLine& line : v->stock) current[line.thing] += line.count;
                std::vector<std::string> things;
                for (const auto& [thing, n] : t.offered) things.push_back(thing);
                for (const auto& [thing, n] : current) things.push_back(thing);
                std::sort(things.begin(), things.end());
                things.erase(std::unique(things.begin(), things.end()), things.end());
                for (const std::string& thing : things) {
                    const int was = t.offered.count(thing) != 0 ? t.offered.at(thing) : 0;
                    const int is = current.count(thing) != 0 ? current.at(thing) : 0;
                    if (is < was) towns_->takeStock(t.id, thing, was - is);
                    if (is > was) towns_->addStock(t.id, thing, is - was);
                }
                const int silverDelta = v->silver - t.offeredSilver;
                if (silverDelta > 0) towns_->addStock(t.id, "Silver", silverDelta);
                if (silverDelta < 0) towns_->takeStock(t.id, "Silver", -silverDelta);
                townOffer(t.id);
            }
        }
        if (hourly && time_.hourOfDay() == townLife_->rules().buyHour) {
            townBuys(t);
        }
        // What the brain's hour and the trade changed in the stores happens on the map too; the bills follow the orders.
        if (hourly && onMapStock.count(t.id) != 0) {
            const std::map<std::string, int>& was = onMapStock.at(t.id);
            std::map<std::string, int> change;
            for (const auto& [thing, n] : t.stock) change[thing] += n;
            for (const auto& [thing, n] : was) change[thing] -= n;
            townStockToMap(t.id, change);
            townBills(t.id);
        }
        // Hand each pawn its plan when the plan changes: where to go, and on alarm the guards fight (T6).
        const bool alarm = t.alarm == TownAlarm::Alarm;
        for (TownResident& r : t.residents) {
            if (!r.alive || r.pawn == 0) continue;
            const Entity e = simTownEntity(r.pawn);
            if (!reg.valid(e) || !things_->spawned(e)) continue;
            bool changed = r.now.activity != r.shownActivity || r.now.site != r.shownSite;
            if (reg.all_of<TownWorker>(e)) {
                // A working resident (towns step 3): the plan sets its hour and its work; the job system does the rest.
                const bool fight = alarm && (t.hostile || r.now.activity == TownActivity::Defend || r.now.activity == TownActivity::Shelter);
                if (!fight) {
                    if (!changed && !hourly) continue;
                    r.shownActivity = r.now.activity;
                    r.shownSite = r.now.site;
                    if (reg.all_of<Fighter>(e)) {
                        fighters_->standDown(e);  // the alarm is over: back to work
                    }
                    if (t.hostile) {
                        reg.remove<Visitor>(e);
                    } else if (!reg.all_of<Visitor>(e) && t.visit != 0) {
                        const Visit* home = trade_->find(t.visit);
                        reg.emplace<Visitor>(e, Visitor{t.visit, home != nullptr && home->trader == e  ? VisitorRole::Trader
                                                                 : r.role == TownRole::Guard ? VisitorRole::Guard
                                                                                             : VisitorRole::Visitor});
                    }
                    const ScheduleKind kind = r.now.activity == TownActivity::Sleep   ? ScheduleKind::Sleep
                                              : r.now.activity == TownActivity::Relax ? ScheduleKind::Joy
                                                                                      : ScheduleKind::Work;
                    std::string why;
                    jobs_->setSchedule(e, time_.hourOfDay(), kind, why);
                    std::string taskWork;
                    if (r.now.activity == TownActivity::Work) {
                        if (const auto it = rules.taskWork.find(townTaskName(r.now.task)); it != rules.taskWork.end()) {
                            taskWork = it->second;
                        }
                    }
                    simTownSetPriorities(reg, *defs_, rules, r, e, taskWork);
                    simTownGiveBed(reg, *jobs_, t, r, e);
                    continue;
                }
                if (!reg.all_of<Fighter>(e)) {
                    fighters_->enlist(e, "the town's alarm");
                    changed = true;
                }
            }
            if (!changed) continue;
            Fighter* f = reg.try_get<Fighter>(e);
            if (f == nullptr) continue;
            // While the colony assaults the town its commander posts the fighters (Assault.cpp); the hour's plan waits.
            if (t.visit != 0 && assault_.phase == AssaultPhase::UnderAttack && assault_.visit == t.visit) {
                const bool posted = std::any_of(assault_.posts.begin(), assault_.posts.end(),
                                                [&](const AssaultPost& p) { return p.pawn == e; });
                if (posted || assault_.routed) continue;
            }
            r.shownActivity = r.now.activity;
            r.shownSite = r.now.site;
            const TownSite* s = t.site(r.now.site);
            CellPos goal{-1, -1, 0};
            if (r.now.activity == TownActivity::Sleep && r.bed != 0) {
                // Their own bed in the house: one the town owns there, given to them.
                if (const TownSite* home = t.site(r.bed)) {
                    const CellRect hr = simTownRect(t, *home);
                    Entity free = kNoEntity;
                    for (const auto [b, bed, pos] : reg.view<Bed, const Position>().each()) {
                        const CellPos bc = cellOf(pos);  // upstairs, perhaps
                        if (!townOver(hr, bc) || !reg.all_of<TownOwned>(b)) continue;
                        if (std::find(bed.owners.begin(), bed.owners.end(), e) != bed.owners.end()) {
                            goal = bc;
                            free = kNoEntity;
                            break;
                        }
                        if (free == kNoEntity && bed.owners.empty()) {
                            free = b;
                            goal = bc;
                        }
                    }
                    if (free != kNoEntity) {
                        for (auto [b, bed] : reg.view<Bed>().each()) {
                            (void)b;
                            bed.owners.erase(std::remove(bed.owners.begin(), bed.owners.end(), e), bed.owners.end());
                        }
                        reg.get<Bed>(free).owners.push_back(e);
                    }
                }
            }
            if (goal.x < 0 && s != nullptr) {
                // A cell inside the site (inside its walls for a building), picked by the resident and the hour.
                const CellRect sr = simTownRect(t, *s);
                const int inset = simTownIsBuilding(s->kind) && s->w > 3 && s->h > 3 ? 1 : 0;
                const int w = std::max(1, sr.sizeX - 2 * inset);
                const int h = std::max(1, sr.sizeY - 2 * inset);
                const uint64_t pick = splitMix64((static_cast<uint64_t>(t.id) << 40) ^ (static_cast<uint64_t>(r.id) << 20) ^
                                                 static_cast<uint64_t>(t.hour));
                const int start = static_cast<int>(pick % static_cast<uint64_t>(w * h));
                for (int k = 0; k < w * h; ++k) {
                    const int i = (start + k) % (w * h);
                    const CellPos c{sr.minX + inset + i % w, sr.minY + inset + i / w, sr.level};
                    if (map_.walkable(c)) {
                        goal = c;
                        break;
                    }
                }
            }
            const bool defend = alarm && r.now.activity == TownActivity::Defend;
            if (defend || t.hostile) {
                // Guards on alarm (and everyone of a town at war with the colony) fight.
                reg.remove<Visitor>(e);
                f->mode = FightMode::Fight;
                if (goal.x >= 0) {
                    f->anchor = goal;
                    f->leash = 12.0f;
                }
            } else {
                if (!reg.all_of<Visitor>(e) && t.visit != 0) {
                    reg.emplace<Visitor>(e, Visitor{t.visit, r.role == TownRole::Guard ? VisitorRole::Guard : VisitorRole::Visitor});
                }
                f->mode = FightMode::Flee;
                f->leash = 0.0f;
            }
            if (goal.x >= 0) {
                f->hasGoal = true;
                f->goal = goal;
            }
            fighters_->replan(e);
        }
        if (check) {
            townWatchEmpty(t);
        }
    }
}

// ---- Real jobs for the town's people (towns step 3) ------------------------------------------------------------------

void Sim::townMakeWorker(uint32_t townId, uint32_t residentId) {
    Town* t = towns_ ? towns_->town(townId) : nullptr;
    TownResident* r = t != nullptr ? t->resident(residentId) : nullptr;
    if (r == nullptr || !r->alive || r->pawn == 0) {
        return;
    }
    entt::registry& reg = things_->registry();
    const Entity e = simTownEntity(r->pawn);
    if (!reg.valid(e) || !things_->spawned(e)) {
        return;
    }
    const TownRules& rules = towns_->rules();
    fighters_->standDown(e);
    jobs_->addWorker(e, {}, true);
    if (Needs* needs = reg.try_get<Needs>(e)) {
        needs->food = r->food;
        needs->rest = r->rest;
    }
    simTownSetPriorities(reg, *defs_, rules, *r, e, std::string());
    reg.emplace_or_replace<TownWorker>(e, TownWorker{townId, CellRect{t->mapX, t->mapY, t->mapW, t->mapH, t->mapLevel}});
    r->background = false;  // the pawn does the work; the brain only plans it
    simTownGiveBed(reg, *jobs_, *t, *r, e);
}

std::map<std::string, int> Sim::townMapStock(uint32_t townId) const {
    std::map<std::string, int> out;
    const Town* t = towns_ ? towns_->town(townId) : nullptr;
    if (t == nullptr) {
        return out;
    }
    const CellRect area{t->mapX, t->mapY, t->mapW, t->mapH, t->mapLevel};
    const entt::registry& reg = things_->registry();
    for (const auto [e, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        (void)e;
        if (const CellPos at = cellOf(pos); stack.count > 0 && at.level >= area.level && area.contains(CellPos{at.x, at.y, area.level})) {  // every storey
            out[defs_->get(thing.def).defName()] += stack.count;
        }
    }
    // What its people have in their arms on the way from one store to another is still the town's.
    for (const auto [e, worker, carrying] : reg.view<const TownWorker, const Carrying>().each()) {
        (void)e;
        if (worker.town != townId || !reg.valid(carrying.thing)) {
            continue;
        }
        if (const StackCount* stack = reg.try_get<StackCount>(carrying.thing); stack != nullptr && stack->count > 0) {
            out[defs_->get(reg.get<Thing>(carrying.thing).def).defName()] += stack->count;
        }
    }
    return out;
}

void Sim::townStockToMap(uint32_t townId, const std::map<std::string, int>& change) {
    const Town* t = towns_ ? towns_->town(townId) : nullptr;
    if (t == nullptr) {
        return;
    }
    entt::registry& reg = things_->registry();
    const CellRect area{t->mapX, t->mapY, t->mapW, t->mapH, t->mapLevel};
    // Where new goods go: the warehouses first (inside their walls), then the town hall, then anywhere in town.
    std::vector<CellRect> places;
    for (const TownSiteKind kind : {TownSiteKind::Storage, TownSiteKind::Seat}) {
        for (const TownSite& s : t->sites) {
            if (s.kind == kind && !s.destroyed && s.w > 2 && s.h > 2) {
                places.push_back(CellRect{t->mapX + s.x + 1, t->mapY + s.y + 1, s.w - 2, s.h - 2, t->mapLevel});
            }
        }
    }
    places.push_back(CellRect{area.minX + 1, area.minY + 1, area.sizeX - 2, area.sizeY - 2, area.level});
    for (const auto& [name, n] : change) {
        const DefId def = defs_->idOf("Things", name);
        if (!def.valid() || n == 0) {
            continue;
        }
        if (n > 0) {
            int left = n;
            for (const CellRect& place : places) {
                for (int y = place.minY; y < place.minY + place.sizeY && left > 0; ++y) {
                    for (int x = place.minX; x < place.minX + place.sizeX && left > 0; ++x) {
                        const CellPos c{x, y, place.level};
                        const int room = std::min(left, jobs_->roomFor(def, c));
                        if (room <= 0) continue;
                        Entity same = kNoEntity;
                        for (const Entity item : things_->itemsAt(c)) {
                            if (reg.get<Thing>(item).def == def) same = item;
                        }
                        if (same != kNoEntity) {
                            reg.get<StackCount>(same).count += room;
                        } else if (things_->spawn(def, c, room) == kNoEntity) {
                            continue;
                        }
                        left -= room;
                    }
                }
            }
            continue;
        }
        // Fewer: taken from the town's stacks of it, ones nobody is fetching first.
        int left = -n;
        std::vector<Entity> stacks;
        for (const auto [e, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
            (void)stack;
            const CellPos at = cellOf(pos);
            if (thing.def == def && at.level >= area.level && area.contains(CellPos{at.x, at.y, area.level})) stacks.push_back(e);
        }
        std::sort(stacks.begin(), stacks.end());
        for (int pass = 0; pass < 2 && left > 0; ++pass) {
            for (const Entity item : stacks) {
                if (left <= 0 || !reg.valid(item) || !things_->spawned(item)) continue;
                if (pass == 0 && jobs_->reservedBy(JobTarget{item, CellPos{}}) != kNoEntity) continue;
                StackCount& stack = reg.get<StackCount>(item);
                if (stack.count > left) {
                    stack.count -= left;
                    left = 0;
                } else {
                    left -= stack.count;
                    jobs_->forget(item);
                    things_->destroy(item);
                }
            }
        }
    }
}

void Sim::townOffer(uint32_t townId) {
    Town* t = towns_ ? towns_->town(townId) : nullptr;
    if (t == nullptr || t->visit == 0 || trade_->find(t->visit) == nullptr) {
        return;
    }
    std::vector<TradeLine> lines;
    t->offered.clear();
    for (const TownOffer& o : towns_->offers(t->id)) {
        lines.push_back(TradeLine{o.thing, o.count});
        t->offered[o.thing] = o.count;
    }
    t->offeredSilver = t->count("Silver");
    trade_->setVisitStock(t->visit, std::move(lines), t->offeredSilver);
}

void Sim::townBills(uint32_t townId) {
    const Town* t = towns_ ? towns_->town(townId) : nullptr;
    if (t == nullptr || !t->onMap) {
        return;
    }
    entt::registry& reg = things_->registry();
    BillSystem& bills = jobs_->bills();
    for (const TownOrder& order : t->orders) {
        if (order.recipe.empty()) continue;
        const DefId recipeDef = defs_->idOf("Recipes", order.recipe);
        const Recipe* recipe = recipeDef.valid() ? bills.recipe(recipeDef) : nullptr;
        if (recipe == nullptr) continue;
        // The town's bench for it, in a site of the order's kind.
        Entity bench = kNoEntity;
        for (const TownSite& s : t->sites) {
            if (s.kind != order.at || s.destroyed || (!order.preset.empty() && s.preset != order.preset)) continue;
            const CellRect sr = simTownRect(*t, s);
            for (const auto [b, thing, owned, pos] : reg.view<const Thing, const TownOwned, const Position>().each()) {
                if (bench == kNoEntity && owned.town == t->id && townOver(sr, cellOf(pos)) && bills.canMake(thing.def, *recipe)) {
                    bench = b;
                }
            }
        }
        if (bench == kNoEntity) continue;
        const auto have = t->stock.find(order.thing);
        const int want = std::max(0, order.keep - (have != t->stock.end() ? have->second : 0));
        uint32_t billId = 0;
        if (const BillList* list = bills.billsOf(bench)) {
            for (const Bill& b : list->bills) {
                if (b.recipe == recipeDef) billId = b.id;
            }
        }
        std::string why;
        if (billId == 0) {
            if (want > 0) bills.addBill(bench, order.recipe, BillMode::Count, want, why);
        } else {
            bills.setBill(bench, billId, BillMode::Count, std::max(1, want), want == 0, why);
        }
    }
}

void Sim::townAreas() {
    std::vector<CellRect> areas;
    if (towns_) {
        for (const Town& t : towns_->towns()) {
            if (t.onMap && !t.hostile && !t.ruined && t.mapW > 0) {
                areas.push_back(CellRect{t.mapX, t.mapY, t.mapW, t.mapH, t.mapLevel});
            }
        }
    }
    jobs_->setTownAreas(std::move(areas));
}

void Sim::townsAfterLoad() {
    if (!towns_) {
        return;
    }
    entt::registry& reg = things_->registry();
    for (const Town& t : towns_->towns()) {
        if (!t.onMap) continue;
        for (const TownResident& r : t.residents) {
            const Entity e = simTownEntity(r.pawn);
            if (r.alive && r.pawn != 0 && !r.background && reg.valid(e) && reg.all_of<Worker>(e)) {
                reg.emplace_or_replace<TownWorker>(e, TownWorker{t.id, CellRect{t.mapX, t.mapY, t.mapW, t.mapH, t.mapLevel}});
            }
        }
    }
    townAreas();
}

void Sim::startDebugTown() {
    const uint64_t seed = townDebugSeed(settings_.seed);
    std::string text;
    std::string faction = TownRules::read(*defs_).debugFaction;
    int lx = 0;
    int ly = 0;
    if (const Def* layout = defs_->find("TownLayouts", settings_.town)) {
        text = layout->json();
        lx = static_cast<int>(layout->numberAt("size", 0, 0.0));
        ly = static_cast<int>(layout->numberAt("size", 1, 0.0));
    } else {
        // Or a town of a style (TownGen.h), its largest size, of the first faction that builds so.
        const TownPlan plan = planTown(*defs_, settings_.town, townTiers(*defs_, settings_.town) - 1, seed);
        if (plan.size <= 0) {
            setupErrors_.push_back("no TownLayouts def and no town style '" + settings_.town + "'");
            return;
        }
        text = plan.layout;
        lx = ly = plan.size;
        for (const DefId id : defs_->idsOfKind("Factions")) {
            if (townStyleOf(*defs_, defs_->get(id).defName()) == settings_.town) {
                faction = defs_->get(id).defName();
                break;
            }
        }
    }
    // East of the middle, where the scenario's colonists land, with room to walk over.
    CellPos corner{std::clamp(map_.width() / 2 + 40, 2, std::max(2, map_.width() - lx - 2)), std::clamp(map_.height() / 2 - ly / 2, 2, std::max(2, map_.height() - ly - 2)), 0};
    if (map_.skyRocks().townIsland() != nullptr) {
        corner = islandCorner(lx);  // over their heads
    }
    uint32_t town = 0;
    std::string error;
    if (!stampTown(text, faction, corner, seed, town, error)) {
        setupErrors_.push_back("the town: " + error);
        return;
    }
    if (map_.skyRocks().townIsland() == nullptr) return;
    // Nobody can walk up: the colony's people start on the first landing place.
    std::vector<Entity> own;
    const entt::registry& reg = things_->registry();
    for (const auto [e, health, stands] : reg.view<const Health, const Position>().each()) {
        (void)health;
        (void)stands;
        const Faction* side = reg.try_get<Faction>(e);
        if (side != nullptr ? side->id == kPlayerFaction : reg.all_of<Colonist>(e)) own.push_back(e);
    }
    std::sort(own.begin(), own.end());
    for (const TownSite& s : towns_->town(town)->sites) {
        if (s.kind == TownSiteKind::Landing) {
            for (const Entity e : own) things_->despawn(e);
            if (!own.empty()) pods_->landHere(own, {}, CellPos{corner.x + s.x + s.w / 2, corner.y + s.y + s.h / 2, corner.level});
            break;
        }
    }
}

// ---- Towns on the world (towns step 4) -----------------------------------------------------------------------------

TownPlan townPlanFor(const World& world, const DefDatabase& defs, int settlement, int room) {
    if (settlement < 0 || settlement >= static_cast<int>(world.settlements().size())) {
        return TownPlan();
    }
    const WorldSettlement& home = world.settlements()[static_cast<size_t>(settlement)];
    const std::string style = townStyleOf(defs, home.faction);
    if (style.empty()) {
        return TownPlan();
    }
    // The world and the tile decide its size and its streets: it is the same town at every visit.
    const uint64_t seed = splitMix64(world.seed() ^ 0x7374796C65ULL ^ (static_cast<uint64_t>(home.tile) << 20));
    int largest = townTierFor(defs, style, seed);
    if (world.generator() == World::kHomeGenerator) {  // set by hand: as big as the map says
        const int top = townTiers(defs, style) - 1;
        largest = home.kind >= PlaceKind::Town ? top : home.kind == PlaceKind::Village ? std::min(1, top) : 0;
    }
    if (const Def* faction = defs.find("Factions", home.faction); faction != nullptr && (faction->has("hideouts") || faction->has("homes"))) {
        // Peoples with places of their own: the first is their one full town, the others are outposts.
        const std::vector<WorldSettlement>& all = world.settlements();
        const bool first = std::none_of(all.begin(), all.begin() + settlement, [&](const WorldSettlement& s) { return s.faction == home.faction; });
        const int top = townTiers(defs, style) - 1;
        largest = first ? top : std::min(largest, top - 1);
    }
    if (const Def* faction = defs.find("Factions", home.faction); faction != nullptr && faction->has("townTier")) {
        largest = std::clamp(static_cast<int>(faction->integer("townTier", 0)), 0, townTiers(defs, style) - 1);  // always this size
    }
    // Round the town on an island comes the rim, and the rock leans out under it.
    const int most = townInTheAir(defs, style) ? room * 4 / 5 : room;
    for (int tier = largest; tier >= 0; --tier) {
        const TownPlan plan = planTown(defs, style, tier, seed);
        if (plan.size > 0 && plan.size <= most) {
            return plan;
        }
    }
    return TownPlan();
}

TownPlan Sim::townPlanOf(int settlement) const {
    if (world_ == nullptr || defs_ == nullptr) {
        return TownPlan();
    }
    return townPlanFor(*world_, *defs_, settlement, std::min(map_.width(), map_.height()) - 2 * 8);  // cells kept free at the map's edge
}

CellPos Sim::islandCorner(int size) const {
    const SkyRock* island = map_.skyRocks().townIsland();
    if (island == nullptr || static_cast<float>(size) * 0.5f > island->plateauM + 0.5f) {
        return CellPos{-1, -1, 0};
    }
    return CellPos{static_cast<int>(std::lround(island->x)) - size / 2, static_cast<int>(std::lround(island->y)) - size / 2, Map::kSkyLevel};
}

std::string Sim::townLayoutOf(int settlement) const {
    if (world_ == nullptr || defs_ == nullptr || settlement < 0 ||
        settlement >= static_cast<int>(world_->settlements().size())) {
        return std::string();
    }
    const TownRules rules = TownRules::read(*defs_);
    static constexpr const char* kHilliness[] = {"Flat", "SmallHills", "LargeHills", "Mountainous", "Impassable"};
    const std::vector<WorldSettlement>& all = world_->settlements();
    const WorldSettlement& asked = all[static_cast<size_t>(settlement)];
    if (world_->generator() == World::kHomeGenerator) {  // the map itself says which are towns
        const Def* own = defs_->find("Factions", asked.faction);
        const auto it = own == nullptr ? rules.worldLayouts.end() : rules.worldLayouts.find(own->text("techLevel", "Industrial"));
        if (asked.kind < PlaceKind::Town || it == rules.worldLayouts.end() || it->second.empty() || !townStyleOf(*defs_, asked.faction).empty()) {
            return std::string();
        }
        return it->second[static_cast<size_t>(splitMix64(world_->seed() ^ 0x746F776E73ULL ^ (static_cast<uint64_t>(settlement) << 24)) % it->second.size())];
    }
    // The settlements that can be towns: a faction whose tech level has layouts, on ground flat enough.
    struct Pick {
        uint64_t order = 0;
        int index = 0;
    };
    std::vector<Pick> candidates;
    for (size_t i = 0; i < all.size(); ++i) {
        const Def* faction = defs_->find("Factions", all[i].faction);
        if (faction == nullptr || faction->flag("noReputation") || !townStyleOf(*defs_, all[i].faction).empty()) continue;  // it has towns of its own kind
        const auto layouts = rules.worldLayouts.find(faction->text("techLevel", "Industrial"));
        if (layouts == rules.worldLayouts.end() || layouts->second.empty()) continue;
        const WorldTile& tile = world_->tile(all[i].tile);
        const std::string hills = kHilliness[std::min<size_t>(static_cast<size_t>(tile.hilliness), 4)];
        if (!rules.worldHilliness.empty() &&
            std::find(rules.worldHilliness.begin(), rules.worldHilliness.end(), hills) == rules.worldHilliness.end()) {
            continue;
        }
        candidates.push_back(Pick{splitMix64(world_->seed() ^ 0x746F776E73ULL ^ (static_cast<uint64_t>(i) << 24)), static_cast<int>(i)});
    }
    std::sort(candidates.begin(), candidates.end(), [](const Pick& a, const Pick& b) {
        return a.order != b.order ? a.order < b.order : a.index < b.index;
    });
    const int span = rules.worldTownsMax - rules.worldTownsMin + 1;
    const int wanted = rules.worldTownsMin + static_cast<int>(splitMix64(world_->seed() ^ 0x636F756E74ULL) % static_cast<uint64_t>(span));
    // Hex-ish distance in tiles; east and west wrap.
    const auto apart = [&](int a, int b) {
        int dx = std::abs(world_->tileX(a) - world_->tileX(b));
        dx = std::min(dx, world_->width() - dx);
        const int dy = std::abs(world_->tileY(a) - world_->tileY(b));
        return std::max(dy, dx + dy / 2);
    };
    std::vector<int> chosen;
    for (const Pick& p : candidates) {
        if (static_cast<int>(chosen.size()) >= wanted) break;
        const int tile = all[static_cast<size_t>(p.index)].tile;
        if (std::any_of(chosen.begin(), chosen.end(),
                        [&](int other) { return apart(tile, all[static_cast<size_t>(other)].tile) < rules.worldMinApart; })) {
            continue;
        }
        chosen.push_back(p.index);
        if (p.index == settlement) {
            const Def* faction = defs_->find("Factions", all[static_cast<size_t>(p.index)].faction);
            const std::vector<std::string>& layouts = rules.worldLayouts.at(faction->text("techLevel", "Industrial"));
            return layouts[static_cast<size_t>(p.order % layouts.size())];
        }
    }
    return std::string();
}

}  // namespace colony
