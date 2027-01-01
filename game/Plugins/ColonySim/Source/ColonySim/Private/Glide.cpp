// Gliders and parachutes (docs/design/gliders.md).
#include "ColonySim/Glide.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr float kGlideSteps = 30.0f;  // steps in a real second at 1x
constexpr float kGlideDt = 1.0f / kGlideSteps;
constexpr float kGlidePi = 3.14159265f;
constexpr float kGlideG = 9.81f;
constexpr float kGlideTerminal = 52.0f;   // m/s a body falls at most
constexpr float kGlideTorn = 0.9f;        // of its health lost: it no longer holds anybody
constexpr float kGlideStepUp = 0.5f;      // a rise it lands on rather than strikes
constexpr float kGlideStandSpeed = 1.2f;  // m/s over the ground: slower, it comes down on the spot
constexpr float kGlideRollSpeed = 6.5f;   // faster, it has to roll
constexpr float kGlideCanopyRoll = 2.0f;  // a parachutist's landing fall
constexpr int kGlideRunSteps = 14;        // from the edge to the pull
constexpr int kGlideRunMost = 50;         // a longer run than this over a brow, and it has tripped
constexpr float kGlideSlopeReach = 9.0f;  // metres either side the lie of the land is felt over

float glideLen(float x, float y) { return std::sqrt(x * x + y * y); }
float glideWrap(float a) {
    while (a > kGlidePi) {
        a -= 2.0f * kGlidePi;
    }
    while (a < -kGlidePi) {
        a += 2.0f * kGlidePi;
    }
    return a;
}
float glideMix(float a, float b, float t) { return a + (b - a) * t; }
float glideToward(float a, float b, float most) { return a + std::clamp(b - a, -most, most); }

struct GlideNumber {
    GlideKnob knob;
    float GlideRules::*field;
};

// What the developer settings show, in their order.
const std::vector<GlideNumber>& glideNumbers() {
    static const std::vector<GlideNumber> numbers = {
        {{"sinkMps", "Fall speed", "How fast every open glider comes down.", "m/s", 0.5f, 8.0f, 0.1f}, &GlideRules::sinkMps},
        {{"farther", "Glide distance", "Times how far each glider carries you for a metre down (simple 1.5, modern 4).", "x", 0.25f, 4.0f, 0.05f}, &GlideRules::farther},
        {{"minOpenM", "Room to open", "Metres you need under your feet to open one.", "m", 0.5f, 10.0f, 0.25f}, &GlideRules::minOpenM},
        {{"openSeconds", "Opening time", "From the pull to full cloth.", "s", 0.05f, 2.0f, 0.05f}, &GlideRules::openSeconds},
        {{"windMps", "Wind", "How hard ordinary wind pushes; a storm is two to three times that.", "m/s", 0.0f, 8.0f, 0.1f}, &GlideRules::windMps},
        {{"gusts", "Gusts", "How much of the wind comes and goes.", "x", 0.0f, 1.5f, 0.05f}, &GlideRules::gusts},
        {{"slopeLift", "Lift at cliffs", "How much the wind rising up a slope or a cliff carries you.", "x", 0.0f, 2.5f, 0.05f}, &GlideRules::slopeLift},
        {{"diveSpeed", "Dive speed", "Leaning forward: times the usual speed.", "x", 1.0f, 3.0f, 0.05f}, &GlideRules::diveSpeed},
        {{"diveSink", "Dive drop", "Leaning forward: times the usual fall speed.", "x", 1.0f, 5.0f, 0.1f}, &GlideRules::diveSink},
        {{"tearPerHit", "Damage from shots", "Share of a glider's health a shot through the cloth costs.", "x", 0.0f, 0.5f, 0.01f}, &GlideRules::tearPerHit},
        {{"worthSeconds", "Colonists: worth it", "Seconds a glide has to save them over walking.", "s", 0.0f, 60.0f, 1.0f}, &GlideRules::worthSeconds},
    };
    return numbers;
}

const GlideNumber* glideNumber(const std::string& key) {
    for (const GlideNumber& n : glideNumbers()) {
        if (key == n.knob.key) {
            return &n;
        }
    }
    return nullptr;
}

}  // namespace

GlideSystem::GlideSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ParkourSystem& parkour,
                         const Weather& weather, const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things), map_(map), combat_(combat), health_(health), parkour_(parkour), weather_(weather), defs_(defs), time_(time),
      seed_(splitMix64(seed ^ 0x676C69646572ULL)) {
    if (const Def* d = defs.find("Rules", "GlideRules")) {
        GlideRules& r = rules_;
        const auto num = [&](const char* path, float& out) { out = static_cast<float>(d->number(path, static_cast<double>(out))); };
        num("sinkMps", r.sinkMps);
        num("farther", r.farther);
        num("minOpenM", r.minOpenM);
        num("openSeconds", r.openSeconds);
        num("bite", r.bite);
        num("windMps", r.windMps);
        num("gusts", r.gusts);
        num("gustM", r.gustM);
        num("slopeLift", r.slopeLift);
        num("diveSpeed", r.diveSpeed);
        num("diveSink", r.diveSink);
        num("brakeSpeed", r.brakeSpeed);
        num("brakeSink", r.brakeSink);
        num("bankMost", r.bankMost);
        num("bankRate", r.bankRate);
        num("speedSeconds", r.speedSeconds);
        num("flareSink", r.flareSink);
        num("flareSpeed", r.flareSpeed);
        num("tearPerHit", r.tearPerHit);
        num("tearSink", r.tearSink);
        num("tearGlide", r.tearGlide);
        num("burnSeconds", r.burnSeconds);
        num("lookSeconds", r.lookSeconds);
        r.reactSteps = static_cast<int>(std::lround(d->number("reactSteps", r.reactSteps)));
        num("jumpAhead", r.jumpAhead);
        num("jumpUp", r.jumpUp);
        num("tripM", r.tripM);
        num("tripSpare", r.tripSpare);
        num("worthSeconds", r.worthSeconds);
        r.sinkMps = std::max(0.1f, r.sinkMps);
        r.gustM = std::max(5.0f, r.gustM);
        r.speedSeconds = std::max(0.05f, r.speedSeconds);
        r.burnSeconds = std::max(0.5f, r.burnSeconds);
    }
    usual_ = rules_;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (!def.has("glider.forwardPerMetre")) {
            continue;
        }
        GliderSpec s;
        const auto num = [&](const char* path, float& out) { out = static_cast<float>(def.number(path, static_cast<double>(out))); };
        s.def = id;
        s.canopy = def.flag("glider.canopy", false);
        num("glider.forwardPerMetre", s.forwardPerMetre);
        num("glider.sinkFactor", s.sinkFactor);
        num("glider.turnRate", s.turnRate);
        num("glider.flareM", s.flareM);
        num("glider.windShare", s.windShare);
        num("glider.cloth", s.cloth);
        num("glider.spanM", s.spanM);
        num("glider.chordM", s.chordM);
        num("glider.overM", s.overM);
        s.forwardPerMetre = std::max(0.05f, s.forwardPerMetre);
        s.sinkFactor = std::max(0.1f, s.sinkFactor);
        byDef_.emplace(id.value, static_cast<uint32_t>(specs_.size()));
        specs_.push_back(s);
    }
}

