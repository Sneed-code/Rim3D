// A town that is lived in (docs/design/town-ai.md "A town you can watch"): what its people put back after a fight or a
// fire, how an enemy's town finds out that the colony is there, and how a town goes on as numbers alone while nobody of
// the colony is on its map. What its people are seen doing is TownLife.cpp; the hours and the work are SimTowns.cpp.
#include "ColonySim/Captives.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Assault.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/TownRooms.h"
#include "ColonySim/Towns.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Weather.h"
#include "ColonySim/WorkMotions.h"
#include "TownWallGoods.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
uint64_t simLifeBits(Entity e) { return static_cast<uint64_t>(static_cast<std::underlying_type_t<Entity>>(e)); }
Entity simLifeEntity(uint64_t bits) { return static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(bits)); }

CellRect simLifeRect(const Town& t, const TownSite& s) { return CellRect{t.mapX + s.x, t.mapY + s.y, s.w, s.h, t.mapLevel}; }
CellRect simLifeArea(const Town& t, int more = 0) { return CellRect{t.mapX - more, t.mapY - more, t.mapW + 2 * more, t.mapH + 2 * more, t.mapLevel}; }

struct SimLifePiece {
    std::vector<Construction::Cost> costs;
    int hitPoints = 1;
    float work = 0.0f;
};

// What a lost piece takes to put back: what it costs everybody, or for a town's own things by how much they stand.
SimLifePiece simLifePiece(const Construction& construction, const DefDatabase& defs, const TownLifeRules& rules, DefId def, DefId stuff) {
    SimLifePiece p;
    p.hitPoints = std::max(1, construction.maxHitPoints(def, stuff));
    if (construction.buildable(def)) {
        p.costs = construction.costOf(def, stuff);
        p.work = construction.workToBuild(def, stuff);
        return p;
    }
    const auto known = rules.materials.find(defs.get(def).text("visual.sound.material"));
    const DefId item = defs.idOf("Things", known != rules.materials.end() ? known->second : rules.otherwise);
    if (item.valid()) {
        p.costs.push_back(Construction::Cost{item, (p.hitPoints + rules.hitPointsPerUnit - 1) / rules.hitPointsPerUnit});
    }
    p.work = static_cast<float>(p.hitPoints) * rules.workPerHitPoint;
    return p;
}

// The order lost things go back up in: house by house as the town lists them, storey by storey, its floor first, then what
// holds a roof, the rest last.
std::vector<size_t> simLifeOrder(const Town& t, const DefDatabase& defs) {
    std::vector<std::tuple<size_t, int, int, int, int, size_t>> keys;
    for (size_t i = 0; i < t.lost.size(); ++i) {
        const TownLost& l = t.lost[i];
        size_t site = t.sites.size();
        for (size_t s = 0; s < t.sites.size() && site == t.sites.size(); ++s) {
            if (simLifeRect(t, t.sites[s]).contains(CellPos{l.x, l.y, t.mapLevel})) {
                site = s;
            }
        }
        const Def* def = defs.find("Things", l.thing);
        const bool shell = def != nullptr && (def->flag("building.holdsRoof") || def->text("thingClass") == "Building_Door");
        // Stairs go in before the floor over them, so that nobody boards up their hole.
        const int turn = def == nullptr ? 3 : def->flag("building.upperFloor") ? 0 : shell ? 1 : def->has("building.climb") ? 2 : 3;
        keys.emplace_back(site, l.level, turn, l.y, l.x, i);
    }
    std::sort(keys.begin(), keys.end());
    std::vector<size_t> out;
    for (const auto& k : keys) {
        out.push_back(std::get<5>(k));
    }
    return out;
}

int simLifeBuilders(const Town& t, const TownLifeRules& rules) {
    return static_cast<int>(std::count_if(t.residents.begin(), t.residents.end(),
                                          [&](const TownResident& r) { return r.alive && (rules.builders >> static_cast<uint32_t>(r.role) & 1u) != 0; }));
}

}  // namespace

