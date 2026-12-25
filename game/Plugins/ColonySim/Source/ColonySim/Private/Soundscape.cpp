#include "ColonySim/Soundscape.h"

#include "ColonySim/Clock.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr const char* kScapeInputNames[kSoundscapeInputs] = {
    "canopy", "leaves", "river", "stillWater", "marsh", "sea", "rain", "afterRain",
    "snow", "wind", "temperature", "roofed", "cave", "people", "height",
};
constexpr const char* kScapePlaceNames[kSoundscapePlaces] = {"around", "river", "water", "marsh", "crowd"};

constexpr float kScapeCanopyM = 30.0f;
constexpr float kScapeLeavesM = 10.0f;
constexpr float kScapeWaterM = 80.0f;
constexpr float kScapePeopleM = 45.0f;
constexpr float kScapePi = 3.14159265f;
// What makes a full value, measured on generated maps (Tools/soundscape --stats): the densest rainforest has a tree on about
// one cell in seven (half the map has half that, a swamp more, a temperate forest a third); leaves as counted below.
constexpr float kScapeFullCanopy = 0.14f;
constexpr float kScapeFullLeaves = 1.00f;

float scapeClamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }

float scapeEase(float from, float to, float v) {
    if (from == to) {
        return v >= to ? 1.0f : 0.0f;
    }
    const float t = scapeClamp01((v - from) / (to - from));
    return t * t * (3.0f - 2.0f * t);
}

// A running centre of the cells of one kind, the near ones counting far more, so it sits at the nearest bank rather
// than in the middle of the lake.
struct ScapeSource {
    float amount = 0.0f;
    float weight = 0.0f;
    float x = 0.0f;
    float y = 0.0f;
    void add(float cx, float cy, float d2, float share) {
        amount += share;
        const float w = share / ((d2 + 9.0f) * (d2 + 9.0f));
        weight += w;
        x += cx * w;
        y += cy * w;
    }
    SoundscapePoint point(const Map& map, float lift) const {
        SoundscapePoint p;
        if (weight > 0.0f) {
            p.there = true;
            p.x = x / weight;
            p.y = y / weight;
            p.z = map.heightAt(p.x, p.y) + lift;
        }
        return p;
    }
};

float scapeHours(const std::vector<std::pair<float, float>>& hours, float hour) {
    if (hours.empty()) {
        return 1.0f;
    }
    // The points are in order of hour; the last runs on into the first past midnight.
    const size_t n = hours.size();
    size_t after = 0;
    while (after < n && hours[after].first <= hour) {
        ++after;
    }
    const std::pair<float, float>& b = hours[after % n];
    const std::pair<float, float>& a = hours[(after + n - 1) % n];
    float span = b.first - a.first;
    float gone = hour - a.first;
    if (span <= 0.0f) {
        span += 24.0f;
    }
    if (gone < 0.0f) {
        gone += 24.0f;
    }
    return a.second + (b.second - a.second) * scapeClamp01(gone / span);
}