// ---- The developer settings -----------------------------------------------------------------------------------------

const std::vector<GlideKnob>& GlideSystem::knobs() {
    static const std::vector<GlideKnob> all = [] {
        std::vector<GlideKnob> out;
        for (const GlideNumber& n : glideNumbers()) {
            out.push_back(n.knob);
        }
        return out;
    }();
    return all;
}

float GlideSystem::knob(const std::string& key) const {
    const GlideNumber* n = glideNumber(key);
    return n != nullptr ? rules_.*(n->field) : 0.0f;
}

float GlideSystem::usual(const std::string& key) const {
    const GlideNumber* n = glideNumber(key);
    return n != nullptr ? usual_.*(n->field) : 0.0f;
}

bool GlideSystem::tune(const std::string& key, float value) {
    const GlideNumber* n = glideNumber(key);
    if (n == nullptr || !std::isfinite(value)) {
        return false;
    }
    rules_.*(n->field) = std::clamp(value, n->knob.low, n->knob.high);
    return true;
}

void GlideSystem::resetTunes() { rules_ = usual_; }

std::vector<GlideTune> GlideSystem::tunes() const {
    std::vector<GlideTune> out;
    for (const GlideNumber& n : glideNumbers()) {
        if (rules_.*(n.field) != usual_.*(n.field)) {
            out.push_back(GlideTune{n.knob.key, rules_.*(n.field)});
        }
    }
    return out;
}

// ---- What it carries ------------------------------------------------------------------------------------------------

const GliderSpec* GlideSystem::spec(DefId def) const {
    const auto it = byDef_.find(def.value);
    return it != byDef_.end() ? &specs_[it->second] : nullptr;
}

float GlideSystem::tornOf(Entity item) const {
    const entt::registry& reg = things_.registry();
    const HitPoints* hp = reg.valid(item) ? reg.try_get<HitPoints>(item) : nullptr;
    return hp != nullptr && hp->max > 0 ? std::clamp(1.0f - static_cast<float>(hp->current) / static_cast<float>(hp->max), 0.0f, 1.0f) : 0.0f;
}

float GlideSystem::ratioOf(Entity item) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(item) ? reg.try_get<Thing>(item) : nullptr;
    const GliderSpec* s = thing != nullptr ? spec(thing->def) : nullptr;
    const float torn = tornOf(item);
    return s != nullptr ? s->forwardPerMetre * rules_.farther * (1.0f - rules_.tearGlide * torn) / (1.0f + rules_.tearSink * torn) : 0.0f;
}

float GlideSystem::sinkOf(Entity item) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(item) ? reg.try_get<Thing>(item) : nullptr;
    const GliderSpec* s = thing != nullptr ? spec(thing->def) : nullptr;
    return s != nullptr ? rules_.sinkMps * s->sinkFactor * (1.0f + rules_.tearSink * tornOf(item)) : 0.0f;
}

Entity GlideSystem::gliderOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    Entity best = kNoEntity;
    float far = 0.0f;
    if (gear != nullptr && !specs_.empty() && !(winged_ && winged_(pawn))) {
        for (const Entity item : gear->inventory) {
            if (!reg.valid(item) || !reg.all_of<Thing>(item) || spec(reg.get<Thing>(item).def) == nullptr || tornOf(item) >= kGlideTorn) {
                continue;
            }
            if (const float r = ratioOf(item); r > far) {
                far = r;
                best = item;
            }
        }
    }
    return best;
}

const Gliding* GlideSystem::of(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) ? reg.try_get<Gliding>(pawn) : nullptr;
}

const GliderSpec* GlideSystem::specOf(Entity pawn) const {
    const Gliding* g = of(pawn);
    const entt::registry& reg = things_.registry();
    return g != nullptr && reg.valid(g->item) && reg.all_of<Thing>(g->item) ? spec(reg.get<Thing>(g->item).def) : nullptr;
}

// ---- The air --------------------------------------------------------------------------------------------------------

float GlideSystem::topAt(float x, float y, float under) const {
    const float cx = std::clamp(x, 0.01f, static_cast<float>(map_.width()) - 0.01f);
    const float cy = std::clamp(y, 0.01f, static_cast<float>(map_.height()) - 0.01f);
    return surface_ ? surface_(cx, cy, under) : map_.heightAt(cx, cy);
}

// Smooth noise from -1 to 1 that drifts and changes; the same for everybody at the same place and time.
float GlideSystem::noise(float x, float y, float t, uint64_t salt) const {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const float ft = std::floor(t);
    const auto smooth = [](float f) { return f * f * (3.0f - 2.0f * f); };
    const float sx = smooth(x - fx);
    const float sy = smooth(y - fy);
    const float st = smooth(t - ft);
    const auto corner = [&](int dx, int dy, int dt) {
        const uint64_t h = splitMix64(seed_ ^ splitMix64(salt + static_cast<uint64_t>(static_cast<int64_t>(fx) + dx) * 0x9E3779B1ULL) ^
                                      splitMix64(static_cast<uint64_t>(static_cast<int64_t>(fy) + dy) * 0x85EBCA77ULL + 17ULL) ^
                                      splitMix64(static_cast<uint64_t>(static_cast<int64_t>(ft) + dt) * 0xC2B2AE3DULL + 31ULL));
        return static_cast<float>(h >> 40) / 8388607.5f - 1.0f;
    };
    float out = 0.0f;
    for (int dt = 0; dt < 2; ++dt) {
        const float a = glideMix(corner(0, 0, dt), corner(1, 0, dt), sx);
        const float b = glideMix(corner(0, 1, dt), corner(1, 1, dt), sx);
        out += glideMix(a, b, sy) * (dt == 0 ? 1.0f - st : st);
    }
    return out;
}

