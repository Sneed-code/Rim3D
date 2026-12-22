// The skyhull on the ground (docs/design/skyhull.md): its deck, what a lift engine holds together, why it can't take off,
// and where it could come down. The flight is SkyhullFlights.cpp.
#include "ColonySim/Skyhull.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony {

namespace {

SkyhullPart skyhullPartFromName(const std::string& name) {
    if (name == "Engine") return SkyhullPart::Engine;
    if (name == "Console") return SkyhullPart::Console;
    if (name == "Thruster") return SkyhullPart::Thruster;
    if (name == "Extender") return SkyhullPart::Extender;
    if (name == "Jammer") return SkyhullPart::Jammer;
    if (name == "Anchor") return SkyhullPart::Anchor;
    return SkyhullPart::None;
}

// RimWorld's curve of launch quality over piloting ability: nothing at 10%, `mid` at 100%, `best` at 250%.
float skyhullPilotQuality(float ability, float mid, float best) {
    if (ability <= 0.1f) {
        return 0.0f;
    }
    if (ability <= 1.0f) {
        return mid * (ability - 0.1f) / 0.9f;
    }
    return mid + (best - mid) * std::min(1.0f, (ability - 1.0f) / 1.5f);
}

}  // namespace

const char* skyhullStageName(SkyhullStage stage) {
    switch (stage) {
        case SkyhullStage::Boarding: return "Boarding";
        case SkyhullStage::Spooling: return "Spooling";
        case SkyhullStage::Cruising: return "Cruising";
        case SkyhullStage::Hovering: return "Hovering";
        case SkyhullStage::Descending: return "Descending";
        case SkyhullStage::Gone: return "Gone";
    }
    return "?";
}

bool SkyhullReport::hasCell(int index) const { return std::binary_search(cells.begin(), cells.end(), index); }

SkyhullRules SkyhullRules::read(const DefDatabase& defs) {
    SkyhullRules r;
    const Def* d = defs.find("Rules", "SkyhullRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* field, float fallback) { return static_cast<float>(d->number(field, fallback)); };
    const auto whole = [&](const char* field, int fallback) { return static_cast<int>(d->integer(field, fallback)); };
    r.deckFloor = d->text("deckFloor", r.deckFloor);
    r.fuelItem = d->text("fuelItem", r.fuelItem);
    r.cellsBase = std::max(1, whole("cellsBase", r.cellsBase));
    r.cellsPerExtender = std::max(0, whole("cellsPerExtender", r.cellsPerExtender));
    r.extendersMax = std::max(0, whole("extendersMax", r.extendersMax));
    r.engineRadius = num("engineRadius", r.engineRadius);
    r.extenderRadius = num("extenderRadius", r.extenderRadius);
    r.fuelPerTile = std::max(0.0f, num("fuelPerTile", r.fuelPerTile));
    r.fuelMin = std::max(0.0f, num("fuelMin", r.fuelMin));
    r.exhaustCells = std::max(0, whole("exhaustCells", r.exhaustCells));
    r.thrusterWorksAbove = num("thrusterWorksAbove", r.thrusterWorksAbove);
    r.boardSeconds = std::max(1, whole("boardSeconds", r.boardSeconds));
    r.spoolSeconds = std::max(1, whole("spoolSeconds", r.spoolSeconds));
    r.climbSeconds = std::max(1, whole("climbSeconds", r.climbSeconds));
    r.secondsPerTile = std::max(0.0, d->number("secondsPerTile", r.secondsPerTile));
    r.hoverSeconds = std::max(1, whole("hoverSeconds", r.hoverSeconds));
    r.descendSeconds = std::max(1, whole("descendSeconds", r.descendSeconds));
    r.cooldownDays = std::max(0.0, d->number("cooldownDays", r.cooldownDays));
    r.cooldownDaysBest = std::max(0.0, d->number("cooldownDaysBest", r.cooldownDaysBest));
    r.mishapChance = num("mishapChance", r.mishapChance);
    r.scorchCells = num("scorchCells", r.scorchCells);
    r.maxSlopeM = num("maxSlopeM", r.maxSlopeM);
    r.pilotShare = num("pilotShare", r.pilotShare);
    r.pilotShareBest = num("pilotShareBest", r.pilotShareBest);
    r.crewShare = num("crewShare", r.crewShare);
    r.crewMax = std::max(0, whole("crewMax", r.crewMax));
    return r;
}

SkyhullSystem::SkyhullSystem(Map& map, Things& things, Floors& floors, HealthSystem& health, AircraftSystem& aircraft,
                             const DefDatabase& defs, const GameTime& time)
    : map_(map), things_(things), floors_(floors), health_(health), aircraft_(aircraft), defs_(defs), time_(time) {
    rules_ = SkyhullRules::read(defs);
    deckDef_ = defs.idOf("Terrain", rules_.deckFloor);
    fuelDef_ = defs.idOf("Things", rules_.fuelItem);
    parts_.assign(defs.size(), PartNumbers{});
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        if (!d.has("skyhull")) {
            continue;
        }
        PartNumbers& p = parts_[id.value];
        p.part = skyhullPartFromName(d.text("skyhull.part"));
        p.range = static_cast<int>(d.integer("skyhull.range"));
        p.max = static_cast<int>(d.integer("skyhull.max"));
        p.quality = static_cast<float>(d.number("skyhull.quality"));
    }
}