std::map<std::string, int> townWallGoods(const entt::registry& reg, const Construction& construction, const DefDatabase& defs, const TownLifeRules& rules, uint32_t townId) {
    std::map<std::string, int> out;
    const Def* def = defs.find("Rules", "TownLife");
    const int spare = def != nullptr ? std::max(0, static_cast<int>(def->integer("repair.spareWalls", 0))) : 0;
    for (const auto [e, thing, owned] : reg.view<const Thing, const TownOwned>().each()) {
        if (owned.town != townId || !defs.get(thing.def).flag("building.holdsRoof")) {
            continue;
        }
        const BuiltOf* of = reg.try_get<BuiltOf>(e);
        for (const Construction::Cost& c : simLifePiece(construction, defs, rules, thing.def, of != nullptr ? of->stuff : DefId{}).costs) {
            int& n = out[defs.get(c.item).defName()];
            n = std::max(n, c.count * spare);
        }
    }
    return out;
}

void Sim::makeCaptives() {
    captives_ = std::make_unique<CaptiveSystem>(*things_, map_, *health_, *defs_);
    captives_->setTrade(trade_.get());
    captives_->setRooms(rooms_.get());
    captives_->setHeight([this](Entity pawn) { return bodyHeightM(pawn); });
    // A prisoner hangs in the shackles of its cell for some hours, then has an hour's rest from them; each at a time of their own.
    jobs_->setShackles([this](Entity pawn, Job& out) {
        const CaptiveRules& rules = captives_->rules();
        const int64_t hang = static_cast<int64_t>(rules.shackleHours) * kSecondsPerHour;
        const int64_t round = hang + static_cast<int64_t>(rules.restHours) * kSecondsPerHour;
        const int64_t own = static_cast<int64_t>(splitMix64(static_cast<uint64_t>(entt::to_integral(pawn))) % static_cast<uint64_t>(round));
        const int64_t at = (time_.seconds + own) % round;
        Entity building = kNoEntity;
        CellPos cell;
        if (!rules.present || at >= hang || health_->incapacitated(pawn) || !captives_->findShackles(pawn, building, cell)) {
            return false;
        }
        out = Job{};
        out.type = JobType::Shackled;
        out.thing = building;
        out.cell = cell;
        out.until = time_.seconds + hang - at;
        return true;
    });
}

void Sim::wireTownLife(uint64_t seed) {
    makeCaptives();
    townLife_ = std::make_unique<TownLife>(*things_, map_, *jobs_, *weather_, *rooms_, *defs_, time_, splitMix64(seed ^ 0x746F776E4C696665ULL));
    townLife_->setTowns([this]() -> const TownBrain* { return towns_.get(); });
    townLife_->setWary([this](const std::string& faction) {
        return trade_ != nullptr && !trade_->hostile(faction) && trade_->goodwill(faction) < townLife_->rules().waryBelow;
    });
    townLife_->setLengths([this](const std::string& act, bool two) -> int64_t {
        const WorkMotion* motion = two ? motionBook_.pairAct(act) : nullptr;
        if (!two) {
            MotionAsk ask;
            ask.job = JobType::TownChore;
            ask.working = true;
            ask.act = act;
            motion = motionBook_.solo(ask);
        }
        if (motion == nullptr || motion->main < 0) {
            return 0;
        }
        const float end = motion->to > 0.0f ? motion->to : motionBook_.takes[static_cast<size_t>(motion->main)].seconds;
        return static_cast<int64_t>(std::ceil((end - motion->from) / motion->rate * static_cast<float>(kStepsPerRealSecondAt1x)));
    });
    jobs_->setTownLife(townLife_.get());
    things_->setTownsLoss([this](Entity thing) { townLoses(thing); });
    construction_->setTownBuilt([this](Entity building) { townHasBuilt(building); });
}

// ---- What is broken and put back --------------------------------------------------------------------------------------

void Sim::townLoses(Entity thing) {
    const entt::registry& reg = things_->registry();
    const TownOwned* owned = reg.try_get<TownOwned>(thing);
    Town* t = towns_ && owned != nullptr ? towns_->town(owned->town) : nullptr;
    if (t == nullptr) {
        return;
    }
    towns_->release(simLifeBits(thing));
    const Footprint* print = reg.try_get<Footprint>(thing);
    if (!t->onMap || t->ruined || print == nullptr || Map::footLevel(print->origin.level) != t->mapLevel || reg.all_of<ConstructionSite>(thing) || !reg.all_of<Thing>(thing)) {
        return;  // a plan that was dropped stays on the list of what is missing
    }
    TownLost lost;
    lost.thing = defs_->get(reg.get<Thing>(thing).def).defName();
    if (const BuiltOf* of = reg.try_get<BuiltOf>(thing); of != nullptr && of->stuff.valid()) {
        lost.stuff = defs_->get(of->stuff).defName();
    }
    lost.x = print->origin.x;
    lost.y = print->origin.y;
    lost.rotation = static_cast<int>(print->rotation);
    lost.gun = reg.all_of<Rigged>(thing);
    lost.level = print->origin.level;
    t->lost.push_back(std::move(lost));
    if (t->hostile && t->emptySince < 0 && settings_.world.visit) {
        towns_->reportHostiles(t->id, 1);  // somebody is taking the town apart
    }
}