WindHere GlideSystem::windAt(float x, float y, float z) const {
    WindHere out;
    const WindDirection dir = weather_.windDirection();
    const float base = static_cast<float>(weather_.windStrength()) * rules_.windMps;
    if (base <= 0.0f) {
        return out;
    }
    const float cx = std::clamp(x, 0.01f, static_cast<float>(map_.width()) - 0.01f);
    const float cy = std::clamp(y, 0.01f, static_cast<float>(map_.height()) - 0.01f);
    const float ground = map_.heightAt(cx, cy);
    const float over = std::max(0.5f, z - ground);
    // Slower near the ground, as wind is; a sixth-root law, held where it stops meaning anything.
    const float speed = base * std::clamp(std::pow(over / 10.0f, 0.16f), 0.6f, 1.45f);
    const float dx = static_cast<float>(dir.x);
    const float dy = static_cast<float>(dir.y);
    // Gusts are lumps of faster and slower air that the wind carries along.
    const float seconds = static_cast<float>(static_cast<double>(time_.steps % 9000000) / static_cast<double>(kGlideSteps));
    const float along = (x * dx + y * dy) / rules_.gustM;
    const float across = (-x * dy + y * dx) / rules_.gustM;
    const float drift = base / rules_.gustM * seconds;
    const float change = seconds / 7.0f;
    const float g1 = noise(along - drift, across, change, 1);
    const float g2 = noise(along * 2.3f - drift * 2.3f, across * 2.3f, change * 1.7f, 2);
    const float g3 = noise(along * 1.7f - drift * 1.7f, across * 1.7f, change * 1.3f, 3);
    const float g4 = noise(along * 1.9f - drift * 1.9f, across * 1.9f, change * 1.4f, 4);
    const float ahead = speed * std::max(0.0f, 1.0f + rules_.gusts * (0.75f * g1 + 0.4f * g2));
    const float side = speed * rules_.gusts * 0.5f * g3;
    out.x = dx * ahead - dy * side;
    out.y = dy * ahead + dx * side;
    out.z = speed * rules_.gusts * 0.35f * g4 * std::min(1.0f, over / 8.0f);
    // Where the ground rises before the wind the air goes up it, most near the slope; behind a brow it comes down again.
    const auto groundAt = [&](float px, float py) {
        return map_.heightAt(std::clamp(px, 0.01f, static_cast<float>(map_.width()) - 0.01f), std::clamp(py, 0.01f, static_cast<float>(map_.height()) - 0.01f));
    };
    const float rise = (groundAt(x + dx * kGlideSlopeReach, y + dy * kGlideSlopeReach) - groundAt(x - dx * kGlideSlopeReach, y - dy * kGlideSlopeReach)) /
                       (2.0f * kGlideSlopeReach);
    const float near = std::exp(-over / 25.0f);
    out.z += speed * rules_.slopeLift * near * (rise > 0.0f ? std::min(rise, 1.2f) : 0.35f * std::max(rise, -1.0f));
    float ox = 0.0f;
    float oy = 0.0f;
    if (rocks_ && rocks_(x + dx * kGlideSlopeReach, y + dy * kGlideSlopeReach, z, ox, oy)) {
        out.z += speed * rules_.slopeLift * 0.7f;  // up the face of a floating rock
    }
    return out;
}

bool GlideSystem::blocked(float x, float y, float z) const {
    if (x < 1.0f || y < 1.0f || x > static_cast<float>(map_.width()) - 1.0f || y > static_cast<float>(map_.height()) - 1.0f) {
        return true;
    }
    float ox = 0.0f;
    float oy = 0.0f;
    return topAt(x, y, z + 3.0f) > z + kGlideStepUp || (rocks_ && (rocks_(x, y, z + 0.9f, ox, oy) || rocks_(x, y, z + 2.6f, ox, oy)));
}

bool GlideSystem::clearTo(float x, float y, float z, float goalX, float goalY, float goalZ, float ratio) const {
    const float d = glideLen(goalX - x, goalY - y);
    if (d > rules_.tripM || ratio <= 0.0f || z - d / ratio < goalZ) {
        return false;
    }
    const float ux = d > 1.0e-3f ? (goalX - x) / d : 0.0f;
    const float uy = d > 1.0e-3f ? (goalY - y) / d : 0.0f;
    constexpr float kFirst = 2.5f;  // off the edge first
    for (float s = kFirst; s < d - 2.0f; s += 2.0f) {
        const float px = x + ux * s;
        const float py = y + uy * s;
        const float pz = z - s / ratio;
        float ox = 0.0f;
        float oy = 0.0f;
        if (topAt(px, py, pz + 3.0f) > pz - 0.8f || (trees_ && s > 6.0f && trees_(px, py) > pz + 1.0f) ||
            (rocks_ && (rocks_(px, py, pz + 0.5f, ox, oy) || rocks_(px, py, pz + 3.0f, ox, oy)))) {
            return false;
        }
    }
    return true;
}

// ---- Out with it ----------------------------------------------------------------------------------------------------

void GlideSystem::tell(Entity pawn, const char* what, float amount) const {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const Gliding* g = reg.try_get<Gliding>(pawn);
    Event e;
    e.type = EventType::PawnGlided;
    e.thing = pawn;
    e.target = g != nullptr ? g->item : kNoEntity;
    if (g != nullptr && reg.valid(g->item) && reg.all_of<Thing>(g->item)) {
        e.def = reg.get<Thing>(g->item).def;
    }
    e.amount = amount;
    e.x = at.x;
    e.y = at.y;
    e.z = g != nullptr ? g->z : map_.heightAt(at.x, at.y, at.level);
    e.cell = cellOf(at);
    e.message = what;
    events_->push_back(std::move(e));
}

