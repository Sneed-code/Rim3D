#include "ColonySim/Volcano.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kVolcanoDt = 1.0f / 30.0f;
constexpr float kVolcanoHour = 3600.0f;  // steps in a game hour
constexpr int kVolcanoBeat = 15;         // steps between two looks at what lava touches
constexpr int kVolcanoRockBeat = 20;     // and between two times ground is made of it
constexpr int kVolcanoRockChunks = 2;    // at most so many blocks of ground at a time: each is drawn afresh
constexpr float kVolcanoWet = 0.03f;     // metres of melt that count
constexpr float kVolcanoGlow = 0.2f;     // the heat of rock that still burns
constexpr float kVolcanoCold = 0.17f;    // and at which it becomes the map's ground
constexpr int kVolcanoFarEvery = 2;       // steps between two updates of lava nobody stands near: longer ones make it creep
constexpr int kVolcanoPourEvery = 4;      // steps between two pours into the crater
constexpr int kVolcanoVents = 12;
constexpr size_t kVolcanoBombs = 160;
constexpr float kVolcanoGravity = 9.81f;

bool volcanoHot(const LavaCell& c) { return c.melt > kVolcanoWet || c.heat > kVolcanoGlow; }

int64_t volcanoHours(const float (&hours)[2], float unit) { return static_cast<int64_t>((hours[0] + (hours[1] - hours[0]) * unit) * kVolcanoHour); }

float volcanoUnit(uint32_t seed, uint64_t salt) { return VolcanoShape::hash((static_cast<uint64_t>(seed) << 20) ^ (salt * 0x9E3779B97F4A7C15ULL)); }

}  // namespace

const char* volcanoPhaseName(VolcanoPhase phase) {
    switch (phase) {
        case VolcanoPhase::Quiet: return "quiet";
        case VolcanoPhase::Restless: return "restless";
        case VolcanoPhase::Erupting: return "erupting";
        case VolcanoPhase::Waning: return "waning";
    }
    return "";
}