SoundscapeRule scapeReadRule(const Def& def, const std::string& path) {
    SoundscapeRule r;
    const auto at = [&](const char* key) { return path + "." + key; };
    const auto num = [&](const char* key, float fallback) {
        return static_cast<float>(def.number(at(key).c_str(), fallback));
    };
    const auto pair = [&](const char* key, float& lo, float& hi) {
        lo = static_cast<float>(def.numberAt(at(key).c_str(), 0, lo));
        hi = std::max(lo, static_cast<float>(def.numberAt(at(key).c_str(), 1, hi)));
    };
    r.id = def.text(at("id").c_str());
    r.cue = def.text(at("cue").c_str());
    const std::string place = def.text(at("place").c_str(), kScapePlaceNames[0]);
    for (size_t i = 0; i < kSoundscapePlaces; ++i) {
        if (place == kScapePlaceNames[i]) {
            r.place = static_cast<SoundscapePlace>(i);
        }
    }
    r.gain = num("gain", r.gain);
    r.insects = def.flag(at("insects").c_str());
    r.hush = scapeClamp01(num("hush", r.hush));
    const std::string biomes = at("biomes");
    for (size_t i = 0; i < def.count(biomes.c_str()); ++i) {
        r.biomes.push_back(def.textAt(biomes.c_str(), i));
    }
    const std::string hours = at("hours");
    for (size_t i = 0; i < def.count(hours.c_str()); ++i) {
        const std::string point = hours + "." + std::to_string(i);
        r.hours.emplace_back(static_cast<float>(def.numberAt(point.c_str(), 0)),
                             static_cast<float>(def.numberAt(point.c_str(), 1)));
    }
    std::sort(r.hours.begin(), r.hours.end());
    const std::string by = at("by");
    for (size_t i = 0; i < def.count(by.c_str()); ++i) {
        const std::string one = by + "." + std::to_string(i);
        SoundscapeFactor f;
        f.of = soundscapeInputOf(def.text((one + ".of").c_str()));
        f.from = static_cast<float>(def.number((one + ".from").c_str(), 0.0));
        f.to = static_cast<float>(def.number((one + ".to").c_str(), 1.0));
        if (f.of != SoundscapeInput::Count) {
            r.by.push_back(f);
        }
    }
    r.drift = scapeClamp01(num("drift", r.drift));
    r.driftSeconds = std::max(1.0f, num("driftSeconds", r.driftSeconds));
    pair("take", r.takeMin, r.takeMax);
    pair("every", r.everyMin, r.everyMax);
    pair("distance", r.nearM, r.farM);
    r.upM = num("up", r.upM);
    return r;
}

}  // namespace

const char* soundscapeInputName(SoundscapeInput input) {
    return input < SoundscapeInput::Count ? kScapeInputNames[static_cast<size_t>(input)] : "";
}

SoundscapeInput soundscapeInputOf(const std::string& name) {
    for (size_t i = 0; i < kSoundscapeInputs; ++i) {
        if (name == kScapeInputNames[i]) {
            return static_cast<SoundscapeInput>(i);
        }
    }
    return SoundscapeInput::Count;
}

