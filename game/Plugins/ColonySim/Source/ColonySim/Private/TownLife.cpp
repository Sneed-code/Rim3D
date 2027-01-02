// The chores a town's people are seen at (TownLife.h, docs/design/town-ai.md "A town you can watch").
#include "ColonySim/TownLife.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/TownRooms.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>

namespace colony {

namespace {

constexpr int kTownLifeYard = 5;        // cells round a building that count as its yard
constexpr float kTownLifeReach = 2.6f;  // metres: further off the one it is done for has left

uint64_t townLifeBits(Entity e) { return static_cast<uint64_t>(static_cast<std::underlying_type_t<Entity>>(e)); }

double townLifeUnit(uint64_t h) { return static_cast<double>(splitMix64(h) >> 11) / 9007199254740992.0; }

float townLifeNumber(const Def& def, const char* path, float fallback) { return static_cast<float>(def.number(path, static_cast<double>(fallback))); }

uint32_t townLifeRoles(const Def& def, const std::string& path) {
    uint32_t out = 0;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        TownRole role = TownRole::Hauler;
        if (townRoleFromName(def.textAt(path.c_str(), i), role)) {
            out |= 1u << static_cast<uint32_t>(role);
        }
    }
    return out;
}

ChorePlace townLifePlace(const std::string& name) {
    static constexpr const char* kNames[] = {"Thing", "Seat", "Open", "Door", "Beast", "Field", "Post", "Path", "Person", "Guest", "Beside", "Wall", "With"};
    for (size_t i = 0; i < std::size(kNames); ++i) {
        if (name == kNames[i]) {
            return static_cast<ChorePlace>(i);
        }
    }
    return ChorePlace::Path;
}

CellRect townLifeRect(const Town& t, const TownSite& s, int more = 0) {
    return CellRect{t.mapX + s.x - more, t.mapY + s.y - more, s.w + 2 * more, s.h + 2 * more, t.mapLevel};
}

// The cell `out` metres in front of a building's door (as Sim::stampTown puts it).
CellPos townLifeDoorstep(const Town& t, const TownSite& s, int out) {
    const CellRect r = townLifeRect(t, s);
    switch (s.facing.empty() ? 'S' : s.facing[0]) {
        case 'S': return CellPos{r.minX + r.sizeX / 2, r.minY - out, r.level};
        case 'N': return CellPos{r.minX + r.sizeX / 2, r.minY + r.sizeY - 1 + out, r.level};
        case 'W': return CellPos{r.minX - out, r.minY + r.sizeY / 2, r.level};
        default: return CellPos{r.minX + r.sizeX - 1 + out, r.minY + r.sizeY / 2, r.level};
    }
}

// One of the eight ways, 0 east and on anticlockwise: Job::progress keeps where somebody with nothing before them faces.
float townLifeWay(float dx, float dy) {
    const float ax = std::fabs(dx);
    const float ay = std::fabs(dy);
    const bool alongX = ay <= ax * 0.4142f;
    const bool alongY = ax < ay * 0.4142f;
    if (alongX) {
        return dx >= 0.0f ? 0.0f : 4.0f;
    }
    if (alongY) {
        return dy > 0.0f ? 2.0f : 6.0f;
    }
    return dy > 0.0f ? (dx > 0.0f ? 1.0f : 3.0f) : (dx < 0.0f ? 5.0f : 7.0f);
}

float townLifeDistSq(const Position& a, const Position& b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); }

bool townLifeHas(const std::vector<std::string>& list, const std::string& name) { return std::find(list.begin(), list.end(), name) != list.end(); }

}  // namespace