VolcanoSystem::VolcanoSystem(Things& things, Map& map, CombatSystem& combat, Fire& fire, Plants& plants, Floors& floors, const DefDatabase& defs,
                             const GameTime& time)
    : things_(things), map_(map), combat_(combat), fire_(fire), plants_(plants), floors_(floors), defs_(defs), time_(time),
      burn_(defs.idOf("DamageTypes", "Burn")), blast_(defs.idOf("DamageTypes", "Bomb")) {
    const Def* def = defs.find("Rules", "VolcanoRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [def](const char* path, float& into) { into = static_cast<float>(def->number(path, into)); };
    const auto two = [def](const std::string& path, float (&into)[2]) {
        into[0] = static_cast<float>(def->number((path + ".0").c_str(), into[0]));
        into[1] = std::max(into[0], static_cast<float>(def->number((path + ".1").c_str(), into[1])));
    };
    two("restlessHours", rules_.restlessHours);
    two("eruptHours", rules_.eruptHours);
    two("throwSpeed", rules_.throwSpeed);
    two("bombSize", rules_.bombSize);
    two("ashDays", rules_.ashDays);
    two("fissureHours", rules_.fissureHours);
    rules_.debris[0] = static_cast<int>(def->integer("debris.0", rules_.debris[0]));
    rules_.debris[1] = std::max(rules_.debris[0], static_cast<int>(def->integer("debris.1", rules_.debris[1])));
    num("waneHours", rules_.waneHours);
    num("lava", rules_.lava);
    num("bombs", rules_.bombs);
    num("small", rules_.small);
    num("great", rules_.great);
    num("bombDamage", rules_.bombDamage);
    num("bombBlast", rules_.bombBlast);
    num("debrisEveryHours", rules_.debrisEveryHours);
    num("flankFrom", rules_.flankFrom);
    num("flankShare", rules_.flankShare);
    num("winterDays", rules_.winterDays);
    num("drain", rules_.drain);
    num("touchDamage", rules_.touchDamage);
    num("burnDamage", rules_.burnDamage);
    num("stoneDamage", rules_.stoneDamage);
    num("igniteChance", rules_.igniteChance);
    num("fleeRadius", rules_.fleeRadius);
    num("safeRadius", rules_.safeRadius);
    num("fissureRate", rules_.fissureRate);
    num("fissureLength", rules_.fissureLength);
    LavaNumbers& f = rules_.flow;
    num("flow.runny", f.runny);
    num("flow.stiffen", f.stiffen);
    num("flow.yield", f.yield);
    num("flow.yieldStiffen", f.yieldStiffen);
    num("flow.fastest", f.fastest);
    num("flow.cool", f.cool);
    num("flow.crustKeeps", f.crustKeeps);
    num("flow.crustGrow", f.crustGrow);
    num("flow.crustTear", f.crustTear);
    num("flow.solid", f.solid);
    num("flow.rockCool", f.rockCool);
    num("flow.quench", f.quench);
    f.every = std::clamp(static_cast<int>(def->integer("flow.every", f.every)), 1, 10);
}

bool VolcanoSystem::here() const {
    return shape_.on && shape_.x >= 0.0f && shape_.y >= 0.0f && shape_.x < static_cast<float>(map_.width()) && shape_.y < static_cast<float>(map_.height());
}

LavaField& VolcanoSystem::lava() {
    if (field_ == nullptr) {
        field_ = std::make_unique<LavaField>(map_.width(), map_.height(), [this](int x, int y) { return floorAt(x, y); });
        field_->numbers = rules_.flow;
    }
    return *field_;
}

LavaField::Floor VolcanoSystem::floorAt(int x, int y) const {
    const CellPos c{x, y, 0};
    LavaField::Floor f;
    f.height = map_.groundHeight(c);
    if (map_.terrain(c) == Terrain::Rock) {
        f.height += map_.rockHeight(c);
        f.solid = true;
        return f;
    }
    if (const float water = map_.waterSurface(c); !std::isnan(water)) {
        f.water = water;
    }
    // A wall, or a door however often it opens: it has to get over it.
    if (map_.buildingAt(c) != kNoEntity && map_.passage(c) != Passage::Open) {
        f.height += std::max(1.0f, 0.1f * static_cast<float>(map_.obstacleDm(c)));
        f.solid = true;
    }
    return f;
}

void VolcanoSystem::say(const char* what, float x, float y, float amount) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Volcano;
    e.message = what;
    e.x = x;
    e.y = y;
    e.z = map_.heightAt(x, y);
    e.cell = CellPos{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
    e.amount = amount;
    events_->push_back(std::move(e));
}

bool VolcanoSystem::erupt(float power, int64_t warn, int64_t last, uint32_t seed) {
    if (owner_ != nullptr) {
        return owner_->erupt(power, warn, last, seed);
    }
    if (!shape_.on || awake() || !std::isfinite(power)) {
        return false;
    }
    VolcanoState& s = state_;
    s.seed = seed;
    ++s.count;
    s.power = std::clamp(power, 0.2f, 3.0f);
    s.lava = rules_.lava * s.power;
    s.bombs = rules_.bombs * s.power;
    s.ash = 1.0f;
    s.erupts = std::max<int64_t>(30, last >= 0 ? last : volcanoHours(rules_.eruptHours, volcanoUnit(seed, 1)));
    s.left = warn >= 0 ? warn : volcanoHours(rules_.restlessHours, volcanoUnit(seed, 2));
    s.phase = VolcanoPhase::Restless;
    say("restless", shape_.x, shape_.y, static_cast<float>(s.left) / kVolcanoHour);
    return true;
}

bool VolcanoSystem::change(float power, float lavaRate, float bombs, float ash) {
    if (owner_ != nullptr) {
        return owner_->change(power, lavaRate, bombs, ash);
    }
    if (!awake() || !std::isfinite(power + lavaRate + bombs + ash)) {
        return false;
    }
    state_.power = power >= 0.0f ? std::clamp(power, 0.2f, 3.0f) : state_.power;
    state_.lava = lavaRate >= 0.0f ? std::min(lavaRate, 600.0f) : state_.lava;
    state_.bombs = bombs >= 0.0f ? std::min(bombs, 300.0f) : state_.bombs;
    state_.ash = ash >= 0.0f ? std::min(ash, 1.0f) : state_.ash;
    return true;
}

bool VolcanoSystem::end() {
    if (owner_ != nullptr) {
        return owner_->end();
    }
    if (!awake()) {
        return false;
    }
    const bool out = state_.phase == VolcanoPhase::Erupting;
    state_.phase = out ? VolcanoPhase::Waning : VolcanoPhase::Quiet;
    state_.left = out ? static_cast<int64_t>(rules_.waneHours * kVolcanoHour) : 0;
    say(out ? "waning" : "quiet", shape_.x, shape_.y, 0.0f);
    return true;
}

uint32_t VolcanoSystem::openVent(LavaVent v) {
    if (static_cast<int>(vents_.size()) >= kVolcanoVents || !std::isfinite(v.x + v.y + v.dirX + v.dirY + v.length + v.rate) ||
        !map_.inBounds(CellPos{static_cast<int>(std::floor(v.x)), static_cast<int>(std::floor(v.y)), 0})) {
        return 0;
    }
    const float len = std::sqrt(v.dirX * v.dirX + v.dirY * v.dirY);
    v.dirX = len > 1.0e-4f ? v.dirX / len : 1.0f;
    v.dirY = len > 1.0e-4f ? v.dirY / len : 0.0f;
    v.length = std::clamp(v.length, 1.0f, 120.0f);
    v.rate = std::clamp(v.rate, 0.1f, 300.0f);
    v.left = std::max<int64_t>(1, v.left);
    v.age = 0;
    v.id = next_++;
    vents_.push_back(v);
    say("fissure", v.x, v.y, v.length);
    return v.id;
}

bool VolcanoSystem::closeVent(uint32_t id) {
    return std::erase_if(vents_, [id](const LavaVent& v) { return id == 0 || v.id == id; }) > 0;
}

void VolcanoSystem::freeze() {
    if (field_ == nullptr) {
        return;
    }
    for (auto& [key, chunk] : field_->chunks()) {
        for (LavaCell& c : chunk->cells) {
            c.rock += c.melt;
            c.melt = 0.0f;
            c.heat = std::min(c.heat, kVolcanoCold * 0.9f);
            c.crust = 1.0f;
            c.vx = c.vy = 0.0f;
        }
        ++chunk->version;
    }
}

void VolcanoSystem::step(Rng& rng) {
    if (owner_ == nullptr) {
        advance(rng);
    }
    pourAll();
    const VolcanoState& s = state();
    if (here() && s.phase == VolcanoPhase::Erupting) {
        throwBombs(rng);
    }
    if (!bombs_.empty()) {
        fly(rng);
    }
    if (owner_ == nullptr && farOn_ && farSize_ > 0) {
        stepFar();
    }
    if (field_ == nullptr) {
        return;
    }
    if (time_.steps % field_->numbers.every == 0) {
        field_->update(kVolcanoDt * static_cast<float>(field_->numbers.every));
    }
    if (time_.steps % kVolcanoBeat == 0) {
        if (here() && s.phase != VolcanoPhase::Erupting) {
            drain(*field_, static_cast<int>(shape_.x), static_cast<int>(shape_.y));
        }
        touch(rng);
        burnPawns(rng);
        layMolten();
    }
    if (time_.steps % kVolcanoRockBeat == 7) {
        harden();
    }
}

void VolcanoSystem::setFar(int x0, int y0, int size, std::function<LavaField::Floor(int, int)> floor) {
    farX_ = x0;
    farY_ = y0;
    farSize_ = size;
    farFloor_ = std::move(floor);
}

// The crater's lava alone: nothing stands there that could burn.
void VolcanoSystem::stepFar() {
    const VolcanoState& s = state_;
    const int x = static_cast<int>(shape_.x) - farX_, y = static_cast<int>(shape_.y) - farY_;
    if (s.phase == VolcanoPhase::Erupting && s.lava > 0.0f) {
        if (far_ == nullptr) {
            far_ = std::make_unique<LavaField>(farSize_, farSize_, farFloor_);
            far_->numbers = rules_.flow;
        }
        pourCrater(*far_, x, y);
    }
    if (far_ == nullptr) {
        return;
    }
    if (time_.steps % kVolcanoFarEvery == 0) {
        far_->update(kVolcanoDt * static_cast<float>(kVolcanoFarEvery));
    }
    if (time_.steps % kVolcanoBeat == 0 && s.phase != VolcanoPhase::Erupting) {
        drain(*far_, x, y);
    }
}

void VolcanoSystem::takeFar(VolcanoSystem& from) {
    if (from.far_ == nullptr || from.farSize_ != map_.width() || from.farSize_ != map_.height()) {
        return;
    }
    LavaField& into = lava();
    into.restoreCount(std::max(into.updates(), from.far_->updates()), into.gone() + from.far_->gone());
    for (const auto& [key, chunk] : from.far_->chunks()) {
        LavaField::Chunk& to = into.make(chunk->cx, chunk->cy);
        for (size_t i = 0; i < to.cells.size(); ++i) {
            const LavaCell& c = chunk->cells[i];
            if (c.any()) {
                const float rock = to.cells[i].rock, laid = to.cells[i].laid;
                to.cells[i] = c;
                to.cells[i].rock += rock;
                to.cells[i].laid += laid;
                to.cells[i].over = false;  // it has yet to burn what grows here
            }
        }
        to.awake = to.awake || chunk->awake;
        to.still = 0;
        ++to.version;
    }
    from.far_.reset();
    layMolten();
}

void VolcanoSystem::advance(Rng& rng) {
    (void)rng;
    VolcanoState& s = state_;
    if (s.phase != VolcanoPhase::Quiet && --s.left <= 0) {
        if (s.phase == VolcanoPhase::Restless) {
            s.phase = VolcanoPhase::Erupting;
            s.left = s.erupts;
            say("erupts", shape_.x, shape_.y, s.power);
        } else if (s.phase == VolcanoPhase::Erupting) {
            s.phase = VolcanoPhase::Waning;
            s.left = static_cast<int64_t>(rules_.waneHours * kVolcanoHour);
            say("waning", shape_.x, shape_.y, 0.0f);
        } else {
            s.phase = VolcanoPhase::Quiet;
            s.left = 0;
            say("quiet", shape_.x, shape_.y, 0.0f);
        }
    }
    float smoke = 0.0f, fire = 0.0f;
    if (s.phase == VolcanoPhase::Restless) {
        smoke = 0.18f + 0.12f * std::max(0.0f, 1.0f - static_cast<float>(s.left) / kVolcanoHour);  // thicker in the last hour
        fire = 0.12f;
    } else if (s.phase == VolcanoPhase::Erupting) {
        smoke = 1.0f;
        fire = 1.0f;
    } else if (s.phase == VolcanoPhase::Waning) {
        const float share = static_cast<float>(s.left) / std::max(1.0f, rules_.waneHours * kVolcanoHour);
        smoke = 0.35f * share;
        fire = 0.25f * share;
    }
    const auto ease = [](float& at, float to, float up, float down) { at += std::clamp(to - at, -down * kVolcanoDt, up * kVolcanoDt); };
    ease(s.smoke, smoke, 0.05f, 0.02f);  // the column takes twenty seconds to stand
    ease(s.fire, fire, 0.35f, 0.08f);
}

void VolcanoSystem::pourCrater(LavaField& into, int x, int y) const {
    const VolcanoState& s = state();
    // The lake fills quickly to the gap in the rim; from then on what wells up runs out. It comes in pulses.
    const int64_t age = s.erupts - s.left;
    const float filling = age < 2700 ? 4.0f : 1.0f;
    const float pulse = 0.75f + 0.5f * shape_.noise(static_cast<float>(age) * 0.0021f, 3.5f, 21);
    // It wells up under the whole lake, most in the middle: out of a narrow pipe it would stand over the lake as a hill.
    if (time_.steps % kVolcanoPourEvery != 0) {
        return;
    }
    const float wide = std::max(4.0f, 0.65f * shape_.crater);
    const int reach = static_cast<int>(wide);
    // The weights 1 - r2 / wide2 add up to half the disc.
    const float each = s.lava * filling * pulse * kVolcanoDt * static_cast<float>(kVolcanoPourEvery) / (0.5f * 3.1415927f * wide * wide);
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const float share = 1.0f - static_cast<float>(dx * dx + dy * dy) / (wide * wide);
            if (share > 0.0f) {
                into.pour(x + dx, y + dy, each * share, 1.0f);
            }
        }
    }
}

