#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Soundscape.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

namespace {

using ScapeIn = SoundscapeInput;

std::shared_ptr<const DefDatabase> scapeTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) MESSAGE(e);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

int scapeTestThreeClips(const std::string&) { return 3; }

// A dense rainforest on a warm, still, dry day.
SoundscapeState scapeTestForest(float hour) {
    SoundscapeState s;
    s.biome = "TropicalRainforest";
    s.hour = hour;
    s.bed = hour >= 6.0f && hour < 20.0f ? "Amb_Tropical_Day" : "Amb_Tropical_Night";
    s.value(ScapeIn::Canopy) = 1.0f;
    s.value(ScapeIn::Leaves) = 1.0f;
    s.value(ScapeIn::Wind) = 0.3f;
    s.value(ScapeIn::Temperature) = 28.0f;
    s.value(ScapeIn::Height) = 1.7f;
    s.ears = SoundscapePoint{true, 100.0f, 100.0f, 16.7f};
    return s;
}

// The loudest gain of each cue after the soundscape has settled in a place.
std::map<std::string, float> scapeTestSettled(Soundscape& scape, const SoundscapeState& at, bool insects = true, float seconds = 40.0f) {
    std::map<std::string, float> heard;
    for (float t = 0.0f; t < seconds; t += 0.1f) {
        scape.update(0.1f, at, insects);
        if (t > seconds * 0.5f) {
            for (const SoundscapeVoice& v : scape.voices()) heard[v.cue] = std::max(heard[v.cue], v.gain);
        }
    }
    return heard;
}

}  // namespace

TEST_CASE("soundscape: every rule names a real cue and real biomes, layers loop and calls do not") {
    const auto db = scapeTestDefs();
    const SoundscapeRules rules = SoundscapeRules::read(*db);
    CHECK(rules.layers.size() >= 10);
    CHECK(rules.calls.size() >= 5);
    const Def* def = db->find("Rules", "Soundscape");
    if (def == nullptr) { CHECK(false); return; }
    const auto look = [&](const std::vector<SoundscapeRule>& list, const char* key, bool loop) {
        std::set<std::string> ids;
        for (size_t i = 0; i < list.size(); ++i) {
            const SoundscapeRule& r = list[i];
            CHECK_MESSAGE(ids.insert(r.id).second, r.id);
            const Def* cue = db->find("SoundCues", r.cue);
            CHECK_MESSAGE(cue != nullptr, r.id << " -> " << r.cue);
            if (cue != nullptr) {
                CHECK_MESSAGE(cue->flag("loop") == loop, r.cue);
                // What has a place needs a range to fade over; what is all round has none.
                const bool placed = !loop || r.place != SoundscapePlace::Around;
                CHECK_MESSAGE((cue->number("range") > 0.0) == placed, r.cue);
                if (!loop) CHECK_MESSAGE(cue->number("range") > static_cast<double>(r.farM), r.cue);
            }
            for (const std::string& b : r.biomes) CHECK_MESSAGE(db->find("Biomes", b) != nullptr, b);
            // A misspelt input would be dropped in silence.
            CHECK_MESSAGE(r.by.size() == def->count((std::string(key) + "." + std::to_string(i) + ".by").c_str()), r.id);
        }
    };
    look(rules.layers, "layers", true);
    look(rules.calls, "calls", false);
}

TEST_CASE("soundscape: the place, the hour and the weather choose what is heard") {
    const SoundscapeRules rules = SoundscapeRules::read(*scapeTestDefs());
    const auto heardIn = [&](const SoundscapeState& at, bool insects = true) {
        Soundscape scape(rules, scapeTestThreeClips, 5);
        return scapeTestSettled(scape, at, insects);
    };
    const auto noon = heardIn(scapeTestForest(12.5f));
    CHECK(noon.count("Amb_Tropical_Day") == 1);
    CHECK(noon.count("Amb_Cicadas") == 1);
    CHECK(noon.count("Amb_NightInsects") == 0);
    CHECK(noon.count("Amb_River") == 0);
    CHECK(noon.count("Amb_RainLeaves") == 0);

    const auto night = heardIn(scapeTestForest(23.0f));
    CHECK(night.count("Amb_NightInsects") == 1);
    CHECK(night.count("Amb_Cicadas") == 0);

    // sneed's Insect sounds setting silences them all.
    CHECK(heardIn(scapeTestForest(12.5f), false).count("Amb_Cicadas") == 0);
    CHECK(heardIn(scapeTestForest(23.0f), false).count("Amb_NightInsects") == 0);

    SoundscapeState rain = scapeTestForest(12.5f);
    rain.value(ScapeIn::Rain) = 1.0f;
    const auto wet = heardIn(rain);
    CHECK(wet.count("Amb_RainLeaves") == 1);
    CHECK(wet.count("Amb_RainRoof") == 0);
    CHECK(wet.count("Amb_Cicadas") == 0);
    rain.value(ScapeIn::Roofed) = 1.0f;
    CHECK(heardIn(rain).count("Amb_RainRoof") == 1);

    SoundscapeState bank = scapeTestForest(12.5f);
    bank.value(ScapeIn::River) = 1.0f;
    CHECK(heardIn(bank).count("Amb_River") == 0);  // no place to hear it from
    bank.place(SoundscapePlace::River) = SoundscapePoint{true, 110.0f, 100.0f, 13.7f};
    CHECK(heardIn(bank).count("Amb_River") == 1);

    // The desert has no cicadas of the jungle.
    SoundscapeState desert = scapeTestForest(12.5f);
    desert.biome = "Desert";
    CHECK(heardIn(desert).count("Amb_Cicadas") == 0);
}