TownLifeRules TownLifeRules::read(const DefDatabase& defs) {
    TownLifeRules r;
    r.tradeFirst.assign(static_cast<size_t>(TownRole::Count), 0.4f);
    const Def* def = defs.find("Rules", "TownLife");
    if (def == nullptr) {
        return r;
    }
    r.present = true;
    for (size_t i = 0; i < r.tradeFirst.size(); ++i) {
        r.tradeFirst[i] = townLifeNumber(*def, (std::string("tradeFirst.") + townRoleName(static_cast<TownRole>(i))).c_str(), r.tradeFirst[i]);
    }
    r.relaxFirst = townLifeNumber(*def, "relaxFirst", r.relaxFirst);
    r.buildersFirst = townLifeNumber(*def, "buildersFirst", r.buildersFirst);
    r.farMetres = townLifeNumber(*def, "farMetres", r.farMetres);
    r.farTimes = std::max(1.0f, townLifeNumber(*def, "farTimes", r.farTimes));
    r.talkMetres = townLifeNumber(*def, "talkMetres", r.talkMetres);
    r.waryBelow = townLifeNumber(*def, "wary.below", r.waryBelow);
    r.waryNear = townLifeNumber(*def, "wary.nearMetres", r.waryNear);
    r.waryFar = townLifeNumber(*def, "wary.farMetres", r.waryFar);
    r.sightMetres = static_cast<int>(def->integer("sightMetres", r.sightMetres));
    r.sightSeconds = std::max(1, static_cast<int>(def->integer("sightSeconds", r.sightSeconds)));
    r.startledMetres = static_cast<int>(def->integer("startled.metres", r.startledMetres));
    r.startledSeconds = def->integer("startled.seconds", r.startledSeconds);
    for (const std::string& style : def->keys("hoursLater")) {
        r.hoursLater[style] = static_cast<int>(def->integer(("hoursLater." + style).c_str(), 0));
    }
    r.builders = townLifeRoles(*def, "repair.builders");
    r.sitesPerBuilder = townLifeNumber(*def, "repair.sitesPerBuilder", r.sitesPerBuilder);
    r.sitesMost = static_cast<int>(def->integer("repair.sitesMost", r.sitesMost));
    r.lookAhead = static_cast<int>(def->integer("repair.lookAhead", r.lookAhead));
    r.hitPointsPerUnit = std::max(1, static_cast<int>(def->integer("repair.hitPointsPerUnit", r.hitPointsPerUnit)));
    r.workPerHitPoint = townLifeNumber(*def, "repair.workPerHitPoint", r.workPerHitPoint);
    for (const std::string& kind : def->keys("repair.materials")) {
        r.materials[kind] = def->text(("repair.materials." + kind).c_str());
    }
    r.otherwise = def->text("repair.otherwise", r.otherwise);
    r.buyHour = static_cast<int>(def->integer("repair.buyHour", r.buyHour));
    r.buyShare = townLifeNumber(*def, "repair.buyShare", r.buyShare);
    r.awayAfterSeconds = def->integer("away.afterSeconds", r.awayAfterSeconds);
    r.awayWorkShare = townLifeNumber(*def, "away.workShare", r.awayWorkShare);
    r.awaySecondsPerHitPoint = std::max(0.1f, townLifeNumber(*def, "away.secondsPerHitPoint", r.awaySecondsPerHitPoint));
    r.awayTidyHours = static_cast<int>(def->integer("away.tidyAfterHours", r.awayTidyHours));
    std::vector<std::string> needs;
    std::vector<std::string> thens;
    std::vector<std::vector<std::string>> withs;
    for (size_t i = 0; i < def->count("chores"); ++i) {
        const std::string at = "chores." + std::to_string(i) + ".";
        const auto path = [&](const char* key) { return at + key; };
        TownChore c;
        c.id = def->text(path("id").c_str());
        c.roles = townLifeRoles(*def, path("roles"));
        c.place = townLifePlace(def->text(path("place").c_str()));
        const std::string side = def->text(path("side").c_str());
        c.side = side == "Front" ? ChoreSide::Front : side == "Back" ? ChoreSide::Back : ChoreSide::Any;
        for (size_t k = 0; k < def->count(path("things").c_str()); ++k) {
            if (const DefId thing = defs.idOf("Things", def->textAt(path("things").c_str(), k)); thing.valid()) {
                c.things.push_back(thing);
            }
        }
        for (size_t k = 0; k < def->count(path("purposes").c_str()); ++k) {
            c.purposes.push_back(def->textAt(path("purposes").c_str(), k));
        }
        for (size_t k = 0; k < def->count(path("kinds").c_str()); ++k) {
            TownSiteKind kind = TownSiteKind::Seat;
            if (townSiteKindFromName(def->textAt(path("kinds").c_str(), k), kind)) {
                c.kinds |= 1u << static_cast<uint32_t>(kind);
            }
        }
        for (size_t k = 0; k < def->count(path("styles").c_str()); ++k) {
            c.styles.push_back(def->textAt(path("styles").c_str(), k));
        }
        c.act = def->text(path("act").c_str());
        c.minutesFrom = static_cast<float>(def->numberAt(path("minutes").c_str(), 0, 10.0));
        c.minutesTo = std::max(c.minutesFrom, static_cast<float>(def->numberAt(path("minutes").c_str(), 1, 20.0)));
        c.hourFrom = static_cast<int>(def->numberAt(path("hours").c_str(), 0, 0.0));
        c.hourTo = static_cast<int>(def->numberAt(path("hours").c_str(), 1, 24.0));
        c.weight = townLifeNumber(*def, path("weight").c_str(), c.weight);
        if (const std::string when = def->text(path("when").c_str()); !when.empty()) {
            c.when = static_cast<uint8_t>((when.find("Work") != std::string::npos ? kChoreWork : 0) | (when.find("Guard") != std::string::npos ? kChoreGuard : 0) |
                                          (when.find("Relax") != std::string::npos ? kChoreRelax : 0) | (when.find("Night") != std::string::npos ? kChoreNight : 0) |
                                          (when.find("Startled") != std::string::npos ? kChoreStartled : 0));
        }
        c.most = static_cast<int>(def->integer(path("most").c_str(), 0));
        c.home = def->flag(path("home").c_str());
        c.dry = def->flag(path("dry").c_str());
        c.share = def->flag(path("share").c_str());
        c.wary = def->flag(path("wary").c_str());
        c.across = def->flag(path("across").c_str());
        c.out = std::max(1, static_cast<int>(def->integer(path("out").c_str(), 1)));
        c.leads = def->flag(path("leads").c_str());
        c.rounds = static_cast<int>(def->integer(path("rounds").c_str(), 0));
        c.load = def->text(path("load").c_str());
        needs.push_back(def->text(path("needs").c_str()));
        thens.push_back(def->text(path("then").c_str()));
        withs.emplace_back();
        for (size_t k = 0; k < def->count(path("with").c_str()); ++k) {
            withs.back().push_back(def->textAt(path("with").c_str(), k));
        }
        r.chores.push_back(std::move(c));
    }
    for (size_t i = 0; i < r.chores.size(); ++i) {
        for (size_t k = 0; k < r.chores.size(); ++k) {
            const std::string& id = r.chores[k].id;
            if (!needs[i].empty() && id == needs[i]) {
                r.chores[i].needs = static_cast<int>(k);
            }
            if (!thens[i].empty() && id == thens[i]) {
                r.chores[i].then = static_cast<int>(k);
            }
            if (townLifeHas(withs[i], id)) {
                r.chores[i].with.push_back(static_cast<int>(k));
            }
        }
    }
    return r;
}

TownLife::TownLife(Things& things, Map& map, JobSystem& jobs, const Weather& weather, Rooms& rooms, const DefDatabase& defs,
                   const GameTime& time, uint64_t seed)
    : things_(things),
      map_(map),
      jobs_(jobs),
      weather_(weather),
      rooms_(rooms),
      defs_(defs),
      time_(time),
      seed_(seed),
      rules_(TownLifeRules::read(defs)),
      chat_(defs.idOf("Interactions", "Chitchat")),
      deepTalk_(defs.idOf("Interactions", "DeepTalk")) {
    if (const Def* social = defs.find("Rules", "SocialRules")) {
        showSeconds_ = std::max<int64_t>(10, social->integer("talkShowSeconds", showSeconds_));
    }
}

const TownChore* TownLife::chore(const Job& job) const {
    return job.type == JobType::TownChore && job.count >= 0 && static_cast<size_t>(job.count) < rules_.chores.size()
               ? &rules_.chores[static_cast<size_t>(job.count)]
               : nullptr;
}