SoundscapeState sampleSoundscape(const Sim& sim, const Snapshot& snap, float x, float y, float z) {
    using In = SoundscapeInput;
    SoundscapeState s;
    const Map& map = sim.map();
    const Plants& plants = sim.plants();
    const Weather& weather = sim.weather();
    const float px = std::min(std::max(x, 0.0f), static_cast<float>(map.width()) - 0.01f);
    const float py = std::min(std::max(y, 0.0f), static_cast<float>(map.height()) - 0.01f);
    const int cx = static_cast<int>(px);
    const int cy = static_cast<int>(py);
    s.ears = SoundscapePoint{true, x, y, z};
    s.hour = static_cast<float>(sim.time().seconds % kSecondsPerDay) / static_cast<float>(kSecondsPerHour);
    s.biome = sim.biome();

    // Plants: every cell close by, every other one farther out.
    float canopy = 0.0f;
    float canopyAll = 0.0f;
    float leaves = 0.0f;
    float leavesAll = 0.0f;
    const int canopyR = static_cast<int>(kScapeCanopyM);
    for (int dy = -canopyR; dy <= canopyR; ++dy) {
        for (int dx = -canopyR; dx <= canopyR; ++dx) {
            const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            const CellPos c{cx + dx, cy + dy, 0};
            if (d >= kScapeCanopyM || !map.inBounds(c)) {
                continue;
            }
            const bool plant = plants.has(c);
            const bool tree = plant && plants.isTree(c) && plants.growth(c) > 0.3f;
            const float w = 1.0f - d / kScapeCanopyM;
            canopyAll += w;
            canopy += tree ? w : 0.0f;
            if (d < kScapeLeavesM) {
                leavesAll += 1.0f;
                // A tree's crown spreads over its neighbours.
                leaves += tree ? 4.0f : plant ? 0.5f : 0.0f;
            }
        }
    }
    s.value(In::Canopy) = canopyAll > 0.0f ? scapeClamp01(canopy / canopyAll / kScapeFullCanopy) : 0.0f;
    s.value(In::Leaves) = leavesAll > 0.0f ? scapeClamp01(leaves / leavesAll / kScapeFullLeaves) : 0.0f;

    // Water, on every second cell.
    ScapeSource river;
    ScapeSource still;
    ScapeSource marsh;
    float open = 0.0f;
    float openAll = 0.0f;
    const int waterR = static_cast<int>(kScapeWaterM);
    for (int dy = -waterR; dy <= waterR; dy += 2) {
        for (int dx = -waterR; dx <= waterR; dx += 2) {
            const float d2 = static_cast<float>(dx * dx + dy * dy);
            const CellPos c{cx + dx, cy + dy, 0};
            if (d2 >= kScapeWaterM * kScapeWaterM || !map.inBounds(c)) {
                continue;
            }
            const float w = 1.0f - std::sqrt(d2) / kScapeWaterM;
            openAll += 1.0f;
            const Terrain t = map.terrain(c);
            const float wx = static_cast<float>(c.x) + 0.5f;
            const float wy = static_cast<float>(c.y) + 0.5f;
            if (t == Terrain::Water || t == Terrain::ShallowWater) {
                float vx = 0.0f;
                float vy = 0.0f;
                map.flowAt(c, vx, vy);
                const float speed = std::sqrt(vx * vx + vy * vy);
                if (speed > 0.05f) {
                    river.add(wx, wy, d2, w * w * speed);
                } else {
                    still.add(wx, wy, d2, w * w);
                    open += t == Terrain::Water ? 1.0f : 0.0f;
                }
            } else if (t == Terrain::Marsh || t == Terrain::Mud) {
                marsh.add(wx, wy, d2, w * w);
            }
        }
    }
    // Sums over a quarter of the cells: a river bank reads some 100 to 250, a pond some 50.
    s.value(In::River) = scapeClamp01(river.amount / 120.0f);
    s.value(In::StillWater) = scapeClamp01(still.amount / 120.0f);
    s.value(In::Marsh) = scapeClamp01(marsh.amount / 60.0f);
    s.value(In::Sea) = openAll > 0.0f ? open / openAll : 0.0f;
    s.place(SoundscapePlace::River) = river.point(map, 0.5f);
    s.place(SoundscapePlace::Water) = still.point(map, 0.5f);
    s.place(SoundscapePlace::Marsh) = marsh.point(map, 0.3f);

    const WeatherEffects now = weather.effects();
    s.value(In::Rain) = now.rainRate;
    s.value(In::Snow) = now.snowRate;
    s.value(In::Wind) = static_cast<float>(weather.windStrength());
    s.value(In::Temperature) = snap.weather.temperature;
    // Down in the insect lair (docs/design/insect-lair.md) it is a cave, whatever stands on the ground above.
    const Roof roof = map.hasDeepLevel() && map.lair().under(px, py, z) ? Roof::Thick : map.roof(CellPos{cx, cy, 0});
    s.value(In::Roofed) = roof == Roof::Thin ? 1.0f : 0.0f;
    s.value(In::Cave) = roof == Roof::Thick ? 1.0f : 0.0f;
    s.value(In::Height) = std::max(0.0f, z - map.heightAt(px, py));

    float people = 0.0f;
    float peopleX = 0.0f;
    float peopleY = 0.0f;
    for (const ThingView& t : snap.things) {
        if (t.category != ThingCategory::Pawn || t.looks < 0 || t.dead || t.downed || t.asleep) {
            continue;
        }
        const float dx = t.x - x;
        const float dy = t.y - y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d < kScapePeopleM) {
            // Everyone within a stone's throw counts whole, then fewer and fewer.
            const float w = std::min(1.0f, 1.5f * (1.0f - d / kScapePeopleM));
            people += w;
            peopleX += t.x * w;
            peopleY += t.y * w;
        }
    }
    s.value(In::People) = people;
    if (people > 0.0f) {
        SoundscapePoint& p = s.place(SoundscapePlace::Crowd);
        p.there = true;
        p.x = peopleX / people;
        p.y = peopleY / people;
        p.z = map.heightAt(p.x, p.y) + 1.5f;
    }
    return s;
}