void Sim::townHasBuilt(Entity building) {
    entt::registry& reg = things_->registry();
    const TownOwned* owned = reg.try_get<TownOwned>(building);
    Town* t = towns_ && owned != nullptr ? towns_->town(owned->town) : nullptr;
    if (t == nullptr) {
        return;
    }
    towns_->claim(t->id, simLifeBits(building));
    const Def& def = defs_->get(reg.get<Thing>(building).def);
    const CellPos at = reg.get<Footprint>(building).origin;
    bool gun = false;
    for (const TownLost& l : t->lost) {
        gun = gun || (l.gun && l.x == at.x && l.y == at.y && l.level == at.level && l.thing == def.defName());
    }
    std::erase_if(t->lost, [&](const TownLost& l) { return l.x == at.x && l.y == at.y && l.level == at.level && l.thing == def.defName(); });
    if (gun) {
        reg.emplace_or_replace<Rigged>(building, Rigged{raids_->factionId(t->faction), t->hostile ? building : kNoEntity, 1.0f, true});
    }
    if (Fuel* fuel = reg.try_get<Fuel>(building)) {
        fuel->amount = readFuelSpec(*defs_, def).capacity;  // its people keep it lit
    }
    townLife_->changed();
}

// Floors are no buildings, so nobody says when one falls: whatever a house's upper storeys lack is put on the list of what is
// missing, and taken off once it is there again. A house has a storey where its walls have one, standing or on that list.
void Sim::townCountsFloors(Town& t) {
    if (t.mapLevel >= Map::kLevels) {
        return;
    }
    const DefId floor = defs_->idOf("Things", "UpperFloor");
    if (!floor.valid()) {
        return;
    }
    const std::string& name = defs_->get(floor).defName();
    std::erase_if(t.lost, [&](const TownLost& l) { return l.thing == name; });
    std::vector<TownLost> missing;
    for (const TownSite& s : t.sites) {
        if (s.w < 4 || s.h < 4) {
            continue;
        }
        const CellRect r = simLifeRect(t, s);
        for (int level = t.mapLevel + 1; level < Map::kLevels; ++level) {
            const auto stood = [&](CellPos c) {
                return map_.inBounds(c) && (map_.buildingAt(c) != kNoEntity || std::any_of(t.lost.begin(), t.lost.end(), [&](const TownLost& l) {
                           return l.x == c.x && l.y == c.y && l.level == c.level;
                       }));
            };
            if (!stood(CellPos{r.minX, r.minY, level}) && !stood(CellPos{r.minX + r.sizeX - 1, r.minY + r.sizeY - 1, level})) {
                break;
            }
            for (int y = r.minY + 1; y < r.minY + r.sizeY - 1; ++y) {
                for (int x = r.minX + 1; x < r.minX + r.sizeX - 1; ++x) {
                    const CellPos c{x, y, level};
                    if (map_.upperFloor(c) || map_.stairwell(c)) {
                        continue;
                    }
                    const bool hole = std::any_of(t.lost.begin(), t.lost.end(), [&](const TownLost& l) {
                        const Def* def = l.level == level - 1 ? defs_->find("Things", l.thing) : nullptr;
                        return def != nullptr && def->has("building.climb") &&
                               footprintRect(CellPos{l.x, l.y, l.level}, std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))),
                                             std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0))), static_cast<Rot4>(std::clamp(l.rotation, 0, 3)))
                                   .contains(CellPos{x, y, l.level});
                    });
                    if (!hole) {
                        missing.push_back(TownLost{name, "WoodLog", x, y, 0, false, level});
                    }
                }
            }
        }
    }
    t.lost.insert(t.lost.end(), missing.begin(), missing.end());
}