TEST_CASE("soundscape: takes cross over without a jump and never settle into a pattern") {
    Soundscape scape(SoundscapeRules::read(*scapeTestDefs()), scapeTestThreeClips, 9);
    const SoundscapeState at = scapeTestForest(12.5f);
    std::map<uint64_t, float> last;
    std::set<uint32_t> clips;
    std::vector<double> starts;
    std::set<uint64_t> takes;
    float jump = 0.0f;
    float quietest = 1.0f;
    size_t most = 0;
    for (int i = 0; i < 20 * 60 * 20; ++i) {  // 20 minutes
        scape.update(0.05f, at);
        std::map<uint64_t, float> now;
        float power = 0.0f;
        most = std::max(most, scape.voices().size());
        for (const SoundscapeVoice& v : scape.voices()) {
            now[v.id] = v.gain;
            const auto was = last.find(v.id);
            jump = std::max(jump, std::abs(v.gain - (was == last.end() ? 0.0f : was->second)));
            if (v.cue == "Amb_Tropical_Day") {
                power += v.gain * v.gain;
                clips.insert(v.clip);
                if (takes.insert(v.id).second) starts.push_back(i * 0.05);
            }
        }
        for (const auto& [id, gain] : last) {
            if (now.find(id) == now.end()) jump = std::max(jump, gain);
        }
        if (i > 400) quietest = std::min(quietest, std::sqrt(power));
        last = std::move(now);
    }
    CHECK(jump < 0.03f);                 // no click, no step
    CHECK(quietest > 0.7f);              // the bed never drops out while takes cross
    CHECK(clips.size() == 3);
    CHECK(most <= 14);                   // of the 48 voices there are
    CHECK(starts.size() > 15);
    // Not on a beat: the times between takes differ.
    double shortest = 1.0e9;
    double longest = 0.0;
    for (size_t i = 1; i < starts.size(); ++i) {
        shortest = std::min(shortest, starts[i] - starts[i - 1]);
        longest = std::max(longest, starts[i] - starts[i - 1]);
    }
    CHECK(longest - shortest > 15.0);
}

TEST_CASE("soundscape: a gunshot silences the creatures, not the river, and they come back") {
    Soundscape scape(SoundscapeRules::read(*scapeTestDefs()), scapeTestThreeClips, 3);
    SoundscapeState at = scapeTestForest(12.5f);
    at.value(ScapeIn::River) = 1.0f;
    at.place(SoundscapePlace::River) = SoundscapePoint{true, 110.0f, 100.0f, 13.7f};
    const auto before = scapeTestSettled(scape, at);
    CHECK(before.at("Amb_Cicadas") > 0.2f);
    scape.disturb(1.0f);
    scape.update(0.05f, at);
    for (const SoundscapeVoice& v : scape.voices()) {
        if (v.cue == "Amb_Cicadas") CHECK(v.gain < 0.001f);
        if (v.cue == "Amb_River") CHECK(v.gain > 0.3f);
    }
    for (int i = 0; i < 20 * 5; ++i) scape.update(0.05f, at);
    CHECK(scape.hushed() == doctest::Approx(1.0f));  // still holding its breath after 5 s
    for (int i = 0; i < 20 * 60; ++i) scape.update(0.05f, at);
    CHECK(scape.hushed() == 0.0f);
    CHECK(scapeTestSettled(scape, at).at("Amb_Cicadas") > 0.2f);
    // A far shot is only a pause, and doesn't cut a deeper silence short.
    scape.disturb(1.0f);
    scape.disturb(0.2f);
    CHECK(scape.hushed() == 1.0f);
}