SoundscapeRules SoundscapeRules::read(const DefDatabase& defs) {
    SoundscapeRules r;
    const Def* def = defs.find("Rules", "Soundscape");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& value) { value = static_cast<float>(def->number(key, value)); };
    num("bed.drift", r.bedDrift);
    num("bed.driftSeconds", r.bedDriftSeconds);
    r.bedTakeMin = static_cast<float>(def->numberAt("bed.take", 0, r.bedTakeMin));
    r.bedTakeMax = std::max(r.bedTakeMin, static_cast<float>(def->numberAt("bed.take", 1, r.bedTakeMax)));
    num("bed.hush", r.bedHush);
    num("takeFade", r.takeFade);
    num("settle", r.settle);
    num("muffleRoof", r.muffleRoof);
    num("muffleCave", r.muffleCave);
    num("hushHold", r.hushHold);
    num("hushReturn", r.hushReturn);
    num("dripSeconds", r.dripSeconds);
    r.takeFade = std::max(0.1f, r.takeFade);
    r.settle = std::max(0.05f, r.settle);
    r.hushReturn = std::max(0.1f, r.hushReturn);
    r.dripSeconds = std::max(1.0f, r.dripSeconds);
    for (size_t i = 0; i < def->count("layers"); ++i) {
        r.layers.push_back(scapeReadRule(*def, "layers." + std::to_string(i)));
    }
    for (size_t i = 0; i < def->count("calls"); ++i) {
        r.calls.push_back(scapeReadRule(*def, "calls." + std::to_string(i)));
    }
    return r;
}

float SoundscapeRules::strength(const SoundscapeRule& rule, const SoundscapeState& at) {
    if (!rule.biomes.empty() && std::find(rule.biomes.begin(), rule.biomes.end(), at.biome) == rule.biomes.end()) {
        return 0.0f;
    }
    if (rule.place != SoundscapePlace::Around && !at.places[static_cast<size_t>(rule.place)].there) {
        return 0.0f;
    }
    float g = rule.gain * scapeHours(rule.hours, at.hour);
    for (const SoundscapeFactor& f : rule.by) {
        g *= scapeEase(f.from, f.to, at.value(f.of));
    }
    return g;
}

Soundscape::Soundscape(SoundscapeRules rules, ClipCount clips, uint64_t seed)
    : rules_(std::move(rules)), clips_(std::move(clips)), rng_(seed, 0x50D5CA9EULL) {
    for (size_t i = 0; i < rules_.layers.size(); ++i) {
        layers_.push_back(makeLayer());
    }
    for (size_t i = 0; i < rules_.calls.size(); ++i) {
        nextCall_.push_back(rng_.unit());  // not all at once when the game starts
        lastCall_.push_back(-1);
    }
}

Soundscape::Layer Soundscape::makeLayer() {
    Layer l;
    l.phaseA = rng_.range(0.0f, 2.0f * kScapePi);
    l.phaseB = rng_.range(0.0f, 2.0f * kScapePi);
    return l;
}

int Soundscape::pickClip(const std::string& cue, int last) {
    const int n = clips_ ? clips_(cue) : 0;
    if (n <= 0) {
        return -1;
    }
    if (n == 1 || last < 0 || last >= n) {
        return static_cast<int>(rng_.below(static_cast<uint32_t>(n)));
    }
    // Any but the one just heard.
    return (last + 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(n - 1)))) % n;
}

void Soundscape::disturb(float loudness) {
    const float l = scapeClamp01(loudness);
    if (l >= hush_) {
        hush_ = l;
        hushHeld_ = rules_.hushHold * l;
    }
}

