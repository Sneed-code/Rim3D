#include "ColonySim/Animals.h"

#include "ColonySim/AnimalLook.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

// What an animal's size does to the way it moves (docs/design/big-animals.md, all ours): how much room its body takes, how
// slowly a heavy one turns and gathers speed, how long its legs make its step, and how a herd spaces itself. One set of
// rules for every kind, worked out from its weight; a def only says what the rule can't know (a long tail, a tight flock).

namespace colony {

namespace {

constexpr float kBodyGravity = 9.81f;
constexpr float kBodyStepsPerSecond = 30.0f;
constexpr float kBodySpiralTurn = 2.3999632f;  // the golden angle: places round a middle that never line up
constexpr float kBodySpiralGap = 1.6f;         // neighbours on that spiral stand this many times its step apart

float bodyCubeRoot(float kg) { return std::cbrt(std::max(0.01f, kg)); }

// Metres from the ground to the hip, by weight: a sheep 0.55, a horse 1.0, an elephant 2.1.
float bodyLeg(float kg) { return 0.15f * std::pow(std::max(0.01f, kg), 0.31f); }

// Metres a step at a Froude number (speed squared over gravity times leg length): animals of every size walk alike at the
// same one, which is why a big one's walk looks slow.
float bodyFroudePace(float froude, float leg) { return std::sqrt(froude * kBodyGravity * leg) / kBodyStepsPerSecond; }

}  // namespace

void AnimalSystem::readBody(const Def& def, Kind& kind) const {
    kind.massKg = bodyMassKg(def);
    const float root = bodyCubeRoot(kind.massKg);
    kind.leg = bodyLeg(kind.massKg);
    kind.ahead = static_cast<float>(def.number("race.bodyAheadM", static_cast<double>(0.5f * rules_.bodyLength * root)));
    kind.side = static_cast<float>(def.number("race.bodySideM", static_cast<double>(rules_.bodySide * root)));
    if (!def.has("race.bodyAheadM") && kind.ahead < rules_.bodyLeast) {
        kind.ahead = 0.0f;  // person-sized or less: the usual room does
        kind.side = 0.0f;
    }
    const std::string flock = def.text("race.flock", kind.predator ? "Pack" : "Loose");
    kind.flock = flock == "Tight" ? AnimalFlock::Tight : flock == "Family" ? AnimalFlock::Family : flock == "Pack" ? AnimalFlock::Pack : AnimalFlock::Loose;
}

float AnimalSystem::grownScale(Entity animal, const Kind& kind) const {
    // Worked out once an hour of the clock, so it is the same whenever the game was loaded.
    const int64_t hour = time_.seconds / kSecondsPerHour;
    if (hour != scalesHour_) {
        scales_.clear();
        scalesHour_ = hour;
    }
    const uint32_t id = static_cast<uint32_t>(entt::to_integral(animal));
    if (const auto it = scales_.find(id); it != scales_.end()) {
        return it->second;
    }
    const Animal& a = things_.registry().get<Animal>(animal);
    const uint64_t salt = splitMix64(seed_ ^ (static_cast<uint64_t>(entt::to_integral(animal)) * 0x9E3779B97F4A7C15ULL));
    const double age = static_cast<double>(std::max<int64_t>(0, hour * kSecondsPerHour - a.bornAt));
    const float grown = kind.adultAgeSeconds > 0 ? static_cast<float>(std::min(1.0, age / static_cast<double>(kind.adultAgeSeconds))) : 1.0f;
    const float scale = makeAnimalLook(kind.look, salt, female_ && female_(animal), grown, 0.0f).scale;
    scales_.emplace(id, scale);
    return scale;
}

AnimalBody AnimalSystem::body(Entity animal) const {
    AnimalBody out;
    const Kind* kind = kindOf(animal);
    if (kind == nullptr) {
        return out;
    }
    const float scale = grownScale(animal, *kind);
    const Animal& a = things_.registry().get<Animal>(animal);
    out.ahead = kind->ahead * scale;
    out.side = kind->side * scale;
    if (kind->ahead < rules_.bodyLeast) {
        out.ahead = 0.0f;
        out.side = 0.0f;
    } else {
        // The young of a large kind are small, but nobody walks through them.
        out.ahead = std::max(out.ahead, kPawnRadius);
        out.side = std::max(out.side, kPawnRadius);
    }
    out.calm = a.temper == AnimalTemper::Calm;
    out.massKg = kind->massKg * scale * scale * scale;
    if (out.massKg >= rules_.turnSlowKg) {
        const float big = std::max(1.0f, out.massKg) / 5000.0f;
        const bool hurries = !out.calm || a.mode == AnimalMode::Flee || things_.registry().all_of<Burning>(animal);
        const float degrees = rules_.turnDegrees / std::sqrt(big) * (hurries ? rules_.turnHurried : 1.0f);
        out.turnPerStep = degrees * 3.14159265f / 180.0f / kBodyStepsPerSecond;
        out.gather = std::clamp(1.0f / (kBodyStepsPerSecond * rules_.gatherSeconds * std::cbrt(big) * (hurries ? 0.5f : 1.0f)), 0.01f, 0.2f);
    }
    return out;
}

bool AnimalSystem::after(Entity who, Entity body) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(who) || !reg.valid(body)) {
        return false;
    }
    if (const Animal* a = reg.try_get<Animal>(who)) {
        return a->enemy == body;
    }
    if (const Worker* w = reg.try_get<Worker>(who); w != nullptr && w->job.type != JobType::None && (w->job.site == body || w->job.thing == body)) {
        return true;
    }
    const Fighter* f = reg.try_get<Fighter>(who);
    return f != nullptr && (f->forcedTarget == body || f->target == body);
}