TEST_CASE("soundscape: calls keep their distance and their pace; leaves drip only after rain") {
    Soundscape scape(SoundscapeRules::read(*scapeTestDefs()), scapeTestThreeClips, 11);
    SoundscapeState at = scapeTestForest(22.0f);
    const auto count = [&](float minutes) {
        std::map<std::string, int> n;
        for (int i = 0; i < static_cast<int>(minutes * 600.0f); ++i) {
            scape.update(0.1f, at);
            for (const SoundscapeCall& c : scape.calls()) {
                ++n[c.cue];
                const float d = std::hypot(c.x - at.ears.x, c.y - at.ears.y);
                if (c.cue == "Amb_Gecko") CHECK((d > 5.9f && d < 25.1f));
                CHECK((c.gain > 0.0f && c.gain <= 1.0f));
            }
        }
        return n;
    };
    auto dry = count(30.0f);
    CHECK(dry["Amb_LeafDrip"] == 0);
    CHECK((dry["Amb_Gecko"] >= 5 && dry["Amb_Gecko"] <= 36));  // every 50 to 220 s
    CHECK(dry["Amb_FrogCall"] == 0);                             // no swamp here
    at.value(ScapeIn::Rain) = 1.0f;
    CHECK(count(1.0f)["Amb_LeafDrip"] == 0);  // lost in the rain itself
    at.value(ScapeIn::Rain) = 0.0f;
    CHECK(count(1.0f)["Amb_LeafDrip"] > 8);
    count(5.0f);
    CHECK(count(2.0f)["Amb_LeafDrip"] == 0);  // dried off
}

TEST_CASE("soundscape: a cue without recordings is left out, and the same seed gives the same sound") {
    const SoundscapeRules rules = SoundscapeRules::read(*scapeTestDefs());
    Soundscape none(rules, [](const std::string&) { return 0; }, 1);
    CHECK(scapeTestSettled(none, scapeTestForest(22.0f)).empty());
    Soundscape a(rules, scapeTestThreeClips, 77);
    Soundscape b(rules, scapeTestThreeClips, 77);
    bool same = true;
    for (int i = 0; i < 2000; ++i) {
        a.update(0.1f, scapeTestForest(12.0f));
        b.update(0.1f, scapeTestForest(12.0f));
        same &= a.voices().size() == b.voices().size() && a.calls().size() == b.calls().size();
        for (size_t v = 0; same && v < a.voices().size(); ++v) {
            same = a.voices()[v].id == b.voices()[v].id && a.voices()[v].gain == b.voices()[v].gain && a.voices()[v].start == b.voices()[v].start;
        }
    }
    CHECK(same);
}

TEST_CASE("soundscape: reading a place finds its trees and its river, and changes nothing in the sim") {
    SimSettings settings;
    settings.seed = 3;
    settings.mapSize = 128;
    settings.flatMap = true;
    Sim sim(settings, scapeTestDefs());
    for (CellPos c{0, 0, 0}; c.y < 128; ++c.y) {
        for (c.x = 0; c.x < 128; ++c.x) {
            if (sim.plants().has(c)) sim.plants().remove(c);
        }
        c.x = 0;
    }
    Map& ground = const_cast<Map&>(sim.map());
    const DefId tree = scapeTestDefs()->idOf("Things", "Plant_TreeTeak");
    for (int y = 0; y < 128; y += 3) {
        for (int x = 0; x < 50; x += 3) sim.plants().place(CellPos{x, y, 0}, tree, 1.0f);
    }
    for (int y = 0; y < 128; ++y) {
        for (int x = 100; x < 108; ++x) {
            ground.setTerrain(CellPos{x, y, 0}, Terrain::Water);
            ground.setFlow(CellPos{x, y, 0}, 0.0f, 1.0f);
        }
    }
    Snapshot snap;
    sim.writeSnapshot(snap);
    const uint64_t hash = sim.stateHash();
    const SoundscapeState wood = sampleSoundscape(sim, snap, 20.5f, 64.5f, 1.7f);
    const SoundscapeState bank = sampleSoundscape(sim, snap, 98.5f, 64.5f, 1.7f);
    CHECK(sim.stateHash() == hash);
    CHECK(wood.value(ScapeIn::Canopy) > 0.8f);
    CHECK(bank.value(ScapeIn::Canopy) < 0.05f);
    CHECK(bank.value(ScapeIn::River) > 0.5f);
    CHECK(bank.value(ScapeIn::River) > 4.0f * wood.value(ScapeIn::River));
    const SoundscapePoint river = bank.places[static_cast<size_t>(SoundscapePlace::River)];
    CHECK(river.there);
    CHECK((river.x > 99.5f && river.x < 104.0f));  // at the near bank
    CHECK(river.y == doctest::Approx(64.5f).epsilon(0.05));
    CHECK(bank.value(ScapeIn::StillWater) == 0.0f);
    // Off the map's edge it reads the edge, and never fails.
    CHECK(sampleSoundscape(sim, snap, -40.0f, 500.0f, 90.0f).value(ScapeIn::Height) > 50.0f);
}