// Whatever else moved it through the air is over.
void GlideSystem::letGoOfRest(Entity pawn) {
    entt::registry& reg = things_.registry();
    const bool tumbling = reg.all_of<Thrown>(pawn);
    reg.remove<Traverse>(pawn);
    reg.remove<Perch>(pawn);
    reg.remove<Hang>(pawn);
    reg.remove<Thrown>(pawn);
    if (tumbling) {
        reg.remove<KnockedDown>(pawn);
    }
    combat_.cancelAim(pawn);
    combat_.motion().stop(pawn);
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->climbed = 0.0f;
    }
    if (Posture* posture = reg.try_get<Posture>(pawn)) {
        posture->stance = Stance::Standing;
    }
    reg.get<Position>(pawn).level = 0;
}

bool GlideSystem::jump(Entity pawn, float x, float y, float z, float vx, float vy, float vz, int openAfter, float openBelow) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture, Health>(pawn) || health_.incapacitated(pawn) ||
        reg.any_of<Rider, Mount, Held>(pawn) || (!reg.all_of<Gliding>(pawn) && aloftNow(reg, pawn)) || !std::isfinite(x + y + z + vx + vy + vz)) {
        return false;
    }
    letGoOfRest(pawn);
    Position& pos = reg.get<Position>(pawn);
    pos.x = std::clamp(x, 1.0f, static_cast<float>(map_.width()) - 1.0f);
    pos.y = std::clamp(y, 1.0f, static_cast<float>(map_.height()) - 1.0f);
    Gliding g;
    g.item = gliderOf(pawn);
    g.z = z;
    g.lift = std::max(0.0f, z - map_.heightAt(pos.x, pos.y));
    g.vx = vx;
    g.vy = vy;
    g.vz = vz;
    const Posture& posture = reg.get<Posture>(pawn);
    g.yaw = glideLen(vx, vy) > 0.3f ? std::atan2(vy, vx) : std::atan2(posture.facingY, posture.facingX);
    g.openAfter = openAfter;
    g.openBelow = openBelow;
    g.way = (entt::to_integral(pawn) & 1U) != 0U ? int8_t{1} : int8_t{-1};
    reg.emplace_or_replace<Gliding>(pawn, g);
    tell(pawn, "jumps", g.lift);
    return true;
}

bool GlideSystem::leap(Entity pawn, float dirX, float dirY, float goalX, float goalY) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn) || gliderOf(pawn) == kNoEntity) {
        return false;
    }
    const Position pos = reg.get<Position>(pawn);
    const float z = map_.heightAt(pos.x, pos.y, pos.level);
    if (!jump(pawn, pos.x, pos.y, z + 0.05f, dirX * rules_.jumpAhead, dirY * rules_.jumpAhead, rules_.jumpUp, kGlideRunSteps, 0.0f)) {
        return false;
    }
    reg.get<Gliding>(pawn).runs = true;
    aimFor(pawn, goalX, goalY, map_.heightAt(goalX, goalY));
    return true;
}

void GlideSystem::pull(Entity pawn, Gliding& g) {
    g.runs = false;
    g.phase = GlidePhase::Opening;
    g.step = 0;
    g.open = 0.0f;
    g.air = glideLen(g.vx, g.vy);
    g.sink = std::max(-6.0f, -g.vz);
    g.bank = 0.0f;
    ++opened_;
    tell(pawn, "opens", g.lift);
}

bool GlideSystem::open(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture, Health>(pawn) || health_.incapacitated(pawn)) {
        error = "it can't";
        return false;
    }
    const Entity item = gliderOf(pawn);
    if (item == kNoEntity) {
        error = "no glider in the bag";
        return false;
    }
    float x = reg.get<Position>(pawn).x;
    float y = reg.get<Position>(pawn).y;
    float z = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    if (const Gliding* g = reg.try_get<Gliding>(pawn)) {
        if (g->phase != GlidePhase::Falling) {
            error = "it is open already";
            return false;
        }
        z = g->z;
        vx = g->vx;
        vy = g->vy;
        vz = g->vz;
    } else if (const Traverse* t = reg.try_get<Traverse>(pawn);
               t != nullptr && (t->kind == TraverseKind::Drop || t->kind == TraverseKind::Leap || (t->kind == TraverseKind::Jet && t->done > t->catchSteps))) {
        // The speed it has now, from where this move takes it in a step.
        float x0 = 0.0f, y0 = 0.0f, z0 = 0.0f, x1 = 0.0f, y1 = 0.0f, z1 = 0.0f;
        const int from = std::max(0, std::min(t->done, t->steps) - 1);
        traversePoint(*t, from, x0, y0, z0);
        traversePoint(*t, from + 1, x1, y1, z1);
        z = t->zNow;
        vx = (x1 - x0) * kGlideSteps;
        vy = (y1 - y0) * kGlideSteps;
        vz = (z1 - z0) * kGlideSteps;
    } else if (const Thrown* thrown = reg.try_get<Thrown>(pawn)) {
        z = thrown->z - 0.9f;  // its feet, from the middle of it
        vx = thrown->vx * kGlideSteps;
        vy = thrown->vy * kGlideSteps;
        vz = thrown->vz * kGlideSteps;
    } else {
        error = "only in the air";
        return false;
    }
    if (z - std::max(topAt(x, y, z + 0.5f), map_.heightAt(x, y) + map_.waterDepthAt(x, y)) < rules_.minOpenM) {
        error = "too close to the ground";
        return false;
    }
    const bool byHand = reg.all_of<PlayerControl>(pawn);
    Gliding kept;
    if (const Gliding* g = reg.try_get<Gliding>(pawn)) {
        kept = *g;
    }
    if (!jump(pawn, x, y, z, vx, vy, vz, 0, 0.0f)) {
        error = "it can't";
        return false;
    }
    if (events_ != nullptr && !events_->empty() && events_->back().type == EventType::PawnGlided && events_->back().thing == pawn) {
        events_->pop_back();  // it was falling already
    }
    Gliding& g = reg.get<Gliding>(pawn);
    g.byHand = byHand;
    g.hasGoal = kept.hasGoal;
    g.goalX = kept.goalX;
    g.goalY = kept.goalY;
    g.goalZ = kept.goalZ;
    pull(pawn, g);
    return true;
}