void VolcanoSystem::pourAll() {
    const VolcanoState& s = state();
    if (here() && s.phase == VolcanoPhase::Erupting && s.lava > 0.0f) {
        const int64_t age = s.erupts - s.left;
        pourCrater(lava(), static_cast<int>(shape_.x), static_cast<int>(shape_.y));
        // A third of the way through a crack opens on the flank, on another side, and later another.
        if (s.power >= rules_.flankFrom) {
            for (const auto& [share, salt] : {std::pair<float, uint64_t>{0.3f, 11}, std::pair<float, uint64_t>{0.6f, 12}}) {
                if (age != static_cast<int64_t>(share * static_cast<float>(s.erupts)) || (salt == 12 && s.power < 1.5f)) {
                    continue;
                }
                const float way = shape_.breach + 1.2f + 3.8f * volcanoUnit(s.seed, salt);
                const float out = shape_.base * (0.35f + 0.2f * volcanoUnit(s.seed, salt + 2));
                LavaVent v;
                v.x = shape_.x + std::cos(way) * out;
                v.y = shape_.y + std::sin(way) * out;
                v.dirX = std::cos(way);
                v.dirY = std::sin(way);
                v.length = 26.0f;
                v.rate = s.lava * rules_.flankShare;
                v.left = static_cast<int64_t>(static_cast<float>(s.left) * 0.8f);
                openVent(v);
            }
        }
    }
    for (LavaVent& v : vents_) {
        ++v.age;
        --v.left;
        // It opens from the middle outwards over ten seconds, and thins out at the end.
        const float open = std::min(1.0f, static_cast<float>(v.age) / 300.0f);
        const float ebb = std::min(1.0f, static_cast<float>(v.left) / 900.0f);
        const int half = static_cast<int>(0.5f * v.length * open);
        const float each = v.rate * (0.25f + 0.75f * open) * ebb * kVolcanoDt / static_cast<float>(2 * half + 1);
        for (int i = -half; i <= half; ++i) {
            const float along = static_cast<float>(i);
            const float side = (VolcanoShape::hash(static_cast<uint64_t>(v.id) * 7919ULL + static_cast<uint64_t>(i + 200)) - 0.5f) * 1.6f;
            lava().pour(static_cast<int>(std::floor(v.x + v.dirX * along - v.dirY * side)), static_cast<int>(std::floor(v.y + v.dirY * along + v.dirX * side)), each, 1.0f);
        }
    }
    std::erase_if(vents_, [](const LavaVent& v) { return v.left <= 0; });
}