SkyhullPart SkyhullSystem::partOf(DefId def) const {
    return def.valid() && def.value < parts_.size() ? parts_[def.value].part : SkyhullPart::None;
}

bool SkyhullSystem::finished(Entity building) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(building) && reg.all_of<Thing, Footprint, Position>(building) && !reg.all_of<ConstructionSite>(building);
}

SkyhullPart SkyhullSystem::partOf(Entity building) const {
    return finished(building) ? partOf(things_.registry().get<Thing>(building).def) : SkyhullPart::None;
}

bool SkyhullSystem::any() const { return !hulls().empty(); }

// ---- Deck ---------------------------------------------------------------------------------------

void SkyhullSystem::step() {
    if (floors_.changes() == floorsSeen_ || !deckDef_.valid()) {
        return;
    }
    for (const auto& [cell, def] : floors_.all()) {
        if (def == deckDef_) {
            deck_[cell] = 0;
        } else if (const auto it = deck_.find(cell); it != deck_.end()) {
            it->second = 1;
        }
    }
    std::vector<int> bare;
    for (auto it = deck_.begin(); it != deck_.end();) {
        if (floors_.all().count(it->first) != 0) {
            ++it;
        } else if (it->second != 0) {
            it->second = 0;  // what lay on it was taken up: the deck shows again
            bare.push_back(it->first);
            ++it;
        } else {
            it = deck_.erase(it);
        }
    }
    for (const int cell : bare) {
        floors_.set(map_.cellAt(cell), deckDef_);
    }
    floorsSeen_ = floors_.changes();
    touch();
}

bool SkyhullSystem::deckAt(CellPos c) const { return map_.onGround(c) && deck_.count(map_.index(c)) != 0; }

void SkyhullSystem::putDeck(const std::vector<std::pair<int, uint8_t>>& cells) {
    for (const auto& [cell, covered] : cells) {
        deck_[cell] = covered;
    }
    floorsSeen_ = ~uint64_t{0};
    touch();
}

void SkyhullSystem::takeDeck(const std::vector<int>& cells) {
    for (const int cell : cells) {
        deck_.erase(cell);
    }
    touch();
}

// ---- Turning it ---------------------------------------------------------------------------------

CellPos HullPlacement::cell(CellPos c) const {
    int x = c.x - fromX;
    int y = c.y - fromY;
    int high = sizeY;
    int wide = sizeX;
    for (int turn = 0; turn < turns; ++turn) {
        const int nx = high - 1 - y;
        y = x;
        x = nx;
        std::swap(high, wide);
    }
    return CellPos{toX + x, toY + y, c.level};
}

CellRect HullPlacement::rect(const CellRect& r) const {
    const CellPos a = cell(CellPos{r.minX, r.minY, r.level});
    const CellPos b = cell(CellPos{r.minX + r.sizeX - 1, r.minY + r.sizeY - 1, r.level});
    return CellRect{std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x) + 1, std::abs(a.y - b.y) + 1, r.level};
}

void HullPlacement::point(float& x, float& y) const {
    float lx = x - static_cast<float>(fromX);
    float ly = y - static_cast<float>(fromY);
    int high = sizeY;
    int wide = sizeX;
    for (int turn = 0; turn < turns; ++turn) {
        const float nx = static_cast<float>(high) - ly;
        ly = lx;
        lx = nx;
        std::swap(high, wide);
    }
    x = static_cast<float>(toX) + lx;
    y = static_cast<float>(toY) + ly;
}

