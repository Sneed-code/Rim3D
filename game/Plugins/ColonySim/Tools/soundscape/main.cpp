// Checks the living soundscape without Unreal (docs/design/soundscape.md): reads real places on a generated rainforest map,
// prints what the rules play there, and mixes a walk through them into a stereo WAV with the game's own recordings.
//
//   soundscape [--seed 42] [--biome TropicalRainforest] [--size 512] [--stats]   what the inputs read over the whole map
//   soundscape --wav out.wav [--sounds game/Content/Rim3D/Sounds/cues]           the walk, mixed as USoundSubsystem mixes it
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Soundscape.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

constexpr int kRate = 32000;
constexpr float kPi = 3.14159265f;

struct Clip {
    std::vector<float> samples;  // mono, at kRate
};

uint32_t le(const std::vector<char>& b, size_t at, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) {
        v |= static_cast<uint32_t>(static_cast<unsigned char>(b[at + static_cast<size_t>(i)])) << (8 * i);
    }
    return v;
}

bool loadWav(const std::filesystem::path& path, Clip& out) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) != 0) {
        return false;
    }
    uint32_t channels = 0;
    uint32_t rate = 0;
    for (size_t at = 12; at + 8 <= b.size();) {
        const size_t size = le(b, at + 4, 4);
        if (std::memcmp(&b[at], "fmt ", 4) == 0) {
            channels = le(b, at + 10, 2);
            rate = le(b, at + 12, 4);
        } else if (std::memcmp(&b[at], "data", 4) == 0 && channels > 0 && rate > 0) {
            const size_t frames = std::min(size, b.size() - at - 8) / (2 * channels);
            std::vector<float> mono(frames);
            for (size_t f = 0; f < frames; ++f) {
                float sum = 0.0f;
                for (uint32_t c = 0; c < channels; ++c) {
                    sum += static_cast<float>(static_cast<int16_t>(le(b, at + 8 + (f * channels + c) * 2, 2)));
                }
                mono[f] = sum / (32768.0f * static_cast<float>(channels));
            }
            const double step = static_cast<double>(rate) / kRate;
            for (double p = 0.0; p + 1.0 < static_cast<double>(frames); p += step) {
                const size_t i = static_cast<size_t>(p);
                const float t = static_cast<float>(p - static_cast<double>(i));
                out.samples.push_back(mono[i] * (1.0f - t) + mono[i + 1] * t);
            }
            return !out.samples.empty();
        }
        at += 8 + size + (size & 1);
    }
    return false;
}

struct CueSound {
    std::vector<Clip> clips;
    float volume = 0.5f;
    float range = 0.0f;
    float nearM = 2.0f;
};

// USoundSubsystem::DistanceGain: -6 dB for each doubling past `near`, eased out over the last 30% of the range.
float distanceGain(const CueSound& cue, float d) {
    if (d >= cue.range) {
        return 0.0f;
    }
    const float fall = d <= cue.nearM ? 1.0f : cue.nearM / d;
    const float edge = std::min(1.0f, (cue.range - d) / (0.3f * cue.range));
    return fall * edge * edge * (3.0f - 2.0f * edge);
}

struct Scene {
    std::string name;
    SoundscapeState at;
    float seconds = 20.0f;
    bool shot = false;  // a gunshot at its start
};

}  // namespace

