// Feasts, weddings, harvest suppers and holidays (docs/design/gatherings.md).
#include "ColonySim/Gatherings.h"

#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/RoomStats.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Spoilage.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr int kGatherTableReach = 8;      // cells from the site: chairs at tables that far join in
constexpr int kGatherFloorReach = 12;     // where the open ground beside it is looked for
constexpr int kGatherGuestMeals = 4;      // laid for guests who have been asked
constexpr float kGatherPlayerNearM = 14.0f;
constexpr int kGatherOldEnough = 18;      // for beer
constexpr float kGatherWetRain = 0.2f;
constexpr float kGatherColdest = -5.0f;  // nobody sits down to an evening in air colder than this (ours)...
constexpr float kGatherHottest = 45.0f;  // ...or hotter than this
constexpr int kGatherSeatsKept = 60;

const char* const kGatherStates[] = {"planned", "preparing", "underway", "clearing"};
const char* const kGatherActs[] = {"Eat", "Vows", "Names", "Dance", "Throw", "Splash", "Mingle"};
const char* const kGatherOutcomes[] = {"none", "sour", "flat", "good", "great"};
const char* const kGatherThoughts[] = {"", "GatheringSour", "GatheringFlat", "GatheringGood", "GatheringGreat"};
const char* const kGatherWent[] = {"", "It went badly.", "It was a dull evening.", "It was a good evening.", "They'll be talking about it for a while."};

void gatherReplace(std::string& text, const char* slot, const std::string& with) {
    const std::string key = slot;
    for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + with.size())) {
        text.replace(at, key.size(), with);
    }
}

std::string gatherCapital(std::string text) {
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

// What is said or written, from the data: one wording, or several of which each gathering takes one. Kept a line each.
std::string gatherWordings(const Def& def, const std::string& path) {
    const size_t count = def.count(path.c_str());
    if (count == 0) {
        return def.text(path.c_str());
    }
    std::string out;
    for (size_t i = 0; i < count; ++i) {
        out += (i > 0 ? "\n" : "") + def.textAt(path.c_str(), i);
    }
    return out;
}

// The next one round, so two feasts running never read the same.
std::string gatherWording(const std::string& wordings, size_t turn) {
    const size_t count = static_cast<size_t>(std::count(wordings.begin(), wordings.end(), '\n')) + 1;
    size_t from = 0;
    for (size_t skip = turn % count; skip > 0; --skip) {
        from = wordings.find('\n', from) + 1;
    }
    return wordings.substr(from, wordings.find('\n', from) - from);
}

float gatherTaste(int tier) {
    return tier >= 3 ? 1.0f : tier == 2 ? 0.8f : tier == 1 ? 0.5f : 0.15f;
}

void gatherFace(GatherPlace& p, float x, float y) {
    const float dx = x - (static_cast<float>(p.cell.x) + 0.5f);
    const float dy = y - (static_cast<float>(p.cell.y) + 0.5f);
    const float d = std::hypot(dx, dy);
    p.faceX = d > 0.01f ? dx / d : 0.0f;
    p.faceY = d > 0.01f ? dy / d : 0.0f;
}

bool gatherIsTable(const Def& def) { return def.flag("building.isTable"); }

}  // namespace

const char* gatherStateName(GatherState state) { return kGatherStates[static_cast<size_t>(state) % std::size(kGatherStates)]; }
const char* gatherActName(GatherAct act) { return kGatherActs[static_cast<size_t>(act) % std::size(kGatherActs)]; }
const char* gatherOutcomeName(GatherOutcome outcome) { return kGatherOutcomes[static_cast<size_t>(outcome) % std::size(kGatherOutcomes)]; }

bool gatherActFromName(const std::string& name, GatherAct& out) {
    for (size_t i = 0; i < std::size(kGatherActs); ++i) {
        if (name == kGatherActs[i]) {
            out = static_cast<GatherAct>(i);
            return true;
        }
    }
    return false;
}

GatheringRules GatheringRules::read(const DefDatabase& defs) {
    GatheringRules r;
    const Def* d = defs.find("Rules", "GatheringRules");
    if (d == nullptr) {
        return r;
    }
    r.present = true;
    const auto whole = [&](const char* name, int fallback, int least) { return std::max(least, static_cast<int>(d->integer(name, fallback))); };
    const auto real = [&](const char* name, float fallback) { return static_cast<float>(d->number(name, static_cast<double>(fallback))); };
    r.prepareHours = whole("prepareHours", r.prepareHours, 1);
    r.guestHours = whole("guestHours", r.guestHours, 0);
    r.latestStartHour = whole("latestStartHour", r.latestStartHour, 0);
    r.giveUpDays = whole("giveUpDays", r.giveUpDays, 0);
    r.feastGapDays = whole("feastGapDays", r.feastGapDays, 0);
    r.clearHours = whole("clearHours", r.clearHours, 0);
    r.gatherMinutes = whole("gatherMinutes", r.gatherMinutes, 1);
    r.harvestGapDays = whole("harvest.gapDays", r.harvestGapDays, 1);
    r.harvestPicked = whole("harvest.picked", r.harvestPicked, 1);
    r.harvestPerPerson = whole("harvest.perPerson", r.harvestPerPerson, 0);
    r.larderPerPerson = whole("larderPerPerson", r.larderPerPerson, 0);
    r.reachM = real("reachM", r.reachM);
    r.mostPeople = whole("mostPeople", r.mostPeople, 2);
    r.hangSeconds = real("hangSeconds", r.hangSeconds);
    r.laySeconds = real("laySeconds", r.laySeconds);
    r.joyPerHour = real("joyPerHour", r.joyPerHour);
    r.polesWanted = whole("poles", r.polesWanted, 0);
    r.foodShare = real("quality.food", r.foodShare);
    r.cameShare = real("quality.came", r.cameShare);
    r.placeShare = real("quality.place", r.placeShare);
    r.musicShare = real("quality.music", r.musicShare);
    r.drinkShare = real("quality.drink", r.drinkShare);
    r.toastBonus = real("quality.toast", r.toastBonus);
    r.guestBonus = real("quality.guests", r.guestBonus);
    r.rainLoss = -real("quality.rain", -r.rainLoss);
    for (int i = 0; i < 4; ++i) {
        const std::string name = kGatherOutcomes[i + 1];
        r.weights[i] = std::max(0.0f, real(("weights." + name).c_str(), r.weights[i]));
        r.guestGoodwill[i] = real(("goodwill." + name).c_str(), r.guestGoodwill[i]);
    }
    r.insultGoodwill = real("goodwill.insult", r.insultGoodwill);
    r.ownHolidayGoodwill = real("goodwill.ownHoliday", r.ownHolidayGoodwill);
    r.mishapChance = real("mishapChance", r.mishapChance);
    for (const std::string& key : d->keys("mishaps")) {
        const std::string at = "mishaps." + key + ".";
        r.mishaps.push_back(GatherMishap{key, real((at + "weight").c_str(), 1.0f), real((at + "quality").c_str(), 0.0f), gatherWordings(*d, at + "says")});
    }
    r.coldFeetBelow = real("coldFeet.below", r.coldFeetBelow);
    r.coldFeetChance = real("coldFeet.chance", r.coldFeetChance);
    r.togetherOpinion = real("together.opinion", r.togetherOpinion);
    r.togetherDays = real("together.days", r.togetherDays);
    r.peaceOpinion = real("peace.opinion", r.peaceOpinion);
    r.peaceDays = real("peace.days", r.peaceDays);
    r.peaceChance = real("peace.chance", r.peaceChance);
    r.inviteFrom = real("inviteFrom", r.inviteFrom);
    for (const std::string& key : d->keys("gifts")) {
        r.gifts.emplace_back(key, whole(("gifts." + key).c_str(), 1, 1));
    }
    return r;
}

GatheringSystem::GatheringSystem(Sim& sim) : sim_(sim), rules_(GatheringRules::read(*sim.defs_)) {
    for (const DefId id : sim.defs_->idsOfKind("Gatherings")) {
        const Def& d = sim.defs_->get(id);
        GatherKind k;
        k.defName = d.defName();
        k.label = d.label();
        k.when = d.text("when", "call");
        k.notice = gatherWordings(d, "notice");
        k.about = d.text("about");
        k.day = k.when == "holiday" ? static_cast<int>(d.integer("day", -1)) : -1;
        k.startHour = std::clamp(static_cast<int>(d.integer("startHour", k.startHour)), 0, 23);
        k.minPeople = std::max(1, static_cast<int>(d.integer("minPeople", k.minPeople)));
        k.drinksEach = static_cast<float>(d.number("drinksEach", 1.0));
        k.foodNeeded = d.flag("foodNeeded", true);
        for (size_t i = 0; i < d.count("acts"); ++i) {
            const std::string at = "acts." + std::to_string(i) + ".";
            GatherActDef a;
            if (gatherActFromName(d.text((at + "act").c_str()), a.act)) {
                a.minutes = std::max(1, static_cast<int>(d.integer((at + "minutes").c_str(), a.minutes)));
                a.says = gatherWordings(d, at + "says");
                k.acts.push_back(std::move(a));
            }
        }
        if (!k.acts.empty()) {
            kinds_.push_back(std::move(k));
        }
    }
}

const GatherKind* GatheringSystem::kindOf(const std::string& defName) const {
    const auto at = std::find_if(kinds_.begin(), kinds_.end(), [&](const GatherKind& k) { return k.defName == defName; });
    return at != kinds_.end() ? &*at : nullptr;
}

// ---- Small helpers ------------------------------------------------------------------------------

int64_t GatheringSystem::now() const { return sim_.time_.seconds; }

double GatheringSystem::unit(uint64_t salt, uint64_t who) const {
    const uint64_t id = state_.book.empty() ? state_.next : state_.book.front().id;
    uint64_t h = splitMix64(sim_.settings_.seed ^ 0x6A7E9F1DULL);
    h = splitMix64(h ^ id);
    h = splitMix64(h ^ static_cast<uint64_t>(now()));
    h = splitMix64(h ^ (salt * 0x9E3779B97F4A7C15ULL) ^ who);
    return static_cast<double>(h >> 11) / static_cast<double>(1ULL << 53);
}

Gathering* GatheringSystem::front() { return state_.book.empty() ? nullptr : &state_.book.front(); }

Gathering* GatheringSystem::find(uint32_t id) {
    const auto at = std::find_if(state_.book.begin(), state_.book.end(), [&](const Gathering& g) { return g.id == id; });
    return at != state_.book.end() ? &*at : nullptr;
}

const Gathering* GatheringSystem::current() const {
    return state_.book.empty() || state_.book.front().state == GatherState::Planned ? nullptr : &state_.book.front();
}

const GatherPlace* GatheringSystem::placeOf(Entity pawn) const {
    const Gathering* g = current();
    if (g == nullptr || g->state != GatherState::Underway) {
        return nullptr;
    }
    const auto at = std::find_if(g->places.begin(), g->places.end(), [&](const GatherPlace& p) { return p.who == pawn; });
    return at != g->places.end() ? &*at : nullptr;
}

GatherAct GatheringSystem::actNow() const {
    const Gathering* g = current();
    const GatherKind* k = g != nullptr ? kindOf(g->kind) : nullptr;
    return k != nullptr && g->act >= 0 && g->act < static_cast<int>(k->acts.size()) ? k->acts[static_cast<size_t>(g->act)].act : GatherAct::Mingle;
}

// Everybody of ours who is on the map and might be asked, able to come this minute or not.
int GatheringSystem::people() const {
    const entt::registry& reg = sim_.things_->registry();
    int n = 0;
    for (const Entity pawn : reg.view<const Worker, const Position>()) {
        n += sim_.facilities_->isColonist(pawn) && !reg.any_of<Slave>(pawn) && !sim_.health_->incapacitated(pawn) ? 1 : 0;
    }
    return n;
}

bool GatheringSystem::danger() const {
    if (sim_.homeAttacked()) {
        return true;
    }
    const auto fighters = sim_.things_->registry().view<const Fighter, const Position>();
    return std::any_of(fighters.begin(), fighters.end(),
                       [this](Entity e) { return sim_.killSideOf(e) == Sim::KillSide::Enemy && !sim_.health_->incapacitated(e); });
}