void HullPlacement::way(float& x, float& y) const {
    for (int turn = 0; turn < turns; ++turn) {
        const float nx = -y;
        y = x;
        x = nx;
    }
}

Rot4 HullPlacement::facing(Rot4 rot, bool byFront) const {
    return static_cast<Rot4>((static_cast<int>(rot) + (byFront ? 4 - turns : turns)) % 4);
}

bool hullTurnsByFront(const Def& def) {
    return def.flag("interactionCell") || def.has("building.climb") || def.has("building.pitchedRoof") || def.flag("heatPusher.inWall") ||
           def.has("building.companion") || def.has("building.companionOf");
}

// ---- The hull -----------------------------------------------------------------------------------

std::vector<CellPos> SkyhullSystem::exhaustCells(Entity thruster) const {
    std::vector<CellPos> out;
    const Footprint* f = things_.registry().valid(thruster) ? things_.registry().try_get<Footprint>(thruster) : nullptr;
    if (f == nullptr) {
        return out;
    }
    const CellRect rect = f->rect();
    for (int back = 1; back <= rules_.exhaustCells; ++back) {
        for (int x = 0; x < f->sizeX; ++x) {
            out.push_back(footprintCell(rect, f->sizeX, f->sizeY, f->rotation, x, -back));  // the nozzle is at the back (-y)
        }
    }
    return out;
}