int TownLife::indexOf(const std::string& id) const {
    for (size_t i = 0; i < rules_.chores.size(); ++i) {
        if (rules_.chores[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const Town* TownLife::townOf(Entity pawn, const TownResident*& resident) const {
    const entt::registry& reg = things_.registry();
    const TownWorker* worker = reg.valid(pawn) ? reg.try_get<TownWorker>(pawn) : nullptr;
    const TownBrain* brain = worker != nullptr && towns_ ? towns_() : nullptr;
    const Town* t = brain != nullptr ? brain->town(worker->town) : nullptr;
    if (t == nullptr || !t->onMap || t->ruined) {
        return nullptr;
    }
    const uint64_t bits = townLifeBits(pawn);
    for (const TownResident& r : t->residents) {
        if (r.pawn == bits && r.alive) {
            resident = &r;
            return t;
        }
    }
    return nullptr;
}

uint8_t TownLife::whenNow(const TownResident& r) const {
    switch (r.now.activity) {
        case TownActivity::Sleep: return kChoreNight;
        case TownActivity::Relax: return kChoreRelax;
        case TownActivity::GuardPost: return kChoreGuard;
        case TownActivity::Eat: return kChoreRelax | kChoreWork;
        case TownActivity::Work:
        case TownActivity::Idle: return kChoreWork;
        default: return 0;
    }
}

int TownLife::hourOf(const Town& t) const {
    const auto later = rules_.hoursLater.find(t.style);
    return (time_.hourOfDay() + 24 - (later != rules_.hoursLater.end() ? later->second % 24 : 0)) % 24;
}

bool TownLife::hoursFit(const Town& t, const TownChore& c) const {
    const int h = hourOf(t);
    return c.hourFrom <= c.hourTo ? h >= c.hourFrom && h < c.hourTo : h >= c.hourFrom || h < c.hourTo;
}

bool TownLife::inPlace(const TownSite& s, const TownChore& c) const {
    if (s.destroyed) {
        return false;
    }
    if (c.purposes.empty() && c.kinds == 0) {
        return true;
    }
    return (c.kinds >> static_cast<uint32_t>(s.kind) & 1u) != 0 || townLifeHas(c.purposes, townPurposeOf(s.preset));
}

uint64_t TownLife::roll(const Town& t, const TownResident& r, uint64_t salt) const {
    return splitMix64(seed_ ^ (static_cast<uint64_t>(t.id) << 48) ^ (static_cast<uint64_t>(r.id) << 32) ^ static_cast<uint64_t>(time_.seconds) ^
                      (salt * 0x9E3779B97F4A7C15ULL));
}

const TownLife::Places& TownLife::placesOf(const Town& t) {
    if (const auto it = places_.find(t.id); it != places_.end()) {
        return it->second;
    }
    Places p;
    p.things.resize(rules_.chores.size());
    const entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const auto [e, owned, print] : reg.view<const TownOwned, const Footprint>().each()) {
        (void)print;
        if (owned.town == t.id && reg.all_of<Thing>(e)) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    std::map<uint32_t, std::vector<size_t>> users;  // a thing's def: the chores done at it
    for (size_t i = 0; i < rules_.chores.size(); ++i) {
        for (const DefId def : rules_.chores[i].things) {
            users[def.value].push_back(i);
        }
    }
    for (const Entity e : all) {
        const DefId def = reg.get<Thing>(e).def;
        const bool seat = defs_.get(def).flag("building.isSittable");
        const auto used = users.find(def.value);
        if (!seat && used == users.end()) {
            continue;
        }
        // The building it stands in, else the one whose yard it stands in.
        const CellRect at = reg.get<Footprint>(e).rect();
        const TownSite* site = nullptr;
        for (const int more : {0, kTownLifeYard}) {
            for (const TownSite& s : t.sites) {
                if (site == nullptr && townLifeRect(t, s, more).contains(CellPos{at.minX, at.minY, t.mapLevel})) {
                    site = &s;
                }
            }
        }
        const auto fitsHere = [&](const TownChore& c) { return (c.purposes.empty() && c.kinds == 0) || (site != nullptr && inPlace(*site, c)); };
        if (seat) {
            p.homeSeats.push_back(e);
            for (size_t i = 0; i < rules_.chores.size(); ++i) {
                if (rules_.chores[i].place == ChorePlace::Seat && rules_.chores[i].things.empty() && !rules_.chores[i].home && fitsHere(rules_.chores[i])) {
                    p.things[i].push_back(e);
                }
            }
        }
        if (used != users.end()) {
            for (const size_t i : used->second) {
                if (fitsHere(rules_.chores[i])) {
                    p.things[i].push_back(e);
                }
            }
        }
    }
    return places_.emplace(t.id, std::move(p)).first->second;
}

// Somebody of the colony stands within `farMetres` of the town: its people are worth watching closely.
bool TownLife::somebodyNear(const Town& t) const {
    const entt::registry& reg = things_.registry();
    for (const auto [e, side, pos] : reg.view<const Faction, const Position>().each()) {
        if (side.id != kPlayerFaction || !reg.all_of<Colonist>(e)) {
            continue;
        }
        const float dx = std::max({static_cast<float>(t.mapX) - pos.x, pos.x - static_cast<float>(t.mapX + t.mapW), 0.0f});
        const float dy = std::max({static_cast<float>(t.mapY) - pos.y, pos.y - static_cast<float>(t.mapY + t.mapH), 0.0f});
        if (dx * dx + dy * dy < rules_.farMetres * rules_.farMetres) {
            return true;
        }
    }
    return false;
}

bool TownLife::standable(Entity pawn, const TownWorker& at, CellPos c) const {
    return townOver(at.rect, c) && map_.walkable(c) && map_.buildingAt(c) == kNoEntity && !jobs_.reservedByOther(JobTarget{kNoEntity, c}, pawn) &&
           !jobs_.avoiding(pawn, JobTarget{kNoEntity, c}) && jobs_.canReach(cellOf(things_.registry().get<Position>(pawn)), c);
}

bool TownLife::standBeside(Entity pawn, const TownWorker& at, const CellRect& rect, const Footprint* print, ChoreSide side, CellPos& out) const {
    const Position& from = things_.registry().get<Position>(pawn);
    bool found = false;
    float best = 0.0f;
    for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
            const bool overX = x < rect.minX || x >= rect.minX + rect.sizeX;
            const bool overY = y < rect.minY || y >= rect.minY + rect.sizeY;
            if (overX == overY) {
                continue;  // on it, or off a corner
            }
            const CellPos c{x, y, rect.level};
            const float ax = from.x - static_cast<float>(x) - 0.5f;
            const float ay = from.y - static_cast<float>(y) - 0.5f;
            float cost = ax * ax + ay * ay;
            if (print != nullptr && side != ChoreSide::Any) {
                float lx = 0.0f;
                float ly = 0.0f;
                footprintLocal(rect, print->sizeX, print->sizeY, print->rotation, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, lx, ly);
                const bool front = ly > static_cast<float>(print->sizeY);
                const bool back = ly < 0.0f;
                cost += (side == ChoreSide::Front ? front : back) ? 0.0f : 1.0e6f;
            }
            if ((!found || cost < best) && standable(pawn, at, c)) {
                found = true;
                best = cost;
                out = c;
            }
        }
    }
    return found;
}

// A free cell between two distances from another, the first of a few drawn at random.
bool TownLife::ringCell(Entity pawn, const TownWorker& at, CellPos centre, int nearest, int furthest, uint64_t salt, CellPos& out) const {
    const uint64_t across = static_cast<uint64_t>(2 * furthest + 1);
    for (uint64_t k = 0; k < 30; ++k) {
        const uint64_t h = splitMix64(salt + k);
        const int dx = static_cast<int>(h % across) - furthest;
        const int dy = static_cast<int>((h >> 20) % across) - furthest;
        const int off = dx * dx + dy * dy;
        if (off < nearest * nearest || off > furthest * furthest) {
            continue;
        }
        const CellPos c{centre.x + dx, centre.y + dy, centre.level};
        if (standable(pawn, at, c)) {
            out = c;
            return true;
        }
    }
    return false;
}

bool TownLife::find(Entity pawn, const Town& t, const TownResident& r, const TownWorker& at, int index, uint64_t salt, Job& out) {
    const TownChore& c = rules_.chores[static_cast<size_t>(index)];
    const entt::registry& reg = things_.registry();
    const Position& me = reg.get<Position>(pawn);
    const bool rain = weather_.deteriorationFactor() > 1.0f;
    const auto wet = [&](CellPos cell) { return c.dry && rain && !rooms_.indoors(cell); };
    const auto set = [&](CellPos cell, Entity target, float dx, float dy) {
        out = Job{};
        out.type = JobType::TownChore;
        out.count = index;
        out.cell = cell;
        out.site = target;
        out.progress = townLifeWay(dx, dy);
        return true;
    };
    const auto towards = [&](CellPos cell, CellPos to) { return set(cell, kNoEntity, static_cast<float>(to.x - cell.x), static_cast<float>(to.y - cell.y)); };
    const auto taken = [&](Entity thing) {
        for (const TownResident& o : t.residents) {
            const Entity other = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(o.pawn));
            if (o.pawn == 0 || other == pawn || !reg.valid(other)) {
                continue;
            }
            const Worker* w = reg.try_get<Worker>(other);
            if (w != nullptr && w->job.type != JobType::None && w->job.site == thing) {
                return true;  // at a chore of theirs, or at the bench's own work
            }
        }
        return false;
    };
    // The seat that stands at a worktop.
    const auto seatAt = [&](const CellRect& top, CellPos& cell) {
        for (int y = top.minY - 1; y <= top.minY + top.sizeY; ++y) {
            for (int x = top.minX - 1; x <= top.minX + top.sizeX; ++x) {
                const CellPos at2{x, y, top.level};
                const bool corner = (x < top.minX || x >= top.minX + top.sizeX) == (y < top.minY || y >= top.minY + top.sizeY);
                const Entity seat = corner || !map_.inBounds(at2) ? kNoEntity : map_.buildingAt(at2);
                if (seat != kNoEntity && reg.all_of<Thing>(seat) && defs_.get(reg.get<Thing>(seat).def).flag("building.isSittable")) {
                    cell = at2;
                    return true;
                }
            }
        }
        return false;
    };
    const TownSite* home = t.site(r.bed);
    switch (c.place) {
        case ChorePlace::Seat:
        case ChorePlace::Thing: {
            const Places& p = placesOf(t);
            std::vector<Entity> left;
            for (const Entity e : c.home && c.place == ChorePlace::Seat ? p.homeSeats : p.things[static_cast<size_t>(index)]) {
                if (!reg.valid(e) || !things_.spawned(e) || !reg.all_of<Footprint>(e)) {
                    continue;
                }
                if (c.home && (home == nullptr || !townOver(townLifeRect(t, *home), cellOf(reg.get<Position>(e))))) {
                    continue;
                }
                left.push_back(e);
            }
            // The nearest of a few drawn at random: near enough to be sensible, not always the same one.
            Entity best = kNoEntity;
            CellPos stand;
            float bestDist = 0.0f;
            for (uint64_t k = 0; k < 4 && !left.empty(); ++k) {
                const size_t pick = static_cast<size_t>(splitMix64(salt + k) % left.size());
                const Entity e = left[pick];
                left.erase(left.begin() + static_cast<std::ptrdiff_t>(pick));
                const float dist = townLifeDistSq(me, reg.get<Position>(e));
                if (best != kNoEntity && dist >= bestDist) {
                    continue;
                }
                const Footprint& print = reg.get<Footprint>(e);
                CellPos cell;
                if (c.place == ChorePlace::Seat) {
                    cell = print.origin;
                    if (!defs_.get(reg.get<Thing>(e).def).flag("building.isSittable") && (taken(e) || !seatAt(print.rect(), cell))) {
                        continue;  // a loom or a wheel without its stool
                    }
                    if (!map_.walkable(cell) || jobs_.reservedByOther(JobTarget{kNoEntity, cell}, pawn) || jobs_.avoiding(pawn, JobTarget{e, CellPos{}}) ||
                        !jobs_.canReach(cellOf(me), cell)) {
                        continue;
                    }
                } else if ((!c.share && taken(e)) || jobs_.avoiding(pawn, JobTarget{e, CellPos{}}) ||
                           !standBeside(pawn, at, print.rect(), &print, c.side, cell)) {
                    continue;
                }
                if (wet(cell)) {
                    continue;
                }
                best = e;
                bestDist = dist;
                stand = cell;
            }
            const bool onIt = best != kNoEntity && c.place == ChorePlace::Seat && defs_.get(reg.get<Thing>(best).def).flag("building.isSittable");
            return best != kNoEntity && set(stand, onIt ? kNoEntity : best, 1.0f, 0.0f);
        }
        case ChorePlace::Door: {
            if (home == nullptr || home->destroyed) {
                return false;
            }
            for (const int off : {1, 2}) {
                const CellPos cell = townLifeDoorstep(t, *home, off);
                if (standable(pawn, at, cell) && !wet(cell)) {
                    return towards(cell, townLifeDoorstep(t, *home, 0));
                }
            }
            return false;
        }
        case ChorePlace::Field:
        case ChorePlace::Open: {
            std::vector<const TownSite*> sites;
            if (c.home) {
                if (home != nullptr) {
                    sites.push_back(home);
                }
            } else {
                for (const TownSite& s : t.sites) {
                    if (inPlace(s, c)) {
                        sites.push_back(&s);
                    }
                }
            }
            if (sites.empty()) {
                return false;
            }
            const TownSite& s = *sites[static_cast<size_t>(splitMix64(salt) % sites.size())];
            const bool field = c.place == ChorePlace::Field;
            const bool centre = c.act == "Speak";
            const CellRect rect = townLifeRect(t, s, field || c.home ? 0 : 3);
            const CellPos middle{rect.minX + rect.sizeX / 2, rect.minY + rect.sizeY / 2, rect.level};
            CellPos best;
            int bestOff = -1;
            const int top = c.home ? townTopLevel(map_, rect) : rect.level;  // on any floor of their house
            for (uint64_t k = 0; k < 30; ++k) {
                const CellPos cell{rect.minX + static_cast<int>(splitMix64(salt + 100 + 2 * k) % static_cast<uint64_t>(rect.sizeX)),
                                   rect.minY + static_cast<int>(splitMix64(salt + 101 + 2 * k) % static_cast<uint64_t>(rect.sizeY)),
                                   rect.level + (top > rect.level ? static_cast<int>(splitMix64(salt + 211 + k) % static_cast<uint64_t>(top - rect.level + 1)) : 0)};
                if (!standable(pawn, at, cell) || rooms_.indoors(cell) != c.home || wet(cell)) {
                    continue;
                }
                const int off = std::abs(cell.x - middle.x) + std::abs(cell.y - middle.y);
                if (bestOff < 0 || off < bestOff) {
                    best = cell;
                    bestOff = off;
                }
                if (!centre) {
                    break;
                }
            }
            const uint64_t way = splitMix64(salt + 7);
            return bestOff >= 0 && set(best, kNoEntity, static_cast<float>(way % 7) - 3.0f, static_cast<float>(way / 7 % 7) - 3.0f);
        }
        case ChorePlace::Beast: {
            std::vector<Entity> beasts;
            for (const auto [e, owned, animal, pos] : reg.view<const TownOwned, const Animal, const Position>().each()) {
                (void)animal;
                (void)pos;
                const Health* h = reg.try_get<Health>(e);
                if (owned.town == t.id && things_.spawned(e) && (h == nullptr || !h->incapacitated())) {
                    beasts.push_back(e);
                }
            }
            if (beasts.empty()) {
                return false;
            }
            std::sort(beasts.begin(), beasts.end());
            const Entity e = beasts[static_cast<size_t>(splitMix64(salt) % beasts.size())];
            const CellPos there = cellOf(reg.get<Position>(e));
            CellPos cell;
            return !taken(e) && standBeside(pawn, at, CellRect{there.x, there.y, 1, 1, there.level}, nullptr, ChoreSide::Any, cell) && !wet(cell) &&
                   set(cell, e, 1.0f, 0.0f);
        }
        case ChorePlace::Post: {
            const uint32_t site = r.now.post >= 0 && static_cast<size_t>(r.now.post) < t.posts.size() ? t.posts[static_cast<size_t>(r.now.post)].site : 0;
            const TownSite* s = site != 0 ? t.site(site) : nullptr;
            if (s == nullptr) {
                return false;
            }
            const CellRect rect = townLifeRect(t, *s, 1);
            const float mx = static_cast<float>(t.mapX) + static_cast<float>(t.mapW) * 0.5f;
            const float my = static_cast<float>(t.mapY) + static_cast<float>(t.mapH) * 0.5f;
            for (uint64_t k = 0; k < 24; ++k) {
                const CellPos cell{rect.minX + static_cast<int>(splitMix64(salt + 2 * k) % static_cast<uint64_t>(rect.sizeX)),
                                   rect.minY + static_cast<int>(splitMix64(salt + 2 * k + 1) % static_cast<uint64_t>(rect.sizeY)), rect.level};
                const CellPos step = townLifeDoorstep(t, *s, 1);
                if (cell == step || !standable(pawn, at, cell)) {
                    continue;  // not in the doorway
                }
                return set(cell, kNoEntity, static_cast<float>(cell.x) + 0.5f - mx, static_cast<float>(cell.y) + 0.5f - my);  // looking out of the town
            }
            return false;
        }
        case ChorePlace::Path: {
            for (uint64_t k = 0; k < 8 && !t.sites.empty(); ++k) {
                const TownSite& s = t.sites[static_cast<size_t>(splitMix64(salt + k) % t.sites.size())];
                if (s.destroyed || s.kind == TownSiteKind::Field) {
                    continue;
                }
                const CellPos cell = townLifeDoorstep(t, s, 3);
                if (standable(pawn, at, cell) && !rooms_.indoors(cell) && !wet(cell)) {
                    return towards(cell, townLifeDoorstep(t, s, k % 2 == 0 ? 0 : 6));
                }
            }
            return false;
        }
        case ChorePlace::Person: {
            // The nearest who stands at something that can wait.
            Entity best = kNoEntity;
            float bestDist = rules_.talkMetres * rules_.talkMetres;
            CellPos stand;
            for (const TownResident& o : t.residents) {
                const Entity e = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(o.pawn));
                if (o.pawn == 0 || !o.alive || e == pawn || !reg.valid(e) || !reg.all_of<Worker, TownWorker, Position>(e) || !things_.spawned(e) ||
                    reg.any_of<Fighter, Talking>(e) || reg.get<Position>(e).level != me.level) {
                    continue;
                }
                const Job& theirs = reg.get<Worker>(e).job;
                const TownChore* busy = chore(theirs);
                const CellPos there = cellOf(reg.get<Position>(e));
                if (!(theirs.type == JobType::Wait || (busy != nullptr && theirs.step == 1 && busy->place != ChorePlace::Seat && busy->place != ChorePlace::Person &&
                                                       busy->place != ChorePlace::With && busy->rounds == 0 && busy->act != "Speak" && busy->act != "SitGround")) ||
                    taken(e) || map_.buildingAt(there) != kNoEntity || wet(there)) {
                    continue;
                }
                const float dist = townLifeDistSq(me, reg.get<Position>(e));
                CellPos cell;
                if (dist < bestDist && standBeside(pawn, at, CellRect{there.x, there.y, 1, 1, there.level}, nullptr, ChoreSide::Any, cell)) {
                    best = e;
                    bestDist = dist;
                    stand = cell;
                }
            }
            return best != kNoEntity && set(stand, best, 1.0f, 0.0f);
        }
        case ChorePlace::Guest: {
            Entity guest = kNoEntity;
            float bestDist = 0.0f;
            for (const auto [e, side, person, pos] : reg.view<const Faction, const Colonist, const Position>().each()) {
                (void)person;
                if (side.id != kPlayerFaction || pos.level != me.level || !townOver(at.rect, cellOf(pos)) || reg.all_of<Prisoner>(e) || taken(e)) {
                    continue;
                }
                const float dist = townLifeDistSq(me, pos);
                if (guest == kNoEntity || dist < bestDist || (dist == bestDist && e < guest)) {
                    guest = e;
                    bestDist = dist;
                }
            }
            CellPos cell;
            return guest != kNoEntity &&
                   ringCell(pawn, at, cellOf(reg.get<Position>(guest)), static_cast<int>(rules_.waryNear), static_cast<int>(rules_.waryNear) + 3, salt, cell) &&
                   set(cell, guest, 1.0f, 0.0f);
        }
        case ChorePlace::Beside: {
            for (const TownResident& o : t.residents) {
                const Entity e = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(o.pawn));
                const Worker* w = o.pawn != 0 && e != pawn && reg.valid(e) && things_.spawned(e) ? reg.try_get<Worker>(e) : nullptr;
                CellPos cell;
                if (w == nullptr || w->job.type != JobType::TownChore || w->job.count != c.needs || w->job.step != 1 ||
                    !ringCell(pawn, at, cellOf(reg.get<Position>(e)), 2, 5, salt, cell) || wet(cell)) {
                    continue;
                }
                return set(cell, e, 1.0f, 0.0f);
            }
            return false;
        }
        case ChorePlace::Wall: {
            // Before a plain piece of their own house's outer wall: not its door, not a window.
            if (home == nullptr || home->destroyed) {
                return false;
            }
            const CellRect house = townLifeRect(t, *home);
            const CellPos step = townLifeDoorstep(t, *home, 1);
            const int round = 2 * (house.sizeX + house.sizeY);
            for (uint64_t k = 0; k < 12; ++k) {
                int along = static_cast<int>(splitMix64(salt + k) % static_cast<uint64_t>(round));
                CellPos cell{house.minX, house.minY - 1, house.level};
                CellPos wall{house.minX, house.minY, house.level};
                if (along < 2 * house.sizeX) {
                    const bool far = along >= house.sizeX;
                    wall = CellPos{house.minX + along % house.sizeX, far ? house.minY + house.sizeY - 1 : house.minY, house.level};
                    cell = CellPos{wall.x, far ? wall.y + 1 : wall.y - 1, house.level};
                } else {
                    along -= 2 * house.sizeX;
                    const bool far = along >= house.sizeY;
                    wall = CellPos{far ? house.minX + house.sizeX - 1 : house.minX, house.minY + along % house.sizeY, house.level};
                    cell = CellPos{far ? wall.x + 1 : wall.x - 1, wall.y, house.level};
                }
                const Entity piece = map_.inBounds(wall) ? map_.buildingAt(wall) : kNoEntity;
                if (piece == kNoEntity || std::abs(cell.x - step.x) + std::abs(cell.y - step.y) < 2 || !standable(pawn, at, cell) ||
                    rooms_.indoors(cell) || wet(cell)) {
                    continue;
                }
                const Dir8Step plain = jobs_.wallBehind(cell);  // never a window or a door
                if (plain.dx == wall.x - cell.x && plain.dy == wall.y - cell.y) {
                    return towards(cell, wall);
                }
            }
            return false;
        }
        case ChorePlace::With: {
            Entity best = kNoEntity;
            float bestDist = rules_.talkMetres * rules_.talkMetres;
            CellPos stand;
            for (const TownResident& o : t.residents) {
                const Entity e = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(o.pawn));
                if (o.pawn == 0 || !o.alive || e == pawn || !reg.valid(e) || !reg.all_of<Worker, TownWorker, Position>(e) || !things_.spawned(e) ||
                    reg.any_of<Fighter, Talking>(e) || reg.get<Position>(e).level != me.level) {
                    continue;
                }
                const Job& theirs = reg.get<Worker>(e).job;
                if (chore(theirs) == nullptr || theirs.step != 1 || std::find(c.with.begin(), c.with.end(), theirs.count) == c.with.end() || taken(e)) {
                    continue;
                }
                const float dist = townLifeDistSq(me, reg.get<Position>(e));
                const CellPos there = cellOf(reg.get<Position>(e));
                if (dist >= bestDist || wet(there)) {
                    continue;
                }
                // The way they look: at what they work at, or where they chose to.
                static constexpr int kWayX[] = {1, 1, 0, -1, -1, -1, 0, 1};
                static constexpr int kWayY[] = {0, 1, 1, 1, 0, -1, -1, -1};
                int dx = kWayX[static_cast<size_t>(theirs.progress) % 8];
                int dy = kWayY[static_cast<size_t>(theirs.progress) % 8];
                int deep = 0;
                const Footprint* top = theirs.site != kNoEntity && reg.valid(theirs.site) ? reg.try_get<Footprint>(theirs.site) : nullptr;
                if (top != nullptr) {
                    const CellRect rect = top->rect();
                    dx = there.x < rect.minX ? 1 : there.x >= rect.minX + rect.sizeX ? -1 : 0;
                    dy = dx != 0 ? 0 : there.y < rect.minY ? 1 : -1;
                    deep = dx != 0 ? rect.sizeX : rect.sizeY;
                }
                if (c.across && (top == nullptr || deep != 1)) {
                    continue;  // too wide to reach over
                }
                const int off = c.side == ChoreSide::Back ? -c.out : c.across ? deep + 1 : c.out;
                CellPos cell{there.x + dx * off, there.y + dy * off, there.level};
                if (c.side == ChoreSide::Any && !c.across ? !standBeside(pawn, at, CellRect{there.x, there.y, 1, 1, there.level}, nullptr, ChoreSide::Any, cell)
                                                          : (top != nullptr && !c.across && off > 0) || !standable(pawn, at, cell)) {
                    continue;
                }
                if (wet(cell)) {
                    continue;
                }
                best = e;
                bestDist = dist;
                stand = cell;
            }
            return best != kNoEntity && set(stand, best, 1.0f, 0.0f);
        }
    }
    return false;
}

