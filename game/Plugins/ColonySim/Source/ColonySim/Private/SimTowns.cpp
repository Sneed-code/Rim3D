// Towns on a map (towns step 2 and the town people's wiring, docs/design/town-ai.md): Sim::stampTown lays a town layout
// out on the map and makes its people; Sim::stepTowns runs the town brain and walks the pawns to their plans.
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"

#include "ColonySim/Animals.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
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
CellRect simTownRect(const Town& t, const TownSite& s) { return CellRect{t.mapX + s.x, t.mapY + s.y, s.w, s.h, 0}; }

bool simTownIsBuilding(TownSiteKind kind) {
    return kind != TownSiteKind::Field && kind != TownSiteKind::Square && kind != TownSiteKind::Yard &&
           kind != TownSiteKind::Tower;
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

    const DefId wallStuff = defs_->idOf("Things", rules.wallStuff);
    const DefId furnitureStuff = defs_->idOf("Things", rules.furnitureStuff);
    // Builds a thing at once, as if its builders had brought everything and done the work.
    const auto build = [&](const std::string& defName, DefId stuff, CellPos cell, Rot4 rot = Rot4::North) -> Entity {
        const DefId def = defs_->idOf("Things", defName);
        if (!def.valid() || !construction_->buildable(def)) {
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
    for (int y = origin.y - 1; y <= origin.y + sizeY; ++y) {
        for (int x = origin.x - 1; x <= origin.x + sizeX; ++x) {
            plants_->remove(CellPos{x, y, 0});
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
                            floors_->set(CellPos{origin.x + lx, origin.y + ly, 0}, floor);
                        }
                    }
                }
            }
        }
    }
    const DefId squareFloor = floorOf(rules.squareFloor);

    // ---- The town wall, open at the gatehouse -------------------------------------------------------------------------
    std::vector<CellRect> gates;
    std::string gatePlot;
    if (const auto wall = layout.find("wall"); wall != layout.end() && wall->is_object()) {
        if (const auto g = wall->find("gates"); g != wall->end() && g->is_array() && !g->empty() && (*g)[0].is_object()) {
            gatePlot = simTownText((*g)[0], "plot");
        }
        for (const TownSite& s : spec.sites) {
            if (s.plot == gatePlot) {
                gates.push_back(CellRect{origin.x + s.x, origin.y + s.y, s.w, s.h, 0});
            }
        }
        for (int i = 0; i < sizeX; ++i) {
            for (const CellPos c : {CellPos{origin.x + i, origin.y, 0}, CellPos{origin.x + i, origin.y + sizeY - 1, 0}}) {
                if (std::none_of(gates.begin(), gates.end(), [&](const CellRect& r) { return r.contains(c); })) {
                    build("Wall", wallStuff, c);
                }
            }
        }
        for (int i = 1; i < sizeY - 1; ++i) {
            for (const CellPos c : {CellPos{origin.x, origin.y + i, 0}, CellPos{origin.x + sizeX - 1, origin.y + i, 0}}) {
                if (std::none_of(gates.begin(), gates.end(), [&](const CellRect& r) { return r.contains(c); })) {
                    build("Wall", wallStuff, c);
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
        const CellRect r{cell.x, cell.y, sx, sy, 0};
        if (r.minX < inside.minX || r.minY < inside.minY || r.minX + sx > inside.minX + inside.sizeX ||
            r.minY + sy > inside.minY + inside.sizeY) {
            return false;
        }
        for (int y = r.minY; y < r.minY + sy; ++y) {
            for (int x = r.minX; x < r.minX + sx; ++x) {
                const CellPos c{x, y, 0};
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
                const CellPos c{x, y, 0};
                if (fits(defName, c, inside, keep) && build(defName, furnitureStuff, c) != kNoEntity) {
                    return true;
                }
            }
        }
        return false;
    };
    for (const TownSite& s : spec.sites) {
        const CellRect r{origin.x + s.x, origin.y + s.y, s.w, s.h, 0};
        if (s.kind == TownSiteKind::Field) {
            const DefId plant = defs_->idOf("Things", s.plant);
            for (int y = 0; y < s.h && plant.valid(); ++y) {
                // Rows sown a few days apart, as the brain's plantings.
                const float growth = static_cast<float>((s.h - 1 - y) % 8) / 7.0f;
                for (int x = 0; x < s.w; ++x) {
                    plants_->place(CellPos{r.minX + x, r.minY + y, 0}, plant, growth);
                }
            }
            continue;
        }
        if (s.kind == TownSiteKind::Square && squareFloor.valid() && s.plot == "square") {
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    floors_->set(CellPos{x, y, 0}, squareFloor);
                }
            }
            continue;
        }
        if (!simTownIsBuilding(s.kind) || s.w < 4 || s.h < 4) {
            continue;
        }
        // The front door in the middle of the facing side (the gatehouse has one at the back too, into the town).
        std::vector<CellPos> doors;
        const auto doorOn = [&](char side) {
            switch (side) {
                case 'S': doors.push_back(CellPos{r.minX + r.sizeX / 2, r.minY, 0}); break;
                case 'N': doors.push_back(CellPos{r.minX + r.sizeX / 2, r.minY + r.sizeY - 1, 0}); break;
                case 'W': doors.push_back(CellPos{r.minX, r.minY + r.sizeY / 2, 0}); break;
                default: doors.push_back(CellPos{r.minX + r.sizeX - 1, r.minY + r.sizeY / 2, 0}); break;
            }
        };
        doorOn(s.facing.empty() ? 'S' : s.facing[0]);
        if (s.plot == gatePlot) {
            doorOn(s.facing == "N" ? 'S' : 'N');
        }
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, 0};
                const bool edge = x == r.minX || y == r.minY || x == r.minX + r.sizeX - 1 || y == r.minY + r.sizeY - 1;
                if (!edge || map_.buildingAt(c) != kNoEntity) continue;
                const bool door = std::any_of(doors.begin(), doors.end(), [&](const CellPos& d) { return d.x == x && d.y == y; });
                build(door ? "Door" : "Wall", wallStuff, c);
            }
        }
        const CellRect inside{r.minX + 1, r.minY + 1, r.sizeX - 2, r.sizeY - 2, 0};
        std::vector<CellPos> keep;
        for (const CellPos& d : doors) {
            // The cells just inside each door stay free.
            for (const CellPos c : {CellPos{d.x + 1, d.y, 0}, CellPos{d.x - 1, d.y, 0}, CellPos{d.x, d.y + 1, 0}, CellPos{d.x, d.y - 1, 0}}) {
                if (inside.contains(c)) keep.push_back(c);
            }
        }
        // Beds in rows two cells apart, so there is a walkway between.
        int bedsLeft = 0;
        if (auto p = rules.presets.find(s.preset); p != rules.presets.end()) {
            bedsLeft = p->second.beds;
        }
        for (int y = inside.minY; y < inside.minY + inside.sizeY && bedsLeft > 0; y += 3) {
            for (int x = inside.minX; x < inside.minX + inside.sizeX && bedsLeft > 0; x += 2) {
                const CellPos c{x, y, 0};
                if (fits("Bed", c, inside, keep) && build("Bed", furnitureStuff, c) != kNoEntity) {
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

    // ---- The brain's town ---------------------------------------------------------------------------------------------
    townId = towns_->addTown(spec, time_.seconds);
    Town& town = *towns_->town(townId);
    town.onMap = true;
    town.mapX = origin.x;
    town.mapY = origin.y;
    for (const Entity e : built) {
        reg.emplace_or_replace<TownOwned>(e, TownOwned{townId});
        towns_->claim(townId, simTownBits(e));
    }
    for (TownResident& r : town.residents) {
        r.background = true;  // the brain works out their economy; the pawns walk the plan
    }

    // ---- Its people ---------------------------------------------------------------------------------------------------
    CellPos middle{origin.x + sizeX / 2, origin.y + sizeY / 2, 0};
    for (const TownSite& s : town.sites) {
        if (s.kind == TownSiteKind::Square) {
            middle = CellPos{origin.x + s.x + s.w / 2, origin.y + s.y + s.h / 2, 0};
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
    rooms_->roofAllNow();  // the town comes built: its rooms are roofed, not left for colonists to roof
    towns_->setLive(townId, true, time_.seconds);
    return true;
}

void Sim::stepTowns() {
    if (!towns_) {
        return;
    }
    entt::registry& reg = things_->registry();
    const TownRules& rules = towns_->rules();
    const int64_t now = time_.seconds;
    const bool check = now % rules.hostileCheckSeconds == 0;

    for (const Town& tc : towns_->towns()) {
        if (!tc.onMap || tc.ruined || !check) continue;
        const uint32_t id = tc.id;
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
        // The colony turned the faction hostile (a resident killed, goodwill gone): the town fights it (T6).
        if (!t.hostile && trade_->hostile(t.faction)) {
            towns_->reportAttackByColony(id);
        }
        // Hostiles inside the town, or just outside its wall (T6).
        const FactionId own = raids_->factionId(t.faction);
        int sizeX = 0, sizeY = 0;
        for (const TownSite& s : t.sites) {
            sizeX = std::max(sizeX, s.x + s.w);
            sizeY = std::max(sizeY, s.y + s.h);
        }
        const CellRect near{t.mapX - 15, t.mapY - 15, sizeX + 30, sizeY + 30, 0};
        int seen = 0;
        for (const auto [e, side, pos] : reg.view<const Faction, const Position>().each()) {
            if (side.id == own || (side.id == kPlayerFaction && !t.hostile)) continue;
            if (reg.any_of<Visitor, Prisoner, Animal>(e)) continue;
            const Health* h = reg.try_get<Health>(e);
            if (h != nullptr && h->incapacitated()) continue;
            if (near.contains(CellPos{static_cast<int>(pos.x), static_cast<int>(pos.y), 0})) ++seen;
        }
        towns_->reportHostiles(id, seen);
    }

    towns_->advance(now);

    // Newcomers get a pawn (T8).
    for (const TownEvent& e : towns_->takeEvents()) {
        Town* t = towns_->town(e.town);
        if (t == nullptr || !t->onMap || e.kind != TownEventKind::ResidentArrived || t->visit == 0) continue;
        TownResident* r = t->resident(e.resident);
        if (r == nullptr) continue;
        r->background = true;
        CellPos at{t->mapX + 1, t->mapY + 1, 0};
        for (const TownSite& s : t->sites) {
            if (s.kind == TownSiteKind::Gate) {
                at = CellPos{t->mapX + s.x + s.w / 2, t->mapY + s.y + s.h + 1, 0};
            }
        }
        std::string why;
        const Entity pawn = trade_->addSettlementMember(t->visit, r->role == TownRole::Guard, at, why);
        if (pawn != kNoEntity) {
            r->pawn = simTownBits(pawn);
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
                std::vector<TradeLine> lines;
                t.offered.clear();
                for (const TownOffer& o : towns_->offers(t.id)) {
                    lines.push_back(TradeLine{o.thing, o.count});
                    t.offered[o.thing] = o.count;
                }
                t.offeredSilver = t.count("Silver");
                trade_->setVisitStock(t.visit, std::move(lines), t.offeredSilver);
            }
        }
        // Hand each pawn its plan when the plan changes: where to go, and on alarm the guards fight (T6).
        const bool alarm = t.alarm == TownAlarm::Alarm;
        for (TownResident& r : t.residents) {
            if (!r.alive || r.pawn == 0) continue;
            if (r.now.activity == r.shownActivity && r.now.site == r.shownSite) continue;
            const Entity e = simTownEntity(r.pawn);
            Fighter* f = reg.valid(e) ? reg.try_get<Fighter>(e) : nullptr;
            if (f == nullptr || !things_->spawned(e)) continue;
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
                        const CellPos bc{static_cast<int>(pos.x), static_cast<int>(pos.y), 0};
                        if (!hr.contains(bc) || !reg.all_of<TownOwned>(b)) continue;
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
                    const CellPos c{sr.minX + inset + i % w, sr.minY + inset + i / w, 0};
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
    }
}

}  // namespace colony