void Sim::townRebuild(Town& t) {
    t.needs.clear();
    townCountsFloors(t);
    if (t.lost.empty() || t.alarm == TownAlarm::Alarm || t.ruined) {
        return;
    }
    const TownLifeRules& rules = townLife_->rules();
    entt::registry& reg = things_->registry();
    std::map<std::string, int> stock = townMapStock(t.id);
    // What stands planned already has its goods spoken for.
    int open = 0;
    for (const auto [e, site, owned] : reg.view<const ConstructionSite, const TownOwned>().each()) {
        (void)e;
        if (owned.town != t.id) {
            continue;
        }
        ++open;
        for (const MaterialCount& m : site.materials) {
            stock[defs_->get(m.item).defName()] -= m.needed - m.have;
        }
    }
    const int able = static_cast<int>(std::floor(static_cast<float>(simLifeBuilders(t, rules)) * rules.sitesPerBuilder));
    int room = std::min(rules.sitesMost, able) - open;
    int looked = 0;
    std::vector<size_t> gone;
    for (const size_t i : simLifeOrder(t, *defs_)) {
        if (looked >= rules.lookAhead) {
            break;
        }
        const TownLost lost = t.lost[i];
        const CellPos at{lost.x, lost.y, lost.level};
        const DefId def = defs_->idOf("Things", lost.thing);
        if (!def.valid() || !map_.inBounds(at)) {
            gone.push_back(i);
            continue;
        }
        if (construction_->buildingSiteAt(at) != kNoEntity || map_.buildingAt(at) != kNoEntity) {
            continue;  // on its way, or something of somebody else's stands there now
        }
        ++looked;
        const DefId stuff = lost.stuff.empty() ? DefId{} : defs_->idOf("Things", lost.stuff);
        const SimLifePiece piece = simLifePiece(*construction_, *defs_, rules, def, stuff);
        const bool stocked = std::all_of(piece.costs.begin(), piece.costs.end(), [&](const Construction::Cost& c) {
            return stock[defs_->get(c.item).defName()] >= c.count;
        });
        if (!stocked) {
            for (const Construction::Cost& c : piece.costs) {
                t.needs[defs_->get(c.item).defName()] += c.count;
            }
            continue;
        }
        if (room <= 0) {
            continue;
        }
        std::string why;
        const Entity site = construction_->placeTheirs(def, stuff, at, static_cast<Rot4>(std::clamp(lost.rotation, 0, 3)), piece.costs, piece.work, why);
        if (site == kNoEntity) {
            continue;  // something lies in the way: another time
        }
        reg.emplace_or_replace<TownOwned>(site, TownOwned{t.id});
        towns_->claim(t.id, simLifeBits(site));
        for (const Construction::Cost& c : piece.costs) {
            stock[defs_->get(c.item).defName()] -= c.count;
        }
        --room;
    }
    std::sort(gone.rbegin(), gone.rend());
    for (const size_t i : gone) {
        t.lost.erase(t.lost.begin() + static_cast<std::ptrdiff_t>(i));
    }
    // Only what the stores don't hold is missing.
    for (auto it = t.needs.begin(); it != t.needs.end();) {
        it->second -= std::max(0, stock[it->first]);
        it = it->second <= 0 ? t.needs.erase(it) : std::next(it);
    }
}

void Sim::townBuys(Town& t) {
    if (t.needs.empty() || t.alarm == TownAlarm::Alarm || t.ruined) {
        return;
    }
    int silver = static_cast<int>(static_cast<float>(t.count("Silver")) * townLife_->rules().buyShare);
    for (const auto& [thing, n] : t.needs) {
        const int each = std::max(1, towns_->buyPrice(thing));
        const int bought = std::min(n, silver / each);
        if (bought > 0) {
            silver -= bought * each;
            towns_->takeStock(t.id, "Silver", bought * each);
            towns_->addStock(t.id, thing, bought);
        }
    }
}

bool Sim::townPutUp(Town& t, const TownLost& lost) {
    const DefId def = defs_->idOf("Things", lost.thing);
    const CellPos at{lost.x, lost.y, lost.level};
    if (!def.valid() || !map_.inBounds(at) || map_.buildingAt(at) != kNoEntity) {
        return false;
    }
    if (construction_->isUpperFloor(def)) {
        rooms_->update();
        return upperFloors_->lay(at);
    }
    const DefId stuff = lost.stuff.empty() ? DefId{} : defs_->idOf("Things", lost.stuff);
    std::string why;
    const Entity site = construction_->placeTheirs(def, stuff, at, static_cast<Rot4>(std::clamp(lost.rotation, 0, 3)), {}, 0.0f, why);
    if (site == kNoEntity) {
        return false;
    }
    entt::registry& reg = things_->registry();
    reg.emplace_or_replace<TownOwned>(site, TownOwned{t.id});
    const std::vector<MaterialCount> needed = reg.get<ConstructionSite>(site).materials;
    for (const MaterialCount& m : needed) {
        construction_->deliver(site, m.item, m.needed);
    }
    return construction_->complete(site) != kNoEntity;
}

