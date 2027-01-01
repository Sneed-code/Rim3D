// The story in the big city (docs/design/story.md "In the city"): the people of a chapter who have a place of their own there, talking
// to them, and what the city does about armed company. The steps themselves are in Story.cpp. Runs on the colony's sim; the city's
// districts are other maps of its.
#include "ColonySim/Sim.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Random.h"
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

constexpr int64_t kStoryCityEvery = 15;    // game seconds between two looks
constexpr float kStoryCityTalkM = 4.5f;    // she stands before somebody: over a counter or a desk too
constexpr float kStoryCityUnseenM = 30.0f; // nobody comes or goes with one of the player's people nearer than this
constexpr float kStoryCityFoeM = 8.0f;     // no talk with one of the other side this near, on the same floor
constexpr float kStoryCityRad = 0.017453293f;

uint64_t storyCitySeed(const std::string& key) {
    uint64_t h = 1469598103934665603ULL;
    for (const char c : key) {
        h = (h ^ static_cast<uint64_t>(static_cast<unsigned char>(c))) * 1099511628211ULL;
    }
    return splitMix64(h);
}

}  // namespace

// The tile of one district of the city; of the city itself for an empty scene, or for one this world has no room for. -1: no city.
int Sim::storyCityTile(const std::string& scene) const {
    const int home = world_ != nullptr ? cityTile(*world_, *defs_) : -1;
    if (home < 0 || scene.empty()) {
        return home;
    }
    const CityRules rules = CityRules::read(*defs_);
    for (const CityRules::District& d : rules.districts) {
        if (d.scene != scene) {
            continue;
        }
        const int width = world_->width();
        const int x = ((world_->tileX(home) + d.east) % width + width) % width;
        const int y = world_->tileY(home) + d.south;
        if (y >= 0 && y < world_->height()) {
            if (const int tile = world_->index(x, y); world_->canVisit(tile) && cityDistrictAt(*world_, *defs_, tile).scene == scene) {
                return tile;
            }
        }
    }
    return home;
}

// Where the city keeps a place for one of the story's people; where one comes in when it has none (an old map, another world).
bool Sim::storyPlace(const std::string& key, CrowdPlace& out) const {
    if (!city_) {
        return false;
    }
    for (const CrowdPlace& p : city_->cast) {
        if (p.action == key) {
            out = p;
            return true;
        }
    }
    out = CrowdPlace{};
    out.cell = city_->arrival;
    for (int r = 2; r < 14; ++r) {  // each of them somewhere else round there
        const int turn = static_cast<int>(storyCitySeed(key) % 8U);
        for (int i = 0; i < 8; ++i) {
            const float way = static_cast<float>((turn + i) % 8) * 45.0f * kStoryCityRad;
            const CellPos c{city_->arrival.x + static_cast<int>(std::lround(std::cos(way) * static_cast<float>(r))),
                            city_->arrival.y + static_cast<int>(std::lround(std::sin(way) * static_cast<float>(r))), 0};
            const auto people = things_->registry().view<const StoryPerson, const Position>();
            const bool taken = std::any_of(people.begin(), people.end(), [&](Entity e) { return cellOf(things_->registry().get<Position>(e)) == c; });
            if (map_.walkable(c) && !taken) {
                out.cell = c;
                out.x = static_cast<float>(c.x) + 0.5f;
                out.y = static_cast<float>(c.y) + 0.5f;
                return true;
            }
        }
    }
    return false;
}

Entity Sim::storyPerson(const std::string& key) const {
    for (const auto [e, person] : things_->registry().view<const StoryPerson>().each()) {
        if (person.key == key && things_->spawned(e)) {
            return e;
        }
    }
    return kNoEntity;
}