SkyhullReport SkyhullSystem::inspect(Entity engine) const {
    SkyhullReport out;
    if (partOf(engine) != SkyhullPart::Engine) {
        return out;
    }
    const entt::registry& reg = things_.registry();
    out.engine = engine;
    out.readyAt = readyAt(engine);
    const auto deckIndex = [&](int x, int y) {
        const CellPos c{x, y, 0};
        return map_.inBounds(c) && deck_.count(map_.index(c)) != 0 ? map_.index(c) : -1;
    };
    // Every deck cell joined to the engine's own, nearest first (a flood fill), then what the field reaches of it.
    const CellRect at = reg.get<Footprint>(engine).rect();
    std::vector<int> joined;
    std::vector<uint8_t> seen(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), 0);
    const auto visit = [&](int x, int y) {
        const int i = deckIndex(x, y);
        if (i >= 0 && seen[static_cast<size_t>(i)] == 0) {
            seen[static_cast<size_t>(i)] = 1;
            joined.push_back(i);
        }
    };
    for (int y = at.minY; y < at.minY + at.sizeY; ++y) {
        for (int x = at.minX; x < at.minX + at.sizeX; ++x) {
            visit(x, y);
        }
    }
    const bool engineOnDeck = at.level == 0 && joined.size() == static_cast<size_t>(at.sizeX * at.sizeY);
    for (size_t k = 0; k < joined.size(); ++k) {
        const CellPos c = map_.cellAt(joined[k]);
        visit(c.x + 1, c.y);
        visit(c.x - 1, c.y);
        visit(c.x, c.y + 1);
        visit(c.x, c.y - 1);
    }
    struct Field {
        float x;
        float y;
        float r2;
    };
    const auto fieldOf = [&](Entity e, float radius) {
        const Position& p = reg.get<Position>(e);
        return Field{p.x, p.y, radius * radius};
    };
    std::vector<Field> fields{fieldOf(engine, rules_.engineRadius)};
    // Extenders count once they stand inside the field themselves, so a chain of them reaches further and further.
    std::vector<Entity> extenders;
    for (const int i : joined) {
        const Entity b = map_.buildingAt(map_.cellAt(i));
        if (b != kNoEntity && partOf(b) == SkyhullPart::Extender) {
            extenders.push_back(b);
        }
    }
    std::sort(extenders.begin(), extenders.end());
    extenders.erase(std::unique(extenders.begin(), extenders.end()), extenders.end());
    const auto reached = [&](float x, float y) {
        return std::any_of(fields.begin(), fields.end(), [&](const Field& f) { return (x - f.x) * (x - f.x) + (y - f.y) * (y - f.y) <= f.r2; });
    };
    for (bool grew = true; grew && out.extenders < rules_.extendersMax;) {
        grew = false;
        for (size_t k = 0; k < extenders.size() && out.extenders < rules_.extendersMax; ++k) {
            const Entity e = extenders[k];
            if (e != kNoEntity && reached(reg.get<Position>(e).x, reg.get<Position>(e).y)) {
                fields.push_back(fieldOf(e, rules_.extenderRadius));
                ++out.extenders;
                extenders[k] = kNoEntity;
                grew = true;
            }
        }
    }
    out.limit = rules_.cellsBase + rules_.cellsPerExtender * out.extenders;
    // The field's cells, still in flood order from the engine, so the far ends are what a hull over its limit loses. A
    // cell counts only joined to the engine through cells that count.
    std::vector<uint8_t> held(seen.size(), 0);
    for (const int i : joined) {
        const CellPos c = map_.cellAt(i);
        const bool first = at.contains(c);
        const auto heldAt = [&](int x, int y) { return map_.inBounds(CellPos{x, y, 0}) && held[static_cast<size_t>(map_.index(CellPos{x, y, 0}))] != 0; };
        const bool beside = heldAt(c.x + 1, c.y) || heldAt(c.x - 1, c.y) || heldAt(c.x, c.y + 1) || heldAt(c.x, c.y - 1);
        if (static_cast<int>(out.cells.size()) < out.limit && (first || beside) &&
            reached(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f)) {
            held[static_cast<size_t>(i)] = 1;
            out.cells.push_back(i);
        } else {
            ++out.leftOut;
        }
    }
    std::sort(out.cells.begin(), out.cells.end());

    // What stands on it, on every level.
    std::vector<Entity> buildings;
    std::vector<Entity> sticksOut;
    for (const int i : out.cells) {
        for (int level = 0; level < Map::kLevels; ++level) {
            const CellPos c = map_.cellAt(i, level);
            const Entity b = map_.buildingAt(c);
            if (b != kNoEntity && finished(b)) {
                buildings.push_back(b);
            }
        }
    }
    std::sort(buildings.begin(), buildings.end());
    buildings.erase(std::unique(buildings.begin(), buildings.end()), buildings.end());
    out.buildings = static_cast<int>(buildings.size());
    const FuelSpec none;
    std::map<uint32_t, int> pushing;  // thrusters by def: each kind has its own most
    bool consoleAny = false;
    for (const Entity b : buildings) {
        const Footprint& f = reg.get<Footprint>(b);
        const DefId def = reg.get<Thing>(b).def;
        const CellRect rect = f.rect();
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, 0};
                if (held[static_cast<size_t>(map_.index(c))] == 0 && (sticksOut.empty() || sticksOut.back() != b)) {
                    sticksOut.push_back(b);
                }
            }
        }
        switch (partOf(def)) {
            case SkyhullPart::Console:
                out.consoles.push_back(b);
                consoleAny = true;
                break;
            case SkyhullPart::Jammer: out.jammer = true; break;
            case SkyhullPart::Thruster: {
                const HitPoints* hp = reg.try_get<HitPoints>(b);
                bool works = hp == nullptr || static_cast<float>(hp->current) >= rules_.thrusterWorksAbove * static_cast<float>(hp->max);
                for (const CellPos& c : exhaustCells(b)) {
                    if (map_.inBounds(c) && (deck_.count(map_.index(c)) != 0 || map_.passage(c) == Passage::Blocked)) {
                        works = false;
                    }
                }
                if (!works) {
                    out.blockedThrusters.push_back(b);
                    break;
                }
                out.thrusters.push_back(b);
                if (++pushing[def.value] <= parts_[def.value].max) {
                    out.thrustRange += parts_[def.value].range;
                }
                break;
            }
            default: break;
        }
        if (const Fuel* fuel = reg.try_get<Fuel>(b)) {
            const FuelSpec spec = readFuelSpec(defs_, defs_.get(def));
            if (defs_.get(def).has("tank") && spec.item == fuelDef_) {
                out.tanks.push_back(b);
                out.fuel += fuel->amount;
                out.fuelCapacity += spec.capacity;
            }
        }
    }
    // Who is on it, and which of the colony's people here are not.
    bool enemies = false;
    for (const auto [e, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
        (void)thing;
        if (health.dead) {
            continue;
        }
        const CellPos ground{static_cast<int>(std::floor(pos.x)), static_cast<int>(std::floor(pos.y)), 0};
        const bool on = map_.inBounds(ground) && held[static_cast<size_t>(map_.index(ground))] != 0;
        const Faction* side = reg.try_get<Faction>(e);
        const bool ours = !reg.any_of<Prisoner, Visitor>(e) && (side == nullptr || side->id == kPlayerFaction);
        if (reg.all_of<Colonist>(e) && ours) {
            (on ? out.aboard : out.ashore).push_back(e);
        } else if (on) {
            const Animal* animal = reg.try_get<Animal>(e);
            const bool foe = !health.downed && ((side != nullptr && side->id != kPlayerFaction && reg.all_of<Fighter>(e) && !reg.all_of<Prisoner>(e)) ||
                                                (animal != nullptr && animal->wild && animal->temper != AnimalTemper::Calm));
            enemies = enemies || foe;
            if (reg.all_of<Prisoner>(e) || (animal != nullptr ? !animal->wild : ours)) {
                ++out.others;
            }
        }
    }
    std::sort(out.aboard.begin(), out.aboard.end());
    std::sort(out.ashore.begin(), out.ashore.end());
    for (const auto [e, thing, foot] : reg.view<const Thing, const Footprint>().each()) {
        (void)foot;
        if (partOf(thing.def) == SkyhullPart::Anchor && finished(e)) {
            out.anchored = true;
        }
    }
    out.range = std::min(out.thrustRange, rules_.fuelPerTile > 0.0f ? static_cast<int>(out.fuel / rules_.fuelPerTile) : out.thrustRange);

    // ---- Why not --------------------------------------------------------------------------------
    const auto labelOf = [&](Entity e) { return defs_.get(reg.get<Thing>(e).def).label(); };
    if (!engineOnDeck) {
        out.problems.push_back("the lift engine has to stand on lift deck");
    }
    if (!consoleAny) {
        out.problems.push_back("there is no pilot console on the deck");
    }
    if (out.thrustRange <= 0) {
        out.problems.push_back(out.blockedThrusters.empty() ? "there are no thrusters on the deck"
                                                            : "no thruster can push: clear the " + std::to_string(rules_.exhaustCells) +
                                                                  " cells behind each one, and repair broken ones");
    }
    if (out.tanks.empty()) {
        out.problems.push_back("there is no chemfuel tank on the deck");
    } else if (out.fuel < rules_.fuelMin) {
        out.problems.push_back("the tanks need at least " + std::to_string(static_cast<int>(std::ceil(rules_.fuelMin))) + " chemfuel (they hold " +
                               std::to_string(static_cast<int>(out.fuel)) + ")");
    }
    if (time_.seconds < out.readyAt) {
        const double hours = static_cast<double>(out.readyAt - time_.seconds) / static_cast<double>(kSecondsPerHour);
        out.problems.push_back("the lift engine is cooling down: " + std::to_string(static_cast<int>(std::ceil(hours))) + " hours left");
    }
    if (!sticksOut.empty()) {
        out.problems.push_back("the " + labelOf(sticksOut.front()) + " stands half off the deck" +
                               (sticksOut.size() > 1 ? " (and " + std::to_string(sticksOut.size() - 1) + " more things)" : std::string()));
    }
    if (enemies) {
        out.problems.push_back("there are enemies on the deck");
    }
    for (const Aircraft& a : aircraft_.all()) {
        const CellPos c{static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)), 0};
        if (map_.inBounds(c) && held[static_cast<size_t>(map_.index(c))] != 0 && a.rider != kNoEntity) {
            out.problems.push_back("someone sits in the " + defs_.get(a.def).label() + " on the deck");
        }
    }
    return out;
}