// The pace of an animal nobody hurries. A big one takes long slow steps and never trots: an elephant or a rhinoceros
// always has a foot on the ground.
float AnimalSystem::walkPace(const Kind& kind, const Animal& a, float distance, float food, float cap) const {
    const float trot = kind.topSpeed * rules_.wanderSpeed;
    const bool heavy = kind.massKg >= rules_.neverTrotKg;
    const float hurried = heavy ? std::min(trot, bodyFroudePace(rules_.tripFroude, kind.leg)) : trot;
    if ((!a.wild && kind.massKg < rules_.turnSlowKg) || distance > rules_.trotBeyond || food < rules_.starvingBelow * cap) {
        return hurried;
    }
    // Longer legs step further, but not faster.
    const float small = rules_.strollPace * std::clamp(std::pow(kind.bodySize, 0.2f), 0.75f, 1.3f);
    return std::min(hurried, kind.massKg >= rules_.turnSlowKg ? bodyFroudePace(rules_.calmFroude, kind.leg) : small);
}

// How far apart the middles of two of a herd stand when nothing presses them.
float AnimalSystem::herdGap(const Kind& kind) const {
    const float body = std::max(kind.ahead, 0.45f) + std::max(kind.side, 0.2f);
    switch (kind.flock) {
        case AnimalFlock::Tight: return 1.05f * body + 0.2f;
        case AnimalFlock::Family: return 1.35f * body + 0.6f;
        case AnimalFlock::Pack: return 1.5f * body + 1.5f;
        default: return 1.4f * body + 1.2f;
    }
}

float AnimalSystem::herdReach(const Kind& kind, int members) const {
    return std::max(rules_.herdRadius * (kind.flock == AnimalFlock::Tight ? 0.5f : 1.0f),
                    1.15f * herdGap(kind) / kBodySpiralGap * std::sqrt(static_cast<float>(std::max(1, members))) + kind.ahead);
}

// Its own place in the herd round the leader, the young nearest the middle; places are a body's length and more apart.
int AnimalSystem::herdPlace(Entity e, const Kind& kind, const Animal& a, float& dx, float& dy) const {
    const entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const auto lead = leaders_.find(a.herd);
    const bool young = kind.adultAgeSeconds > now - a.bornAt;
    int place = 1;
    int members = 1;
    for (const auto [other, m] : reg.view<const Animal>().each()) {
        if (m.herd != a.herd || other == e || (lead != leaders_.end() && other == lead->second)) {
            continue;
        }
        const Health* h = reg.try_get<Health>(other);
        if (h != nullptr && (h->dead || h->downed)) {
            continue;
        }
        ++members;
        const bool otherYoung = kind.adultAgeSeconds > now - m.bornAt;
        if (otherYoung != young ? otherYoung : other < e) {
            ++place;
        }
    }
    const uint64_t h = splitMix64(static_cast<uint64_t>(a.herd) * 0x9E3779B97F4A7C15ULL ^ seed_);
    const uint64_t mine = splitMix64(static_cast<uint64_t>(entt::to_integral(e)) ^ h);
    const float turned = static_cast<float>(h & 0xFFFFu) / 65536.0f * 6.2831853f;
    const float off = static_cast<float>(mine & 0xFFFFu) / 65536.0f - 0.5f;  // nobody stands exactly on the pattern
    const float angle = turned + kBodySpiralTurn * static_cast<float>(place) + 0.25f * off;
    const float r = herdGap(kind) / kBodySpiralGap * std::sqrt(static_cast<float>(place) + 0.5f) * (1.0f + 0.12f * off);
    dx = std::cos(angle) * r;
    dy = std::sin(angle) * r;
    return members;
}