// ---- An enemy's town --------------------------------------------------------------------------------------------------

void Sim::townLooksOut(Town& t) {
    const CellRect seen = simLifeArea(t, townLife_->rules().sightMetres);
    const entt::registry& reg = things_->registry();
    for (const auto [e, side, pos] : reg.view<const Faction, const Position>().each()) {
        if (side.id == kPlayerFaction && seen.contains(CellPos{static_cast<int>(pos.x), static_cast<int>(pos.y), Map::footLevel(pos.level)}) &&
            !reg.any_of<Animal, Visitor>(e) && things_->spawned(e) && !health_->incapacitated(e)) {
            towns_->reportHostiles(t.id, 1);
            return;
        }
    }
}

void Sim::townsHurt(size_t firstEvent) {
    if (!towns_) {
        return;
    }
    for (const Town& t : towns_->towns()) {
        if (!t.onMap || t.ruined || t.alarm == TownAlarm::Alarm || t.asleepSince >= 0) {
            continue;
        }
        const entt::registry& reg = things_->registry();
        const CellRect heard = simLifeArea(t, 2 * townLife_->rules().sightMetres);
        const CellRect startles = simLifeArea(t, townLife_->rules().startledMetres);
        bool alarm = false;
        bool startled = false;
        for (size_t i = firstEvent; i < events_.size() && !(alarm && startled); ++i) {
            const Event& e = events_[i];
            if (e.type == EventType::Explosion) {
                startled = startled || townOver(startles, e.cell);
            } else if (e.type == EventType::ShotFired || e.type == EventType::MeleeHit || e.type == EventType::SocialFight) {
                // Whoever's shot or blow it was.
                const Position* pos = reg.valid(e.thing) ? reg.try_get<Position>(e.thing) : nullptr;
                startled = startled || (pos != nullptr && townOver(startles, cellOf(*pos)));
            }
            if (!t.hostile) {
                continue;
            }
            if (!reg.valid(e.thing)) {
                continue;
            }
            if (e.type == EventType::PawnInjured || e.type == EventType::PawnDied) {
                const TownWorker* worker = reg.try_get<TownWorker>(e.thing);
                alarm = worker != nullptr && worker->town == t.id;
            } else if (e.type == EventType::ShotFired) {
                const Faction* side = reg.try_get<Faction>(e.thing);
                const Position* pos = reg.try_get<Position>(e.thing);
                alarm = side != nullptr && side->id == kPlayerFaction && pos != nullptr && townOver(heard, cellOf(*pos));
            }
        }
        if (startled) {
            towns_->startle(t.id, time_.seconds + townLife_->rules().startledSeconds);
        }
        if (alarm) {
            towns_->reportHostiles(t.id, 1);
        }
    }
}

// An enemy's town goes about its day until it sees the colony: no assault begins before its people are at arms.
bool Sim::townUnaware(uint32_t visit) const {
    if (!towns_ || visit == 0) {
        return false;
    }
    for (const Town& t : towns_->towns()) {
        if (t.visit != visit || !t.onMap || t.ruined) {
            continue;
        }
        const entt::registry& reg = things_->registry();
        return t.alarm != TownAlarm::Alarm || std::none_of(t.residents.begin(), t.residents.end(), [&](const TownResident& r) {
                   const Entity e = simLifeEntity(r.pawn);
                   return r.alive && r.pawn != 0 && reg.valid(e) && reg.all_of<Fighter>(e);
               });
    }
    return false;
}

// ---- As numbers alone -------------------------------------------------------------------------------------------------