const std::vector<SkyhullReport>& SkyhullSystem::hulls() const {
    // Things move and burn: worked out again each second (30 steps), and at once when something was built or taken down.
    const uint64_t stamp = (static_cast<uint64_t>(time_.steps / 30) << 32) ^ map_.buildingChanges() ^ (floors_.changes() << 20);
    if (stamp == stamp_) {
        return hulls_;
    }
    stamp_ = stamp;
    hulls_.clear();
    std::vector<Entity> engines;
    for (const auto [e, thing, foot] : things_.registry().view<const Thing, const Footprint>().each()) {
        (void)foot;
        if (partOf(thing.def) == SkyhullPart::Engine && finished(e)) {
            engines.push_back(e);
        }
    }
    std::sort(engines.begin(), engines.end());
    for (const Entity e : engines) {
        hulls_.push_back(inspect(e));
    }
    return hulls_;
}

const SkyhullReport* SkyhullSystem::hullOf(Entity building) const {
    if (!finished(building)) {
        return nullptr;
    }
    const std::vector<SkyhullReport>& all = hulls();
    for (const SkyhullReport& h : all) {
        if (h.engine == building) {
            return &h;
        }
    }
    const CellPos at = things_.registry().get<Footprint>(building).origin;
    for (const SkyhullReport& h : all) {
        if (map_.inBounds(at) && h.hasCell(map_.index(CellPos{at.x, at.y, 0}))) {
            return &h;
        }
    }
    return nullptr;
}