void VolcanoSystem::throwBombs(Rng& rng) {
    const VolcanoState& s = state();
    // In bursts: most of them in a few seconds, then hardly any.
    const float burst = shape_.noise(static_cast<float>(s.erupts - s.left) * 0.006f, 8.5f, 22);
    const float chance = s.bombs / 60.0f * kVolcanoDt * std::max(0.15f, 6.0f * (burst - 0.55f) / 0.45f);
    if (rng.unit() >= chance || bombs_.size() >= kVolcanoBombs) {
        return;
    }
    LavaBomb b;
    b.id = next_++;
    const float way = rng.unit() * 6.2831853f;
    const float lean = 0.12f + 0.55f * rng.unit();  // radians off straight up
    const float fast = (rules_.throwSpeed[0] + (rules_.throwSpeed[1] - rules_.throwSpeed[0]) * rng.unit()) * std::sqrt(std::clamp(s.power, 0.4f, 2.0f));
    const float roll = rng.unit();
    b.size = rules_.bombSize[0] + (rules_.bombSize[1] - rules_.bombSize[0]) * roll * roll;
    b.x = shape_.x + std::cos(way) * 4.0f;
    b.y = shape_.y + std::sin(way) * 4.0f;
    b.z = std::max(shape_.ground + shape_.height - shape_.depth, map_.heightAt(b.x, b.y)) + 4.0f;
    b.vx = std::cos(way) * std::sin(lean) * fast;
    b.vy = std::sin(way) * std::sin(lean) * fast;
    b.vz = std::cos(lean) * fast;
    bombs_.push_back(b);
}