void Sim::townPlacePeople(Town& t) {
    entt::registry& reg = things_->registry();
    const Visit* v = trade_->find(t.visit);
    const CellPos middle = v != nullptr ? v->spot : CellPos{t.mapX + t.mapW / 2, t.mapY + t.mapH / 2, t.mapLevel};
    std::vector<CellPos> taken;
    for (TownResident& r : t.residents) {
        const Entity e = simLifeEntity(r.pawn);
        if (!r.alive || r.pawn == 0 || !reg.valid(e) || !things_->spawned(e)) {
            continue;
        }
        if (reg.all_of<Worker>(e)) {
            jobs_->interrupt(e, "the hour's plan");
        }
        uint64_t salt = splitMix64((static_cast<uint64_t>(t.id) << 40) ^ (static_cast<uint64_t>(r.id) << 20) ^ static_cast<uint64_t>(t.hour) ^ 0x706C616365ULL);
        const TownSite* s = t.site(r.now.activity == TownActivity::Sleep || r.now.site == 0 ? r.bed : r.now.site);
        if (s == nullptr && !t.sites.empty()) {
            s = &t.sites[static_cast<size_t>(salt % t.sites.size())];
        }
        if (s == nullptr) {
            continue;
        }
        // Where it works, else its home, else the middle of the town: a tower at the wall's corner has room to stand only outside.
        const CellRect town{t.mapX, t.mapY, t.mapW, t.mapH, t.mapLevel};
        const CellRect square{middle.x - 6, middle.y - 6, 13, 13, t.mapLevel};
        const TownSite* home = t.site(r.bed);
        const CellRect tries[] = {simLifeRect(t, *s), home != nullptr ? simLifeRect(t, *home) : square, square};
        bool placed = false;
        for (const CellRect& rect : tries) {
            const int top = &rect != &tries[2] ? townTopLevel(map_, rect) : rect.level;
            const int inset = rect.sizeX > 3 && rect.sizeY > 3 && s->kind != TownSiteKind::Field && s->kind != TownSiteKind::Square ? 1 : 0;
            for (int k = 0; k < 40 && !placed; ++k) {
                salt = splitMix64(salt);
                const CellPos c{rect.minX + inset + static_cast<int>(salt % static_cast<uint64_t>(rect.sizeX - 2 * inset)),
                                rect.minY + inset + static_cast<int>((salt >> 20) % static_cast<uint64_t>(rect.sizeY - 2 * inset)),
                                // Asleep upstairs, up and about on any floor.
                                top == rect.level ? rect.level : r.now.activity == TownActivity::Sleep ? top - k / 20 * (top - rect.level) : rect.level + static_cast<int>((salt >> 40) % static_cast<uint64_t>(top - rect.level + 1))};
                if (townOver(town, c) && map_.walkable(c) && map_.buildingAt(c) == kNoEntity && std::find(taken.begin(), taken.end(), c) == taken.end() &&
                    jobs_->canReach(middle, c)) {
                    taken.push_back(c);
                    putAt(e, c);
                    placed = true;
                }
            }
        }
    }
}

bool Sim::townsAsleep() const {
    return towns_ && !towns_->towns().empty() &&
           std::all_of(towns_->towns().begin(), towns_->towns().end(), [](const Town& t) { return t.onMap && t.asleepSince >= 0; });
}

void Sim::townWatchEmpty(Town& t) {
    if (!settings_.world.visit) {
        return;  // the colony's own map
    }
    const entt::registry& reg = things_->registry();
    bool busy = t.alarm == TownAlarm::Alarm || assault_.phase == AssaultPhase::UnderAttack || fire_->count() > 0 || !raids_->state().squads.empty() ||
                !convoys_->state().convoys.empty() || !convoys_->state().trains.empty() || !caravans_->caravans().empty() ||
                !landing_->shuttles().empty() || !pending_.empty();
    if (!busy) {
        // Whoever has no side is the colony's (FighterSystem::factionOf): most colonists have none. Looking only for those with one,
        // the town fell asleep around its visitors after an hour, and nobody could set out for home any more.
        const auto here = [&](Entity e) {
            const Health* h = reg.try_get<Health>(e);
            return fighters_->factionOf(e) == kPlayerFaction && things_->spawned(e) && (h == nullptr || !h->dead);
        };
        for (const auto [e, who, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)who;
            (void)pos;
            busy = busy || here(e);
        }
        for (const auto [e, side, pos] : reg.view<const Faction, const Position>().each()) {
            (void)side;
            (void)pos;
            busy = busy || here(e);
        }
    }
    if (busy) {
        t.emptySince = -1;
    } else if (t.emptySince < 0) {
        t.emptySince = time_.seconds;
    } else if (time_.seconds - t.emptySince >= townLife_->rules().awayAfterSeconds) {
        townSleeps(t);
    }
}