void Soundscape::runLayer(Layer& layer, const std::string& cue, float target, float hush, float drift, float driftSeconds,
                          float takeMin, float takeMax, bool placed, const SoundscapePoint& where, float muffle,
                          float seconds) {
    constexpr float kSilent = 0.004f;
    layer.level += (target - layer.level) * (1.0f - std::exp(-seconds / rules_.settle));
    if (target <= 0.0f && layer.level < kSilent) {
        layer.level = 0.0f;
        layer.takes.clear();
        return;
    }
    if (layer.takes.empty() && target < kSilent) {
        return;
    }
    if (placed && where.there) {
        if (!layer.where.there || layer.takes.empty()) {
            layer.where = where;
        } else {
            // The nearest bank slides along as you walk; it never jumps across the river.
            const float k = 1.0f - std::exp(-seconds / 0.6f);
            layer.where.x += (where.x - layer.where.x) * k;
            layer.where.y += (where.y - layer.where.y) * k;
            layer.where.z += (where.z - layer.where.z) * k;
        }
    }
    layer.clock += seconds;
    for (Take& t : layer.takes) {
        t.age += seconds;
        if (t.leaving >= 0.0f) {
            t.leaving += seconds;
        }
    }
    layer.takes.erase(std::remove_if(layer.takes.begin(), layer.takes.end(),
                                     [&](const Take& t) { return t.leaving >= rules_.takeFade; }),
                      layer.takes.end());
    layer.takeLeft -= seconds;
    if (layer.takes.empty() || layer.takeLeft <= 0.0f) {
        const int clip = pickClip(cue, layer.lastClip);
        if (clip < 0) {
            layer.takes.clear();
            return;
        }
        const bool first = layer.takes.empty();
        for (Take& t : layer.takes) {
            t.leaving = t.leaving < 0.0f ? 0.0f : t.leaving;
        }
        Take t;
        t.id = nextId_++;
        t.clip = static_cast<uint32_t>(clip);
        t.start = rng_.unit();
        t.age = first ? rules_.takeFade : 0.0f;  // the level itself fades the first one in
        layer.takes.push_back(t);
        layer.lastClip = clip;
        layer.takeLeft = rules_.takeFade + rng_.range(takeMin, takeMax);
    }
    // Two slow waves whose lengths never line up: no pattern to hear.
    const float w = 2.0f * kScapePi / driftSeconds;
    const float c = static_cast<float>(std::fmod(layer.clock, 100000.0));
    const float wave = 0.6f * std::sin(c * w + layer.phaseA) + 0.4f * std::sin(c * w * 0.3819f + layer.phaseB);
    const float swell = 1.0f - drift * (0.5f - 0.5f * wave);
    const float level = layer.level * swell * (1.0f - hush_ * hush);
    for (const Take& t : layer.takes) {
        const float in = scapeClamp01(t.age / rules_.takeFade);
        const float out = t.leaving < 0.0f ? 1.0f : 1.0f - scapeClamp01(t.leaving / rules_.takeFade);
        SoundscapeVoice v;
        v.id = t.id;
        v.cue = cue;
        v.clip = t.clip;
        v.start = t.start;
        // Equal power: two recordings of the same thing keep the same loudness while they cross.
        v.gain = level * std::sin(in * kScapePi * 0.5f) * std::sin(out * kScapePi * 0.5f);
        v.placed = placed;
        v.muffle = placed ? 0.0f : muffle;
        v.x = layer.where.x;
        v.y = layer.where.y;
        v.z = layer.where.z;
        voices_.push_back(std::move(v));
    }
}