bool GlideSystem::fold(Entity pawn, std::string& error) {
    Gliding* g = things_.registry().valid(pawn) ? things_.registry().try_get<Gliding>(pawn) : nullptr;
    if (g == nullptr || g->phase == GlidePhase::Falling) {
        error = "no glider open";
        return false;
    }
    tell(pawn, "folds", g->lift);
    g->phase = GlidePhase::Falling;
    g->step = 0;
    g->open = 0.0f;
    g->openAfter = 0;
    g->openBelow = 0.0f;
    g->bank = 0.0f;
    return true;
}

void GlideSystem::steer(Entity pawn, float dirX, float dirY, float lean) {
    Gliding* g = things_.registry().valid(pawn) ? things_.registry().try_get<Gliding>(pawn) : nullptr;
    if (g == nullptr || !std::isfinite(dirX + dirY + lean)) {
        return;
    }
    const float len = glideLen(dirX, dirY);
    g->byHand = true;
    g->wantX = len > 0.05f ? dirX / len : 0.0f;
    g->wantY = len > 0.05f ? dirY / len : 0.0f;
    g->wantLean = std::clamp(lean, -1.0f, 1.0f);
}

void GlideSystem::aimFor(Entity pawn, float x, float y, float z) {
    if (Gliding* g = things_.registry().valid(pawn) ? things_.registry().try_get<Gliding>(pawn) : nullptr) {
        g->hasGoal = true;
        g->goalX = x;
        g->goalY = y;
        g->goalZ = z;
        g->byHand = false;
    }
}

// ---- The flying -----------------------------------------------------------------------------------------------------

// Its own way: to its goal, pointing as far into the wind as it takes to track there; round over it while it is too high;
// and past whatever stands in the way.
void GlideSystem::choose(Entity pawn, Gliding& g, const GliderSpec& s, const Position& pos, const WindHere& wind, float& yaw, float& lean) const {
    (void)pawn;
    const float ratio = ratioOf(g.item);
    const float sink = std::max(0.2f, sinkOf(g.item));
    const float speed = std::max(0.5f, ratio * sink);
    const float now = std::max(0.6f, g.air);
    float course = g.yaw;
    lean = 0.0f;
    if (g.hasGoal) {
        const float dx = g.goalX - pos.x;
        const float dy = g.goalY - pos.y;
        const float d = glideLen(dx, dy);
        const float h = std::max(0.0f, g.z - g.goalZ);
        // How fast it can come round, which its speed and the most it banks say.
        const float round = std::max(0.2f, std::min(s.turnRate, 0.9f * kGlideG * std::tan(rules_.bankMost) / std::max(2.5f, now)));
        const float ring = std::max(5.0f, 1.3f * speed / round);
        if (d > 0.5f) {
            course = std::atan2(dy, dx);
        }
        const float with = d > 0.5f ? (wind.x * dx + wind.y * dy) / d : 0.0f;
        const float makes = std::max(0.5f, speed + with);
        const float down = h / sink;
        const float there = d / makes;
        // The turn towards it costs time too; what is left over after that can be braked away.
        const float turn = std::fabs(glideWrap(course - g.yaw)) / round;
        if (!s.canopy && d <= ring * 1.8f && down > there * 1.35f + turn + 0.8f) {
            // Over it, and too high: round and down.
            const float a = std::atan2(pos.y - g.goalY, pos.x - g.goalX) + static_cast<float>(g.way) * 0.7f;
            course = std::atan2(g.goalY + ring * std::sin(a) - pos.y, g.goalX + ring * std::cos(a) - pos.x);
            lean = down > 14.0f ? 1.0f : -0.5f;
        } else if (!s.canopy && d > ring * 1.8f && down > there * 1.25f + 2.5f) {
            lean = std::clamp((down / std::max(0.5f, there) - 1.25f) * 1.5f, 0.0f, 1.0f);  // height to spare: faster
        } else if (!s.canopy && with > -0.3f * speed && down > there * 1.05f) {
            lean = -std::clamp((down / std::max(0.5f, there) - 1.05f) * 2.0f, 0.0f, 1.0f);  // a little too high: slower
        } else if (with < -0.5f * speed) {
            lean = 0.6f;  // against a wind that would hold it where it is
        }
    }
    const auto headingFor = [&](float c) {
        const float side = -wind.x * std::sin(c) + wind.y * std::cos(c);
        return glideWrap(c + std::asin(std::clamp(-side / now, -0.92f, 0.92f)));
    };
    // The first way that is clear, nearest to the one it wants.
    static constexpr float kTry[] = {0.0f, 0.35f, 0.7f, 1.1f, 1.6f, 2.2f, 3.0f};
    const auto clear = [&](float heading) {
        const float vx = now * std::cos(heading) + wind.x;
        const float vy = now * std::sin(heading) + wind.y;
        for (float t = 0.4f; t <= rules_.lookSeconds; t += 0.5f) {
            const float px = pos.x + vx * t;
            const float py = pos.y + vy * t;
            const float pz = g.z - sink * t;
            if (px < 2.0f || py < 2.0f || px > static_cast<float>(map_.width()) - 2.0f || py > static_cast<float>(map_.height()) - 2.0f) {
                return false;
            }
            const float ground = map_.heightAt(px, py);
            const float top = topAt(px, py, g.z + 3.0f);
            if (pz <= ground + 0.4f && top <= ground + kGlideStepUp) {
                return map_.waterDepthAt(px, py) < 1.0f || map_.waterDepthAt(pos.x, pos.y) >= 1.0f;  // it is down before that
            }
            float ox = 0.0f;
            float oy = 0.0f;
            if (top > pz + 0.3f || (rocks_ && rocks_(px, py, pz + 1.2f, ox, oy))) {
                return false;
            }
        }
        return true;
    };
    yaw = headingFor(course);
    for (const float off : kTry) {
        const float first = headingFor(course + static_cast<float>(g.way) * off);
        if (clear(first)) {
            yaw = first;
            break;
        }
        const float second = headingFor(course - static_cast<float>(g.way) * off);
        if (off > 0.0f && clear(second)) {
            yaw = second;
            break;
        }
    }
}