void VolcanoSystem::debris(float x, float y, int count, Rng& rng) {
    float dx = shape_.on ? shape_.x - x : 1.0f, dy = shape_.on ? shape_.y - y : 0.0f;
    const float len = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
    dx /= len;
    dy /= len;
    for (int i = 0; i < count && bombs_.size() < kVolcanoBombs; ++i) {
        LavaBomb b;
        b.id = next_++;
        b.size = rules_.bombSize[0] + (rules_.bombSize[1] - rules_.bombSize[0]) * rng.unit();
        const float out = 45.0f * std::sqrt(rng.unit()), way = rng.unit() * 6.2831853f;
        const float tx = x + std::cos(way) * out, ty = y + std::sin(way) * out;
        const float flies = 7.0f + 9.0f * rng.unit();  // seconds: they come down one after the other
        const float speed = 34.0f + 10.0f * rng.unit();
        b.x = tx + dx * speed * flies;
        b.y = ty + dy * speed * flies;
        b.vx = -dx * speed;
        b.vy = -dy * speed;
        b.vz = -4.0f;
        b.z = map_.heightAt(std::clamp(tx, 0.0f, static_cast<float>(map_.width() - 1)), std::clamp(ty, 0.0f, static_cast<float>(map_.height() - 1))) - b.vz * flies +
              0.5f * kVolcanoGravity * flies * flies;
        bombs_.push_back(b);
    }
}

void VolcanoSystem::fly(Rng& rng) {
    std::vector<LavaBomb> down;
    const float w = static_cast<float>(map_.width()), h = static_cast<float>(map_.height());
    std::erase_if(bombs_, [&](LavaBomb& b) {
        b.vz -= kVolcanoGravity * kVolcanoDt;
        b.x += b.vx * kVolcanoDt;
        b.y += b.vy * kVolcanoDt;
        b.z += b.vz * kVolcanoDt;
        const bool over = b.x >= 0.0f && b.y >= 0.0f && b.x < w && b.y < h;
        if (!over) {
            return b.z < -200.0f || (b.vz < 0.0f && b.z < shape_.ground - 5.0f);
        }
        const CellPos c{static_cast<int>(b.x), static_cast<int>(b.y), 0};
        float under = map_.heightAt(b.x, b.y);
        if (map_.roof(c) != Roof::None) {
            under += map_.terrain(c) == Terrain::Rock ? map_.rockHeight(c) : 3.0f;
        } else if (const float water = map_.waterSurface(c); !std::isnan(water)) {
            under = std::max(under, water);
        }
        if (b.z > under + 0.4f * b.size || b.vz > 0.0f) {
            return false;
        }
        down.push_back(b);
        return true;
    });
    for (const LavaBomb& b : down) {
        land(b, rng);
    }
}