void Sim::townSleeps(Town& t) {
    entt::registry& reg = things_->registry();
    // What is half built goes back into the stores; it is on the list of what is missing still.
    std::vector<Entity> open;
    for (const auto [e, site, owned] : reg.view<const ConstructionSite, const TownOwned>().each()) {
        (void)site;
        if (owned.town == t.id) {
            open.push_back(e);
        }
    }
    std::sort(open.begin(), open.end());
    for (const Entity site : open) {
        std::string ignored;
        construction_->cancel(site, ignored);
    }
    for (TownResident& r : t.residents) {
        const Entity e = simLifeEntity(r.pawn);
        if (!r.alive || r.pawn == 0 || !reg.valid(e) || !things_->spawned(e)) {
            continue;
        }
        if (reg.all_of<Worker>(e)) {
            jobs_->interrupt(e, "nobody is about");
        }
        if (const Needs* needs = reg.try_get<Needs>(e)) {
            r.food = needs->food;
            r.rest = needs->rest;
        }
        if (const Joy* joy = reg.try_get<Joy>(e)) {
            r.joy = joy->level;
        }
    }
    t.stock = townMapStock(t.id);
    t.asleepSince = time_.seconds;
    towns_->setLive(t.id, false, time_.seconds);
}

bool Sim::stepAsleep(bool tick) {
    if (!townsAsleep()) {
        return false;
    }
    if (!pending_.empty()) {
        wakeTowns();
        return false;
    }
    events_.clear();
    time_.tick = tick;
    time_.steps += 1;
    if (tick) {
        time_.seconds += 1;
        weather_->step(time_.seconds);
    }
    return true;
}

void Sim::wakeTowns() {
    if (!towns_) {
        return;
    }
    std::vector<uint32_t> ids;
    for (const Town& t : towns_->towns()) {
        if (t.asleepSince >= 0) {
            ids.push_back(t.id);
        }
    }
    for (const uint32_t id : ids) {
        townWakes(*towns_->town(id));
    }
    if (cityDamage_ && !ids.empty()) {
        cityDamage_->mend(time_.seconds);  // what was put right while nobody was there
    }
}