int main(int argc, char** argv) {
    uint64_t seed = 42;
    int size = 512;
    std::string biome = "TropicalRainforest";
    std::string data = COLONY_DATA_DIR;
    std::string sounds = std::string(COLONY_DATA_DIR) + "/../game/Content/Rim3D/Sounds/cues";
    std::string wav;
    bool stats = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--seed" && more) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--size" && more) size = std::atoi(argv[++i]);
        else if (a == "--biome" && more) biome = argv[++i];
        else if (a == "--data" && more) data = argv[++i];
        else if (a == "--sounds" && more) sounds = argv[++i];
        else if (a == "--wav" && more) wav = argv[++i];
        else if (a == "--stats") stats = true;
        else {
            std::printf("unknown argument %s\n", a.c_str());
            return 2;
        }
    }
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    if (!DefDatabase::loadDirectory(data, *db, errors)) {
        for (const std::string& e : errors) std::printf("%s\n", e.c_str());
        return 1;
    }
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 32;
    settings.world.enabled = true;
    {
        // A small map first, only to look the world over for a tile of the biome.
        Sim look(settings, db);
        const World* world = look.world();
        for (int t = 0; world != nullptr && t < world->tileCount() && settings.world.startTile < 0; ++t) {
            const WorldTile& tile = world->tile(t);
            if (!tile.water && tile.settlement == kNoSettlement && world->biomeName(tile) == biome) {
                settings.world.startTile = t;
            }
        }
    }
    if (settings.world.startTile < 0) {
        std::printf("no %s tile on the world of seed %llu\n", biome.c_str(), static_cast<unsigned long long>(seed));
        return 1;
    }
    settings.mapSize = size;
    Sim sim(settings, db);
    sim.stepMany(2);
    Snapshot snap;
    sim.writeSnapshot(snap);
    std::printf("%s, tile %d, %d m\n", sim.biome().c_str(), settings.world.startTile, size);

    // The whole map, every 16 m, from a person's ears.
    std::vector<SoundscapeState> all;
    for (int y = 8; y < size; y += 16) {
        for (int x = 8; x < size; x += 16) {
            const float fx = static_cast<float>(x) + 0.5f;
            const float fy = static_cast<float>(y) + 0.5f;
            all.push_back(sampleSoundscape(sim, snap, fx, fy, sim.map().heightAt(fx, fy) + 1.7f));
        }
    }
    if (stats) {
        std::printf("%-12s %6s %6s %6s %6s %6s\n", "input", "10%", "50%", "75%", "90%", "max");
        for (size_t i = 0; i < kSoundscapeInputs; ++i) {
            std::vector<float> v;
            for (const SoundscapeState& s : all) v.push_back(s.values[i]);
            std::sort(v.begin(), v.end());
            const auto at = [&](double p) { return static_cast<double>(v[static_cast<size_t>(p * static_cast<double>(v.size() - 1))]); };
            std::printf("%-12s %6.2f %6.2f %6.2f %6.2f %6.2f\n", soundscapeInputName(static_cast<SoundscapeInput>(i)), at(0.1), at(0.5),
                        at(0.75), at(0.9), at(1.0));
        }
    }

    // The walk: the place on the map that has the most of each thing, at a telling hour and in telling weather.
    const auto most = [&](SoundscapeInput in, SoundscapeInput without) {
        const SoundscapeState* best = &all.front();
        float score = -1.0e9f;
        for (const SoundscapeState& s : all) {
            const float v = s.value(in) - s.value(without);
            if (s.value(SoundscapeInput::Cave) < 0.5f && v > score) {
                score = v;
                best = &s;
            }
        }
        return *best;
    };
    using In = SoundscapeInput;
    const SoundscapeState forest = most(In::Canopy, In::River);
    const SoundscapeState river = most(In::River, In::Rain);
    const SoundscapeState marsh = most(In::Marsh, In::River);
    std::vector<Scene> scenes;
    const Def* biomeDef = db->find("Biomes", sim.biome());
    const auto scene = [&](const char* name, SoundscapeState s, float hour, float rain, float wind, float seconds) -> Scene& {
        s.hour = hour;
        s.value(In::Rain) = rain;
        s.value(In::Wind) = wind;
        s.value(In::Temperature) = 27.0f;
        const char* slot = s.value(In::Roofed) > 0.5f ? "visual.sound.indoor" : s.value(In::Cave) > 0.5f ? "visual.sound.cave"
                         : hour >= 6.0f && hour < 20.0f ? "visual.sound.day" : "visual.sound.night";
        s.bed = biomeDef != nullptr ? biomeDef->text(slot) : std::string();
        Scene one;
        one.name = name;
        one.at = s;
        one.seconds = seconds;
        scenes.push_back(one);
        return scenes.back();
    };
    scene("forest, noon", forest, 12.5f, 0.0f, 0.6f, 25.0f);
    scene("a gunshot, and the jungle falls silent", forest, 12.5f, 0.0f, 0.6f, 14.0f).shot = true;
    scene("river bank", river, 15.0f, 0.0f, 0.8f, 22.0f);
    scene("storm wind in the trees, rain coming", forest, 16.0f, 0.15f, 1.9f, 16.0f);
    scene("heavy rain on leaves", forest, 16.3f, 1.0f, 1.7f, 20.0f);
    SoundscapeState hut = forest;
    hut.value(In::Roofed) = 1.0f;
    scene("the same rain from under a roof", hut, 16.5f, 1.0f, 1.5f, 18.0f);
    scene("after the rain, leaves dripping", forest, 17.0f, 0.0f, 0.5f, 18.0f);
    scene("swamp at night", marsh, 22.0f, 0.0f, 0.4f, 28.0f);
    scene("forest, deep night", forest, 1.0f, 0.0f, 0.4f, 25.0f);
    SoundscapeState cave = forest;
    cave.value(In::Cave) = 1.0f;
    scene("a cave", cave, 1.0f, 0.0f, 0.4f, 18.0f);
    SoundscapeState market = river;
    market.value(In::River) = 0.0f;
    market.value(In::People) = 40.0f;
    market.value(In::Canopy) = 0.1f;
    market.place(SoundscapePlace::Crowd) = SoundscapePoint{true, market.ears.x + 8.0f, market.ears.y, market.ears.z};
    scene("a crowded town square", market, 11.0f, 0.0f, 0.6f, 20.0f);

    std::map<std::string, CueSound> cues;
    for (DefId id : db->idsOfKind("SoundCues")) {
        const Def& def = db->get(id);
        const std::filesystem::path folder = std::filesystem::path(sounds) / def.defName();
        CueSound cue;
        cue.volume = static_cast<float>(def.number("volume", 0.5));
        cue.range = static_cast<float>(def.number("range", 30.0));
        cue.nearM = static_cast<float>(def.number("near", std::min(10.0f, std::max(1.0f, cue.range / 15.0f))));
        if (def.defName().rfind("Amb_", 0) == 0 || def.defName() == "Weather_Rain") {
            std::vector<std::filesystem::path> files;
            std::error_code gone;
            for (const auto& f : std::filesystem::directory_iterator(folder, gone)) {
                if (f.path().extension() == ".wav") files.push_back(f.path());
            }
            std::sort(files.begin(), files.end());
            for (const auto& f : files) {
                Clip clip;
                if (loadWav(f, clip)) cue.clips.push_back(std::move(clip));
            }
        }
        cues[def.defName()] = std::move(cue);
    }
    // Without the sound files (a report only) every cue counts as having one recording.
    const bool mix = !wav.empty();
    Soundscape scape(SoundscapeRules::read(*db), [&](const std::string& cue) {
        const auto it = cues.find(cue);
        return it == cues.end() ? 0 : mix ? static_cast<int>(it->second.clips.size()) : 1;
    }, seed);

    const float tick = 0.05f;
    const size_t block = static_cast<size_t>(tick * kRate);
    size_t frames = 0;
    for (Scene& s : scenes) {
        frames += static_cast<size_t>(std::lround(s.seconds / tick)) * block;
    }
    std::vector<float> left(frames, 0.0f);
    std::vector<float> right(frames, 0.0f);
    size_t now = 0;
    std::map<uint64_t, double> cursors;
    std::map<uint64_t, float> gains;
    std::map<uint64_t, float> lowpass;
    for (const Scene& s : scenes) {
        std::printf("%6.1f s  %s\n", static_cast<double>(now) / kRate, s.name.c_str());
        if (s.shot) scape.disturb(1.0f);
        std::map<std::string, float> heard;
        std::map<std::string, int> called;
        const long ticks = std::lround(s.seconds / tick);
        for (long t = 0; t < ticks; ++t) {
            scape.update(tick, s.at, true);
            const size_t from = now;
            for (const SoundscapeVoice& v : scape.voices()) {
                const CueSound& cue = cues[v.cue];
                float d = 0.0f;
                float pan = 0.0f;
                if (v.placed) {
                    const float dx = v.x - s.at.ears.x;
                    const float dy = v.y - s.at.ears.y;
                    d = std::sqrt(dx * dx + dy * dy);
                    pan = d > 0.5f ? dx / d : 0.0f;
                }
                const float g = cue.volume * v.gain * std::pow(0.25f, v.muffle) * (v.placed ? distanceGain(cue, d) : 1.0f);
                heard[v.cue] = std::max(heard[v.cue], g);
                if (cue.clips.empty()) continue;
                const std::vector<float>& c = cue.clips[v.clip % cue.clips.size()].samples;
                if (cursors.find(v.id) == cursors.end()) {
                    cursors[v.id] = static_cast<double>(v.start) * static_cast<double>(c.size());
                    gains[v.id] = g;
                }
                size_t p = static_cast<size_t>(cursors[v.id]) % c.size();
                const float was = gains[v.id];
                // One-pole low-pass for the muffling, as the engine's filter does.
                const float a = v.muffle > 0.01f ? 1.0f - std::exp(-2.0f * kPi * 20000.0f / (1.0f + 3.0f * v.muffle) / kRate) : 1.0f;
                float& lowL = lowpass[v.id * 2];
                float& lowR = lowpass[v.id * 2 + 1];
                for (size_t i = 0; i < block; ++i) {
                    const float k = was + (g - was) * static_cast<float>(i) / static_cast<float>(block);
                    lowL += a * (c[p] - lowL);
                    lowR += a * ((v.placed ? c[p] : c[(p + c.size() / 2) % c.size()]) - lowR);
                    left[from + i] += k * lowL * (v.placed ? std::sqrt(0.5f * (1.0f - 0.8f * pan)) : 1.0f);
                    right[from + i] += k * lowR * (v.placed ? std::sqrt(0.5f * (1.0f + 0.8f * pan)) : 1.0f);
                    p = p + 1 == c.size() ? 0 : p + 1;
                }
                cursors[v.id] = static_cast<double>(p);
                gains[v.id] = g;
            }
            for (const SoundscapeCall& call : scape.calls()) {
                ++called[call.cue];
                const CueSound& cue = cues[call.cue];
                if (cue.clips.empty()) continue;
                const float dx = call.x - s.at.ears.x;
                const float dy = call.y - s.at.ears.y;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float g = cue.volume * call.gain * distanceGain(cue, d);
                const float pan = d > 0.5f ? dx / d : 0.0f;
                const std::vector<float>& c = cue.clips[call.clip % cue.clips.size()].samples;
                for (size_t i = 0; i < c.size() && from + i < left.size(); ++i) {
                    left[from + i] += g * c[i] * std::sqrt(0.5f * (1.0f - 0.8f * pan));
                    right[from + i] += g * c[i] * std::sqrt(0.5f * (1.0f + 0.8f * pan));
                }
            }
            now += block;
        }
        for (const auto& [cue, g] : heard) {
            if (g > 0.004f) std::printf("            %-20s %5.1f dB\n", cue.c_str(), static_cast<double>(20.0f * std::log10(g)));
        }
        for (const auto& [cue, n] : called) std::printf("            %-20s %d calls\n", cue.c_str(), n);
    }
    if (!mix) {
        return 0;
    }
    // Louder than the game plays it by a fixed amount, so the levels between the scenes stay true.
    float peak = 0.001f;
    for (size_t i = 0; i < frames; ++i) {
        peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
    }
    const float up = std::min(4.0f, 0.89f / peak);
    std::printf("peak %.1f dB, written %.1f dB louder\n", static_cast<double>(20.0f * std::log10(peak)), static_cast<double>(20.0f * std::log10(up)));
    std::ofstream out(wav, std::ios::binary);
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) out.put(static_cast<char>((v >> (8 * i)) & 0xFF));
    };
    const uint32_t bytes = static_cast<uint32_t>(frames * 4);
    out.write("RIFF", 4);
    put(36 + bytes, 4);
    out.write("WAVEfmt ", 8);
    put(16, 4);
    put(1, 2);
    put(2, 2);
    put(kRate, 4);
    put(kRate * 4, 4);
    put(4, 2);
    put(16, 2);
    out.write("data", 4);
    put(bytes, 4);
    for (size_t i = 0; i < frames; ++i) {
        put(static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(left[i] * up * 32767.0f))), 2);
        put(static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(right[i] * up * 32767.0f))), 2);
    }
    return out ? 0 : 1;
}