void VolcanoSystem::land(const LavaBomb& b, Rng& rng) {
    const CellPos c{static_cast<int>(b.x), static_cast<int>(b.y), 0};
    const bool wet = !std::isnan(map_.waterSurface(c));
    say(wet ? "splash" : "bomb", b.x, b.y, b.size);
    if (hot(c)) {
        return;  // into the lava it came from
    }
    const float big = b.size / std::max(0.1f, rules_.bombSize[1]);
    if (blast_.valid()) {
        Explosion ex;
        ex.x = b.x;
        ex.y = b.y;
        ex.z = std::max(b.z, map_.heightAt(b.x, b.y));
        ex.level = 0;
        ex.radius = std::max(1.0f, rules_.bombBlast * std::sqrt(big));
        ex.damage = rules_.bombDamage * (0.35f + 0.65f * big);
        ex.damageType = blast_;
        ex.seed = rng.next();
        combat_.explode(ex);
    }
    if (wet) {
        return;
    }
    fire_.igniteRadius(b.x, b.y, 0, 1.0f + 1.5f * b.size, 0.6f, time_.seconds);
    if (b.size > 0.6f && map_.roof(c) == Roof::None) {
        lava().pour(c.x, c.y, 0.45f * b.size, 0.62f);
    }
}

void VolcanoSystem::drain(LavaField& of, int x, int y) const {
    // What is left of the lake sinks back down the way it came, all but a skin over the floor.
    const float keep = 1.0f - rules_.drain * kVolcanoDt * static_cast<float>(kVolcanoBeat);
    const int r = static_cast<int>(shape_.crater * 0.95f);
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            LavaCell* c = dx * dx + dy * dy <= r * r ? of.edit(x + dx, y + dy) : nullptr;
            if (c != nullptr && c->melt > 1.2f) {
                c->melt = std::max(1.2f, c->melt * keep);
            }
        }
    }
}

bool VolcanoSystem::hot(CellPos cell) const {
    const LavaCell* c = field_ != nullptr && cell.level == 0 ? field_->at(cell.x, cell.y) : nullptr;
    return c != nullptr && volcanoHot(*c);
}