int64_t TownLife::lasts(const TownChore& c) const {
    const bool two = c.place == ChorePlace::With;
    const int64_t once = lengths_ && (two || c.rounds > 0) ? lengths_(c.act, two) : 0;
    return once * static_cast<int64_t>(std::max(1, c.rounds));
}

int64_t TownLife::since(const Job& job) const {
    const TownChore* c = chore(job);
    return c != nullptr && job.until != 0 ? time_.seconds - (job.until - lasts(*c)) : -kTownTogetherSeconds;
}

bool TownLife::think(Entity pawn, Job& out, bool first) {
    const TownResident* r = nullptr;
    const Town* t = rules_.present ? townOf(pawn, r) : nullptr;
    if (t == nullptr || t->alarm == TownAlarm::Alarm) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const TownWorker& at = reg.get<TownWorker>(pawn);
    // What follows the chore that has just ended: who picked the basket up now carries it.
    if (const auto it = next_.find(pawn); it != next_.end()) {
        const auto [follows, ended] = it->second;
        next_.erase(it);
        if (time_.seconds - ended <= 2 && t->startledUntil <= time_.seconds && find(pawn, *t, *r, at, follows, roll(*t, *r, 50), out)) {
            return true;
        }
    }
    const uint8_t when = t->startledUntil > time_.seconds ? kChoreStartled : whenNow(*r);
    if (first) {
        if (when == 0 || when == kChoreNight) {
            return false;
        }
        const uint32_t role = static_cast<uint32_t>(r->role);
        float share = (when & kChoreRelax) != 0 ? rules_.relaxFirst : (when & kChoreGuard) != 0 ? 1.0f : rules_.tradeFirst[role];
        share = when == kChoreStartled ? 1.0f : share;
        if ((when & kChoreWork) != 0 && (rules_.builders >> role & 1u) != 0 && !t->lost.empty()) {
            share = std::min(share, rules_.buildersFirst);  // there is something to build up again
        }
        if (townLifeUnit(roll(*t, *r, 1)) >= static_cast<double>(share)) {
            return false;
        }
    }
    // Who is at what already.
    std::vector<int> busy(rules_.chores.size(), 0);
    std::vector<int> under(rules_.chores.size(), 0);
    for (const TownResident& o : t->residents) {
        const Entity e = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(o.pawn));
        const Worker* w = o.pawn != 0 && e != pawn && reg.valid(e) ? reg.try_get<Worker>(e) : nullptr;
        if (w != nullptr && chore(w->job) != nullptr) {
            ++busy[static_cast<size_t>(w->job.count)];
            under[static_cast<size_t>(w->job.count)] += w->job.step == 1 ? 1 : 0;
        }
    }
    const Places& places = placesOf(*t);
    const bool wary = wary_ && wary_(t->faction);
    std::vector<float> weights(rules_.chores.size(), 0.0f);
    float total = 0.0f;
    for (size_t i = 0; i < rules_.chores.size(); ++i) {
        const TownChore& c = rules_.chores[i];
        if ((c.when & when) == 0 || (c.roles != 0 && (c.roles >> static_cast<uint32_t>(r->role) & 1u) == 0) || (c.wary && !wary) ||
            (c.most > 0 && busy[i] >= c.most) || (c.needs >= 0 && under[static_cast<size_t>(c.needs)] == 0) || !hoursFit(*t, c) ||
            (!c.styles.empty() && !townLifeHas(c.styles, t->style)) ||
            ((c.place == ChorePlace::Thing || (c.place == ChorePlace::Seat && !c.home)) && places.things[i].empty()) ||
            (c.place == ChorePlace::With && std::none_of(c.with.begin(), c.with.end(), [&under](int k) { return under[static_cast<size_t>(k)] > 0; }))) {
            continue;
        }
        weights[i] = c.weight;
        total += c.weight;
    }
    for (uint64_t attempt = 0; attempt < 5 && total > 0.0f; ++attempt) {
        float pick = static_cast<float>(townLifeUnit(roll(*t, *r, 10 + attempt))) * total;
        size_t chosen = weights.size();
        for (size_t i = 0; i < weights.size(); ++i) {
            if (weights[i] <= 0.0f) {
                continue;
            }
            chosen = i;
            if (pick < weights[i]) {
                break;
            }
            pick -= weights[i];
        }
        if (chosen == weights.size()) {
            return false;
        }
        if (find(pawn, *t, *r, at, static_cast<int>(chosen), roll(*t, *r, 100 + attempt), out)) {
            return true;
        }
        total -= weights[chosen];
        weights[chosen] = 0.0f;
    }
    return false;
}