// Something else is going on, or is about to: this waits.
bool GatheringSystem::busy(std::string* why) const {
    if (sim_.underWay(why)) {
        return true;
    }
    if (sim_.raids_->raidDue(4 * kSecondsPerHour)) {
        if (why != nullptr) {
            *why = "an attack is on its way";
        }
        return true;
    }
    if (danger()) {
        if (why != nullptr) {
            *why = "enemies are about";
        }
        return true;
    }
    return false;
}

bool GatheringSystem::canCome(Entity pawn) const {
    const entt::registry& reg = sim_.things_->registry();
    if (!sim_.things_->spawned(pawn) || !sim_.facilities_->isColonist(pawn) || sim_.health_->incapacitated(pawn) ||
        reg.any_of<Fighter, PlayerControl, SocialFight, Slave>(pawn)) {
        return false;
    }
    const Worker* worker = reg.try_get<Worker>(pawn);
    if (worker == nullptr || jobIsLyingDown(worker->job) || worker->job.type == JobType::Operate || worker->job.type == JobType::TendPatient ||
        worker->job.type == JobType::BedRest) {
        return false;
    }
    std::string ignored;
    return sim_.jobs_->takesOrders(pawn, ignored);
}

std::vector<Entity> GatheringSystem::guestsFree() const {
    std::vector<Entity> out;
    for (const Entity pawn : sim_.things_->registry().view<const Worker, const Position>()) {
        if (canCome(pawn)) {
            out.push_back(pawn);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string GatheringSystem::nameOf(Entity pawn) const { return pawn == kNoEntity ? std::string("Somebody") : sim_.feedName(pawn); }

std::string GatheringSystem::factionLabel(const std::string& faction) const {
    const Def* d = sim_.defs_->find("Factions", faction);
    return d != nullptr ? d->label() : faction;
}

std::string GatheringSystem::whenWords(int64_t at) const {
    const int64_t days = at / kSecondsPerDay - sim_.time_.day();
    return days <= 0 ? "today" : days == 1 ? "tomorrow" : "in " + std::to_string(days) + " days";
}

std::string GatheringSystem::words(std::string text, const Gathering& g) const {
    const entt::registry& reg = sim_.things_->registry();
    std::string place = "the table";
    if (reg.valid(g.site) && reg.all_of<Thing>(g.site)) {
        place = "the " + sim_.defs_->get(reg.get<Thing>(g.site).def).label();
    }
    gatherReplace(text, "{a}", nameOf(g.a));
    gatherReplace(text, "{b}", nameOf(g.b));
    gatherReplace(text, "{speaker}", nameOf(g.speaker));
    gatherReplace(text, "{place}", place);
    gatherReplace(text, "{guests}", factionLabel(g.guests));
    gatherReplace(text, "{day}", whenWords(g.startAt));
    gatherReplace(text, "{hour}", std::to_string(g.startAt % kSecondsPerDay / kSecondsPerHour) + ":00");
    gatherReplace(text, "{meals}", std::to_string(g.mealsWanted > 0 ? g.mealsWanted : people() + (g.guests.empty() ? 0 : kGatherGuestMeals)));
    gatherReplace(text, "{picked}", std::to_string(state_.picked));
    gatherReplace(text, "{count}", std::to_string(g.came.size()));
    return gatherCapital(std::move(text));
}

// 0 paste, 1 simple, 2 fine, 3 lavish; -1 not a meal.
int GatheringSystem::mealTier(const std::string& def) const {
    const Def* d = sim_.defs_->find("Things", def);
    if (d == nullptr) {
        return -1;
    }
    const std::string rank = d->text("ingestible.preferability");
    return rank == "MealLavish" ? 3 : rank == "MealFine" ? 2 : rank == "MealSimple" ? 1 : rank == "MealAwful" ? 0 : -1;
}

bool GatheringSystem::isDrink(const std::string& def) const { return def == "Beer"; }

int GatheringSystem::mealsInStore() const {
    const entt::registry& reg = sim_.things_->registry();
    std::vector<int8_t> tier(sim_.defs_->size(), int8_t{-2});
    int n = 0;
    for (const auto [item, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        int8_t& t = tier[thing.def.value];
        if (t == -2) {
            t = static_cast<int8_t>(mealTier(sim_.defs_->get(thing.def).defName()));
        }
        n += t >= 0 && !reg.all_of<Forbidden>(item) ? stack.count : 0;
    }
    return n;
}

void GatheringSystem::letter(const Gathering& g, const std::string& text, bool good) const {
    Event e;
    e.type = EventType::Letter;
    e.def = sim_.defs_->idOf("Gatherings", g.kind);
    e.message = text;
    e.count = static_cast<int>(good ? LetterKind::PositiveEvent : LetterKind::NeutralEvent);
    e.thing = g.site;
    const entt::registry& reg = sim_.things_->registry();
    if (reg.valid(g.site) && reg.all_of<Position>(g.site)) {
        e.cell = cellOf(reg.get<Position>(g.site));
    }
    sim_.events_.push_back(std::move(e));
}

void GatheringSystem::write(Gathering& g, const std::string& line) const {
    if (!line.empty() && g.lines.size() < 12) {
        g.lines.push_back(line);
    }
}

std::vector<Entity> GatheringSystem::visitors(const Gathering& g) const {
    const Visit* visit = g.visit != 0 ? sim_.trade_->find(g.visit) : nullptr;
    std::vector<Entity> out;
    if (visit != nullptr && visit->phase == VisitPhase::Staying) {
        for (const Entity m : visit->members) {
            if (sim_.things_->spawned(m) && !sim_.health_->incapacitated(m)) {
                out.push_back(m);
            }
        }
    }
    return out;
}

// ---- Where --------------------------------------------------------------------------------------

// Free cells at `from` to `to` rings round a cell, nearest first, that somebody can walk to.
std::vector<CellPos> GatheringSystem::openRound(CellPos centre, int from, int to) const {
    std::vector<CellPos> out;
    const Map& map = sim_.map_;
    for (int ring = from; ring <= to; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                const CellPos c{centre.x + dx, centre.y + dy, centre.level};
                if (std::max(std::abs(dx), std::abs(dy)) == ring && map.inBounds(c) && map.walkable(c) && map.buildingAt(c) == kNoEntity &&
                    map.obstacleDm(c) == 0 && !map.isDoor(c)) {
                    out.push_back(c);
                }
            }
        }
    }
    return out;
}

// Chairs drawn up to the site's table and the tables round it, nearest first.
std::vector<CellPos> GatheringSystem::seatsBy(const Gathering& g) const {
    std::vector<CellPos> out;
    const entt::registry& reg = sim_.things_->registry();
    if (!sim_.things_->spawned(g.site)) {
        return out;
    }
    const Map& map = sim_.map_;
    const CellPos from = cellOf(reg.get<Position>(g.site));
    for (const auto [chair, thing, footprint, pos] : reg.view<const Thing, const Footprint, const Position>().each()) {
        const CellRect rect = footprint.rect();
        if (rect.level != from.level || std::abs(rect.minX - from.x) > kGatherTableReach || std::abs(rect.minY - from.y) > kGatherTableReach ||
            reg.any_of<Toppled, Unowned, ConstructionSite>(chair) || !sim_.defs_->get(thing.def).flag("building.isSittable")) {
            continue;
        }
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                const CellPos around[4] = {{x + 1, y, c.level}, {x - 1, y, c.level}, {x, y + 1, c.level}, {x, y - 1, c.level}};
                const bool atTable = std::any_of(std::begin(around), std::end(around), [&](CellPos n) {
                    const Entity b = map.inBounds(n) ? map.buildingAt(n) : kNoEntity;
                    return b != kNoEntity && !reg.any_of<Toppled>(b) && gatherIsTable(sim_.defs_->get(reg.get<Thing>(b).def));
                });
                if (atTable && map.walkable(c)) {
                    out.push_back(c);
                }
            }
        }
    }
    const auto dist = [&](CellPos c) { return (c.x - from.x) * (c.x - from.x) + (c.y - from.y) * (c.y - from.y); };
    std::sort(out.begin(), out.end(), [&](CellPos p, CellPos q) {
        const int dp = dist(p);
        const int dq = dist(q);
        return dp != dq ? dp < dq : p.y != q.y ? p.y < q.y : p.x < q.x;
    });
    if (out.size() > static_cast<size_t>(kGatherSeatsKept)) {
        out.resize(static_cast<size_t>(kGatherSeatsKept));
    }
    return out;
}

bool GatheringSystem::chooseSite(Gathering& g, std::string& error) const {
    const entt::registry& reg = sim_.things_->registry();
    const std::vector<Entity> free = guestsFree();
    CellPos from;
    bool someone = false;
    if (!free.empty()) {
        from = cellOf(reg.get<Position>(free.front()));
        someone = true;
    }
    const auto usable = [&](Entity b) {
        if (!sim_.things_->spawned(b) || !reg.all_of<Thing, Footprint>(b) || reg.any_of<Toppled, Unowned, ConstructionSite>(b)) {
            return false;
        }
        const Def& def = sim_.defs_->get(reg.get<Thing>(b).def);
        if (!gatherIsTable(def) && def.defName() != "Campfire") {
            return false;
        }
        const std::vector<CellPos> open = openRound(cellOf(reg.get<Position>(b)), 1, 3);
        return !open.empty() && (!someone || std::any_of(open.begin(), open.end(), [&](CellPos c) { return sim_.jobs_->canReach(from, c); }));
    };
    if (usable(g.site)) {
        return true;
    }
    std::vector<Entity> all;
    for (const Entity b : reg.view<const Thing, const Footprint, const Position>()) {
        const Def& def = sim_.defs_->get(reg.get<Thing>(b).def);
        if (gatherIsTable(def) || def.defName() == "Campfire") {
            all.push_back(b);
        }
    }
    std::sort(all.begin(), all.end());
    Entity best = kNoEntity;
    float bestScore = 0.0f;
    for (const Entity b : all) {
        if (!usable(b)) {
            continue;
        }
        Gathering trial;
        trial.site = b;
        const CellRect rect = reg.get<Footprint>(b).rect();
        const RoomStatValues* stats = sim_.roomStats_->statsOf(sim_.rooms_->roomAtLast(openRound(cellOf(reg.get<Position>(b)), 1, 3).front()));
        const float score = 1.0f + 10.0f * static_cast<float>(seatsBy(trial).size()) + static_cast<float>(rect.sizeX * rect.sizeY) +
                            (stats != nullptr ? std::clamp(stats->impressiveness, 0.0f, 100.0f) * 0.4f : 0.0f);
        if (best == kNoEntity || score > bestScore) {
            best = b;
            bestScore = score;
        }
    }
    if (best == kNoEntity) {
        error = "there is no table or campfire anybody can get to";
        return false;
    }
    g.site = best;
    return true;
}

// The emptiest ground near the site: for the dance, the vows and the buckets.
void GatheringSystem::chooseFloor(Gathering& g) const {
    const entt::registry& reg = sim_.things_->registry();
    const CellPos site = cellOf(reg.get<Position>(g.site));
    const std::vector<CellPos> beside = openRound(site, 1, 3);
    const Map& map = sim_.map_;
    g.floor = beside.empty() ? site : beside.front();
    int bestScore = -1000000;
    for (const CellPos c : openRound(site, 2, kGatherFloorReach)) {
        if ((c.x + c.y) % 2 != 0 || beside.empty() || !sim_.jobs_->canReach(beside.front(), c)) {
            continue;
        }
        int open = 0;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                open += map.inBounds(n) && map.walkable(n) && map.buildingAt(n) == kNoEntity && map.obstacleDm(n) == 0 ? 1 : 0;
            }
        }
        const int away = std::max(std::abs(c.x - site.x), std::abs(c.y - site.y));
        const bool sameSky = (map.roof(c) == Roof::None) == (map.roof(beside.front()) == Roof::None);
        const int score = open * 3 - away * 2 + (sameSky ? 10 : 0);
        if (score > bestScore) {
            bestScore = score;
            g.floor = c;
        }
    }
}

void GatheringSystem::choosePoles(Gathering& g) const {
    g.poles.clear();
    g.polesUp = 0;
    const int wanted = rules_.polesWanted;
    for (int i = 0; i < wanted; ++i) {
        const double turn = 6.283185307179586 * static_cast<double>(i) / static_cast<double>(wanted);
        const CellPos at{g.floor.x + static_cast<int>(std::lround(5.0 * std::cos(turn))), g.floor.y + static_cast<int>(std::lround(5.0 * std::sin(turn))),
                         g.floor.level};
        for (const CellPos c : openRound(at, 0, 2)) {
            const bool apart = std::none_of(g.poles.begin(), g.poles.end(), [&](CellPos p) { return std::abs(p.x - c.x) + std::abs(p.y - c.y) < 3; });
            const int fromMiddle = std::max(std::abs(c.x - g.floor.x), std::abs(c.y - g.floor.y));
            if (apart && fromMiddle >= 3 && sim_.jobs_->canReach(g.floor, c)) {
                g.poles.push_back(c);
                break;
            }
        }
    }
}