// ---- Pilots -------------------------------------------------------------------------------------

namespace {
int skyhullPilotLevel(const entt::registry& reg, Entity pawn) {
    const Colonist* c = reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    const SkillRecord* skill = c != nullptr ? c->skill("Intellectual") : nullptr;
    return skill != nullptr && !skill->disabled ? skill->level : 0;
}
}  // namespace

Entity SkyhullSystem::bestPilot(const SkyhullReport& hull) const {
    const entt::registry& reg = things_.registry();
    Entity best = kNoEntity;
    int bestLevel = -1;
    for (const Entity pawn : hull.aboard) {
        if (!things_.spawned(pawn) || health_.incapacitated(pawn) || reg.all_of<Slave>(pawn) || aircraft_.ridden(pawn) != nullptr) {
            continue;
        }
        const int level = skyhullPilotLevel(reg, pawn);
        if (level > bestLevel) {
            best = pawn;
            bestLevel = level;
        }
    }
    return best;
}

float SkyhullSystem::launchQuality(const SkyhullReport& hull, Entity pilot) const {
    const entt::registry& reg = things_.registry();
    float q = rules_.crewShare * static_cast<float>(std::min<int>(rules_.crewMax, static_cast<int>(hull.aboard.size())));
    std::map<uint32_t, int> counted;
    for (const Entity t : hull.thrusters) {
        const DefId def = reg.valid(t) ? reg.get<Thing>(t).def : DefId{};
        if (def.valid() && ++counted[def.value] <= parts_[def.value].max) {
            q += parts_[def.value].quality;
        }
    }
    // Piloting: RimWorld's ability stands on Intellectual; ours is a tenth of it a level.
    q += skyhullPilotQuality(static_cast<float>(skyhullPilotLevel(reg, pilot)) * 0.1f, rules_.pilotShare, rules_.pilotShareBest);
    int second = 0;
    for (const Entity pawn : hull.aboard) {
        if (pawn != pilot && !health_.incapacitated(pawn)) {
            second = std::max(second, skyhullPilotLevel(reg, pawn));
        }
    }
    q += skyhullPilotQuality(static_cast<float>(second) * 0.1f, rules_.pilotShare * 0.5f, rules_.pilotShareBest * 0.5f);
    return std::clamp(q, 0.0f, 1.0f);
}

// ---- Landing ------------------------------------------------------------------------------------

bool SkyhullSystem::landable(CellPos c, std::string* why) const {
    const auto no = [&](const char* text) {
        if (why != nullptr) {
            *why = text;
        }
        return false;
    };
    if (!map_.inBounds(c)) {
        return no("the hull would hang over the edge of the map");
    }
    const Terrain t = map_.terrain(c);
    if (t != Terrain::Sand && t != Terrain::Soil && t != Terrain::RoughStone && t != Terrain::Mud) {
        return no(t == Terrain::Rock ? "there is rock in the way" : "there is water in the way");
    }
    if (map_.buildingAt(c) != kNoEntity) {
        return no("there is a building in the way");
    }
    if (map_.roof(c) != Roof::None || map_.floorAbove(c)) {
        return no("there is a roof in the way");
    }
    if (map_.geyser(c)) {
        return no("there is a steam geyser in the way");
    }
    if (deck_.count(map_.index(c)) != 0) {
        return no("another hull's deck is in the way");
    }
    return true;
}

bool SkyhullSystem::canLand(const std::vector<CellPos>& cells, int x, int y, std::string* why) const {
    float low = std::numeric_limits<float>::max();
    float high = std::numeric_limits<float>::lowest();
    for (const CellPos& rel : cells) {
        const CellPos c{x + rel.x, y + rel.y, 0};
        if (!landable(c, why)) {
            return false;
        }
        low = std::min(low, map_.groundHeight(c));
        high = std::max(high, map_.groundHeight(c));
    }
    if (high - low > rules_.maxSlopeM) {
        if (why != nullptr) {
            *why = "the ground is too steep";
        }
        return false;
    }
    return !cells.empty();
}