void GlideSystem::fly(Entity pawn, Gliding& g, const GliderSpec& s) {
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(pawn);
    WindHere wind = windAt(pos.x, pos.y, g.z + s.overM);
    const float under = std::max(topAt(pos.x, pos.y, g.z + 0.6f), map_.heightAt(pos.x, pos.y) + map_.waterDepthAt(pos.x, pos.y));
    const float room = g.z - under;
    float yaw = g.yaw;
    float lean = 0.0f;
    if (g.byHand) {
        if (g.wantX != 0.0f || g.wantY != 0.0f) {
            yaw = std::atan2(g.wantY, g.wantX);
        }
        lean = g.wantLean;
    } else {
        choose(pawn, g, s, pos, wind, yaw, lean);
    }
    if (s.canopy) {
        lean = 0.0f;
    }
    // The last metres: nose up, unless the ground falls away again.
    if (g.phase == GlidePhase::Open && room < s.flareM) {
        g.phase = GlidePhase::Flare;
        g.step = 0;
    } else if (g.phase == GlidePhase::Flare && room > s.flareM * 2.0f + 1.0f) {
        g.phase = GlidePhase::Open;
        g.step = 0;
    }
    const bool flare = g.phase == GlidePhase::Flare;
    g.lean = glideToward(g.lean, flare ? -1.0f : lean, 2.5f * kGlideDt);
    // Into the turn: it banks, and the bank turns it. A parachute only swings round.
    const float off = glideWrap(yaw - g.yaw);
    const float rate = std::clamp(off * 2.2f, -s.turnRate, s.turnRate) * g.open;
    const float turning = std::max(2.5f, g.air);
    if (s.canopy) {
        g.yaw = glideWrap(g.yaw + rate * kGlideDt);
        // It swings under its canopy with the gusts.
        const float across = -wind.x * std::sin(g.yaw) + wind.y * std::cos(g.yaw);
        g.bank = glideToward(g.bank, std::clamp(0.05f * across, -0.3f, 0.3f), 0.5f * kGlideDt);
    } else {
        const float wanted = std::clamp(std::atan(rate * turning / kGlideG), -rules_.bankMost, rules_.bankMost);
        g.bank = glideToward(g.bank, flare ? wanted * 0.4f : wanted, rules_.bankRate * kGlideDt);
        g.yaw = glideWrap(g.yaw + std::clamp(kGlideG * std::tan(g.bank) / turning, -s.turnRate, s.turnRate) * kGlideDt);
    }
    // Speed and fall through the air.
    const float torn = tornOf(g.item);
    float sink = sinkOf(g.item);
    float ahead = rules_.sinkMps * s.sinkFactor * s.forwardPerMetre * rules_.farther * (1.0f - rules_.tearGlide * torn);
    if (flare) {
        sink = std::min(sink, rules_.flareSink * (s.canopy ? 2.5f : 1.0f));
        ahead *= rules_.flareSpeed;
    } else if (g.lean > 0.0f) {
        ahead *= glideMix(1.0f, rules_.diveSpeed, g.lean);
        sink *= glideMix(1.0f, rules_.diveSink, g.lean);
    } else {
        ahead *= glideMix(1.0f, rules_.brakeSpeed, -g.lean);
        sink *= glideMix(1.0f, rules_.brakeSink, -g.lean);
    }
    const float upright = std::max(0.3f, std::cos(g.bank));
    if (!s.canopy && !flare) {
        sink /= upright * std::sqrt(upright);
    }
    const float ease = std::min(1.0f, kGlideDt / rules_.speedSeconds * (flare ? 1.8f : 1.0f));
    g.air += (ahead - g.air) * ease;
    if (g.phase == GlidePhase::Opening) {
        // Quicker when it has to be: whatever it falls at, the cloth holds before the ground does.
        const float left = std::max(0.1f, room / std::max(1.0f, g.sink));
        g.open = std::min(1.0f, g.open + kGlideDt / std::max(kGlideDt, std::min(rules_.openSeconds, 0.6f * left)));
        g.sink += kGlideG * (1.0f - g.open) * kGlideDt;
        if (g.open >= 1.0f) {
            g.phase = GlidePhase::Open;
            g.step = 0;
        }
    }
    if (g.sink > sink) {
        const float must = (g.sink * g.sink - sink * sink) / (2.0f * std::max(0.25f, room - 0.6f));
        g.sink = std::max(sink, g.sink - std::max(rules_.bite * g.open, must) * kGlideDt);
    } else {
        g.sink += (sink - g.sink) * std::min(1.0f, kGlideDt / 0.4f);
    }
    // The air carries it along: the whole of the steady wind, and as much of a gust as it feels.
    const WindDirection steady = weather_.windDirection();
    const float mean = wind.x * static_cast<float>(steady.x) + wind.y * static_cast<float>(steady.y);
    const float side = -wind.x * static_cast<float>(steady.y) + wind.y * static_cast<float>(steady.x);
    const float feels = std::clamp(s.windShare, 0.0f, 2.0f);
    const float nearGround = flare ? 0.7f : 1.0f;
    const float blowX = (static_cast<float>(steady.x) * mean - static_cast<float>(steady.y) * side * feels) * g.open * nearGround;
    const float blowY = (static_cast<float>(steady.y) * mean + static_cast<float>(steady.x) * side * feels) * g.open * nearGround;
    const float toX = g.air * std::cos(g.yaw) + blowX;
    const float toY = g.air * std::sin(g.yaw) + blowY;
    // Weight: a gust takes a moment to move a body.
    const float take = std::min(1.0f, kGlideDt / 0.35f);
    g.vx += (toX - g.vx) * take;
    g.vy += (toY - g.vy) * take;
    g.vz = -g.sink + wind.z * feels * g.open * (flare ? 0.0f : 1.0f);

    float nx = pos.x + g.vx * kGlideDt;
    float ny = pos.y + g.vy * kGlideDt;
    float nz = g.z + g.vz * kGlideDt;
    if (blocked(nx, ny, nz) && !blocked(pos.x, pos.y, nz)) {
        // Against a wall, a face of rock or the edge of the map: along it if it can, down it if not.
        const float hard = glideLen(g.vx, g.vy);
        if (!blocked(nx, pos.y, nz)) {
            ny = pos.y;
            g.vy = 0.0f;
        } else if (!blocked(pos.x, ny, nz)) {
            nx = pos.x;
            g.vx = 0.0f;
        } else {
            nx = pos.x;
            ny = pos.y;
            g.vx = g.vy = 0.0f;
        }
        if (hard > 3.0f && g.air > 2.5f) {
            tell(pawn, "bump", hard);
        }
        g.air = std::min(g.air, std::max(0.8f, glideLen(g.vx, g.vy)));
        g.way = static_cast<int8_t>(-g.way);
    }
    Position& at = reg.get<Position>(pawn);
    at.x = std::clamp(nx, 1.0f, static_cast<float>(map_.width()) - 1.0f);
    at.y = std::clamp(ny, 1.0f, static_cast<float>(map_.height()) - 1.0f);
    const float floor = std::max(topAt(at.x, at.y, std::max(g.z, nz) + kGlideStepUp), map_.heightAt(at.x, at.y) + map_.waterDepthAt(at.x, at.y));
    g.z = nz;
    if (nz <= floor + 0.02f) {
        g.z = floor;
        touchDown(pawn, g, at.x, at.y);
    }
}