void Sim::townWakes(Town& t) {
    entt::registry& reg = things_->registry();
    const TownLifeRules& rules = townLife_->rules();
    const int64_t gone = std::max<int64_t>(0, time_.seconds - t.asleepSince);
    t.asleepSince = -1;
    t.emptySince = -1;
    const bool war = trade_->hostile(t.faction);
    if (t.hostile && !war) {
        towns_->reportPeace(t.id);
    }
    t.hostile = war;
    const std::map<std::string, int> was = townMapStock(t.id);
    t.stock = was;
    towns_->setLive(t.id, true, time_.seconds);  // the hours it lived meanwhile

    // Those who died, and what lay about.
    for (TownResident& r : t.residents) {
        const Entity e = simLifeEntity(r.pawn);
        if (!r.alive && r.pawn != 0 && reg.valid(e) && things_->spawned(e)) {
            const Health* h = reg.try_get<Health>(e);
            if (h == nullptr || !h->dead) {
                raids_->leaveMap(e);
                r.pawn = 0;
            }
        }
    }
    if (gone >= static_cast<int64_t>(rules.awayTidyHours) * kSecondsPerHour) {
        const CellRect area = simLifeArea(t, 5);
        std::vector<Entity> bodies;
        for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
            const Faction* side = reg.try_get<Faction>(e);
            if (health.dead && things_->spawned(e) && townOver(area, cellOf(pos)) && (side == nullptr || side->id != kPlayerFaction)) {
                bodies.push_back(e);
            }
        }
        std::sort(bodies.begin(), bodies.end());
        for (const Entity body : bodies) {
            jobs_->forget(body);
            things_->destroy(body);  // buried
        }
        for (int y = area.minY; y < area.minY + area.sizeY; ++y) {
            for (int x = area.minX; x < area.minX + area.sizeX; ++x) {
                if (const CellPos c{x, y, area.level}; map_.inBounds(c) && filth_->has(c)) {
                    filth_->clear(c);
                }
            }
        }
        // The rows in its fields are at another age than when the colony left.
        const int64_t days = gone / kSecondsPerDay;
        for (const TownSite& s : t.sites) {
            const DefId plant = s.kind == TownSiteKind::Field ? defs_->idOf("Things", s.plant) : DefId{};
            for (int y = 0; plant.valid() && y < s.h; ++y) {
                const float growth = static_cast<float>((static_cast<int64_t>(s.h - 1 - y) + days) % 8) / 7.0f;
                for (int x = 0; x < s.w; ++x) {
                    const CellPos c{t.mapX + s.x + x, t.mapY + s.y + y, t.mapLevel};
                    plants_->remove(c);
                    plants_->place(c, plant, growth);
                }
            }
        }
    }

    // What its builders got done: damage first, then what was gone, with goods from the stores or bought.
    if (!t.ruined) {
        double budget = static_cast<double>(simLifeBuilders(t, rules)) * static_cast<double>(rules.awayWorkShare) * static_cast<double>(gone) /
                        static_cast<double>(rules.awaySecondsPerHitPoint);
        std::vector<Entity> hurt;
        for (const auto [e, owned, hp, print] : reg.view<const TownOwned, const HitPoints, const Footprint>().each()) {
            (void)print;
            if (owned.town == t.id && hp.current < hp.max) {
                hurt.push_back(e);
            }
        }
        std::sort(hurt.begin(), hurt.end());
        for (const Entity e : hurt) {
            HitPoints& hp = reg.get<HitPoints>(e);
            const int mended = std::min(hp.max - hp.current, static_cast<int>(std::min(budget, 1.0e6)));
            hp.current += mended;
            budget -= static_cast<double>(mended);
        }
        int silver = static_cast<int>(static_cast<double>(t.count("Silver")) *
                                      std::min(1.0, static_cast<double>(rules.buyShare) * static_cast<double>(gone) / static_cast<double>(kSecondsPerDay)));
        std::vector<TownLost> lost;
        for (const size_t i : simLifeOrder(t, *defs_)) {
            lost.push_back(t.lost[i]);
        }
        for (const TownLost& l : lost) {
            const DefId def = defs_->idOf("Things", l.thing);
            if (!def.valid()) {
                continue;
            }
            const SimLifePiece piece = simLifePiece(*construction_, *defs_, rules, def, l.stuff.empty() ? DefId{} : defs_->idOf("Things", l.stuff));
            if (budget < static_cast<double>(piece.hitPoints)) {
                break;
            }
            int price = 0;
            for (const Construction::Cost& c : piece.costs) {
                const std::string name = defs_->get(c.item).defName();
                price += std::max(0, c.count - t.count(name)) * std::max(1, towns_->buyPrice(name));
            }
            if (price > silver || !townPutUp(t, l)) {
                continue;
            }
            silver -= price;
            towns_->takeStock(t.id, "Silver", price);
            for (const Construction::Cost& c : piece.costs) {
                towns_->takeStock(t.id, defs_->get(c.item).defName(), c.count);
            }
            budget -= static_cast<double>(piece.hitPoints);
        }
    }

    // The stores on the map are the brain's again.
    std::map<std::string, int> change;
    for (const auto& [thing, n] : t.stock) change[thing] += n;
    for (const auto& [thing, n] : was) change[thing] -= n;
    townStockToMap(t.id, change);
    rooms_->roofAllNow();
    townLife_->changed();

    // Its people, a day or more older.
    const float healed = std::min(1.0f, static_cast<float>(gone) / static_cast<float>(3 * kSecondsPerDay));
    for (TownResident& r : t.residents) {
        const Entity e = simLifeEntity(r.pawn);
        if (!r.alive || r.pawn == 0 || !reg.valid(e) || !things_->spawned(e)) {
            continue;
        }
        if (reg.all_of<Fighter, TownWorker>(e)) {
            fighters_->standDown(e);
        }
        if (healed >= 1.0f) {
            health_->makeWell(e);
        } else {
            health_->mend(e, healed);
        }
        if (Needs* needs = reg.try_get<Needs>(e)) {
            needs->food = r.food;
            needs->rest = r.rest;
        }
        if (Joy* joy = reg.try_get<Joy>(e)) {
            joy->level = r.joy;
        }
        r.shownSite = ~0u;  // the plan counts as new
    }
    towns_->replan(t.id);
    townPlacePeople(t);
    townOffer(t.id);
    townBills(t.id);
    townAreas();
}

}  // namespace colony