bool SkyhullSystem::findLanding(const std::vector<CellPos>& cells, int x, int y, CellPos& out) const {
    if (cells.empty()) {
        return false;
    }
    int sizeX = 0;
    int sizeY = 0;
    for (const CellPos& c : cells) {
        sizeX = std::max(sizeX, c.x + 1);
        sizeY = std::max(sizeY, c.y + 1);
    }
    const int w = map_.width();
    const int h = map_.height();
    // Which cells are no good, once: trying the hull at many places then costs little.
    std::vector<uint8_t> bad(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    for (size_t i = 0; i < bad.size(); ++i) {
        bad[i] = landable(map_.cellAt(static_cast<int>(i)), nullptr) ? 0 : 1;
    }
    std::vector<std::pair<int64_t, CellPos>> places;
    constexpr int kStride = 2;
    for (int py = 1; py + sizeY < h; py += kStride) {
        for (int px = 1; px + sizeX < w; px += kStride) {
            const int64_t dx = px - x;
            const int64_t dy = py - y;
            places.emplace_back(dx * dx + dy * dy, CellPos{px, py, 0});
        }
    }
    std::sort(places.begin(), places.end(), [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : (a.second.y != b.second.y ? a.second.y < b.second.y : a.second.x < b.second.x);
    });
    if (canLand(cells, x, y)) {
        out = CellPos{x, y, 0};
        return true;
    }
    for (const auto& [d2, p] : places) {
        (void)d2;
        bool clear = true;
        for (const CellPos& rel : cells) {
            if (bad[static_cast<size_t>(p.y + rel.y) * static_cast<size_t>(w) + static_cast<size_t>(p.x + rel.x)] != 0) {
                clear = false;
                break;
            }
        }
        if (clear && canLand(cells, p.x, p.y)) {
            out = p;
            return true;
        }
    }
    return false;
}

void SkyhullSystem::burn(const SkyhullReport& hull, float amount) {
    entt::registry& reg = things_.registry();
    for (const Entity tank : hull.tanks) {
        if (Fuel* fuel = reg.valid(tank) ? reg.try_get<Fuel>(tank) : nullptr; fuel != nullptr && amount > 0.0f) {
            const float take = std::min(fuel->amount, amount);
            fuel->amount -= take;
            amount -= take;
        }
    }
    touch();
}

int64_t SkyhullSystem::readyAt(Entity engine) const {
    const auto it = readyAt_.find(engine);
    return it != readyAt_.end() ? it->second : 0;
}

void SkyhullSystem::setReadyAt(Entity engine, int64_t second) {
    // Engines that are gone or have cooled are forgotten here, so the list stays as short as the engines.
    for (auto it = readyAt_.begin(); it != readyAt_.end();) {
        it = things_.exists(it->first) && it->second > time_.seconds ? std::next(it) : readyAt_.erase(it);
    }
    if (second > time_.seconds) {
        readyAt_[engine] = second;
    } else {
        readyAt_.erase(engine);
    }
    touch();
}

bool SkyhullSystem::restore(const std::vector<std::pair<int, uint8_t>>& deck, const std::vector<std::pair<Entity, int64_t>>& readyAt) {
    deck_.clear();
    readyAt_.clear();
    for (const auto& [cell, covered] : deck) {
        if (cell < 0 || cell >= map_.width() * map_.height() || covered > 1) {
            return false;
        }
        deck_[cell] = covered;
    }
    for (const auto& [engine, second] : readyAt) {
        readyAt_[engine] = second;
    }
    floorsSeen_ = ~uint64_t{0};
    touch();
    return true;
}

void SkyhullSystem::hashState(StateHasher& h) const {
    if (deck_.empty() && readyAt_.empty()) {
        return;  // older hashes stay
    }
    h.add(static_cast<uint64_t>(deck_.size()));
    for (const auto& [cell, covered] : deck_) {
        h.add(cell * 2 + static_cast<int>(covered));
    }
    for (const auto& [engine, second] : readyAt_) {
        h.add(static_cast<uint32_t>(entt::to_integral(engine)));
        h.add(second);
    }
}

}  // namespace colony
