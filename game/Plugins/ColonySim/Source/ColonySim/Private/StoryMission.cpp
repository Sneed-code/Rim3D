// The Count's mission (docs/design/story.md "The mission"): a tower full of somebody else's guards, one person in it who has to come
// along, and the way back with her on one's back and then in the car, hunted. All of it is the chapter def's `mission` block; the steps
// are in Story.cpp, the people of the cast in StoryCity.cpp. Runs on the colony's sim; the city's districts are other maps of its.
#include "ColonySim/Sim.h"

#include "RideFit.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Stealth.h"
#include "ColonySim/TalkSight.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int64_t kMissionEvery = 10;      // steps between two looks
constexpr float kMissionSeatM = 1.5f;      // past the car's own reach, with somebody on one's back
constexpr float kMissionUnseenM = 45.0f;   // nobody of theirs is made nearer than this to her, or cleared away
constexpr float kMissionGateM = 22.0f;     // where she brings them nobody follows her: one of theirs this near can still do something
constexpr const char* kMissionRope = "StoryBound";

std::string missionPath(const char* list, size_t i, const char* field) { return std::string("mission.") + list + "." + std::to_string(i) + "." + field; }

int64_t missionSteps(double realSeconds) { return static_cast<int64_t>(realSeconds * static_cast<double>(kStepsPerRealSecondAt1x)); }

float missionFar(const Position& a, float x, float y) { return std::hypot(a.x - x, a.y - y); }

}  // namespace

// ---- Places -------------------------------------------------------------------------------------