// Where a tame animal of a flock (`race.flock` Tight) strolls: by the nearest of its own kind. False for the rest, for one
// alone and for one that stands among them already.
bool AnimalSystem::flockSpot(Entity e, const Kind& kind, Rng& rng, float& dx, float& dy) const {
    if (kind.flock != AnimalFlock::Tight) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const DefId def = reg.get<Thing>(e).def;
    float best = 900.0f;  // within 30 m
    Entity mate = kNoEntity;
    for (const auto [other, m, op, thing] : reg.view<const Animal, const Position, const Thing>().each()) {
        const Health* h = reg.try_get<Health>(other);
        if (other == e || m.wild || !(thing.def == def) || op.level != pos.level || (h != nullptr && h->dead)) {
            continue;
        }
        const float d2 = (op.x - pos.x) * (op.x - pos.x) + (op.y - pos.y) * (op.y - pos.y);
        if (d2 < best || (d2 == best && other < mate)) {
            best = d2;
            mate = other;
        }
    }
    const float gap = herdGap(kind);
    if (mate == kNoEntity || best < 4.0f * gap * gap) {
        return false;
    }
    const Position& at = reg.get<Position>(mate);
    const float angle = rng.range(0.0f, 6.2831853f);
    dx = at.x - pos.x + std::cos(angle) * 1.2f * gap;
    dy = at.y - pos.y + std::sin(angle) * 1.2f * gap;
    return true;
}

// Whether a big body can stand at (x, y) without standing in another that stands or is going there.
bool AnimalSystem::roomAt(Entity e, const Kind& kind, float x, float y) const {
    if (kind.ahead <= 0.0f) {
        return true;
    }
    const entt::registry& reg = things_.registry();
    const AnimalBody mine = body(e);
    if (mine.ahead <= 0.0f) {
        return true;
    }
    const Position& pos = reg.get<Position>(e);
    // It ends up facing the way it walked.
    float fx = x - pos.x;
    float fy = y - pos.y;
    const float way = std::sqrt(fx * fx + fy * fy);
    if (way < 0.01f) {
        return true;
    }
    fx /= way;
    fy /= way;
    for (const auto [other, m, op, om] : reg.view<const Animal, const Position, const Mover>().each()) {
        const bool goes = !om.arrived();
        const float ox = (goes ? static_cast<float>(m.goal.x) + 0.5f : op.x) - x;
        const float oy = (goes ? static_cast<float>(m.goal.y) + 0.5f : op.y) - y;
        const float d2 = ox * ox + oy * oy;
        if (other == e || op.level != pos.level || d2 > 144.0f) {
            continue;
        }
        const Kind* its = kindOf(other);
        if (its == nullptr || its->ahead <= 0.0f || m.burrow != BurrowPhase::None) {
            continue;
        }
        const Health* h = reg.try_get<Health>(other);
        if (h != nullptr && h->dead) {
            continue;
        }
        const AnimalBody theirs = body(other);
        const float d = std::sqrt(std::max(d2, 1.0e-4f));
        const float along = (ox * fx + oy * fy) / d;
        const float across = (oy * fx - ox * fy) / d;
        const float me = std::sqrt(along * along * mine.ahead * mine.ahead + across * across * mine.side * mine.side);
        // The other may turn: it counts between its length and its width.
        if (d < me + 0.5f * (theirs.ahead + theirs.side) + 0.1f) {
            return false;
        }
    }
    return true;
}

// A straight way for a broad body: with room for its flanks if there is one, else as narrow as a person's.
bool AnimalSystem::wayFits(Entity e, float x0, float y0, float x1, float y1, int level, bool alsoNarrow) const {
    const float chest = std::clamp(0.8f * body(e).side, kPawnRadius, 1.2f);
    if (chest > kPawnRadius && straightWalkIsClear(map_, x0, y0, x1, y1, chest, level) && trunksClearOfLine(map_, x0, y0, x1, y1, chest, level)) {
        return true;
    }
    return (chest <= kPawnRadius || alsoNarrow) && straightWalkIsClear(map_, x0, y0, x1, y1, kPawnRadius, level);
}

}  // namespace colony