StoryCityState Sim::storyCity(const std::string& goal, const std::string& who, const std::string& scene) {
    StoryCityState out;
    if (goal == "Heard") {
        for (const OtherMap& m : otherMaps_) {
            if (const Entity heard = m.sim->storyPerson(who); heard != kNoEntity) {
                m.sim->things_->registry().get<StoryPerson>(heard).talked = false;
            }
        }
        return out;
    }
    out.tile = storyCityTile(scene);
    out.exists = out.tile >= 0;
    if (!out.exists) {
        return out;
    }
    const Traveller she = findTraveller();
    const bool up = she.pawn != kNoEntity && !she.from->health_->incapacitated(she.pawn);
    if (goal == "Leave") {
        out.done = up && !cityDistrictAt(*world_, *defs_, she.tile).any();
        return out;
    }
    Sim* const there = otherMap(out.tile);
    CrowdPlace place;
    const bool named = !who.empty() && there != nullptr && there->storyPlace(who, place);
    if (named) {
        out.placed = true;
        out.x = place.x;
        out.y = place.y;
    }
    if (goal == "Visit") {
        out.done = up && she.tile == out.tile;
        return out;
    }
    if (goal == "Carry" || goal == "Deliver") {  // the prisoner goes along: wherever that is (StoryMission.cpp)
        for (size_t i = 0; i <= otherMaps_.size(); ++i) {
            Sim& map = i < otherMaps_.size() ? *otherMaps_[i].sim : *this;
            const Entity held = map.storyPerson(who);
            if (held == kNoEntity) {
                continue;
            }
            const entt::registry& there2 = map.things_->registry();
            if (goal == "Deliver") {
                out.done = there2.get<StoryPerson>(held).talked;
                return out;
            }
            out.done = there2.all_of<Rider>(held);
            const Position& lies = there2.get<Position>(held);
            out.placed = true;
            out.tile = i < otherMaps_.size() ? otherMaps_[i].tile : homeTile();
            out.x = lies.x;
            out.y = lies.y;
        }
        return out;
    }
    const Entity person = there != nullptr ? there->storyPerson(who) : kNoEntity;
    if (person == kNoEntity) {
        return out;
    }
    entt::registry& reg = there->things_->registry();
    const Position& at = reg.get<Position>(person);
    out.placed = true;
    out.x = at.x;
    out.y = at.y;
    if (up && she.from == there) {
        const Position& hers = reg.get<Position>(she.pawn);
        out.near = hers.level == at.level && std::hypot(hers.x - at.x, hers.y - at.y) <= kStoryCityTalkM;
    }
    out.done = goal == "Seize" ? reg.get<StoryPerson>(person).bound : goal == "Talk" && reg.get<StoryPerson>(person).talked;
    return out;
}

bool Sim::storyUsable(const QuestSystem& story, Entity pawn, Entity thing, std::string& label, std::string& error) const {
    const entt::registry& reg = things_->registry();
    const StoryPerson* person = reg.valid(thing) ? reg.try_get<StoryPerson>(thing) : nullptr;
    if (person == nullptr) {
        return false;
    }
    const std::string goal = story.wantsPerson(person->key);
    const Colonist* she = reg.try_get<Colonist>(pawn);
    if (goal.empty() || she == nullptr || !she->protagonist) {
        return false;
    }
    label = (goal == "Choose" ? "answer " : goal == "Seize" ? "tie up and search " : "speak to ") + reg.get<Colonist>(thing).firstName + " " + reg.get<Colonist>(thing).lastName;
    if (trade_->hostile(trade_->factionOf(thing))) {
        error = "not while the guards are shooting";
    } else if (goal == "Carry" || goal == "Deliver") {
        return false;  // carried and seated like anybody who is down
    } else if (goal == "Talk" && enemyNear(pawn, kStoryCityFoeM, true)) {
        error = "not with an armed guard in the room";
    }
    return true;
}

bool Sim::storyUse(const QuestSystem& story, Entity pawn, Entity thing, std::string& error) {
    std::string label;
    if (!storyUsable(story, pawn, thing, label, error) || !error.empty()) {
        return false;
    }
    if (story.wantsPerson(things_->registry().get<StoryPerson>(thing).key) == "Seize") {
        return storyBind(pawn, thing);
    }
    StoryPerson& person = things_->registry().get<StoryPerson>(thing);
    if (story.wantsPerson(person.key) != "Talk") {
        error = "choose what to answer";
        return false;
    }
    person.talked = true;  // the story sees it at its next look
    return true;
}

bool Sim::storyTalk(const std::string& scene, const std::string& who) {
    for (const OtherMap& m : otherMaps_) {
        std::vector<Entity> people;  // `who` may name several, with commas between
        bool all = true;
        for (size_t at = 0; all && at <= who.size();) {
            const size_t end = std::min(who.find(',', at), who.size());
            const Entity person = m.sim->storyPerson(who.substr(at, end - at));
            all = person != kNoEntity;
            people.push_back(person);
            at = end + 1;
        }
        if (all) {
            std::string ignored;
            return startTalk(scene, people, ignored);
        }
    }
    return false;
}