bool Sim::storyPresetCell(const std::string& preset, int x, int y, int level, CellPos& out) {
    if (!city_) {
        return false;
    }
    for (const CityPreset& p : city_->presets) {
        if (p.id != preset) {
            continue;
        }
        SavedBlueprint one;
        one.sizeX = p.turns % 2 == 0 ? p.sizeX : p.sizeY;
        one.sizeY = p.turns % 2 == 0 ? p.sizeY : p.sizeX;
        BlueprintPart spot;
        spot.x = x;
        spot.y = y;
        one.parts.push_back(spot);
        one = turnBlueprint(one, p.turns);
        const CellPos wanted{p.corner.x + one.parts.front().x, p.corner.y + one.parts.front().y, level};
        for (int r = 0; r <= 3; ++r) {  // a chair may stand just there
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    const CellPos c{wanted.x + dx, wanted.y + dy, level};
                    if (std::max(std::abs(dx), std::abs(dy)) == r && map_.inBounds(c) && map_.walkable(c) && map_.regions().canReach(c, city_->arrival)) {
                        out = c;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool Sim::storyKerb(const std::string& key, CellPos& out) {
    CrowdPlace door;
    return storyPlace(key, door) && roomForMachine(door.cell, out);
}

// Somebody of the cast whose place isn't one of the city's rooms: `room` is a cell of a pre-made building ([preset, x, y, level] as its
// blueprint has them), `kerb` the street before the room of somebody else.
void Sim::storyCastPlace(const Def& def, size_t cast) {
    const std::string base = "cast." + std::to_string(cast) + ".";
    const std::string key = def.text((base + "key").c_str());
    const std::string kerb = def.text((base + "kerb").c_str());
    const std::string preset = def.text((base + "room.preset").c_str());
    if ((kerb.empty() && preset.empty()) || !city_ ||
        std::any_of(city_->cast.begin(), city_->cast.end(), [&](const CrowdPlace& p) { return p.action == key; })) {
        return;
    }
    CrowdPlace place;
    const bool found = !kerb.empty() ? storyKerb(kerb, place.cell)
                                     : storyPresetCell(preset, static_cast<int>(def.integer((base + "room.x").c_str(), 0)), static_cast<int>(def.integer((base + "room.y").c_str(), 0)),
                                                       static_cast<int>(def.integer((base + "room.level").c_str(), 0)), place.cell);
    if (found) {
        place.x = static_cast<float>(place.cell.x) + 0.5f;
        place.y = static_cast<float>(place.cell.y) + 0.5f;
        place.yaw = static_cast<float>(def.number((base + "room.yaw").c_str(), 0.0));
        place.action = key;
        city_->cast.push_back(std::move(place));
    }
}

bool Sim::storySpotAway(CellPos from, float least, float most, uint64_t seed, CellPos& out) {
    Rng rng(seed);
    for (int i = 0; i < 40; ++i) {
        const float way = rng.unit() * 6.2831853f;
        const float far = least + (most - least) * rng.unit();
        const CellPos about{from.x + static_cast<int>(std::lround(std::cos(way) * far)), from.y + static_cast<int>(std::lround(std::sin(way) * far)), 0};
        CellPos spot;
        if (map_.inBounds(about) && map_.walkable(about) && roomForMachine(about, spot) && map_.regions().canReach(spot, from) &&
            std::hypot(static_cast<float>(spot.x - from.x), static_cast<float>(spot.y - from.y)) >= least * 0.8f) {
            out = spot;
            return true;
        }
    }
    return false;
}

// ---- The prisoner -------------------------------------------------------------------------------

Entity Sim::missionPrisoner(const Def& def, Sim*& where) {
    const std::string key = def.text("mission.prisoner");
    where = this;
    Entity found = storyPerson(key);
    for (size_t i = 0; found == kNoEntity && i < otherMaps_.size(); ++i) {
        where = otherMaps_[i].sim.get();
        found = where->storyPerson(key);
    }
    return found;
}

bool Sim::storyBind(Entity by, Entity who) {
    entt::registry& reg = things_->registry();
    if (!reg.valid(who) || !reg.all_of<StoryPerson, Position, Health>(who)) {
        return false;
    }
    std::vector<Entity> hers;
    if (const Gear* gear = reg.try_get<Gear>(who)) {
        hers = gear->apparel;
        hers.insert(hers.end(), gear->stowed.begin(), gear->stowed.end());
        hers.insert(hers.end(), gear->inventory.begin(), gear->inventory.end());
        if (gear->weapon != kNoEntity) {
            hers.push_back(gear->weapon);
        }
    }
    apparel_->strip(who);
    for (const Entity item : hers) {
        if (!reg.valid(item) || !things_->spawned(item)) {
            continue;
        }
        if (by == kNoEntity) {
            things_->destroy(item);  // what she had on is in the player's bag since the first time
            continue;
        }
        reg.remove<ApparelOwner>(item);  // the player's to keep (sneed)
        things_->despawn(item);
        reg.get_or_emplace<Gear>(by).inventory.push_back(item);
        reg.emplace_or_replace<EquippedBy>(item, EquippedBy{by});
    }
    reg.get<StoryPerson>(who).bound = true;
    return true;
}

uint32_t Sim::storyCarBeside(Entity carrier) const {
    const entt::registry& reg = things_->registry();
    const Entity who = pawnCarrier_->carrying(carrier);
    if (who == kNoEntity || !reg.valid(who) || !reg.all_of<StoryPerson>(who) || pawnCarrier_->busy(carrier)) {
        return 0;
    }
    const Position& at = reg.get<Position>(carrier);
    uint32_t car = 0;
    float least = 1.0e9f;
    for (const Aircraft& a : aircraft_->all()) {
        const AircraftSpec* const s = aircraft_->spec(a.def);
        const float far = missionFar(at, a.x, a.y);
        if (s != nullptr && s->ground && s->rideable && s->seats.size() >= 3 && at.level == 0 && far <= s->mountReach + kMissionSeatM && far < least &&
            a.phase != AircraftPhase::Wreck && a.phase != AircraftPhase::Overturned && !aircraft_->hostile(a.faction, carrier)) {
            car = a.id;
            least = far;
        }
    }
    return car;
}

bool Sim::storySeat(Entity carrier, std::string& error) {
    entt::registry& reg = things_->registry();
    const Entity who = pawnCarrier_->carrying(carrier);
    const uint32_t id = storyCarBeside(carrier);
    if (id == 0) {
        return false;
    }
    const size_t seats = 1 + aircraft_->spec(aircraft_->find(id)->def)->seats.size() / 3;
    pawnCarrier_->drop(carrier);
    const DefId rope = defs_->idOf("Hediffs", kMissionRope);
    health_->setEnvironmentSeverity(who, rope, 0.0f);
    health_->refresh(who);
    reg.remove<KnockedDown>(who);  // put down, not floored: nobody waits for her to get up
    for (size_t seat = 1; seat < seats; ++seat) {
        if (riding_->mountCraft(who, id, static_cast<uint8_t>(seat), false, error)) {
            reg.get<Rider>(who).stay = true;
            return true;
        }
    }
    health_->setEnvironmentSeverity(who, rope, 1.0f);
    health_->refresh(who);
    return false;
}

// She lies tied wherever she isn't seated, until she is where she was to be brought.
void Sim::stepMissionPrisoner(const Quest& quest, const Def& def) {
    Sim* where = nullptr;
    const Entity who = missionPrisoner(def, where);
    if (who == kNoEntity) {
        return;
    }
    entt::registry& reg = where->things_->registry();
    StoryPerson& person = reg.get<StoryPerson>(who);
    const int now = quests_->stepNamed(quest, def, "");
    if (!person.bound && now > quests_->stepNamed(quest, def, def.text("mission.seize")) && now >= 0) {
        person.bound = where->storyBind(kNoEntity, who);  // her people had her back: she hasn't got far
    }
    const bool lies = person.bound && !person.talked && !reg.all_of<Rider>(who) && now >= 0 && now <= quests_->stepNamed(quest, def, def.text("mission.deliver"));
    const DefId rope = defs_->idOf("Hediffs", kMissionRope);
    if ((where->health_->environmentSeverity(who, rope) > 0.0f) != lies) {
        where->health_->setEnvironmentSeverity(who, rope, lies ? 1.0f : 0.0f);
        where->health_->refresh(who);
    }
}

// ---- The other side -----------------------------------------------------------------------------

void Sim::stepMissionStep(const Quest& quest, const Def& def) {
    const std::string kind = quest.kind;
    const std::string faction = def.text("mission.faction");
    const int now = quests_->stepNamed(quest, def, "");
    const auto at = [&](const char* field) { return quests_->stepNamed(quest, def, def.text((std::string("mission.") + field).c_str())); };
    const uint64_t seed = splitMix64(settings_.seed ^ (static_cast<uint64_t>(quest.id) << 32) ^ 0x6D697373696F6EULL);
    const Traveller she = findTraveller();
    Sim* const tower = otherMap(storyCityTile(def.text("mission.district")));
    if (tower != nullptr && tower->city_ && now >= at("from") && now <= at("deliver")) {
        const std::string preset = def.text("mission.preset");
        if (quests_->note(quest, "guards").empty() && now <= at("seize")) {
            quests_->setNote(kind, "guards", "1");
            for (size_t i = 0; i < def.count("mission.guards"); ++i) {
                CellPos cell;
                if (tower->storyPresetCell(preset, static_cast<int>(def.integer(missionPath("guards", i, "x").c_str(), 0)), static_cast<int>(def.integer(missionPath("guards", i, "y").c_str(), 0)),
                                           static_cast<int>(def.integer(missionPath("guards", i, "level").c_str(), 0)), cell)) {
                    (void)tower->sites_->postGuard(faction, def.text(missionPath("guards", i, "kind").c_str()), cell, splitMix64(seed + i), true);
                }
            }
        }
        // The car stands at the kerb from the first.
        if (CellPos kerb, spot; quests_->note(quest, "car").empty() &&
                                tower->storyPresetCell(preset, static_cast<int>(def.integer("mission.car.x", 0)), static_cast<int>(def.integer("mission.car.y", 0)), 0, kerb) &&
                                tower->roomForMachine(kerb, spot)) {
            quests_->setNote(kind, "car", "1");
            uint32_t id = 0;
            std::string ignored;
            (void)tower->aircraft_->spawn(defs_->idOf("Things", def.text("mission.car.thing")), static_cast<float>(spot.x) + 0.5f, static_cast<float>(spot.y) + 0.5f,
                                          static_cast<float>(def.number("mission.car.yaw", 0.0)) * 0.017453293f, static_cast<uint32_t>(kPlayerFaction), id, ignored);
        }
    }
    if (she.pawn == kNoEntity || now < 0) {
        return;
    }
    entt::registry& reg = she.from->things_->registry();
    const Position hers = reg.get<Position>(she.pawn);
    const int64_t since = time_.seconds - quest.stepAt;
    const auto theirs = [&](const Sim& map) {
        int n = 0;
        const FactionId side = map.raids_->factionId(faction);
        for (const auto [e, fighter] : map.things_->registry().view<const Fighter>().each()) {
            n += map.fighters_->factionOf(e) == side && !map.health_->incapacitated(e) && (fighter.alert == Alert::Alerted || !map.things_->registry().all_of<SitePost>(e)) ? 1 : 0;
        }
        return n;
    };
    if (now == at("carry") && she.from == tower) {
        for (size_t i = 0; i < def.count("mission.waves"); ++i) {
            const std::string sent = "wave" + std::to_string(i);
            const bool due = since >= missionSteps(def.number(missionPath("waves", i, "after").c_str(), 1.0e6)) ||
                             (def.has(missionPath("waves", i, "level").c_str()) && since >= missionSteps(6.0) && hers.level <= def.integer(missionPath("waves", i, "level").c_str(), 0));
            if (!due || !quests_->note(quest, sent).empty() || theirs(*tower) >= def.integer("mission.most", 14)) {
                continue;
            }
            CellPos from;
            const CellPos door = CellPos{static_cast<int>(hers.x), static_cast<int>(hers.y), 0};
            CellPos home = door;
            (void)tower->storyPresetCell(def.text("mission.preset"), static_cast<int>(def.integer("mission.car.x", 0)), static_cast<int>(def.integer("mission.car.y", 0)), 0, home);
            if (!tower->storySpotAway(home, kMissionUnseenM, 85.0f, splitMix64(seed ^ (0x100U + i)), from)) {
                continue;
            }
            quests_->setNote(kind, sent, "1");
            const size_t kinds = def.count(missionPath("waves", i, "kinds").c_str());
            const int count = static_cast<int>(def.integer(missionPath("waves", i, "count").c_str(), 4));
            for (int n = 0; n < count && kinds > 0; ++n) {
                const CellPos c{from.x + n % 3 - 1, from.y + n / 3 - 1, 0};
                (void)tower->sites_->postGuard(faction, def.textAt(missionPath("waves", i, "kinds").c_str(), static_cast<size_t>(n) % kinds), tower->map_.walkable(c) ? c : from,
                                               splitMix64(seed ^ (static_cast<uint64_t>(i * 64 + static_cast<size_t>(n)) << 20)), false);
            }
            quests_->tell(kind, def.text(missionPath("waves", i, "text").c_str()), true);
        }
    }
    // The chase: on every stretch of the way some more of them, but none where she is going.
    if (now == at("deliver") && she.from != this && she.from->city_ != nullptr && she.tile != storyCityTile(def.text("mission.to")) && reg.all_of<Rider>(she.pawn)) {
        const std::string slot = "chase" + std::to_string(she.tile);
        const std::string was = quests_->note(quest, slot);  // "how many:when the last"
        const int sent = was.empty() ? 0 : std::atoi(was.c_str());
        const size_t colon = was.find(':');
        const int64_t last = colon == std::string::npos ? quest.stepAt : static_cast<int64_t>(std::strtoll(was.c_str() + colon + 1, nullptr, 10));
        const std::string allText = quests_->note(quest, "chased");
        const int all = allText.empty() ? 0 : std::atoi(allText.c_str());
        int driving = 0;
        const FactionId side = she.from->raids_->factionId(faction);
        for (const auto [e, rider] : reg.view<const Rider>().each()) {
            driving += rider.craft != 0 && rider.seat == 0 && she.from->fighters_->factionOf(e) == side ? 1 : 0;
        }
        const size_t cars = def.count("mission.chase.cars");
        // From a street that leads to her, not out of a closed yard.
        const auto comes = [&](CellPos start) {
            const std::vector<CellPos> way = rideFitting(*she.from->riding_, she.from->map_, reg.get<Rider>(she.pawn), static_cast<float>(start.x) + 0.5f, static_cast<float>(start.y) + 0.5f, cellOf(hers));
            return !way.empty() && missionFar(hers, static_cast<float>(way.back().x), static_cast<float>(way.back().y)) < kMissionGateM;
        };
        CellPos from;
        if (cars > 0 && since >= missionSteps(def.number("mission.chase.first", 6.0)) && sent < def.integer("mission.chase.perTile", 3) && all < def.integer("mission.chase.total", 9) &&
            driving < def.integer("mission.chase.atOnce", 3) && (sent == 0 || time_.seconds - last >= missionSteps(def.number("mission.chase.every", 10.0))) &&
            she.from->storySpotAway(cellOf(hers), 60.0f, 120.0f, splitMix64(seed ^ static_cast<uint64_t>(time_.seconds)), from) && comes(from)) {
            const size_t pick = static_cast<size_t>(all) % cars;
            const std::string crewPath = "mission.chase.cars." + std::to_string(pick) + ".crew";
            uint32_t id = 0;
            std::string ignored;
            const float yaw = std::atan2(hers.y - static_cast<float>(from.y), hers.x - static_cast<float>(from.x));
            if (she.from->aircraft_->spawn(defs_->idOf("Things", def.text(("mission.chase.cars." + std::to_string(pick) + ".thing").c_str())), static_cast<float>(from.x) + 0.5f,
                                           static_cast<float>(from.y) + 0.5f, yaw, static_cast<uint32_t>(side), id, ignored)) {
                for (size_t s = 0; s < def.count(crewPath.c_str()); ++s) {
                    const Entity pawn = she.from->sites_->postGuard(faction, def.textAt(crewPath.c_str(), s), from, splitMix64(seed ^ (static_cast<uint64_t>(time_.seconds) << 8) ^ s), false);
                    if (pawn != kNoEntity && she.from->riding_->mountCraft(pawn, id, static_cast<uint8_t>(s), false, ignored)) {
                        reg.get<Rider>(pawn).stay = true;  // the machine is their weapon
                    }
                }
                if (all == 0) {
                    quests_->tell(kind, def.text("mission.chase.text"), true);
                }
                quests_->setNote(kind, slot, std::to_string(sent + 1) + ":" + std::to_string(time_.seconds));
                quests_->setNote(kind, "chased", std::to_string(all + 1));
            }
        }
    }
}

// They all come after her while they know where she is; those she has left behind give up, and when it is over they are gone.
void Sim::stepMissionForce(const Quest& quest, const Def& def, bool over) {
    (void)quest;
    const std::string faction = def.text("mission.faction");
    const Traveller she = findTraveller();
    for (OtherMap& m : otherMaps_) {
        Sim& map = *m.sim;
        entt::registry& reg = map.things_->registry();
        const FactionId side = map.raids_->factionId(faction);
        const bool here = she.pawn != kNoEntity && she.from == &map;
        const bool gate = m.tile == storyCityTile(def.text("mission.to"));  // the Count's own streets: they turn back there
        const Position hers = here ? reg.get<Position>(she.pawn) : Position{};
        std::vector<Entity> gone;
        for (const auto [e, fighter, pos] : reg.view<Fighter, const Position>().each()) {
            if (map.fighters_->factionOf(e) != side || map.health_->incapacitated(e)) {
                continue;
            }
            const bool posted = reg.all_of<SitePost>(e);
            if (over || gate || (!posted && !here)) {
                if (!here || missionFar(pos, hers.x, hers.y) > (gate ? kMissionGateM : kMissionUnseenM)) {
                    gone.push_back(e);
                }
                continue;
            }
            if (!here || (posted && fighter.alert != Alert::Alerted) || fighter.target != kNoEntity) {
                continue;
            }
            const CellPos goal = cellOf(hers);
            if (!fighter.hasGoal || fighter.goal.level != goal.level || std::abs(fighter.goal.x - goal.x) + std::abs(fighter.goal.y - goal.y) > 8) {
                fighter.mode = FightMode::Fight;
                fighter.advances = true;
                fighter.hasGoal = true;
                fighter.goal = goal;
                fighter.anchor = goal;
                map.fighters_->replan(e);
            }
        }
        std::sort(gone.begin(), gone.end());
        for (const Entity e : gone) {
            map.raids_->leaveMap(e);
        }
    }
}

// ---- Before the Count ---------------------------------------------------------------------------

// The car has pulled up outside: out she comes, and whoever waits there is beside it (then the step's scene plays). And a step with
// `bring`: she stands before whom it is about without having to walk there.
void Sim::stepMissionBring(const Quest& quest, const Def& def) {
    const Traveller she = findTraveller();
    const int now = quests_->stepNamed(quest, def, "");
    if (she.pawn == kNoEntity || now < 0 || she.from == this || she.tile != storyCityTile(def.text("mission.to"))) {
        return;
    }
    Sim& map = *she.from;
    entt::registry& reg = map.things_->registry();
    const auto stand = [&](Entity who, const Position& by, float least, float most) {
        CellPos best;
        float far = 1.0e9f;
        const int r = static_cast<int>(std::ceil(most));
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                const CellPos c{static_cast<int>(std::floor(by.x)) + dx, static_cast<int>(std::floor(by.y)) + dy, by.level};
                const float off = missionFar(by, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
                if (off < least || off > most || off >= far || !map.map_.walkable(c) || !map.map_.regions().canReach(map.city_->arrival, c)) {
                    continue;
                }
                const auto people = reg.view<const Mover, const Position>();
                if (std::none_of(people.begin(), people.end(), [&](Entity e) { return e != who && cellOf(reg.get<Position>(e)) == c; })) {
                    best = c;
                    far = off;
                }
            }
        }
        if (far > most) {
            return false;
        }
        Position& pos = reg.get<Position>(who);
        pos.x = static_cast<float>(best.x) + 0.5f;
        pos.y = static_cast<float>(best.y) + 0.5f;
        pos.level = best.level;
        Mover& mover = reg.get<Mover>(who);
        mover.path.clear();
        mover.next = 0;
        mover.vx = 0.0f;
        mover.vy = 0.0f;
        mover.fromX = pos.x;
        mover.fromY = pos.y;
        return true;
    };
    std::string ignored;
    const std::string step = "steps." + std::to_string(now) + ".";
    if (now == quests_->stepNamed(quest, def, def.text("mission.deliver"))) {
        if (Sim* where = nullptr; !joined()) {  // a world in pieces has no road from there to here: she is taken to have been driven
            if (const Entity far = missionPrisoner(def, where); far != kNoEntity && where != &map) {
                where->things_->registry().get<StoryPerson>(far).talked = true;
                return;
            }
        }
        const Entity who = map.storyPerson(def.text("mission.prisoner"));
        const Entity waits = map.storyPerson(def.text("mission.waits"));
        CellPos kerb;
        if (who == kNoEntity || waits == kNoEntity || reg.get<StoryPerson>(who).talked || !map.storyKerb(def.text("mission.door"), kerb)) {
            return;
        }
        const Position at = reg.get<Position>(she.pawn);
        const Rider* const rider = map.riding_->of(she.pawn);
        const Aircraft* const car = rider != nullptr && rider->craft != 0 ? map.aircraft_->find(rider->craft) : nullptr;
        const bool hasHer = map.pawnCarrier_->carrying(she.pawn) == who || missionFar(reg.get<Position>(who), at.x, at.y) < 6.0f;
        if (!hasHer || missionFar(at, static_cast<float>(kerb.x), static_cast<float>(kerb.y)) > static_cast<float>(def.number("mission.within", 30.0)) ||
            (car != nullptr && car->vx * car->vx + car->vy * car->vy > 2.0f) || map.enemyNear(she.pawn, kMissionGateM)) {
            return;
        }
        reg.get<StoryPerson>(who).talked = true;
        map.pawnCarrier_->drop(she.pawn);
        map.health_->setEnvironmentSeverity(who, defs_->idOf("Hediffs", kMissionRope), 0.0f);
        map.health_->refresh(who);
        reg.remove<KnockedDown>(who);
        if (reg.all_of<Rider>(who)) {
            map.riding_->dismount(who, ignored);
        }
        if (reg.all_of<Rider>(she.pawn)) {
            map.riding_->dismount(she.pawn, ignored);
        }
        std::vector<Entity> last;  // whoever came this far after her turns round at the sight of the Count's guards
        for (const auto [e, fighter] : reg.view<const Fighter>().each()) {
            (void)fighter;
            if (map.fighters_->factionOf(e) == map.raids_->factionId(def.text("mission.faction"))) {
                last.push_back(e);
            }
        }
        std::sort(last.begin(), last.end());
        for (const Entity e : last) {
            map.raids_->leaveMap(e);
        }
        const Position stands = reg.get<Position>(she.pawn);
        (void)stand(who, stands, 1.2f, 6.0f);
        (void)stand(waits, stands, 2.0f, 7.0f);
        return;
    }
    if (!def.flag((step + "bring").c_str())) {
        return;
    }
    const Entity whom = map.storyPerson(def.text((step + "who").c_str()));
    const bool playing = map.talkStaging_ && time_.seconds - quest.stepAt < static_cast<int64_t>(kStepsPerRealSecondAt1x) * 3;
    bool all = whom != kNoEntity && !playing && !reg.get<StoryPerson>(whom).talked;
    for (size_t i = 0; all && i < def.count((step + "with").c_str()); ++i) {
        all = map.storyPerson(def.textAt((step + "with").c_str(), i)) != kNoEntity;
    }
    if (!all || !stand(she.pawn, reg.get<Position>(whom), 1.1f, kStoryTalkM)) {
        return;
    }
    // Whoever was brought in is in there now.
    for (const std::string& left : {def.text("mission.prisoner"), def.text("mission.waits")}) {
        if (const Entity e = map.storyPerson(left); e != kNoEntity) {
            map.raids_->leaveMap(e);
        }
    }
    reg.get<StoryPerson>(whom).talked = true;
}

void Sim::stepStoryMission() {
    if (settings_.world.visit || world_ == nullptr || otherMaps_.empty() || time_.seconds % kMissionEvery != 0) {
        return;
    }
    for (size_t i = 0; i < quests_->state().quests.size(); ++i) {
        const Quest quest = quests_->state().quests[i];  // its notes change under way
        const Def* const def = defs_->find("Quests", quest.kind);
        if (def == nullptr || !def->has("mission")) {
            continue;
        }
        const int now = quests_->stepNamed(quest, *def, "");
        if (quest.state == QuestState::Active && now >= 0 && now < quests_->stepNamed(quest, *def, def->text("mission.from"))) {
            continue;
        }
        const bool over = now < 0 || now > quests_->stepNamed(quest, *def, def->text("mission.deliver"));
        if (!over) {
            stepMissionStep(quest, *def);
            stepMissionPrisoner(quest, *def);
        }
        stepMissionBring(quest, *def);
        stepMissionForce(quest, *def, over);
    }
}

}  // namespace colony