void Soundscape::update(float seconds, const SoundscapeState& state, bool insects) {
    using In = SoundscapeInput;
    voices_.clear();
    calls_.clear();
    seconds = std::min(std::max(seconds, 0.0f), 1.0f);

    if (hushHeld_ > 0.0f) {
        hushHeld_ -= seconds;
    } else {
        hush_ = std::max(0.0f, hush_ - seconds / rules_.hushReturn);
    }
    SoundscapeState at = state;
    if (at.value(In::Rain) > 0.05f) {
        drip_ = 1.0f;
    } else {
        drip_ = std::max(0.0f, drip_ - seconds / rules_.dripSeconds);
    }
    at.value(In::AfterRain) = at.value(In::Rain) > 0.05f ? 0.0f : drip_;

    const float wantMuffle = at.value(In::Cave) > 0.5f ? rules_.muffleCave : at.value(In::Roofed) > 0.5f ? rules_.muffleRoof : 0.0f;
    muffle_ = muffle_ < 0.0f ? wantMuffle : muffle_ + (wantMuffle - muffle_) * (1.0f - std::exp(-seconds / 0.25f));

    // The bed: the one wanted now, and any others on their way out. The ears are inside with the indoor and cave beds.
    const SoundscapePoint nowhere;
    if (!at.bed.empty() && std::none_of(beds_.begin(), beds_.end(), [&](const BedLayer& b) { return b.cue == at.bed; })) {
        beds_.push_back(BedLayer{at.bed, makeLayer()});
    }
    for (BedLayer& b : beds_) {
        runLayer(b.layer, b.cue, b.cue == at.bed ? 1.0f : 0.0f, rules_.bedHush, rules_.bedDrift, rules_.bedDriftSeconds,
                 rules_.bedTakeMin, rules_.bedTakeMax, false, nowhere, 0.0f, seconds);
    }
    beds_.erase(std::remove_if(beds_.begin(), beds_.end(),
                               [&](const BedLayer& b) { return b.cue != at.bed && b.layer.level <= 0.0f; }),
                beds_.end());

    for (size_t i = 0; i < rules_.layers.size(); ++i) {
        const SoundscapeRule& r = rules_.layers[i];
        const float target = r.insects && !insects ? 0.0f : SoundscapeRules::strength(r, at);
        const bool placed = r.place != SoundscapePlace::Around;
        // What sounds inside (a cave's drips) is not muffled by the roof over it.
        const bool inside = std::any_of(r.by.begin(), r.by.end(), [](const SoundscapeFactor& f) {
            return (f.of == In::Cave || f.of == In::Roofed) && f.to > f.from;
        });
        runLayer(layers_[i], r.cue, target, r.hush, r.drift, r.driftSeconds, r.takeMin, r.takeMax, placed,
                 at.places[static_cast<size_t>(r.place)], inside ? 0.0f : muffle_, seconds);
    }

    for (size_t i = 0; i < rules_.calls.size(); ++i) {
        const SoundscapeRule& r = rules_.calls[i];
        const float g = r.insects && !insects ? 0.0f : SoundscapeRules::strength(r, at) * (1.0f - hush_ * r.hush);
        if (g <= 0.02f || r.gain <= 0.0f) {
            continue;
        }
        // The wait is counted in shares of a full wait, and runs slower where the rule is weaker.
        nextCall_[i] -= seconds * std::min(1.0f, g / r.gain) / std::max(0.1f, r.everyMax);
        if (nextCall_[i] > 0.0f) {
            continue;
        }
        nextCall_[i] = rng_.range(r.everyMin / std::max(0.1f, r.everyMax), 1.0f);
        const int clip = pickClip(r.cue, lastCall_[i]);
        if (clip < 0) {
            continue;
        }
        lastCall_[i] = clip;
        const SoundscapePoint& from = r.place == SoundscapePlace::Around ? at.ears : at.places[static_cast<size_t>(r.place)];
        const float angle = rng_.range(0.0f, 2.0f * kScapePi);
        const float d = rng_.range(r.nearM, r.farM);
        SoundscapeCall call;
        call.cue = r.cue;
        call.clip = static_cast<uint32_t>(clip);
        call.gain = r.gain * rng_.range(0.6f, 1.0f);
        call.x = from.x + std::cos(angle) * d;
        call.y = from.y + std::sin(angle) * d;
        call.z = from.z + (r.place == SoundscapePlace::Around ? -at.value(In::Height) : 0.0f) + r.upM;
        calls_.push_back(std::move(call));
    }
}

}  // namespace colony