void GlideSystem::fall(Entity pawn, Gliding& g) {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(pawn);
    g.vz = std::max(-kGlideTerminal, g.vz - kGlideG * kGlideDt);
    float nx = at.x + g.vx * kGlideDt;
    float ny = at.y + g.vy * kGlideDt;
    const float nz = g.z + g.vz * kGlideDt;
    if (g.step > 6 && blocked(nx, ny, nz + 0.4f)) {
        nx = at.x;
        ny = at.y;
        g.vx = g.vy = 0.0f;
    }
    at.x = std::clamp(nx, 1.0f, static_cast<float>(map_.width()) - 1.0f);
    at.y = std::clamp(ny, 1.0f, static_cast<float>(map_.height()) - 1.0f);
    g.z = nz;
    const float floor = std::max(topAt(at.x, at.y, g.z + kGlideStepUp + 0.5f), map_.heightAt(at.x, at.y) + map_.waterDepthAt(at.x, at.y));
    const float room = g.z - floor;
    if (g.runs && room < 1.0f && g.step < kGlideRunMost) {
        if (room < 0.05f) {  // over the brow on its feet
            g.z = floor + 0.05f;
            g.vz = std::max(g.vz, 0.0f);
        }
        return;
    }
    const bool due = (g.openAfter > 0 && g.step >= g.openAfter) || (g.openBelow > 0.0f && room <= g.openBelow);
    if (due && g.step > 2) {
        if (const Entity item = gliderOf(pawn); item != kNoEntity && room > 0.3f) {
            g.item = item;
            pull(pawn, g);
            return;
        }
        collapse(pawn, g, "nothing to open");
        return;
    }
    if (room <= 0.6f) {
        collapse(pawn, g, "falls");  // the last of it, and the landing, as any falling body
    }
}

// Nothing holds it: a body in the air like any other.
void GlideSystem::collapse(Entity pawn, Gliding& g, const char* why) {
    entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    g.lift = std::max(0.0f, g.z - map_.heightAt(at.x, at.y));
    tell(pawn, why, g.lift);
    const float vx = g.vx;
    const float vy = g.vy;
    const float vz = g.vz;
    const float up = g.lift + 0.9f;
    reg.remove<Gliding>(pawn);
    if (tumble_) {
        tumble_(pawn, vx, vy, vz, up);
    }
}

void GlideSystem::touchDown(Entity pawn, Gliding& g, float x, float y) {
    entt::registry& reg = things_.registry();
    int level = 0;
    float z = 0.0f;
    bool floor = true;
    const bool able = !health_.incapacitated(pawn);
    if (!parkour_.surfaceBelow(x, y, g.z + kGlideStepUp, level, z, floor) || (!floor && level == Map::kSkyLevel)) {
        collapse(pawn, g, "slips");  // bare steep rock: nobody stands there
        return;
    }
    const float speed = glideLen(g.vx, g.vy);
    const bool wet = level == 0 && map_.waterDepthAt(x, y) >= 1.0f;
    const bool canopy = specOf(pawn) != nullptr && specOf(pawn)->canopy;
    g.lift = 0.0f;
    tell(pawn, wet ? "water" : "landed", speed);
    ++landed_;
    const float vx = g.vx;
    const float vy = g.vy;
    reg.remove<Gliding>(pawn);
    Position& at = reg.get<Position>(pawn);
    at.level = level;
    if (floor) {
        reg.remove<Perch>(pawn);
    } else {
        reg.emplace_or_replace<Perch>(pawn, Perch{z});
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = able && !wet ? vx * kGlideDt : 0.0f;
        mover->vy = able && !wet ? vy * kGlideDt : 0.0f;
    }
    if (!able || wet) {
        return;
    }
    if (speed > (canopy ? kGlideCanopyRoll : kGlideRollSpeed)) {
        parkour_.alight(pawn, x, y, z, level, floor, vx, vy, LandingKind::Roll, time_.steps);
    } else if (speed < kGlideStandSpeed || canopy) {
        parkour_.alight(pawn, x, y, z, level, floor, vx, vy, LandingKind::Crouch, time_.steps);
    }
}

void GlideSystem::hurtCloth(Entity item, float share) {
    HitPoints* hp = things_.registry().valid(item) ? things_.registry().try_get<HitPoints>(item) : nullptr;
    if (hp != nullptr && share > 0.0f) {
        hp->current = std::max(1, hp->current - std::max(1, static_cast<int>(std::lround(share * static_cast<float>(hp->max)))));
    }
}