bool VolcanoSystem::hotNear(CellPos cell, float radius) const {
    if (field_ == nullptr || cell.level != 0) {
        return false;
    }
    // Lava lies in sheets: every other cell is enough. Whole blocks without any are passed over.
    const int r = static_cast<int>(radius);
    constexpr int kC = LavaField::kChunk;
    const int x0 = std::max(0, cell.x - r), x1 = std::min(map_.width() - 1, cell.x + r), y0 = std::max(0, cell.y - r), y1 = std::min(map_.height() - 1, cell.y + r);
    for (int cy = y0 / kC; cy <= y1 / kC; ++cy) {
        for (int cx = x0 / kC; cx <= x1 / kC; ++cx) {
            const LavaField::Chunk* chunk = field_->chunk(cx, cy);
            if (chunk == nullptr || !chunk->awake) {
                continue;
            }
            for (int y = std::max(y0, cy * kC); y <= std::min(y1, cy * kC + kC - 1); ++y) {
                for (int x = std::max(x0, cx * kC) + (y & 1); x <= std::min(x1, cx * kC + kC - 1); x += 2) {
                    const int dx = x - cell.x, dy = y - cell.y;
                    if (static_cast<float>(dx * dx + dy * dy) <= radius * radius && volcanoHot(chunk->cells[static_cast<size_t>((y % kC) * kC + x % kC)])) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// Everything lava runs over burns; what stands beside it catches fire if it can, or holds it back until it gives.
void VolcanoSystem::touch(Rng& rng) {
    constexpr int kC = LavaField::kChunk;
    static constexpr int kDx[4] = {1, 0, -1, 0};
    static constexpr int kDy[4] = {0, 1, 0, -1};
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<Entity, bool>> beset;  // buildings it stands against or runs under, and whether they burn
    std::vector<CellPos> covered;
    std::vector<CellPos> beside;
    const bool look = time_.steps % (kVolcanoBeat * 2) == 0;
    for (auto& [key, held] : field_->chunks()) {
        LavaField::Chunk& chunk = *held;
        if (!chunk.awake) {
            continue;
        }
        if (look) {
            chunk.fresh = false;  // something may have been built or have fallen
        }
        for (int i = 0; i < kC * kC; ++i) {
            LavaCell& cell = chunk.cells[static_cast<size_t>(i)];
            if (!volcanoHot(cell)) {
                continue;
            }
            const CellPos c{chunk.cx * kC + i % kC, chunk.cy * kC + i / kC, 0};
            if (!cell.over) {
                cell.over = true;
                covered.push_back(c);
            }
            if (const Entity on = map_.buildingAt(c); on != kNoEntity) {
                beset.emplace_back(on, true);
            }
            for (int d = 0; d < 4; ++d) {
                const CellPos n{c.x + kDx[d], c.y + kDy[d], 0};
                if (!map_.inBounds(n) || hot(n)) {
                    continue;
                }
                beside.push_back(n);
                if (const Entity by = map_.buildingAt(n); by != kNoEntity) {
                    beset.emplace_back(by, false);
                }
            }
        }
    }
    for (const CellPos c : covered) {
        const std::vector<Entity> items = things_.itemsAt(c);
        for (const Entity item : items) {
            things_.destroy(item);
        }
        fire_.ignite(c, 0.5f);
        combat_.hurtPlant(c, 100000, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.2f);
        if (floors_.at(c).valid()) {
            floors_.set(c, DefId{});
        }
        const float water = map_.waterSurface(c);
        if (!std::isnan(water) && (c.x + c.y * 3) % 5 == 0) {
            say("steam", static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, 1.0f);
        }
    }
    for (const CellPos c : beside) {
        if (rng.unit() < rules_.igniteChance) {
            fire_.ignite(c);
        }
    }
    std::sort(beset.begin(), beset.end());
    beset.erase(std::unique(beset.begin(), beset.end(), [](const auto& l, const auto& r) { return l.first == r.first; }), beset.end());
    for (const auto& [thing, under] : beset) {
        if (!reg.valid(thing) || !reg.all_of<Position>(thing)) {
            continue;
        }
        const CellPos at = cellOf(reg.get<Position>(thing));
        const bool burns = fire_.flammabilityAt(at) > 0.0f;
        const float hurt = (burns ? rules_.burnDamage : rules_.stoneDamage) * (under ? 3.0f : 1.0f);
        const int damage = static_cast<int>(hurt) + (rng.unit() < hurt - std::floor(hurt) ? 1 : 0);
        if (damage > 0) {
            combat_.damageBuilding(thing, damage);
        }
    }
}

void VolcanoSystem::burnPawns(Rng& rng) {
    if (!burn_.valid()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [e, health, at] : reg.view<const Health, const Position>().each()) {
        (void)health;
        if (at.level != 0 || !hot(cellOf(at)) || reg.all_of<Thrown>(e)) {
            continue;
        }
        const Flight* wings = reg.try_get<Flight>(e);
        if (wings == nullptr || wings->phase == FlightPhase::Ground || wings->lift < 1.0f) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity e : pawns) {
        const bool dead = reg.get<Health>(e).dead;
        if (!dead) {
            fire_.setPawnAlight(e, time_.seconds, true);
            combat_.hurtPawn(e, burn_, rules_.touchDamage, rng);
        }
    }
}

void VolcanoSystem::layMolten() {
    constexpr int kC = LavaField::kChunk;
    for (const auto& [key, chunk] : field_->chunks()) {
        for (int i = 0; i < kC * kC; ++i) {
            const int x = chunk->cx * kC + i % kC, y = chunk->cy * kC + i / kC;
            if (x < map_.width() && y < map_.height()) {
                fire_.setMolten(y * map_.width() + x, volcanoHot(chunk->cells[static_cast<size_t>(i)]));
            }
        }
    }
}

// Cold rock becomes the map's own ground, a block or two at a time: from then on one walks and builds on it like on any other.
void VolcanoSystem::harden() {
    constexpr int kC = LavaField::kChunk;
    int blocks = 0;
    for (auto& [key, chunk] : field_->chunks()) {
        const auto ready = [&](const LavaCell& c) { return c.melt <= 0.0f && c.rock >= 0.01f && c.heat < kVolcanoCold; };
        const int due = static_cast<int>(std::count_if(chunk->cells.begin(), chunk->cells.end(), ready));
        if (due == 0 || (due < kC && chunk->awake)) {
            continue;
        }
        bool any = false;
        for (int i = 0; i < kC * kC; ++i) {
            LavaCell& cell = chunk->cells[static_cast<size_t>(i)];
            const CellPos c{chunk->cx * kC + i % kC, chunk->cy * kC + i / kC, 0};
            if (!ready(cell) || !map_.inBounds(c)) {
                continue;
            }
            // Not under a building's feet: there it stays what it is, a crust against the wall.
            bool built = false;
            for (int dy = -1; dy <= 0; ++dy) {
                for (int dx = -1; dx <= 0; ++dx) {
                    const CellPos n{c.x + dx, c.y + dy, 0};
                    built = built || (map_.inBounds(n) && (map_.buildingAt(n) != kNoEntity || map_.levelled(n)));
                }
            }
            if (built) {
                continue;
            }
            const float before = map_.groundHeight(c);
            const float water = map_.waterSurface(c);
            const float after = std::round((before + cell.rock) * 100.0f) / 100.0f;
            map_.raiseGround(c, after);
            if (map_.terrain(c) != Terrain::Rock) {
                const float deep = std::isnan(water) ? -1.0f : water - after;
                map_.setTerrain(c, deep <= 0.0f ? Terrain::RoughStone : deep > 0.7f ? Terrain::Water : Terrain::ShallowWater);
            }
            cell.laid += cell.rock;
            cell.rock = 0.0f;
            cell.over = false;  // a later flow finds what has grown or been put here since
            field_->noteCell(c.x, c.y);
            any = true;
        }
        if (any) {
            ++chunk->version;
            if (++blocks >= kVolcanoRockChunks) {
                break;
            }
        }
    }
}

void VolcanoSystem::hashState(StateHasher& h) const {
    h.add(static_cast<int>(state_.phase));
    h.add(state_.left);
    h.add(state_.erupts);
    for (const float v : {state_.power, state_.lava, state_.bombs, state_.ash, state_.smoke, state_.fire}) {
        h.add(v);
    }
    h.add(state_.seed);
    h.add(state_.count);
    h.add(next_);
    for (const LavaVent& v : vents_) {
        h.add(v.id);
        h.add(v.x);
        h.add(v.y);
        h.add(v.rate);
        h.add(v.left);
    }
    for (const LavaBomb& b : bombs_) {
        h.add(b.id);
        h.add(b.x);
        h.add(b.y);
        h.add(b.z);
        h.add(b.vz);
    }
    if (field_ != nullptr) {
        field_->hashState(h);
    }
    if (far_ != nullptr) {
        far_->hashState(h);
    }
}

VolcanoSystem::SavedField VolcanoSystem::saveField(const LavaField* f) {
    SavedField s;
    if (f == nullptr) {
        return s;
    }
    s.updates = f->updates();
    s.gone = f->gone();
    constexpr int kC = LavaField::kChunk;
    for (const auto& [key, chunk] : f->chunks()) {
        s.chunks.push_back(SavedChunk{key, chunk->awake, chunk->still, static_cast<uint32_t>(chunk->version)});
        for (int i = 0; i < kC * kC; ++i) {
            const LavaCell& c = chunk->cells[static_cast<size_t>(i)];
            if (c.any() || c.over) {
                s.cells.push_back(SavedCell{(chunk->cy * kC + i / kC) * f->width() + chunk->cx * kC + i % kC, c});
            }
        }
    }
    return s;
}

bool VolcanoSystem::restoreField(LavaField& f, const SavedField& s) {
    f.restoreCount(s.updates, s.gone);
    const int high = (f.height() + LavaField::kChunk - 1) / LavaField::kChunk;
    for (const SavedChunk& c : s.chunks) {
        if (c.key < 0 || c.key >= f.chunksWide() * high) {
            return false;
        }
        LavaField::Chunk& chunk = f.make(c.key % f.chunksWide(), c.key / f.chunksWide());
        chunk.awake = c.awake;
        chunk.still = c.still;
        chunk.version = c.version;
    }
    for (const SavedCell& c : s.cells) {
        LavaCell* cell = c.cell >= 0 && c.cell < f.width() * f.height() ? f.edit(c.cell % f.width(), c.cell / f.width()) : nullptr;
        if (cell == nullptr) {
            return false;
        }
        *cell = c.lava;
    }
    return true;
}

VolcanoSystem::Saved VolcanoSystem::save() const {
    Saved s;
    s.state = state_;
    s.vents = vents_;
    s.bombs = bombs_;
    s.next = next_;
    s.lava = saveField(field_.get());
    s.far = saveField(far_.get());
    return s;
}

bool VolcanoSystem::restore(const Saved& s) {
    state_ = s.state;
    vents_ = s.vents;
    bombs_ = s.bombs;
    next_ = s.next;
    field_.reset();
    far_.reset();
    if (s.lava.updates >= 0) {
        if (!restoreField(lava(), s.lava)) {
            return false;
        }
        layMolten();
    }
    if (s.far.updates >= 0 && farSize_ > 0) {
        far_ = std::make_unique<LavaField>(farSize_, farSize_, farFloor_);
        far_->numbers = rules_.flow;
        return restoreField(*far_, s.far);
    }
    return true;
}

}  // namespace colony