// ---- The book -----------------------------------------------------------------------------------

Gathering* GatheringSystem::enter(Gathering g) {
    g.id = state_.next++;
    const uint32_t id = g.id;
    const auto at = std::find_if(state_.book.begin(), state_.book.end(),
                                 [&](const Gathering& o) { return o.state == GatherState::Planned && o.startAt > g.startAt; });
    state_.book.insert(at, std::move(g));
    return find(id);
}

// The next evening nothing else is on, with time to get ready.
int64_t GatheringSystem::eveningFor(const GatherKind& kind, int64_t from) const {
    const int64_t today = from / kSecondsPerDay;
    const int64_t lead = std::min(rules_.prepareHours, 3) * kSecondsPerHour;
    for (int64_t day = today; day < today + 12; ++day) {
        const int64_t at = day * kSecondsPerDay + kind.startHour * kSecondsPerHour;
        const bool taken = std::any_of(state_.book.begin(), state_.book.end(), [&](const Gathering& g) { return g.startAt / kSecondsPerDay == day; });
        const bool holiday = state_.holidays && std::any_of(kinds_.begin(), kinds_.end(), [&](const GatherKind& k) {
            return k.day >= 0 && k.day == static_cast<int>(day % kDaysPerYear) && day >= 3;
        });
        if (at - from >= lead && !taken && !holiday) {
            return at;
        }
    }
    return (today + 12) * kSecondsPerDay + kind.startHour * kSecondsPerHour;
}