bool TownLife::fits(Entity pawn, const Job& job, std::string& why) const {
    const TownChore* c = chore(job);
    const TownResident* r = nullptr;
    const Town* t = c != nullptr ? townOf(pawn, r) : nullptr;
    if (t == nullptr) {
        why = "it is no town chore any more";
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (job.site != kNoEntity && (!reg.valid(job.site) || !things_.spawned(job.site))) {
        why = "what it was at is gone";
        return false;
    }
    if (t->startledUntil > time_.seconds && (c->when & kChoreStartled) == 0) {
        why = "a shot fell";
        return false;
    }
    if (time_.seconds % 60 == static_cast<int64_t>(r->id % 60) && (c->when & (whenNow(*r) | kChoreStartled)) == 0) {
        why = "the hour has other plans";
        return false;
    }
    return true;
}

// The two stand and talk: the pair's motion and faces show from it (SimMotions.cpp).
bool TownLife::talks(Entity a, Entity b, int64_t until) {
    entt::registry& reg = things_.registry();
    const Talking* now = reg.try_get<Talking>(a);
    if (now != nullptr && now->with == b && now->until > time_.seconds + 1) {
        return true;
    }
    const DefId def = deepTalk_.valid() && splitMix64(static_cast<uint64_t>(until) ^ townLifeBits(a)) % 8 == 0 ? deepTalk_ : chat_;
    if (!def.valid() || (now == nullptr && reg.all_of<Talking>(b))) {
        return false;
    }
    const int64_t shows = time_.seconds + showSeconds_;
    const bool leads = now == nullptr || !now->started;  // each has the word in turn
    reg.emplace_or_replace<Talking>(a, Talking{def, b, shows, leads, true});
    reg.emplace_or_replace<Talking>(b, Talking{def, a, shows, !leads, true});
    return true;
}

bool TownLife::work(Entity pawn, Job& job) {
    entt::registry& reg = things_.registry();
    const TownResident* r = nullptr;
    const Town* t = townOf(pawn, r);
    const TownChore* c = chore(job);
    if (t == nullptr || c == nullptr) {
        return true;
    }
    if (job.until == 0) {
        const float minutes = c->minutesFrom + static_cast<float>(townLifeUnit(roll(*t, *r, 3))) * (c->minutesTo - c->minutesFrom);
        const bool calls = c->place == ChorePlace::Person || c->place == ChorePlace::Guest;  // hold somebody else up, so never longer
        job.until = time_.seconds + std::max<int64_t>(1, static_cast<int64_t>(minutes * 60.0f * (calls || somebodyNear(*t) ? 1.0f : rules_.farTimes)));
        if (const int64_t whole = lasts(*c); whole > 0) {
            job.until = time_.seconds + whole + (c->place == ChorePlace::With ? kTownTogetherSeconds : 0);
        }
    }
    if (time_.seconds >= job.until) {
        if (c->then >= 0) {
            next_[pawn] = {c->then, time_.seconds};
        }
        return true;
    }
    if (c->place == ChorePlace::Person || c->place == ChorePlace::Beast || c->place == ChorePlace::Guest || c->place == ChorePlace::Beside ||
        c->place == ChorePlace::With) {
        const float reach = c->place == ChorePlace::Guest ? rules_.waryFar : c->place == ChorePlace::Beside ? 7.0f : kTownLifeReach;
        if (townLifeDistSq(reg.get<Position>(pawn), reg.get<Position>(job.site)) > reach * reach) {
            return true;  // they went on
        }
    }
    if (c->place == ChorePlace::Beside) {
        const Worker* w = reg.try_get<Worker>(job.site);
        if (w == nullptr || w->job.type != JobType::TownChore || w->job.count != c->needs) {
            return true;  // it is over
        }
    }
    if (c->place == ChorePlace::With) {
        Worker* w = reg.try_get<Worker>(job.site);
        if (w == nullptr || chore(w->job) == nullptr || w->job.step != 1 || reg.all_of<Fighter>(job.site) ||
            std::find(c->with.begin(), c->with.end(), w->job.count) == c->with.end()) {
            return true;
        }
        w->job.until = std::max(w->job.until, time_.seconds + 2);  // they stay for it
    }
    if (c->place == ChorePlace::Person) {
        Worker* w = reg.try_get<Worker>(job.site);
        const TownChore* theirs = w != nullptr ? chore(w->job) : nullptr;
        if (w == nullptr || !(w->job.type == JobType::Wait || (theirs != nullptr && w->job.step == 1)) || reg.all_of<Fighter>(job.site) ||
            !talks(pawn, job.site, job.until)) {
            return true;
        }
        w->job.until = std::max(w->job.until, time_.seconds + 2);  // they stay for it
    }
    if (time_.tick && whenNow(*r) == kChoreRelax) {
        if (Joy* joy = reg.try_get<Joy>(pawn)) {
            const TownBrain* brain = towns_();
            joy->level = std::min(1.0f, joy->level + static_cast<float>(brain->rules().joyPerHour / static_cast<double>(kSecondsPerHour)));
        }
    }
    return false;
}

// ---- On the job system ----------------------------------------------------------------------------------------------

bool JobSystem::thinkTownFirst(Entity pawn, Job& out) {
    return townLife_ != nullptr && things_.registry().all_of<TownWorker>(pawn) && townLife_->think(pawn, out, true);
}

bool JobSystem::thinkTownAfter(Entity pawn, Job& out) {
    return townLife_ != nullptr && things_.registry().all_of<TownWorker>(pawn) && townLife_->think(pawn, out, false);
}

JobSystem::StepResult JobSystem::townChoreWork(Entity pawn, Job& job) {
    return townLife_ == nullptr || townLife_->work(pawn, job) ? StepResult::Next : StepResult::Running;
}

}  // namespace colony