// Shots that go through an open cloth leave a hole.
void GlideSystem::shots() {
    entt::registry& reg = things_.registry();
    if (reg.storage<Projectile>().empty()) {
        return;
    }
    for (const Entity pawn : order_) {
        const Gliding* g = reg.valid(pawn) ? reg.try_get<Gliding>(pawn) : nullptr;
        const GliderSpec* s = g != nullptr && g->phase != GlidePhase::Falling ? specOf(pawn) : nullptr;
        if (s == nullptr) {
            continue;
        }
        const Position& pos = reg.get<Position>(pawn);
        const float cloth = g->z + s->overM;
        const float c = std::cos(g->yaw);
        const float d = std::sin(g->yaw);
        int holes = 0;
        for (const auto [shot, p] : reg.view<const Projectile>().each()) {
            (void)shot;
            const float before = p.z - p.vz - cloth;
            const float after = p.z - cloth;
            if (p.launcher == pawn || before * after > 0.0f || before == after) {
                continue;
            }
            const float t = before / (before - after);
            const float hx = p.x - p.vx * (1.0f - t) - pos.x;
            const float hy = p.y - p.vy * (1.0f - t) - pos.y;
            const float along = (hx * c + hy * d) / std::max(0.1f, 0.5f * s->chordM);
            const float side = (-hx * d + hy * c) / std::max(0.1f, 0.5f * s->spanM);
            holes += along * along + side * side <= 1.0f ? 1 : 0;
        }
        if (holes > 0) {
            hurtCloth(g->item, static_cast<float>(holes) * rules_.tearPerHit * s->cloth);
            ++torn_;
            tell(pawn, "torn", static_cast<float>(holes));
        }
    }
}

void GlideSystem::step() {
    entt::registry& reg = things_.registry();
    if (specs_.empty()) {
        return;
    }
    // Anybody of any side who finds itself falling and has one pulls it out; the player's own waits for the player.
    order_.clear();
    for (const auto [pawn, t] : reg.view<const Traverse>().each()) {
        if (t.kind == TraverseKind::Drop && t.landing == LandingKind::Hard && t.done >= rules_.reactSteps) {
            order_.push_back(pawn);
        }
    }
    for (const auto [pawn, t] : reg.view<const Thrown>().each()) {
        if (t.steps >= 2 * rules_.reactSteps && t.vz < 0.0f && t.bounces == 0) {
            order_.push_back(pawn);
        }
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (reg.valid(pawn) && reg.all_of<Gear, Position>(pawn) && !reg.all_of<PlayerControl>(pawn) && !reg.get<Gear>(pawn).inventory.empty()) {
            const Position& at = reg.get<Position>(pawn);
            const float z = reg.all_of<Thrown>(pawn) ? reg.get<Thrown>(pawn).z : reg.get<Traverse>(pawn).zNow;
            if (falls_ == nullptr || falls_->hard(pawn, z - topAt(at.x, at.y, z))) {
                std::string ignored;
                open(pawn, ignored);
            }
        }
    }
    if (reg.storage<Gliding>().empty()) {
        return;
    }
    order_.clear();
    for (const Entity e : reg.view<Gliding>()) {
        order_.push_back(e);
    }
    std::sort(order_.begin(), order_.end());
    shots();
    for (const Entity pawn : order_) {
        if (!reg.valid(pawn) || !reg.all_of<Gliding>(pawn)) {
            continue;
        }
        if (!things_.spawned(pawn) || !reg.all_of<Position, Posture, Health>(pawn) || reg.any_of<Rider, Held>(pawn)) {
            reg.remove<Gliding>(pawn);
            continue;
        }
        Gliding& g = reg.get<Gliding>(pawn);
        ++g.step;
        if (g.phase == GlidePhase::Falling) {
            if (health_.incapacitated(pawn)) {
                collapse(pawn, g, "falls");
                continue;
            }
            fall(pawn, g);
        } else {
            const GliderSpec* s = specOf(pawn);
            // Hands let go of a glider; a parachute has a harness, and brings even a dead man down softly.
            const bool holds = s != nullptr && (s->canopy || (!health_.incapacitated(pawn) && !reg.any_of<Stunned, KnockedDown>(pawn)));
            if (s != nullptr && burning_ && burning_(pawn)) {
                HitPoints* hp = reg.try_get<HitPoints>(g.item);
                const int every = std::max(1, static_cast<int>(rules_.burnSeconds * kGlideSteps / std::max(1.0f, hp != nullptr ? static_cast<float>(hp->max) : 1.0f) / std::max(0.05f, s->cloth)));
                if (hp != nullptr && time_.steps % every == 0) {
                    hp->current = std::max(1, hp->current - 1);
                }
            }
            if (!holds || tornOf(g.item) >= kGlideTorn) {
                collapse(pawn, g, holds ? "gives way" : "lets go");
                continue;
            }
            if (reg.all_of<Thrown>(pawn)) {
                reg.remove<Thrown>(pawn);
            }
            fly(pawn, g, *s);
        }
        // Whoever looks at it: how fast it goes, which way it faces.
        Gliding* still = reg.try_get<Gliding>(pawn);
        if (still == nullptr) {
            continue;
        }
        const Position& at = reg.get<Position>(pawn);
        still->lift = std::max(0.0f, still->z - map_.heightAt(at.x, at.y));
        if (Mover* mover = reg.try_get<Mover>(pawn)) {
            mover->path.clear();
            mover->next = 0;
            mover->vx = still->vx * kGlideDt;
            mover->vy = still->vy * kGlideDt;
        }
        Posture& posture = reg.get<Posture>(pawn);
        posture.stance = Stance::Standing;
        posture.facingX = std::cos(still->yaw);
        posture.facingY = std::sin(still->yaw);
    }
}

void GlideSystem::hashThing(Entity e, StateHasher& h) const {
    const Gliding* g = things_.registry().try_get<Gliding>(e);
    if (g == nullptr) {
        return;
    }
    h.add(static_cast<int>(g->phase));
    h.add(g->step);
    h.add(static_cast<uint64_t>(entt::to_integral(g->item)));
    h.add(g->z);
    h.add(g->vx);
    h.add(g->vy);
    h.add(g->vz);
    h.add(g->air);
    h.add(g->sink);
    h.add(g->yaw);
    h.add(g->bank);
    h.add(g->lean);
    h.add(g->open);
    h.add(g->wantX);
    h.add(g->wantY);
    h.add(g->wantLean);
    h.add(g->byHand);
    h.add(g->hasGoal);
    h.add(g->goalX);
    h.add(g->goalY);
    h.add(g->goalZ);
    h.add(g->openBelow);
    h.add(g->openAfter);
    h.add(static_cast<int>(g->way));
    h.add(g->runs);
}

void GlideSystem::hashState(StateHasher& h) const {
    for (const GlideTune& t : tunes()) {
        h.add(t.key.data(), t.key.size());
        h.add(t.value);
    }
}

}  // namespace colony