std::vector<std::string> GatheringSystem::friendsToAsk() const {
    std::vector<std::pair<float, std::string>> found;
    for (const DefId id : sim_.defs_->idsOfKind("Factions")) {
        const Def& f = sim_.defs_->get(id);
        const float goodwill = sim_.trade_->goodwill(f.defName());
        if (f.flag("canVisit") && !sim_.trade_->hostile(f.defName()) && goodwill >= rules_.inviteFrom) {
            found.emplace_back(-goodwill, f.defName());
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (auto& [ignored, name] : found) {
        out.push_back(std::move(name));
    }
    return out;
}

std::string GatheringSystem::factionHoliday(const std::string& faction, int dayOfYear) const {
    // The beliefs file: one Customs def for each faction, named after it or with `faction`, and its `holidays`.
    for (const DefId id : sim_.defs_->idsOfKind("Customs")) {
        const Def& d = sim_.defs_->get(id);
        if (faction.empty() || d.text("faction", d.defName()) != faction) {
            continue;
        }
        for (size_t i = 0; i < d.count("holidays"); ++i) {
            const std::string at = "holidays." + std::to_string(i) + ".";
            if (static_cast<int>(d.integer((at + "day").c_str(), -1)) == dayOfYear) {
                return d.text((at + "name").c_str(), d.text((at + "label").c_str()));
            }
        }
    }
    return std::string();
}

std::string GatheringSystem::whyNot(const std::string& kind) const {
    const GatherKind* k = kindOf(kind);
    if (k == nullptr || !rules_.present) {
        return "nobody here knows that one";
    }
    if (k->when != "call") {
        return "that one comes when it comes";
    }
    if (std::any_of(state_.book.begin(), state_.book.end(), [](const Gathering& g) { return g.state != GatherState::Clearing; })) {
        return "there is one in the book already";
    }
    if (people() < k->minPeople) {
        return "it takes " + std::to_string(k->minPeople) + " people to make a party";
    }
    const int64_t next = state_.lastAt >= 0 ? state_.lastAt + rules_.feastGapDays * kSecondsPerDay : 0;
    if (now() < next) {
        const int64_t days = (next - now() + kSecondsPerDay - 1) / kSecondsPerDay;
        return "they are still full from the last one (" + std::to_string(days) + (days == 1 ? " day)" : " days)");
    }
    Gathering trial;
    std::string error;
    return chooseSite(trial, error) ? std::string() : error;
}

bool GatheringSystem::plan(const std::string& kind, const std::string& guests, std::string& error) {
    error = whyNot(kind);
    if (!error.empty()) {
        return false;
    }
    if (!guests.empty()) {
        const std::vector<std::string> friends = friendsToAsk();
        if (std::find(friends.begin(), friends.end(), guests) == friends.end()) {
            error = "they wouldn't come";
            return false;
        }
    }
    const GatherKind* k = kindOf(kind);
    Gathering g;
    g.kind = k->defName;
    g.title = gatherCapital(k->label);
    g.startAt = eveningFor(*k, now());
    g.guests = guests;
    if (!chooseSite(g, error)) {
        return false;
    }
    Gathering* in = enter(std::move(g));
    letter(*in, words(gatherWording(k->notice, in->id), *in), true);
    return true;
}

bool GatheringSystem::callOff(uint32_t id, std::string& error) {
    Gathering* g = find(id);
    if (g == nullptr || g->state == GatherState::Clearing) {
        error = "there is no such gathering in the book";
        return false;
    }
    drop(*g, "called off");
    return true;
}

bool GatheringSystem::putOff(uint32_t id, std::string& error) {
    Gathering* g = find(id);
    if (g == nullptr || (g->state != GatherState::Planned && g->state != GatherState::Preparing)) {
        error = "it can't be put off any more";
        return false;
    }
    if (!visitors(*g).empty()) {
        error = "the guests are here";
        return false;
    }
    giveBack(*g);
    g->state = GatherState::Planned;
    g->startAt += kSecondsPerDay;
    g->poles.clear();
    g->polesUp = 0;
    std::stable_sort(state_.book.begin(), state_.book.end(), [](const Gathering& x, const Gathering& y) {
        const bool xp = x.state == GatherState::Planned;
        const bool yp = y.state == GatherState::Planned;
        return xp != yp ? !xp : xp && x.startAt < y.startAt;
    });
    return true;
}

bool GatheringSystem::invite(uint32_t id, const std::string& faction, std::string& error) {
    Gathering* g = find(id);
    if (g == nullptr || g->visit != 0 || (g->state != GatherState::Planned && g->state != GatherState::Preparing)) {
        error = "it is too late to change who is asked";
        return false;
    }
    if (!faction.empty()) {
        const std::vector<std::string> friends = friendsToAsk();
        if (std::find(friends.begin(), friends.end(), faction) == friends.end()) {
            error = "they wouldn't come";
            return false;
        }
    }
    g->guests = faction;
    return true;
}

bool GatheringSystem::place(uint32_t id, Entity site, std::string& error) {
    Gathering* g = find(id);
    if (g == nullptr || g->state != GatherState::Planned) {
        error = "the table is being laid already";
        return false;
    }
    Gathering trial;
    trial.site = site;
    if (!chooseSite(trial, error)) {
        return false;
    }
    if (trial.site != site) {
        error = "it has to be a table or a campfire people can get to";
        return false;
    }
    g->site = site;
    return true;
}

bool GatheringSystem::toast(Entity pawn, std::string& error) {
    Gathering* g = front();
    const entt::registry& reg = sim_.things_->registry();
    if (g == nullptr || g->state != GatherState::Underway) {
        error = "nobody is drinking to anything";
        return false;
    }
    if (g->toasted) {
        error = "once was enough";
        return false;
    }
    if (!sim_.things_->spawned(pawn) || !sim_.facilities_->isColonist(pawn) || !sim_.things_->spawned(g->site)) {
        error = "that pawn isn't there";
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const Position& site = reg.get<Position>(g->site);
    if (at.level != site.level || std::hypot(at.x - site.x, at.y - site.y) > kGatherPlayerNearM) {
        error = "too far from the table";
        return false;
    }
    g->toasted = true;
    write(*g, nameOf(pawn) + " raised a cup. Everybody else did too.");
    Event e;
    e.type = EventType::FacilityNote;
    e.thing = g->site;
    e.target = pawn;
    e.def = reg.get<Thing>(g->site).def;
    e.message = nameOf(pawn) + " raises a cup, and " + std::to_string(g->places.size()) + " cups go up.";
    e.cell = cellOf(site);
    sim_.events_.push_back(std::move(e));
    return true;
}

bool GatheringSystem::option(const std::string& what, bool on) {
    bool* which = what == "holidays" ? &state_.holidays : what == "weddings" ? &state_.weddings : what == "harvest" ? &state_.harvest
                  : what == "guests" ? &state_.guests : nullptr;
    if (which == nullptr) {
        return false;
    }
    *which = on;
    return true;
}

bool GatheringSystem::now(const std::string& kind, std::string& error) {
    const GatherKind* k = kindOf(kind);
    if (k == nullptr || !rules_.present) {
        error = "there is no gathering called " + kind;
        return false;
    }
    const std::vector<Entity> free = guestsFree();
    if (free.size() < 2) {
        error = "there have to be two people awake to hold it";
        return false;
    }
    Gathering g;
    g.kind = k->defName;
    g.title = gatherCapital(k->label);
    g.startAt = now();
    if (!chooseSite(g, error)) {
        return false;
    }
    if (k->when == "wedding") {
        // A couple if there is one, else the first two grown-ups who could be.
        for (const bool loose : {false, true}) {
            for (size_t i = 0; i < free.size() && g.a == kNoEntity; ++i) {
                for (size_t j = i + 1; j < free.size() && g.a == kNoEntity; ++j) {
                    const Bond* bond = sim_.social_->bondBetween(free[i], free[j]);
                    const bool fits = loose ? sim_.social_->partner(free[i]) == kNoEntity && sim_.social_->partner(free[j]) == kNoEntity &&
                                                  sim_.social_->attractedTo(free[i], free[j]) && sim_.social_->attractedTo(free[j], free[i])
                                            : bond != nullptr && bond->kind == BondKind::Lover;
                    if (fits) {
                        g.a = free[i];
                        g.b = free[j];
                    }
                }
            }
        }
        if (g.a == kNoEntity) {
            error = "there is nobody here to marry";
            return false;
        }
        g.title = nameOf(g.a) + " and " + nameOf(g.b) + "'s wedding";
    }
    // Whatever was going on is over.
    if (Gathering* other = front(); other != nullptr && other->state != GatherState::Planned) {
        if (other->state != GatherState::Clearing) {
            close(*other, GatherOutcome::None);
        }
        state_.book.erase(state_.book.begin());
    }
    chooseFloor(g);
    choosePoles(g);
    g.polesUp = static_cast<int>(g.poles.size());
    g.mealsWanted = static_cast<int>(free.size());
    g.drinksWanted = static_cast<int>(std::ceil(k->drinksEach * static_cast<float>(free.size())));
    g.laid.push_back(GatherFood{"MealFine", g.mealsWanted, false});
    g.laid.push_back(GatherFood{"Beer", g.drinksWanted, false});
    g.id = state_.next++;
    g.state = GatherState::Preparing;
    state_.book.insert(state_.book.begin(), std::move(g));
    return true;
}

bool GatheringSystem::engaged(Entity a, Entity b) {
    const auto k = std::find_if(kinds_.begin(), kinds_.end(), [](const GatherKind& kind) { return kind.when == "wedding"; });
    if (promised(a, b)) {
        return true;
    }
    Gathering g;
    std::string ignored;
    if (!rules_.present || !state_.weddings || k == kinds_.end() || people() < k->minPeople || !chooseSite(g, ignored)) {
        return false;
    }
    g.kind = k->defName;
    g.a = a;
    g.b = b;
    g.title = nameOf(a) + " and " + nameOf(b) + "'s wedding";
    g.startAt = eveningFor(*k, now() + kSecondsPerDay / 2);  // half a day to tell everybody
    if (const std::vector<std::string> friends = friendsToAsk(); state_.guests && !friends.empty()) {
        g.guests = friends.front();
    }
    Gathering* in = enter(std::move(g));
    letter(*in, words(gatherWording(k->notice, in->id), *in), true);
    return true;
}

bool GatheringSystem::promised(Entity a, Entity b) const {
    return std::any_of(state_.book.begin(), state_.book.end(), [&](const Gathering& g) {
        return g.state != GatherState::Clearing && ((g.a == a && g.b == b) || (g.a == b && g.b == a));
    });
}

bool GatheringSystem::holds() const {
    const Gathering* g = current();
    return g != nullptr && (g->state == GatherState::Underway || (g->state == GatherState::Preparing && g->visit != 0 && g->startAt - now() < 4 * kSecondsPerHour));
}

std::vector<std::pair<int, const GatherKind*>> GatheringSystem::holidaysAhead() const {
    std::vector<std::pair<int, const GatherKind*>> out;
    const int today = static_cast<int>(sim_.time_.dayOfYear());
    const int year = static_cast<int>(kDaysPerYear);
    for (const GatherKind& k : kinds_) {
        if (k.day >= 0) {
            int ahead = (k.day - today + year) % year;
            if (ahead == 0 && sim_.time_.hourOfDay() >= k.startHour) {
                ahead = year;
            }
            if (sim_.time_.day() + ahead < 3) {
                ahead += year;  // the day they came down is no anniversary
            }
            out.emplace_back(ahead, &k);
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& x, const auto& y) { return x.first != y.first ? x.first < y.first : x.second->day < y.second->day; });
    return out;
}

// Holidays go in the book a day ahead, a harvest supper once enough has been brought in.
void GatheringSystem::planAhead() {
    if (people() < 2) {
        return;
    }
    const auto put = [&](const GatherKind& k, int64_t at) {
        Gathering g;
        std::string ignored;
        if (people() < k.minPeople || !chooseSite(g, ignored)) {
            return false;
        }
        g.kind = k.defName;
        g.title = gatherCapital(k.label);
        g.startAt = at;
        if (const std::vector<std::string> friends = friendsToAsk(); state_.guests && !friends.empty()) {
            g.guests = friends.front();
        }
        Gathering* in = enter(std::move(g));
        letter(*in, words(gatherWording(k.notice, in->id), *in), true);
        return true;
    };
    if (state_.holidays) {
        for (const auto& [ahead, k] : holidaysAhead()) {
            const int64_t day = sim_.time_.day() + ahead;
            const int64_t at = day * kSecondsPerDay + k->startHour * kSecondsPerHour;
            if (ahead > 1 || at - now() < 3 * kSecondsPerHour || state_.lastHoliday >= static_cast<int>(day)) {
                continue;
            }
            state_.lastHoliday = static_cast<int>(day);
            const bool taken = std::any_of(state_.book.begin(), state_.book.end(), [&](const Gathering& g) {
                return g.state != GatherState::Clearing && std::abs(g.startAt - at) < kSecondsPerDay / 2;
            });
            if (!taken) {
                put(*k, at);
            }
        }
    }
    if (state_.harvest && state_.book.empty() && state_.picked >= std::max(rules_.harvestPicked, rules_.harvestPerPerson * people()) &&
        (state_.lastHarvest < 0 || now() - state_.lastHarvest >= rules_.harvestGapDays * kSecondsPerDay) &&
        (state_.lastAt < 0 || now() - state_.lastAt >= 2 * kSecondsPerDay)) {
        const auto k = std::find_if(kinds_.begin(), kinds_.end(), [](const GatherKind& kind) { return kind.when == "harvest"; });
        // Not out of an empty larder: everybody gets a plate and there is something left for breakfast.
        if (k != kinds_.end() && mealsInStore() >= people() * (1 + rules_.larderPerPerson) && put(*k, eveningFor(*k, now()))) {
            state_.lastHarvest = now();
            state_.picked = 0;
        }
    }
}

// ---- Getting ready ------------------------------------------------------------------------------

bool GatheringSystem::wantsItem(Entity item) const {
    const Gathering* g = current();
    const entt::registry& reg = sim_.things_->registry();
    if (g == nullptr || g->state != GatherState::Preparing || !reg.valid(item) || !reg.all_of<Thing, StackCount>(item) || reg.all_of<Forbidden>(item)) {
        return false;
    }
    return roomFor(sim_.defs_->get(reg.get<Thing>(item).def).defName()) > 0;
}

int GatheringSystem::roomFor(const std::string& def) const {
    const Gathering* g = current();
    if (g == nullptr || g->state != GatherState::Preparing) {
        return 0;
    }
    const bool drink = isDrink(def);
    if (!drink && mealTier(def) < 0) {
        return 0;
    }
    int there = 0;
    for (const GatherFood& f : g->laid) {
        there += isDrink(f.def) == drink ? f.count : 0;
    }
    return std::max(0, (drink ? g->drinksWanted : g->mealsWanted) - there);
}

int GatheringSystem::lay(Entity item, int count) {
    Gathering* g = front();
    const entt::registry& reg = sim_.things_->registry();
    if (g == nullptr || !reg.valid(item) || !reg.all_of<Thing>(item)) {
        return 0;
    }
    const std::string def = sim_.defs_->get(reg.get<Thing>(item).def).defName();
    const int taken = std::min(count, roomFor(def));
    if (taken <= 0) {
        return 0;
    }
    const bool human = sim_.spoilage_ != nullptr && sim_.spoilage_->humanlikeIngredient(item);
    const auto at = std::find_if(g->laid.begin(), g->laid.end(), [&](const GatherFood& f) { return f.def == def && f.human == human; });
    if (at != g->laid.end()) {
        at->count += taken;
    } else {
        g->laid.push_back(GatherFood{def, taken, human});
    }
    return taken;
}

bool GatheringSystem::poleToHang(int& index, CellPos& cell) const {
    const Gathering* g = current();
    if (g == nullptr || g->state != GatherState::Preparing || g->polesUp >= static_cast<int>(g->poles.size())) {
        return false;
    }
    index = g->polesUp;
    cell = g->poles[static_cast<size_t>(index)];
    return true;
}

bool GatheringSystem::hang(int index) {
    int next = 0;
    CellPos cell;
    if (!poleToHang(next, cell) || next != index) {
        return false;
    }
    ++front()->polesUp;
    return true;
}

std::vector<GatheringSystem::Plate> GatheringSystem::plates() const {
    std::vector<Plate> out;
    const Gathering* g = current();
    const entt::registry& reg = sim_.things_->registry();
    if (g == nullptr || g->state == GatherState::Clearing || !sim_.things_->spawned(g->site) || !reg.all_of<Footprint>(g->site)) {
        return out;
    }
    // The site's own cells, then those of the tables its chairs stand at.
    std::vector<CellPos> cells;
    const auto add = [&](Entity table) {
        const CellRect rect = reg.get<Footprint>(table).rect();
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                if (std::find(cells.begin(), cells.end(), c) == cells.end()) {
                    cells.push_back(c);
                }
            }
        }
    };
    if (!gatherIsTable(sim_.defs_->get(reg.get<Thing>(g->site).def))) {
        return out;  // round a campfire people hold their plates
    }
    add(g->site);
    for (const CellPos seat : seatsBy(*g)) {
        for (const CellPos n : {CellPos{seat.x + 1, seat.y, seat.level}, CellPos{seat.x - 1, seat.y, seat.level}, CellPos{seat.x, seat.y + 1, seat.level},
                                CellPos{seat.x, seat.y - 1, seat.level}}) {
            const Entity b = sim_.map_.inBounds(n) ? sim_.map_.buildingAt(n) : kNoEntity;
            if (b != kNoEntity && gatherIsTable(sim_.defs_->get(reg.get<Thing>(b).def))) {
                add(b);
            }
        }
    }
    size_t at = 0;
    const size_t most = cells.size() * 4;
    for (const GatherFood& f : g->laid) {
        for (int i = 0; i < f.count && out.size() < most; ++i) {
            out.push_back(Plate{cells[at++ % cells.size()], f.def});
        }
    }
    return out;
}

void GatheringSystem::prepare(Gathering& g) {
    const GatherKind* k = kindOf(g.kind);
    std::string error;
    if (k == nullptr || !chooseSite(g, error)) {
        drop(g, error);
        return;
    }
    chooseFloor(g);
    choosePoles(g);
    const int count = std::min(people(), rules_.mostPeople);
    const int guests = g.guests.empty() ? 0 : kGatherGuestMeals;
    g.mealsWanted = count + guests;
    if (k->when != "call") {
        // Nobody asked for it: the larder isn't emptied for it.
        g.mealsWanted = std::clamp(mealsInStore() - count * rules_.larderPerPerson, 0, g.mealsWanted);
    }
    g.drinksWanted = static_cast<int>(std::ceil(k->drinksEach * static_cast<float>(count + guests)));
    g.state = GatherState::Preparing;
}

void GatheringSystem::bringGuests(Gathering& g) {
    if (g.guests.empty() || g.visit != 0 || g.startAt - now() > rules_.guestHours * kSecondsPerHour || now() >= g.startAt) {
        return;
    }
    if (busy(nullptr)) {
        return;
    }
    uint32_t id = 0;
    std::string error;
    if (sim_.trade_->hostile(g.guests) || !sim_.trade_->startVisit(g.guests, VisitKind::Visitors, std::string(), -1, id, error)) {
        write(g, gatherCapital(factionLabel(g.guests)) + " were asked and nobody came.");
        g.guests.clear();
        return;
    }
    g.visit = id;
    sim_.trade_->keepVisit(id, g.startAt + 6 * kSecondsPerHour);
    size_t at = 0;
    const std::vector<CellPos> round = openRound(g.floor, 1, 4);
    for (const Entity m : visitors(g)) {
        if (!round.empty()) {
            sim_.trade_->sendTo(m, round[(at++ * 5) % round.size()]);
        }
    }
}

void GatheringSystem::postpone(Gathering& g, const std::string& why) {
    if (++g.delays > rules_.giveUpDays) {
        drop(g, why);
        return;
    }
    release(g, "it is put off");
    giveBack(g);
    if (g.visit != 0) {
        sim_.trade_->keepVisit(g.visit, now() + 2 * kSecondsPerHour);
        g.visit = 0;
    }
    g.state = GatherState::Planned;
    g.act = -1;
    g.places.clear();
    g.came.clear();
    g.poles.clear();
    g.polesUp = 0;
    const GatherKind* k = kindOf(g.kind);
    g.startAt = (sim_.time_.day() + 1) * kSecondsPerDay + (k != nullptr ? k->startHour : 18) * kSecondsPerHour;
    letter(g, g.title + " is put off until tomorrow: " + why + ".", false);
}

// The hour has come. True once everybody has been called.
bool GatheringSystem::ready(Gathering& g) {
    const GatherKind* k = kindOf(g.kind);
    std::string why;
    if (k == nullptr) {
        drop(g, "nobody knows how it goes");
        return false;
    }
    const auto wait = [&](const std::string& reason) {
        // By the half hour, until it is too late in the evening.
        if (now() / kSecondsPerDay != g.startAt / kSecondsPerDay || sim_.time_.hourOfDay() >= std::max(rules_.latestStartHour, k->startHour + 1)) {
            postpone(g, reason);
        }
        return false;
    };
    if (busy(&why)) {
        return wait(why);
    }
    if (!sim_.things_->spawned(g.site) && !chooseSite(g, why)) {
        return wait(why);
    }
    const std::vector<CellPos> beside = openRound(cellOf(sim_.things_->registry().get<Position>(g.site)), 1, 3);
    const float air = beside.empty() ? 20.0f : sim_.temperature_->temperatureAt(beside.front());
    if (air < kGatherColdest) {
        return wait("it is freezing round the table");
    }
    if (air > kGatherHottest) {
        return wait("it is far too hot round the table");
    }
    const std::vector<Entity> free = guestsFree();
    if (static_cast<int>(free.size()) < std::min(k->minPeople, 2)) {
        return wait("too few people are free");
    }
    if (g.a != kNoEntity && (std::find(free.begin(), free.end(), g.a) == free.end() || std::find(free.begin(), free.end(), g.b) == free.end())) {
        const entt::registry& reg = sim_.things_->registry();
        const auto driven = [&](Entity p) { return reg.valid(p) && reg.all_of<PlayerControl>(p); };
        const bool byHand = driven(g.a) || driven(g.b);
        if (!byHand) {
            return wait("one of the couple can't be there");
        }
    }
    const int meals = std::max(0, g.mealsWanted - roomFor("MealSimple"));
    if (k->foodNeeded && meals * 2 < static_cast<int>(free.size())) {
        return wait("there isn't enough food on the table");
    }
    return true;
}

// ---- The evening --------------------------------------------------------------------------------

bool GatheringSystem::settle(Entity pawn, CellPos cell, int64_t until) {
    if (sim_.things_->registry().all_of<Visitor>(pawn)) {
        sim_.trade_->sendTo(pawn, cell);
        return true;
    }
    std::string ignored;
    return sim_.jobs_->startParty(pawn, cell, until, rules_.joyPerHour, ignored);
}

// Gives everybody who can come a place for the act that begins now.
void GatheringSystem::seatEverybody(Gathering& g) {
    const entt::registry& reg = sim_.things_->registry();
    const GatherAct act = g.act < 0 ? GatherAct::Mingle : actNow();
    std::vector<Entity> who = guestsFree();
    // Those too far off to be worth calling stay at their work.
    const Position site = reg.get<Position>(g.site);
    who.erase(std::remove_if(who.begin(), who.end(), [&](Entity p) {
        const Position& at = reg.get<Position>(p);
        return at.level == site.level && std::hypot(at.x - site.x, at.y - site.y) > rules_.reachM;
    }), who.end());
    if (who.size() > static_cast<size_t>(rules_.mostPeople)) {
        who.resize(static_cast<size_t>(rules_.mostPeople));
    }
    const std::vector<Entity> strangers = visitors(g);
    who.insert(who.end(), strangers.begin(), strangers.end());
    const auto has = [&](Entity p) { return p != kNoEntity && std::find(who.begin(), who.end(), p) != who.end(); };
    const auto skill = [&](Entity p, const char* name) { return reg.all_of<Colonist>(p) ? sim_.jobs_->skillLevel(p, name) : -1; };
    const auto best = [&](const char* name, auto&& fits) {
        Entity found = kNoEntity;
        int level = -1;
        for (const Entity p : who) {
            if (!reg.all_of<Visitor>(p) && p != g.a && p != g.b && fits(p) && skill(p, name) > level) {
                found = p;
                level = skill(p, name);
            }
        }
        return found;
    };
    const auto anyone = [](Entity) { return true; };
    // One speaker for the whole evening: the farmer at a harvest supper, else whoever talks best.
    if (!has(g.speaker) || g.act < 0) {
        const GatherKind* k = kindOf(g.kind);
        g.speaker = best(k != nullptr && k->when == "harvest" ? "Plants" : "Social", anyone);
    }

    std::vector<GatherPlace> places;
    std::vector<CellPos> taken = g.poles;
    std::vector<Entity> left = who;
    const auto free = [&](CellPos c) { return std::find(taken.begin(), taken.end(), c) == taken.end(); };
    const auto put = [&](Entity p, CellPos c, GatherRole role) -> GatherPlace* {
        const auto at = std::find(left.begin(), left.end(), p);
        if (at == left.end() || !free(c) || (!reg.all_of<Visitor>(p) && !sim_.jobs_->partyCellOk(p, c))) {
            return nullptr;
        }
        left.erase(at);
        taken.push_back(c);
        GatherPlace made;
        made.who = p;
        made.cell = c;
        made.role = role;
        places.push_back(made);
        return &places.back();
    };
    const auto openFloor = [&](CellPos c) {
        const Map& map = sim_.map_;
        return free(c) && map.inBounds(c) && map.walkable(c) && map.buildingAt(c) == kNoEntity && map.obstacleDm(c) == 0;
    };
    const float mx = static_cast<float>(g.floor.x) + 0.5f;
    const float my = static_cast<float>(g.floor.y) + 0.5f;
    // Everybody left stands round the floor, or the site, looking on.
    const auto standRound = [&](CellPos centre, int from, int to, GatherRole role) {
        const float cx = static_cast<float>(centre.x) + 0.5f;
        const float cy = static_cast<float>(centre.y) + 0.5f;
        const std::vector<CellPos> round = openRound(centre, from, to);
        // Every second cell first, so that they don't stand shoulder to shoulder while there is room.
        for (const int parity : {0, 1}) {
            for (const CellPos c : round) {
                if (left.empty()) {
                    return;
                }
                if (((c.x + c.y) & 1) == parity) {
                    if (GatherPlace* p = put(left.front(), c, role)) {
                        gatherFace(*p, cx, cy);
                    }
                }
            }
        }
    };
    // Two and two, `gap` cells apart, on the open floor.
    const auto pairUp = [&](int gap, size_t mostPairs) {
        std::vector<std::pair<Entity, Entity>> pairs;
        std::vector<Entity> single = left;
        const auto take = [&](Entity x, Entity y) {
            const auto ax = std::find(single.begin(), single.end(), x);
            const auto ay = std::find(single.begin(), single.end(), y);
            if (x == y || ax == single.end() || ay == single.end()) {
                return;
            }
            pairs.emplace_back(x, y);
            single.erase(std::remove_if(single.begin(), single.end(), [&](Entity p) { return p == x || p == y; }), single.end());
        };
        take(g.a, g.b);
        for (const Entity p : std::vector<Entity>(single)) {
            const Entity mate = sim_.social_->partner(p);
            if (mate != kNoEntity) {
                take(p, mate);
            }
        }
        const auto woman = [&](Entity p) {
            const Colonist* c = reg.try_get<Colonist>(p);
            return c != nullptr && c->female;
        };
        while (single.size() >= 2 && pairs.size() < mostPairs) {
            // The one they like best of those left; a man and a woman before two alike.
            const Entity x = single.front();
            Entity y = kNoEntity;
            float liked = 0.0f;
            for (size_t i = 1; i < single.size(); ++i) {
                const float score = sim_.social_->opinion(x, single[i]) + (woman(x) != woman(single[i]) ? 30.0f : 0.0f);
                if (y == kNoEntity || score > liked) {
                    y = single[i];
                    liked = score;
                }
            }
            take(x, y);
        }
        std::vector<CellPos> floor = openRound(g.floor, 0, 4);
        const int apart = act == GatherAct::Dance ? 3 : 2;  // dancers step about
        for (const auto& [x, y] : pairs) {
            for (const CellPos c : floor) {
                const CellPos d{c.x + gap, c.y, c.level};
                const bool room = openFloor(c) && openFloor(d) && std::none_of(places.begin(), places.end(), [&](const GatherPlace& p) {
                    return p.with != kNoEntity && std::abs(p.cell.y - c.y) < apart && (std::abs(p.cell.x - c.x) < apart || std::abs(p.cell.x - d.x) < apart);
                });
                if (!room || !sim_.jobs_->partyCellOk(x, c) || !sim_.jobs_->partyCellOk(y, d)) {
                    continue;
                }
                // He leads.
                const bool swap = woman(x) && !woman(y);
                GatherPlace* first = put(x, c, x == g.a || x == g.b ? GatherRole::Couple : GatherRole::Guest);
                if (first == nullptr) {
                    break;
                }
                first->with = y;
                first->lead = !swap;
                first->faceX = 1.0f;
                if (GatherPlace* second = put(y, d, y == g.a || y == g.b ? GatherRole::Couple : GatherRole::Guest)) {
                    second->with = x;
                    second->lead = swap;
                    second->faceX = -1.0f;
                } else {
                    places.back().with = kNoEntity;
                }
                break;
            }
        }
    };

    // Somebody of ours who stands at the edge of the floor, turned to it, to play the flute or juggle for the others (the props are only for show).
    const auto perform = [&](GatherRole role) {
        const auto isLeft = [&](Entity e) { return std::find(left.begin(), left.end(), e) != left.end(); };
        // (Nobody is taken from the one they are together with.)
        const Entity p = best("Artistic", [&](Entity e) { return e != g.speaker && e != g.a && e != g.b && isLeft(e) && !isLeft(sim_.social_->partner(e)); });
        if (p == kNoEntity || skill(p, "Artistic") < 2) {
            return;
        }
        for (const CellPos c : openRound(g.floor, 2, 6)) {
            const bool room = openFloor(c) && std::none_of(places.begin(), places.end(), [&](const GatherPlace& o) {
                return std::abs(o.cell.x - c.x) < 2 && std::abs(o.cell.y - c.y) < 2;
            });
            GatherPlace* made = room ? put(p, c, role) : nullptr;
            if (made != nullptr) {
                gatherFace(*made, mx, my);
                return;
            }
        }
    };

    if (act == GatherAct::Vows && has(g.a) && has(g.b)) {
        // The two face each other, whoever marries them stands at the side, the rest look on.
        const CellPos c{g.floor.x, g.floor.y, g.floor.level};
        const CellPos d{c.x + 1, c.y, c.level};
        const CellPos s{c.x, c.y + 1, c.level};
        if (GatherPlace* p = put(g.a, c, GatherRole::Couple)) {
            p->with = g.b;
            p->lead = true;
            p->faceX = 1.0f;
        }
        if (GatherPlace* p = put(g.b, d, GatherRole::Couple)) {
            p->with = g.a;
            p->faceX = -1.0f;
        }
        if (g.speaker != kNoEntity) {
            if (GatherPlace* p = put(g.speaker, s, GatherRole::Speaker)) {
                p->faceY = -1.0f;
            }
        }
        standRound(g.floor, 3, 7, GatherRole::Watcher);
    } else if (act == GatherAct::Names || act == GatherAct::Vows) {
        if (g.speaker != kNoEntity) {
            if (GatherPlace* p = put(g.speaker, g.floor, GatherRole::Speaker)) {
                gatherFace(*p, site.x, site.y);
            }
        }
        standRound(g.floor, 2, 7, GatherRole::Watcher);
    } else if (act == GatherAct::Eat) {
        const std::vector<CellPos> seats = seatsBy(g);
        std::vector<Entity> order;
        for (const Entity first : {g.a, g.b, g.speaker}) {
            if (has(first) && std::find(order.begin(), order.end(), first) == order.end()) {
                order.push_back(first);
            }
        }
        for (const Entity p : who) {
            if (std::find(order.begin(), order.end(), p) == order.end()) {
                order.push_back(p);
            }
        }
        size_t next = 0;
        for (const CellPos seat : seats) {
            for (size_t i = next; i < order.size(); ++i) {
                // Guests eat standing: a chair is something their fighters' legs don't know about.
                if (!reg.all_of<Visitor>(order[i]) && put(order[i], seat, order[i] == g.a || order[i] == g.b ? GatherRole::Couple : GatherRole::Guest) != nullptr) {
                    std::swap(order[next], order[i]);
                    ++next;
                    break;
                }
            }
        }
        standRound(cellOf(site), 1, 7, GatherRole::Guest);
    } else if (act == GatherAct::Throw) {
        // In a half ring in front of the plate.
        for (const CellPos c : openRound(g.floor, 4, 6)) {
            if (left.empty()) {
                break;
            }
            if (c.y > g.floor.y && ((c.x + c.y) & 1) == 0) {
                if (GatherPlace* p = put(left.front(), c, GatherRole::Guest)) {
                    gatherFace(*p, mx, my);
                }
            }
        }
        standRound(g.floor, 5, 8, GatherRole::Watcher);
    } else if (act == GatherAct::Dance) {
        // Whoever plays best sits down with the instrument, if they can play at all.
        const Entity player = best("Artistic", anyone);
        if (player != kNoEntity && skill(player, "Artistic") >= 2) {
            std::vector<CellPos> seats = seatsBy(g);
            std::stable_sort(seats.begin(), seats.end(), [&](CellPos p, CellPos q) {
                return std::abs(p.x - g.floor.x) + std::abs(p.y - g.floor.y) < std::abs(q.x - g.floor.x) + std::abs(q.y - g.floor.y);
            });
            for (const CellPos seat : seats) {
                if (put(player, seat, GatherRole::Musician) != nullptr) {
                    break;
                }
            }
        }
        if (std::none_of(places.begin(), places.end(), [](const GatherPlace& p) { return p.role == GatherRole::Musician; })) {
            perform(GatherRole::Musician);  // no chair: on its feet, with a flute
        }
        if (left.size() >= 6) {
            perform(GatherRole::Juggler);
        }
        pairUp(1, 12);
        // Every second one of the rest dances alone, the others stand round and cheer.
        size_t alone = left.size() / 2;
        for (const CellPos c : openRound(g.floor, 1, 5)) {
            const bool room = alone > 0 && openFloor(c) && std::none_of(places.begin(), places.end(), [&](const GatherPlace& p) {
                return std::abs(p.cell.x - c.x) < 3 && std::abs(p.cell.y - c.y) < 3;
            });
            if (!room) {
                continue;
            }
            if (GatherPlace* p = put(left.front(), c, GatherRole::Guest)) {
                gatherFace(*p, mx, my);
                --alone;
            }
        }
        standRound(g.floor, 3, 8, GatherRole::Watcher);
    } else if (act == GatherAct::Splash) {
        pairUp(2, 20);
        standRound(g.floor, 2, 7, GatherRole::Guest);
    } else {
        if (left.size() >= 5) {
            perform(GatherRole::Musician);
        }
        if (left.size() >= 5) {
            perform(GatherRole::Juggler);
        }
        pairUp(1, 20);
        standRound(g.floor, 1, 7, GatherRole::Guest);
    }

    g.places.clear();
    const int64_t until = g.until + 90;  // the next act calls them before they wander off
    for (const GatherPlace& p : places) {
        if (settle(p.who, p.cell, until)) {
            g.places.push_back(p);
        }
    }
}

void GatheringSystem::beginAct(Gathering& g, int act) {
    const GatherKind* k = kindOf(g.kind);
    g.act = act;
    g.fed = false;
    const GatherActDef* def = act >= 0 && act < static_cast<int>(k->acts.size()) ? &k->acts[static_cast<size_t>(act)] : nullptr;
    g.until = now() + (def != nullptr ? def->minutes : rules_.gatherMinutes) * kSecondsPerMinute;
    if (g.visit != 0) {
        sim_.trade_->keepVisit(g.visit, g.until + 2 * kSecondsPerHour);
    }
    if (!sim_.things_->spawned(g.site)) {
        std::string ignored;
        g.site = kNoEntity;
        if (!chooseSite(g, ignored)) {
            drop(g, "the table is gone");
            return;
        }
    }
    seatEverybody(g);
    if (def == nullptr) {
        return;
    }
    std::string line = gatherWording(def->says, g.id);
    if (def->act == GatherAct::Names) {
        int dead = 0;
        for (const Entity b : sim_.things_->registry().view<const Grave>()) {
            for (const BuriedPerson& p : sim_.things_->registry().get<Grave>(b).dead) {
                dead += p.own ? 1 : 0;
            }
        }
        gatherReplace(line, "{dead}", dead == 0 ? std::string("and nobody is missing") : dead == 1 ? std::string("and one doesn't") : "and " + std::to_string(dead) + " don't");
    }
    // Lines about a speaker wait for one.
    if (g.speaker != kNoEntity || line.find("{speaker}") == std::string::npos) {
        write(g, words(std::move(line), g));
    }
    // One thing at most goes wrong, during the first act people sit or stand about in after the vows.
    if (g.mishap.empty() && def->act != GatherAct::Vows && def->act != GatherAct::Names && unit(3) < static_cast<double>(rules_.mishapChance)) {
        mishap(g);
    }
}

void GatheringSystem::eatUp(Gathering& g) {
    const entt::registry& reg = sim_.things_->registry();
    g.fed = true;
    const auto takeMeal = [&](GatherFood& out) {
        GatherFood* best = nullptr;
        for (GatherFood& f : g.laid) {
            if (f.count > 0 && !isDrink(f.def) && (best == nullptr || mealTier(f.def) > mealTier(best->def))) {
                best = &f;
            }
        }
        if (best == nullptr) {
            return false;
        }
        --best->count;
        out = GatherFood{best->def, 1, best->human};
        return true;
    };
    for (const GatherPlace& p : g.places) {
        const bool guest = reg.valid(p.who) && reg.all_of<Visitor>(p.who);
        if (!guest && !sim_.jobs_->atItsPlace(p.who)) {
            continue;
        }
        GatherFood meal;
        if (takeMeal(meal)) {
            ++g.served;
            g.taste += gatherTaste(mealTier(meal.def));
            if (!guest) {
                sim_.jobs_->eatServed(p.who, sim_.defs_->idOf("Things", meal.def), meal.human);
            }
        } else {
            ++g.hungry;
        }
        const auto beer = std::find_if(g.laid.begin(), g.laid.end(), [&](const GatherFood& f) { return isDrink(f.def) && f.count > 0; });
        const Colonist* c = reg.valid(p.who) ? reg.try_get<Colonist>(p.who) : nullptr;
        if (beer != g.laid.end() && (guest || (c != nullptr && c->age >= kGatherOldEnough))) {
            --beer->count;
            ++g.drunk;
            if (!guest) {
                sim_.drugs_->takeDose(p.who, sim_.defs_->idOf("Things", beer->def), now());
            }
        }
    }
    g.laid.erase(std::remove_if(g.laid.begin(), g.laid.end(), [](const GatherFood& f) { return f.count <= 0; }), g.laid.end());
}

void GatheringSystem::minute(Gathering& g) {
    const entt::registry& reg = sim_.things_->registry();
    const GatherKind* k = kindOf(g.kind);
    const GatherActDef* def = g.act >= 0 && g.act < static_cast<int>(k->acts.size()) ? &k->acts[static_cast<size_t>(g.act)] : nullptr;
    const int64_t left = g.until - now();
    const auto here = [&](Entity p) {
        const auto at = std::lower_bound(g.came.begin(), g.came.end(), p);
        if (at == g.came.end() || *at != p) {
            g.came.insert(at, p);
        }
    };
    std::vector<Entity> gone;
    for (const GatherPlace& p : g.places) {
        if (!reg.valid(p.who) || !sim_.things_->spawned(p.who)) {
            gone.push_back(p.who);
            continue;
        }
        if (reg.all_of<Visitor>(p.who)) {
            continue;
        }
        if (reg.get<Worker>(p.who).job.type != JobType::Party) {
            gone.push_back(p.who);  // called away, or taken in hand
        } else if (sim_.jobs_->atItsPlace(p.who)) {
            here(p.who);
        }
    }
    g.places.erase(std::remove_if(g.places.begin(), g.places.end(), [&](const GatherPlace& p) { return std::find(gone.begin(), gone.end(), p.who) != gone.end(); }),
                   g.places.end());
    for (GatherPlace& p : g.places) {
        if (std::find(gone.begin(), gone.end(), p.with) != gone.end()) {
            p.with = kNoEntity;
        }
    }
    // The one the player walks is there when it is near.
    if (sim_.things_->spawned(g.site)) {
        const Position& site = reg.get<Position>(g.site);
        for (const auto [pawn, pos] : reg.view<const PlayerControl, const Position>().each()) {
            if (sim_.facilities_->isColonist(pawn) && pos.level == site.level && std::hypot(pos.x - site.x, pos.y - site.y) <= kGatherPlayerNearM) {
                here(pawn);
            }
        }
    }
    if (def == nullptr) {
        // They are still coming: it starts once they are all there, or when they have been waited for long enough.
        const bool all = !g.places.empty() && std::all_of(g.places.begin(), g.places.end(), [&](const GatherPlace& p) {
            return reg.all_of<Visitor>(p.who) || sim_.jobs_->atItsPlace(p.who);
        });
        if (all) {
            g.until = now();
        }
        return;
    }
    // Whoever woke up or finished late finds a place at the edge.
    if (left > 10 * kSecondsPerMinute && (now() / kSecondsPerMinute) % 5 == 0 && g.places.size() < static_cast<size_t>(rules_.mostPeople)) {
        std::vector<CellPos> round;
        for (const Entity p : guestsFree()) {
            const Position& at = reg.get<Position>(p);
            const bool placed = std::any_of(g.places.begin(), g.places.end(), [&](const GatherPlace& o) { return o.who == p; });
            if (placed || std::hypot(at.x - static_cast<float>(g.floor.x), at.y - static_cast<float>(g.floor.y)) > rules_.reachM) {
                continue;
            }
            if (round.empty()) {
                round = openRound(g.floor, 3, 9);
            }
            for (const CellPos c : round) {
                const bool used = std::find(g.poles.begin(), g.poles.end(), c) != g.poles.end() ||
                                  std::any_of(g.places.begin(), g.places.end(), [&](const GatherPlace& o) { return o.cell == c; });
                if (!used && sim_.jobs_->partyCellOk(p, c)) {
                    GatherPlace late;
                    late.who = p;
                    late.cell = c;
                    late.role = def->act == GatherAct::Eat ? GatherRole::Guest : GatherRole::Watcher;
                    gatherFace(late, static_cast<float>(g.floor.x) + 0.5f, static_cast<float>(g.floor.y) + 0.5f);
                    if (settle(p, c, g.until + 90)) {
                        g.places.push_back(late);
                    }
                    break;
                }
            }
        }
    }
    const bool outside = sim_.map_.roof(g.floor) == Roof::None;
    if (outside && sim_.weather_->effects().rainRate > kGatherWetRain && def->act != GatherAct::Splash) {
        ++g.wet;
    }
    if (def->act == GatherAct::Dance && std::any_of(g.places.begin(), g.places.end(), [&](const GatherPlace& p) {
            return p.role == GatherRole::Musician && sim_.jobs_->atItsPlace(p.who);
        })) {
        ++g.music;
    }
    if (def->act == GatherAct::Eat && !g.fed && left <= def->minutes * kSecondsPerMinute * 2 / 5) {
        eatUp(g);
    }
    if (def->act == GatherAct::Splash && left <= def->minutes * kSecondsPerMinute / 2) {
        for (const GatherPlace& p : g.places) {
            const PawnGrime* dirt = sim_.grime_->of(p.who);
            if (dirt != nullptr && !dirt->clean() && !reg.all_of<Visitor>(p.who) && sim_.jobs_->atItsPlace(p.who)) {
                sim_.grime_->set(p.who, 0.0f, 0.0f, 0.0f, -1, now());
            }
        }
    }
}

// Something that can go wrong with the people who are here, by its weight.
void GatheringSystem::mishap(Gathering& g) {
    const entt::registry& reg = sim_.things_->registry();
    std::vector<Entity> ours;
    for (const GatherPlace& p : g.places) {
        if (reg.valid(p.who) && !reg.all_of<Visitor>(p.who)) {
            ours.push_back(p.who);
        }
    }
    if (ours.size() < 2) {
        return;
    }
    struct Way {
        const GatherMishap* what;
        Entity a;
        Entity b;
    };
    std::vector<Way> ways;
    float sum = 0.0f;
    const Entity any = ours[static_cast<size_t>(unit(11) * static_cast<double>(ours.size())) % ours.size()];
    int meals = 0;
    int beers = 0;
    for (const GatherFood& f : g.laid) {
        (isDrink(f.def) ? beers : meals) += f.count;
    }
    for (const GatherMishap& m : rules_.mishaps) {
        if (m.weight <= 0.0f) {
            continue;
        }
        Way way{&m, kNoEntity, kNoEntity};
        if (m.key == "brawl") {
            float worst = -19.0f;
            for (const Entity x : ours) {
                for (const Entity y : ours) {
                    const float o = x != y ? sim_.social_->opinion(x, y) : 0.0f;
                    if (x != y && o < worst) {
                        worst = o;
                        way.a = x;
                        way.b = y;
                    }
                }
            }
        } else if (m.key == "badpot") {
            way.a = meals > 0 && sim_.health_->diseaseId("FoodPoisoning").valid() ? any : kNoEntity;
        } else if (m.key == "table") {
            way.a = meals >= 4 ? any : kNoEntity;
        } else if (m.key == "cups") {
            const Colonist* c = reg.try_get<Colonist>(any);
            way.a = beers >= 3 && c != nullptr && c->age >= kGatherOldEnough ? any : kNoEntity;
        } else if (m.key == "ex") {
            for (const Entity x : ours) {
                for (const Entity y : {g.a, g.b}) {
                    const Bond* bond = y != kNoEntity && x != y ? sim_.social_->bondBetween(x, y) : nullptr;
                    if (bond != nullptr && (bond->kind == BondKind::ExLover || bond->kind == BondKind::ExSpouse)) {
                        way.a = x;
                        way.b = y;
                    }
                }
            }
        } else if (m.key == "insult") {
            way.a = !visitors(g).empty() ? any : kNoEntity;
        }
        if (way.a != kNoEntity) {
            ways.push_back(way);
            sum += m.weight;
        }
    }
    if (ways.empty()) {
        return;
    }
    float roll = static_cast<float>(unit(12)) * sum;
    size_t pick = 0;
    while (pick + 1 < ways.size() && roll >= ways[pick].what->weight) {
        roll -= ways[pick].what->weight;
        ++pick;
    }
    const Way& way = ways[pick];
    const std::string& key = way.what->key;
    std::string text = gatherWording(way.what->says, g.id);
    std::string ignored;
    int lost = 0;
    if (key == "brawl") {
        if (!sim_.social_->interact(way.a, way.b, "Insult", 1, ignored)) {
            return;  // too far apart to hear it: nothing came of it
        }
    } else if (key == "badpot") {
        const DefId sick = sim_.health_->diseaseId("FoodPoisoning");
        const int ill = 1 + static_cast<int>(unit(13) * std::min(3.0, static_cast<double>(ours.size()) / 3.0));
        sim_.health_->contract(way.a, sick);
        for (int i = 1; i < ill; ++i) {
            const Entity other = ours[static_cast<size_t>(unit(14, static_cast<uint64_t>(i)) * static_cast<double>(ours.size())) % ours.size()];
            if (other != way.a) {
                sim_.health_->contract(other, sick);
            }
        }
    } else if (key == "table") {
        for (GatherFood& f : g.laid) {
            if (!isDrink(f.def) && lost < meals / 3) {
                const int fell = std::min(f.count, meals / 3 - lost);
                f.count -= fell;
                lost += fell;
            }
        }
    } else if (key == "cups") {
        for (int i = 0; i < 3; ++i) {
            sim_.drugs_->takeDose(way.a, sim_.defs_->idOf("Things", "Beer"), now());
        }
        for (GatherFood& f : g.laid) {
            f.count -= isDrink(f.def) ? std::min(3, f.count) : 0;
        }
    } else if (key == "ex") {
        sim_.social_->remember(way.b, way.a, "shamed me at my wedding", -15.0f, 20.0f, 1);
    } else if (key == "insult") {
        sim_.trade_->adjustGoodwill(g.guests, rules_.insultGoodwill, ignored, "they were made fun of at our table");
    }
    g.mishap = key;
    gatherReplace(text, "{a}", nameOf(way.a));
    gatherReplace(text, "{b}", nameOf(way.b));
    gatherReplace(text, "{lost}", std::to_string(lost));
    text = gatherCapital(std::move(text));
    write(g, text);
    letter(g, text, false);
}

// The end of the vows.
void GatheringSystem::marry(Gathering& g) {
    const auto at = [&](Entity p) { return std::binary_search(g.came.begin(), g.came.end(), p); };
    if (!at(g.a) || !at(g.b)) {
        postpone(g, "one of the couple wasn't there");
        return;
    }
    const float least = std::min(sim_.social_->opinion(g.a, g.b), sim_.social_->opinion(g.b, g.a));
    if (least < rules_.coldFeetBelow && unit(21) < static_cast<double>(rules_.coldFeetChance)) {
        const bool first = sim_.social_->opinion(g.a, g.b) <= sim_.social_->opinion(g.b, g.a);
        const Entity off = first ? g.a : g.b;
        const Entity left = first ? g.b : g.a;
        sim_.social_->part(off, left);
        sim_.mood_->remember(off, "WalkedOut", now());
        sim_.mood_->remember(left, "LeftAtTheVows", now());
        const auto m = std::find_if(rules_.mishaps.begin(), rules_.mishaps.end(), [](const GatherMishap& x) { return x.key == "coldfeet"; });
        g.mishap = "coldfeet";
        std::string text = m != rules_.mishaps.end() ? gatherWording(m->says, g.id) : "{a} walked off.";
        gatherReplace(text, "{a}", nameOf(off));
        gatherReplace(text, "{b}", nameOf(left));
        write(g, text);
        letter(g, text, false);
        return;
    }
    sim_.social_->marry(g.a, g.b);
    write(g, nameOf(g.a) + " and " + nameOf(g.b) + " are married.");
}

float GatheringSystem::quality(const Gathering& g) const {
    const GatherKind* k = kindOf(g.kind);
    const entt::registry& reg = sim_.things_->registry();
    const float came = std::max(1.0f, static_cast<float>(g.came.size()));
    const float all = static_cast<float>(std::clamp(people(), 1, rules_.mostPeople));
    // Food: what has been eaten, else what is on the table.
    float food = 0.0f;
    if (g.served + g.hungry > 0) {
        food = g.taste / static_cast<float>(g.served + g.hungry);
    } else {
        float taste = 0.0f;
        for (const GatherFood& f : g.laid) {
            taste += isDrink(f.def) ? 0.0f : gatherTaste(mealTier(f.def)) * static_cast<float>(f.count);
        }
        food = std::min(1.0f, taste / std::max(all, static_cast<float>(g.mealsWanted)));
    }
    float place = 0.5f;
    if (reg.valid(g.site) && sim_.map_.roof(g.floor) != Roof::None) {
        const RoomStatValues* stats = sim_.roomStats_->statsOf(sim_.rooms_->roomAtLast(g.floor));
        place = stats != nullptr ? std::clamp(stats->impressiveness / 100.0f, 0.0f, 1.0f) : 0.3f;
    }
    place = 0.5f * place + 0.5f * (g.poles.empty() ? 1.0f : static_cast<float>(g.polesUp) / static_cast<float>(g.poles.size()));
    // Music while they dance, or a good speaker.
    int danced = 0;
    for (const GatherActDef& a : k != nullptr ? k->acts : std::vector<GatherActDef>{}) {
        danced += a.act == GatherAct::Dance ? a.minutes : 0;
    }
    const float speech = reg.valid(g.speaker) && reg.all_of<Colonist>(g.speaker) ? static_cast<float>(sim_.jobs_->skillLevel(g.speaker, "Social")) / 12.0f : 0.0f;
    const float music = std::min(1.0f, danced > 0 ? 0.3f * speech + static_cast<float>(g.music) / static_cast<float>(danced) : speech);
    float beers = static_cast<float>(g.drunk);
    if (g.served + g.hungry == 0) {
        for (const GatherFood& f : g.laid) {
            beers += isDrink(f.def) ? static_cast<float>(f.count) : 0.0f;
        }
    }
    const float drink = g.drinksWanted > 0 ? std::min(1.0f, beers / static_cast<float>(g.drinksWanted)) : 1.0f;
    float q = rules_.foodShare * food + rules_.cameShare * std::min(1.0f, came / all) + rules_.placeShare * place + rules_.musicShare * music +
              rules_.drinkShare * drink;
    q += g.toasted ? rules_.toastBonus : 0.0f;
    q += !visitors(g).empty() ? rules_.guestBonus : 0.0f;
    q -= rules_.rainLoss * std::min(1.0f, static_cast<float>(g.wet) / 60.0f);
    for (const GatherMishap& m : rules_.mishaps) {
        q += m.key == g.mishap ? m.quality : 0.0f;
    }
    return std::clamp(q, 0.0f, 1.0f);
}

void GatheringSystem::finish(Gathering& g) {
    const GatherKind* k = kindOf(g.kind);
    const entt::registry& reg = sim_.things_->registry();
    const float q = quality(g);
    // RimWorld's: the good ones by quality.
    const float w[4] = {rules_.weights[0], rules_.weights[1], rules_.weights[2] * q, rules_.weights[3] * q};
    float roll = static_cast<float>(unit(31)) * (w[0] + w[1] + w[2] + w[3]);
    int at = 0;
    while (at < 3 && roll >= w[at]) {
        roll -= w[at];
        ++at;
    }
    GatherOutcome outcome = static_cast<GatherOutcome>(at + 1);
    if (g.mishap == "coldfeet") {
        outcome = GatherOutcome::Sour;
    }
    const auto has = [&](GatherAct act) { return std::any_of(k->acts.begin(), k->acts.end(), [&](const GatherActDef& a) { return a.act == act; }); };
    const bool wedding = g.a != kNoEntity;
    for (const Entity p : g.came) {
        if (!reg.valid(p)) {
            continue;
        }
        const bool couple = p == g.a || p == g.b;
        if (wedding && g.mishap != "coldfeet") {
            const bool share = couple && sim_.social_->rules().harems && sim_.social_->inHarem(p) && sim_.social_->haremMan(p) != p;
            sim_.mood_->remember(p, !couple ? "AttendedWedding" : share ? "WeddingPartyHarem" : "WeddingParty", now());
        }
        if (!couple && (!wedding || outcome == GatherOutcome::Sour || outcome == GatherOutcome::Great)) {
            sim_.mood_->remember(p, kGatherThoughts[static_cast<size_t>(outcome)], now());
        }
        if (has(GatherAct::Splash)) {
            sim_.mood_->remember(p, "Soaked", now());
        }
        if (has(GatherAct::Names)) {
            bool misses = false;
            for (const Entity b : reg.view<const Grave>()) {
                for (const BuriedPerson& dead : reg.get<Grave>(b).dead) {
                    misses = misses || std::any_of(dead.mourners.begin(), dead.mourners.end(), [&](const Mourner& m) { return m.who == p; });
                }
            }
            if (misses) {
                sim_.mood_->remember(p, "NamesRead", now());
            }
        }
        // Each comes away thinking better, or worse, of three of the others.
        const float shift = outcome == GatherOutcome::Sour ? -0.5f : outcome == GatherOutcome::Flat ? 0.3f : outcome == GatherOutcome::Good ? 1.0f : 1.6f;
        const size_t others = std::min<size_t>(3, g.came.size() - 1);
        const size_t self = static_cast<size_t>(std::lower_bound(g.came.begin(), g.came.end(), p) - g.came.begin());
        const size_t skip = g.came.size() > 1 ? static_cast<size_t>(unit(32) * static_cast<double>(g.came.size() - 1)) % (g.came.size() - 1) : 0;
        for (size_t i = 0; i < others; ++i) {
            const Entity other = g.came[(self + 1 + (skip + i) % (g.came.size() - 1)) % g.came.size()];
            if (reg.valid(other)) {
                sim_.social_->remember(p, other, "a night at the table", rules_.togetherOpinion * shift, rules_.togetherDays, 2);
            }
        }
    }
    if (has(GatherAct::Names)) {
        // Old quarrels, some of them.
        for (size_t i = 0; i < g.came.size(); ++i) {
            for (size_t j = i + 1; j < g.came.size(); ++j) {
                const Entity x = g.came[i];
                const Entity y = g.came[j];
                if (!reg.valid(x) || !reg.valid(y) || (!sim_.social_->rival(x, y) && !sim_.social_->rival(y, x))) {
                    continue;
                }
                const uint64_t both = static_cast<uint64_t>(entt::to_integral(x)) * 65537ULL + static_cast<uint64_t>(entt::to_integral(y));
                if (unit(33, both) < static_cast<double>(rules_.peaceChance)) {
                    sim_.social_->remember(x, y, "shook hands on Count Night", rules_.peaceOpinion, rules_.peaceDays, 1);
                    sim_.social_->remember(y, x, "shook hands on Count Night", rules_.peaceOpinion, rules_.peaceDays, 1);
                    write(g, nameOf(x) + " and " + nameOf(y) + " shook hands.");
                }
            }
        }
    }
    if (has(GatherAct::Throw)) {
        Entity best = kNoEntity;
        double most = -1.0;
        for (const Entity p : g.came) {
            if (reg.valid(p) && !reg.all_of<PlayerControl>(p)) {
                const double score = unit(34, entt::to_integral(p)) * 12.0 + static_cast<double>(std::max(0, sim_.jobs_->skillLevel(p, "Shooting")));
                if (score > most) {
                    most = score;
                    best = p;
                }
            }
        }
        if (best != kNoEntity) {
            sim_.mood_->remember(best, "BestDent", now());
            write(g, nameOf(best) + " made the best dent.");
        }
    }
    if (k->when == "harvest" && reg.valid(g.speaker)) {
        sim_.mood_->remember(g.speaker, "HonouredAtSupper", now());
    }
    if (const Def* rules = sim_.defs_->find("Rules", "GatheringRules"); rules != nullptr && g.mishap.empty()) {
        const std::string ending = gatherWording(gatherWordings(*rules, std::string("endings.") + gatherOutcomeName(outcome)), g.id);
        if (!ending.empty()) {
            write(g, ending);
        }
    }
    // What the guests make of it.
    const std::vector<Entity> strangers = visitors(g);
    if (!strangers.empty()) {
        std::string ignored;
        const std::string theirs = factionHoliday(g.guests, static_cast<int>(sim_.time_.dayOfYear()));
        float delta = rules_.guestGoodwill[at];
        if (!theirs.empty() && outcome != GatherOutcome::Sour) {
            delta += rules_.ownHolidayGoodwill;
            write(g, "It was " + theirs + ", and they were fed on it.");
        }
        if (delta != 0.0f) {
            sim_.trade_->adjustGoodwill(g.guests, delta, ignored, delta > 0.0f ? "they ate at our table" : "a bad evening at our table");
        }
        if (static_cast<int>(outcome) >= static_cast<int>(GatherOutcome::Good) && !rules_.gifts.empty()) {
            const auto& [thing, count] = rules_.gifts[static_cast<size_t>(unit(35) * static_cast<double>(rules_.gifts.size())) % rules_.gifts.size()];
            const std::vector<CellPos> round = openRound(cellOf(reg.get<Position>(g.site)), 1, 4);
            if (!round.empty() && sim_.things_->spawn(thing, round.front(), count) != kNoEntity) {
                write(g, gatherCapital(factionLabel(g.guests)) + " left " + std::to_string(count) + " " + sim_.defs_->find("Things", thing)->label() + (thing.rfind("Meal", 0) == 0 ? "s" : "") + " by the table.");
            }
        }
        sim_.trade_->keepVisit(g.visit, now() + kSecondsPerHour);
    }
    std::string text = g.title + ": " + kGatherWent[static_cast<size_t>(outcome)];
    if (!g.lines.empty()) {
        text += " " + g.lines.back();
    }
    letter(g, text, outcome != GatherOutcome::Sour);
    state_.lastAt = now();
    close(g, outcome);
}

// Written down and cleared away.
void GatheringSystem::close(Gathering& g, GatherOutcome outcome) {
    PastGathering past;
    past.id = g.id;
    past.title = g.title;
    past.kind = g.kind;
    past.at = now();
    past.outcome = outcome;
    past.people = static_cast<int>(g.came.size());
    past.guests = static_cast<int>(visitors(g).size());
    past.faction = g.guests;
    past.lines = g.lines;
    state_.past.push_back(std::move(past));
    if (state_.past.size() > GatheringState::kPastKept) {
        state_.past.erase(state_.past.begin());
    }
    release(g, "it is over");
    giveBack(g);
    g.places.clear();
    g.state = GatherState::Clearing;
    g.until = now() + rules_.clearHours * kSecondsPerHour;
}

// It won't be held. A wedding is quietly a marriage all the same.
void GatheringSystem::drop(Gathering& g, const std::string& why) {
    const bool started = g.state == GatherState::Underway;
    const entt::registry& reg = sim_.things_->registry();
    const Bond* bond = g.a != kNoEntity && reg.valid(g.a) && reg.valid(g.b) ? sim_.social_->bondBetween(g.a, g.b) : nullptr;
    if (bond != nullptr && bond->kind == BondKind::Lover) {
        const Health* ha = reg.try_get<Health>(g.a);
        const Health* hb = reg.try_get<Health>(g.b);
        if ((ha == nullptr || !ha->dead) && (hb == nullptr || !hb->dead)) {
            sim_.social_->marry(g.a, g.b);
            write(g, nameOf(g.a) + " and " + nameOf(g.b) + " got married without the party.");
        }
    }
    if (g.visit != 0) {
        sim_.trade_->keepVisit(g.visit, now() + kSecondsPerHour / 2);
    }
    letter(g, g.title + " is off: " + why + ".", false);
    if (started || !g.lines.empty()) {
        write(g, "It was " + std::string(why == "called off" ? "called off." : "cut short: " + why + "."));
        close(g, GatherOutcome::None);
    } else {
        giveBack(g);
        g.state = GatherState::Clearing;
        g.until = now();
    }
}

void GatheringSystem::release(Gathering& g, const char* why) {
    const entt::registry& reg = sim_.things_->registry();
    for (const GatherPlace& p : g.places) {
        const Worker* worker = reg.valid(p.who) ? reg.try_get<Worker>(p.who) : nullptr;
        if (worker != nullptr && worker->job.type == JobType::Party) {
            sim_.jobs_->interrupt(p.who, why);
        }
    }
}

// What is left on the table goes back to being meals somebody can pick up.
void GatheringSystem::giveBack(Gathering& g) {
    const entt::registry& reg = sim_.things_->registry();
    CellPos from = g.floor;
    if (sim_.things_->spawned(g.site)) {
        from = cellOf(reg.get<Position>(g.site));
    }
    const std::vector<CellPos> round = openRound(from, 1, 6);
    size_t at = 0;
    for (GatherFood& f : g.laid) {
        const Def* d = sim_.defs_->find("Things", f.def);
        const int most = d != nullptr ? std::max(1, static_cast<int>(d->integer("stackLimit", 1))) : 1;
        while (f.count > 0 && at < round.size()) {
            const int n = std::min(most, f.count);
            sim_.things_->spawn(f.def, round[at++], n);
            f.count -= n;
        }
    }
    g.laid.clear();
}

bool GatheringSystem::apply(const GatheringCommand& command, std::string& error) {
    switch (command.action) {
        case GatheringAction::Plan: return plan(command.text, command.other, error);
        case GatheringAction::CallOff: return callOff(command.id, error);
        case GatheringAction::PutOff: return putOff(command.id, error);
        case GatheringAction::Invite: return invite(command.id, command.other, error);
        case GatheringAction::Place: return place(command.id, command.thing, error);
        case GatheringAction::Toast: return toast(command.thing, error);
        case GatheringAction::Option:
            error = "there is no such option";
            return option(command.text, command.on);
        case GatheringAction::Now: return now(command.text, error);
    }
    error = "nobody knows what that means";
    return false;
}

void GatheringSystem::view(GatheringView& out) const {
    const Gathering* g = current();
    if (g == nullptr) {
        return;
    }
    const int hour = sim_.time_.hourOfDay();
    out.id = g->id;
    out.def = sim_.defs_->idOf("Gatherings", g->kind);
    out.state = static_cast<uint8_t>(g->state);
    out.act = static_cast<uint8_t>(actNow());
    out.underway = g->state == GatherState::Underway;
    out.evening = hour >= 18 || hour < 6;
    out.floor = g->floor;
    const int count = static_cast<int>(g->poles.size());
    for (int i = 0; i < count; ++i) {
        // Round in a ring, once both ends stand.
        const int next = (i + 1) % count;
        const bool up = i < g->polesUp;
        out.poles.push_back(GatherPoleView{g->poles[static_cast<size_t>(i)], up, up && next < g->polesUp && next != i ? next : -1});
    }
    for (const Plate& p : plates()) {
        const auto before = std::count_if(out.plates.begin(), out.plates.end(), [&](const GatherPlateView& o) { return o.cell == p.cell; });
        out.plates.push_back(GatherPlateView{p.cell, sim_.defs_->idOf("Things", p.def), static_cast<int32_t>(before)});
    }
}

void GatheringSystem::step(const std::vector<Event>& events) {
    if (!rules_.present) {
        return;
    }
    for (const Event& e : events) {
        if (e.type == EventType::JobEnded && e.job == JobType::HarvestPlant && e.message == "done") {
            ++state_.picked;
        }
    }
    if (now() % kSecondsPerMinute != 0) {
        return;
    }
    if (now() % (10 * kSecondsPerMinute) == 0) {
        planAhead();
        // A couple that parted, or lost one of the two, won't be wanting it.
        const entt::registry& reg = sim_.things_->registry();
        for (Gathering& g : state_.book) {
            const GatherKind* k = kindOf(g.kind);
            if (k == nullptr || k->when != "wedding" || (g.state != GatherState::Planned && g.state != GatherState::Preparing)) {
                continue;
            }
            const bool both = g.a != kNoEntity && g.b != kNoEntity && reg.valid(g.a) && reg.valid(g.b) && sim_.social_->mates(g.a, g.b) &&
                              !(reg.all_of<Health>(g.a) && reg.get<Health>(g.a).dead) && !(reg.all_of<Health>(g.b) && reg.get<Health>(g.b).dead);
            const bool byHand = g.startAt <= now() && g.state == GatherState::Preparing;
            if (!both && !byHand) {
                g.a = kNoEntity;
                g.b = kNoEntity;
                drop(g, "there is nobody to marry any more");
            }
        }
    }
    state_.book.erase(std::remove_if(state_.book.begin(), state_.book.end(),
                                     [&](const Gathering& g) { return g.state == GatherState::Clearing && (now() >= g.until || state_.book.size() > 6); }),
                      state_.book.end());
    // Whichever is being held comes first in the book; the cleared one makes way for the next.
    if (state_.book.size() > 1 && state_.book[0].state == GatherState::Clearing && state_.book[1].startAt - now() <= rules_.prepareHours * kSecondsPerHour) {
        state_.book.erase(state_.book.begin());
    }
    Gathering* g = front();
    if (g == nullptr) {
        return;
    }
    switch (g->state) {
        case GatherState::Planned:
            if (g->startAt - now() <= rules_.prepareHours * kSecondsPerHour && !danger()) {
                prepare(*g);
            } else if (now() > g->startAt) {
                postpone(*g, "enemies are about");
            }
            break;
        case GatherState::Preparing:
            if (now() % (5 * kSecondsPerMinute) == 0 && danger()) {
                postpone(*g, "enemies are about");
                break;
            }
            bringGuests(*g);
            if (now() >= g->startAt && now() % (g->startAt == now() ? kSecondsPerMinute : 10 * kSecondsPerMinute) == 0 && ready(*g)) {
                g->state = GatherState::Underway;
                beginAct(*g, -1);
            }
            break;
        case GatherState::Underway: {
            if (danger()) {
                drop(*g, "enemies turned up");
                break;
            }
            const GatherKind* k = kindOf(g->kind);
            if (k == nullptr) {
                drop(*g, "nobody knows how it goes");
                break;
            }
            minute(*g);
            if (now() < g->until) {
                break;
            }
            const bool vows = g->act >= 0 && k->acts[static_cast<size_t>(g->act)].act == GatherAct::Vows;
            if (vows) {
                marry(*g);
                if (g->state != GatherState::Underway) {
                    break;
                }
            }
            if (g->came.empty()) {
                postpone(*g, "nobody came");
            } else if (g->act + 1 < static_cast<int>(k->acts.size()) && g->mishap != "coldfeet") {
                beginAct(*g, g->act + 1);
            } else {
                finish(*g);
            }
            break;
        }
        case GatherState::Clearing:
            break;
    }
}

void GatheringSystem::hashState(StateHasher& h) const {
    if (state_.book.empty() && state_.past.empty() && state_.lastHoliday < 0) {
        return;  // nothing yet: a game without gatherings hashes as it always did
    }
    const auto text = [&](const std::string& s) { h.add(s.c_str(), s.size()); };
    h.add(state_.next);
    h.add(state_.holidays);
    h.add(state_.weddings);
    h.add(state_.harvest);
    h.add(state_.guests);
    h.add(state_.lastAt);
    h.add(state_.lastHarvest);
    h.add(state_.picked);
    h.add(state_.lastHoliday);
    h.add(static_cast<uint64_t>(state_.past.size()));
    for (const Gathering& g : state_.book) {
        h.add(g.id);
        text(g.kind);
        h.add(static_cast<int>(g.state));
        h.add(g.startAt);
        h.add(g.until);
        h.add(g.act);
        h.add(g.delays);
        h.add(static_cast<uint64_t>(entt::to_integral(g.a)));
        h.add(static_cast<uint64_t>(entt::to_integral(g.b)));
        h.add(static_cast<uint64_t>(entt::to_integral(g.site)));
        h.add(static_cast<uint64_t>(entt::to_integral(g.speaker)));
        text(g.guests);
        h.add(g.visit);
        h.add(g.floor.x);
        h.add(g.floor.y);
        h.add(g.polesUp);
        h.add(g.mealsWanted);
        h.add(g.drinksWanted);
        for (const GatherFood& f : g.laid) {
            text(f.def);
            h.add(f.count);
        }
        h.add(g.served);
        h.add(g.hungry);
        h.add(g.taste);
        h.add(g.drunk);
        h.add(g.wet);
        h.add(g.music);
        h.add(g.fed);
        h.add(g.toasted);
        text(g.mishap);
        for (const Entity p : g.came) {
            h.add(static_cast<uint64_t>(entt::to_integral(p)));
        }
        for (const GatherPlace& p : g.places) {
            h.add(static_cast<uint64_t>(entt::to_integral(p.who)));
            h.add(p.cell.x);
            h.add(p.cell.y);
            h.add(static_cast<int>(p.role));
        }
    }
}

}  // namespace colony