bool Sim::storyPose(Entity pawn, CityPose& out) const {
    const entt::registry& reg = things_->registry();
    const StoryPerson* person = city_ ? reg.try_get<StoryPerson>(pawn) : nullptr;
    const Fighter* f = person != nullptr ? reg.try_get<Fighter>(pawn) : nullptr;
    CrowdPlace place;
    if (f == nullptr || f->walk != 0 || !storyPlace(person->key, place) || !(cellOf(reg.get<Position>(pawn)) == place.cell)) {
        return false;
    }
    out.act = place.act;
    const Position& at = reg.get<Position>(pawn);
    out.x = place.seatM > 0.0f ? place.x : at.x;
    out.y = place.seatM > 0.0f ? place.y : at.y;
    out.seatM = place.seatM;
    const float yaw = (place.yaw - 90.0f) * kStoryCityRad;  // the rules' people look along their own -Y
    out.faceX = std::cos(yaw);
    out.faceY = std::sin(yaw);
    return true;
}

bool Sim::storySilver(int count, bool really) {
    std::vector<Sim*> maps{this};
    if (const Traveller she = findTraveller(); she.from != nullptr && she.from != this) {
        maps.insert(maps.begin(), she.from);  // what was brought along first
    }
    int have = 0;
    for (const Sim* map : maps) {
        have += map == this ? map->trade_->silverOnMap() : map->storySilverBrought();
    }
    if (have < count) {
        return false;
    }
    for (Sim* map : maps) {
        const int part = std::min(count, map == this ? map->trade_->silverOnMap() : map->storySilverBrought());
        std::string ignored;
        if (really && part > 0 && !map->trade_->paySilver(part, ignored)) {
            return false;
        }
        count -= part;
    }
    return true;
}

// Silver on the ground of another map that the player's side may call its own: none of a town's.
int Sim::storySilverBrought() const { return city_ ? 0 : trade_->silverOnMap(); }

void Sim::stepStoryCity() {
    if (settings_.world.visit || world_ == nullptr || time_.seconds % kStoryCityEvery != 0) {
        return;
    }
    const Quest* const quest = quests_->storyQuest();
    const Def* const def = quest != nullptr ? defs_->find("Quests", quest->kind) : nullptr;
    const std::vector<size_t> wanted = def != nullptr && def->has("cast") ? quests_->castNow(*quest, *def) : std::vector<size_t>{};
    const auto path = [](size_t i, const char* field) { return "cast." + std::to_string(i) + "." + field; };
    for (OtherMap& m : otherMaps_) {
        Sim& map = *m.sim;
        if (!map.city_ || map.trade_->hostile(map.cityFaction())) {
            continue;  // no city, or nobody comes out while there is shooting
        }
        entt::registry& reg = map.things_->registry();
        const auto seen = [&](const Position& at) {
            for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
                (void)person;
                if (map.fighters_->factionOf(e) == kPlayerFaction && std::hypot(pos.x - at.x, pos.y - at.y) < kStoryCityUnseenM) {
                    return true;
                }
            }
            return false;
        };
        std::vector<Entity> gone;
        for (const auto [e, person, pos] : reg.view<const StoryPerson, const Position>().each()) {
            const bool stays = std::any_of(wanted.begin(), wanted.end(), [&](size_t i) { return def->text(path(i, "key").c_str()) == person.key; });
            if (!stays && !seen(pos)) {
                gone.push_back(e);
            }
        }
        std::sort(gone.begin(), gone.end());
        for (const Entity e : gone) {
            map.raids_->leaveMap(e);
        }
        for (const size_t i : wanted) {
            const std::string key = def->text(path(i, "key").c_str());
            CrowdPlace place;
            if (storyCityTile(def->text(path(i, "district").c_str())) != m.tile) {
                continue;
            }
            map.storyCastPlace(*def, i);
            if (key == def->text("mission.prisoner") && std::any_of(otherMaps_.begin(), otherMaps_.end(), [&](const OtherMap& o) { return o.sim->storyPerson(key) != kNoEntity; })) {
                continue;  // she is being carried off just now
            }
            if ( map.storyPerson(key) != kNoEntity || !map.storyPlace(key, place)) {
                continue;
            }
            GuestInfo who;
            who.seed = storyCitySeed(quest->kind + def->text(path(i, "as").c_str(), key));  // `as`: the same person somewhere else, later on
            who.first = def->text(path(i, "first").c_str());
            who.nick = def->text(path(i, "nick").c_str(), who.first);
            who.last = def->text(path(i, "last").c_str());
            who.female = def->flag(path(i, "female").c_str());
            std::string error;
            const Entity made = map.trade_->placePerson(def->text(path(i, "kind").c_str()), place.cell, who, static_cast<int>(def->integer(path(i, "age").c_str(), 0)), error);
            if (made != kNoEntity) {
                reg.emplace_or_replace<StoryPerson>(made, StoryPerson{key, false, false});
                if (def->flag(path(i, "bound").c_str())) {
                    (void)map.storyBind(kNoEntity, made);
                }
            }
        }
    }
    if (def != nullptr && def->has("company")) {
        stepCompany(*quest, *def);
    }
}

std::string Sim::cityFaction() const {
    for (const Visit& v : trade_->state().visits) {
        if (v.kind == VisitKind::Settlement) {
            return v.faction;
        }
    }
    return std::string();
}

// Armed company in the city (sneed 2027-01-01): told once that it will be taken as hostile; who goes on with them is shot at, without a
// mark against anybody, but for each of theirs who is killed. Only while a chapter says so (`company` of its def), only when the
// main character is there too: a caravan that comes to trade is nobody's business.
bool Sim::withCompany(const Traveller& she, float metres) const {
    if (she.pawn == kNoEntity) {
        return false;
    }
    const entt::registry& reg = she.from->things_->registry();
    const Position& at = reg.get<Position>(she.pawn);
    for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        if (e != she.pawn && she.from->fighters_->factionOf(e) == kPlayerFaction && !reg.all_of<Prisoner>(e) && !she.from->health_->incapacitated(e) &&
            std::hypot(pos.x - at.x, pos.y - at.y) <= metres) {
            return true;
        }
    }
    return false;
}

void Sim::stepCompany(const Quest& quest, const Def& def) {
    const std::string kind = quest.kind;
    const std::string was = quests_->note(quest, "company");  // "", "told", "fire"
    const std::string sinceText = quests_->note(quest, "companyAt");
    const int64_t since = sinceText.empty() ? 0 : static_cast<int64_t>(std::strtoll(sinceText.c_str(), nullptr, 10));
    const auto become = [&](const std::string& now) {
        quests_->setNote(kind, "company", now);
        quests_->setNote(kind, "companyAt", std::to_string(time_.seconds));
    };
    const auto say = [&](const char* log, const char* text, bool bad) {
        quests_->sayLog(def.text(log));
        quests_->tell(kind, def.text(text), bad);
    };
    const Traveller she = findTraveller();
    const bool inCity = she.pawn != kNoEntity && she.from->city_ != nullptr && cityDistrictAt(*world_, *defs_, she.tile).any();
    bool close = inCity;
    for (int d = 0; d < 8 && !close && she.pawn != kNoEntity && she.tile >= 0 && she.tile != homeTile(); ++d) {
        const int next = world_->neighbour(she.tile, d);
        close = next >= 0 && cityDistrictAt(*world_, *defs_, next).any();
    }
    const bool company = close && withCompany(she, static_cast<float>(def.number("company.withM", 120.0)));
    const int quiet = static_cast<int>(def.integer("company.quietSeconds", 900));
    if (was == "fire") {
        const std::string faction = inCity ? she.from->cityFaction() : std::string();
        if (inCity && company) {
            she.from->trade_->openFire(faction, quiet, static_cast<float>(def.number("company.perKill", -1.0)));
            quests_->setNote(kind, "companyAt", std::to_string(time_.seconds));
        } else if (time_.seconds - since >= quiet) {
            become("");
            say("company.peaceLog", "company.peaceText", false);
        }
        return;
    }
    if (!company) {
        if (!was.empty() && !close) {
            become("");  // away again: next time it is said again
        }
        return;
    }
    if (was.empty()) {
        become("told");
        say("company.warnLog", "company.warnText", true);
        return;
    }
    if (!inCity) {
        quests_->setNote(kind, "companyAt", std::to_string(time_.seconds));  // they only watch, until she comes in with them
        return;
    }
    const std::string faction = she.from->cityFaction();
    if (time_.seconds - since >= static_cast<int64_t>(def.integer("company.graceSeconds", 900)) && !faction.empty() && !she.from->trade_->hostile(faction)) {
        she.from->trade_->openFire(faction, quiet, static_cast<float>(def.number("company.perKill", -1.0)));
        become("fire");
        say("company.fireLog", "company.fireText", true);
    }
}

// What to say before she goes to one of the city's tiles with others (fast travel): empty when nothing is wrong with it. Going anyway
// counts as having been told.
std::string Sim::companyWarning(int tile) const {
    const Quest* const quest = quests_->storyQuest();
    const Def* const def = quest != nullptr ? defs_->find("Quests", quest->kind) : nullptr;
    return def != nullptr && world_ != nullptr && cityDistrictAt(*world_, *defs_, tile).any() ? def->text("company.warnText") : std::string();
}

void Sim::companyTold() {
    if (const Quest* const quest = quests_->storyQuest(); quest != nullptr && quests_->note(*quest, "company").empty()) {
        const std::string kind = quest->kind;
        quests_->setNote(kind, "company", "told");
        quests_->setNote(kind, "companyAt", std::to_string(time_.seconds));
    }
}

}  // namespace colony
