#include "ColonySim/BrowHairs.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FaceLooks.h"
#include "ColonySim/LivingFace.h"
#include "ColonySim/RaceFaces.h"
#include "ColonySim/RealFaces.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

// The game's own numbers.
std::shared_ptr<const DefDatabase> faceTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

float faceTestLength(const RealFaceWeights& w) {
    float sum = 0.0f;
    for (float v : w) sum += v * v;
    return std::sqrt(sum);
}

float faceTestApart(const RealFaceWeights& a, const RealFaceWeights& b) {
    RealFaceWeights d = {};
    for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i];
    return faceTestLength(d);
}

}  // namespace

TEST_CASE("Living face: everybody rests a little differently, uneven, never still, never more than a rest") {
    const auto defs = faceTestDefs();
    const LivingFaceRules rules = LivingFaceRules::read(*defs);
    int uneven = 0;
    for (uint32_t person = 1; person <= 200; ++person) {
        LivingFaceInput in;
        in.person = person * 7919u;
        const LivingFace a = livingFace(rules, in);
        in.seconds = 3.0f;
        const LivingFace b = livingFace(rules, in);
        in.seconds = 0.0f;
        const LivingFace again = livingFace(rules, in);
        CHECK(a.blink[0] == again.blink[0]);
        CHECK(a.smile[1] == again.smile[1]);
        CHECK(a.brows[0] == b.brows[0]);  // whose side is stronger stays theirs
        CHECK(std::fabs(a.browInnerUp - b.browInnerUp) + std::fabs(a.browOuterUp[0] - b.browOuterUp[0]) + std::fabs(a.smile[0] - b.smile[0]) > 0.0f);
        for (int s = 0; s < 2; ++s) {
            CHECK(a.blink[s] >= 0.0f);
            CHECK(a.blink[s] < 0.22f);  // awake and rested: the eye is open
            CHECK(a.smile[s] < 0.22f);
            CHECK(a.frown[s] == 0.0f);
            CHECK(a.brows[s] > 0.8f);
            CHECK(a.brows[s] < 1.2f);
        }
        CHECK(a.jawOpen < 0.05f);
        if (std::fabs(a.mouth[0] - a.mouth[1]) > 0.02f) ++uneven;
    }
    CHECK(uneven > 150);
}

TEST_CASE("Living face: tired lids hang, frightened ones don't, a low mood turns the mouth down") {
    const auto defs = faceTestDefs();
    const LivingFaceRules rules = LivingFaceRules::read(*defs);
    LivingFaceInput in;
    in.person = 42;
    in.mood = 60.0f;
    const LivingFace fresh = livingFace(rules, in);
    in.rest = 0.0f;
    const LivingFace tired = livingFace(rules, in);
    CHECK(tired.blink[0] > fresh.blink[0] + 0.05f);
    in.afraid = 1.0f;
    CHECK(livingFace(rules, in).blink[0] == 0.0f);
    in.afraid = 0.0f;
    in.mood = 0.0f;
    const LivingFace sad = livingFace(rules, in);
    CHECK(sad.frown[0] > 0.0f);
    CHECK(sad.smile[0] <= fresh.smile[0]);
}

TEST_CASE("Real faces: a number is always the same face, two are clearly different ones, none is far out") {
    const auto defs = faceTestDefs();
    const RealFaceRules rules = RealFaceRules::read(*defs);
    CHECK(rules.lopsidedWays[9]);
    std::vector<RealFaceWeights> faces;
    float least = 100.0f;
    float sum = 0.0f;
    for (uint32_t seed = 1; seed <= 100; ++seed) {
        faces.push_back(realFace(rules, seed));
        CHECK(faces.back() == realFace(rules, seed));
        CHECK(faceTestLength(faces.back()) <= rules.most + 0.001f);
        float sexed = 0.0f;
        for (size_t i = 0; i < faces.back().size(); ++i) sexed += faces.back()[i] * rules.sexWay[i];
        CHECK(std::fabs(sexed) < 0.001f);  // no roll makes a woman's face a man's
    }
    for (size_t i = 0; i < faces.size(); ++i) {
        for (size_t k = i + 1; k < faces.size(); ++k) {
            const float apart = faceTestApart(faces[i], faces[k]);
            least = std::min(least, apart);
            sum += apart;
        }
    }
    CHECK(least > 1.2f);
    CHECK(sum / 4950.0f > 3.0f);
}

TEST_CASE("Real faces: blending goes from one preset to the other, the strength from the base's face to theirs") {
    const auto defs = faceTestDefs();
    const RealFaceRules rules = RealFaceRules::read(*defs);
    const RealFaceWeights a = realFace(rules, 3);
    const RealFaceWeights b = realFace(rules, 4);
    CHECK(blendFaces(a, b, 0.0f, 1.0f) == a);
    CHECK(faceTestApart(blendFaces(a, b, 1.0f, 1.0f), b) < 0.001f);
    CHECK(faceTestApart(blendFaces(a, b, 0.5f, 1.0f), a) < faceTestApart(a, b));
    CHECK(faceTestLength(blendFaces(a, b, 0.3f, 0.0f)) == 0.0f);
    for (int s = 0; s < 2; ++s) {
        CHECK(rules.presets[s].size() >= 6);
        for (const RealFacePreset& preset : rules.presets[s]) CHECK_FALSE(preset.name.empty());
    }
}

TEST_CASE("Body frames: a number is always the same build, people differ, none is far out") {
    const auto defs = faceTestDefs();
    const RealFaceRules rules = RealFaceRules::read(*defs);
    for (int s = 0; s < 2; ++s) {
        CHECK(rules.frames[s].size() >= 5);
        float low = 1.0f;
        float high = -1.0f;
        for (uint32_t seed = 1; seed <= 100; ++seed) {
            const float hips = bodyFrameSlider(rules, s == 0, seed, "bodyHips");
            CHECK(hips == bodyFrameSlider(rules, s == 0, seed, "bodyHips"));
            CHECK(std::fabs(hips) <= 0.6f);
            CHECK(std::fabs(bodyFrameSlider(rules, s == 0, seed, "legLength")) <= 0.03f);
            low = std::min(low, hips);
            high = std::max(high, hips);
        }
        CHECK(high - low > 0.3f);
        CHECK(bodyFrameSlider(rules, s == 0, 5, "faceJaw") == 0.0f);
    }
}

TEST_CASE("No bare scalp: roots under every hairstyle but those meant to show skin") {
    const auto defs = faceTestDefs();
    CHECK(scalpUnderHair(*defs, "Long") == 1.0f);
    CHECK(scalpUnderHair(*defs, "Bald") == 0.0f);
    CHECK(scalpUnderHair(*defs, "Balding") == 0.0f);
    CHECK(scalpUnderHair(*defs, "Buzz cut") == doctest::Approx(0.5f));
    CHECK(realFaceSlider(*defs, false, "faceJaw") > 0.0f);
    CHECK(realFaceSlider(*defs, true, "faceEarsOut") == 0.0f);
}

TEST_CASE("Face looks: makeup is a person's own, some of the women's and hardly a man's, and never chalk on deep skin") {
    const FaceLookRules rules = FaceLookRules::read(*faceTestDefs());
    CHECK(rules.looks.size() >= 5);
    CHECK(rules.looks[0].name == "None");
    int worn[2] = {0, 0};
    for (uint32_t seed = 0; seed < 2000; ++seed) {
        CHECK(ownMakeup(rules, true, seed) == ownMakeup(rules, true, seed));
        worn[0] += ownMakeup(rules, true, seed) > 0 ? 1 : 0;
        worn[1] += ownMakeup(rules, false, seed) > 0 ? 1 : 0;
    }
    CHECK(worn[0] > 300);
    CHECK(worn[0] < 900);
    CHECK(worn[1] < 160);
    const std::array<float, 3> pale = {0.70f, 0.50f, 0.40f};
    const std::array<float, 3> deep = {0.09f, 0.045f, 0.025f};
    const auto light = [](const std::array<float, 4>& c) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; };
    for (int i = 0; i < static_cast<int>(rules.looks.size()); ++i) {
        const FaceMakeup onDeep = makeupOn(rules, i, 1.0f, true, deep, 7);
        CHECK(light(onDeep.shadow) <= 0.3f * deep[0] + 0.59f * deep[1] + 0.11f * deep[2]);
        CHECK(light(onDeep.lip) <= 0.3f * deep[0] + 0.59f * deep[1] + 0.11f * deep[2]);
        // None of it leaves only the lips' own shine.
        const FaceMakeup off = makeupOn(rules, i, 0.0f, true, pale, 7);
        CHECK(off.shadow[3] == 0.0f);
        CHECK(off.lip == ownLips(rules, true, pale, 7));
        CHECK(off.liner == 0.0f);
        CHECK(off.gloss == doctest::Approx(rules.gloss[0]));
    }
    CHECK(makeupOn(rules, 99, 1.0f, true, pale, 7).lip == ownLips(rules, true, pale, 7));
    // Lipstick is chosen in character creation: random people have bare lips.
    for (uint32_t seed = 0; seed < 500; ++seed) {
        const FaceMakeup own = makeupOn(rules, ownMakeup(rules, true, seed), 1.0f, true, pale, seed);
        const std::array<float, 4> bare = ownLips(rules, true, pale, seed);
        for (size_t k = 0; k < 4; ++k) CHECK(own.lip[k] == doctest::Approx(bare[k]));
    }
}

TEST_CASE("Face looks: bare lips are the person's own skin, deeper and redder, on every skin, and not the same on everybody") {
    const FaceLookRules rules = FaceLookRules::read(*faceTestDefs());
    CHECK(rules.lips.size() >= 4);
    const std::array<float, 3> skins[] = {{0.79f, 0.51f, 0.39f}, {0.57f, 0.34f, 0.21f}, {0.37f, 0.19f, 0.11f}, {0.16f, 0.075f, 0.045f}, {0.055f, 0.028f, 0.018f}};
    for (const std::array<float, 3>& skin : skins) {
        float palest = 1.0f;
        float deepest = 0.0f;
        for (uint32_t seed = 0; seed < 200; ++seed) {
            const std::array<float, 4> lip = ownLips(rules, true, skin, seed);
            CHECK(lip == ownLips(rules, true, skin, seed));
            CHECK(lip[3] > 0.5f);
            const float ratio = (0.3f * lip[0] + 0.59f * lip[1] + 0.11f * lip[2]) / (0.3f * skin[0] + 0.59f * skin[1] + 0.11f * skin[2]);
            CHECK(ratio < 0.98f);
            CHECK(ratio > 0.40f);
            CHECK(lip[0] / lip[1] > skin[0] / skin[1]);
            palest = std::min(palest, ratio);
            deepest = std::max(deepest, ratio);
        }
        CHECK(deepest - palest > 0.08f);
    }
}

TEST_CASE("Brows: a number is always the same brows, many differ, and every slider does what it says") {
    const BrowRules rules = BrowRules::read(*faceTestDefs());
    CHECK(rules.shapes.size() >= 6);
    const auto covered = [&rules](const BrowStyle& style, float* middle) {
        const std::vector<uint8_t> card = drawBrows(rules, true, style, 1, 256);
        CHECK(card.size() == 256u * 256u * 2u);
        // The upper brow alone: how much there is of it, and how high its middle lies over its two ends.
        double sum = 0.0;
        double high = 0.0;
        for (size_t y = 0; y < 140; ++y) {
            for (size_t x = 0; x < 256; ++x) {
                const double a = card[2 * (y * 256 + x) + 1];
                sum += a;
                high += a * static_cast<double>(y);
            }
        }
        if (middle != nullptr) *middle = static_cast<float>(high / sum);
        return static_cast<float>(sum);
    };
    BrowStyle plain;
    float level = 0.0f;
    float raised = 0.0f;
    const float usual = covered(plain, &level);
    CHECK(usual > 0.0f);
    BrowStyle style = plain;
    style.thickness = 1.5f;
    CHECK(covered(style, nullptr) > usual * 1.1f);
    style = plain;
    style.fullness = 0.4f;
    CHECK(covered(style, nullptr) < usual * 0.8f);
    style = plain;
    style.arch = 1.0f;
    covered(style, &raised);
    CHECK(raised < level - 1.0f);  // up the picture
    std::vector<int> seen(rules.shapes.size(), 0);
    for (uint32_t seed = 0; seed < 500; ++seed) {
        const BrowStyle own = ownBrows(rules, seed % 2 == 0, seed);
        CHECK(own.thickness == ownBrows(rules, seed % 2 == 0, seed).thickness);
        CHECK(own.thickness >= 0.7f);
        CHECK(own.thickness <= 1.3f);
        ++seen[static_cast<size_t>(own.shape)];
    }
    CHECK(std::count(seen.begin(), seen.end(), 0) <= 1);
    CHECK(drawBrows(rules, false, plain, 3, 128) == drawBrows(rules, false, plain, 3, 128));
}

TEST_CASE("Face looks: people wear the scans of people about as light as they are") {
    const FaceLookRules rules = FaceLookRules::read(*faceTestDefs());
    for (const bool female : {true, false}) {
        const std::vector<ScannedSkin>& skins = rules.skins[female ? 0 : 1];
        CHECK(skins.size() >= 4);
        std::vector<bool> seen(skins.size(), false);
        for (uint32_t seed = 0; seed < 300; ++seed) {
            const int deep = ownSkin(rules, female, 0.25f, seed);
            const int pale = ownSkin(rules, female, 0.80f, seed);
            CHECK(skins[static_cast<size_t>(deep)].light < 0.70f);
            CHECK(skins[static_cast<size_t>(pale)].light > 0.55f);
            seen[static_cast<size_t>(deep)] = seen[static_cast<size_t>(pale)] = true;
        }
        CHECK(std::count(seen.begin(), seen.end(), true) >= 5);
    }
}

TEST_CASE("Race faces: the other races follow the same rules as people, each as far as its own look allows") {
    const std::shared_ptr<const DefDatabase> defs = faceTestDefs();
    const RealFaceRules faces = RealFaceRules::read(*defs);
    const FaceLookRules looks = FaceLookRules::read(*defs);
    const BrowRules brows = BrowRules::read(*defs);
    const RaceFace person = raceFace(*defs, "");
    for (uint32_t seed = 0; seed < 50; ++seed) {
        CHECK(raceRealFace(person, realFace(faces, seed)) == realFace(faces, seed));
        CHECK(raceMakeup(person, looks, true, seed) == ownMakeup(looks, true, seed));
        CHECK(raceBrows(person, brows, true, seed).shape == ownBrows(brows, true, seed).shape);
        CHECK(raceBrows(person, brows, true, seed).thickness == doctest::Approx(ownBrows(brows, true, seed).thickness));
    }
    CHECK(raceFaceSlider(*defs, "", false, "faceNoseLength") == 0.0f);
    for (const char* name : {"Imp", "Orc", "Drow", "Delver", "Ash", "War", "Frost"}) {
        CAPTURE(name);
        const RaceFace race = raceFace(*defs, name);
        CHECK(race.real >= (race.presets[0].empty() ? 0.8f : 0.1f));  // plainly different people, by faces of the race's own too
        CHECK(race.real <= 1.25f);  // and none of them odd
        float least = 2.0f;
        float most = 0.0f;
        for (uint32_t seed = 0; seed < 200; ++seed) {
            least = std::min(least, raceFeatures(race, seed));
            most = std::max(most, raceFeatures(race, seed));
        }
        CHECK(least >= 0.5f);  // never taken for a person
        if (!race.skins[0].empty()) CHECK(least == doctest::Approx(1.0f));  // whole heads measured off pictures: always all of it
        else CHECK(most > least + 0.2f);
        CHECK(most <= 1.0f);
        for (const bool female : {true, false}) {
            const size_t s = female ? 0 : 1;
            if (!race.browWear[s].empty()) CHECK(race.browWear[s].size() == brows.shapes.size());
            CHECK(race.makeupWear[s].size() == looks.looks.size());
            std::vector<int> shapes(brows.shapes.size(), 0);
            int painted = 0;
            for (uint32_t seed = 0; seed < 400; ++seed) {
                const BrowStyle own = raceBrows(race, brows, female, seed);
                CHECK(own.thickness >= kLeastBrow);
                CHECK(own.thickness <= kMostBrow);
                CHECK(own.arch <= 1.0f);
                ++shapes[static_cast<size_t>(own.shape)];
                painted += raceMakeup(race, looks, female, seed) > 0 ? 1 : 0;
            }
            CHECK(std::count_if(shapes.begin(), shapes.end(), [](int n) { return n > 0; }) >= 5);
            CHECK(painted < (std::string(name) == "Drow" && female ? 320 : 160));
        }
    }
    // Their own skin colours a race's lips already: less of the bare lips' colour over it, and a lipstick as strong as on anybody.
    const std::array<float, 3> skin = {0.09f, 0.07f, 0.10f};
    const FaceMakeup full = makeupOn(looks, 0, 1.0f, true, skin, 5);
    const FaceMakeup less = makeupOn(looks, 0, 1.0f, true, skin, 5, 0.5f);
    CHECK(less.lip[3] == doctest::Approx(full.lip[3] * 0.5f));
    CHECK(less.lip[0] == doctest::Approx(full.lip[0]));
    CHECK(makeupOn(looks, 5, 1.0f, true, skin, 5, 0.5f).lip[3] >= looks.looks[5].worn.lip[3]);
}

TEST_CASE("Race faces: the Drow have whole faces of their own, and random ones are mostly one of them") {
    const std::shared_ptr<const DefDatabase> defs = faceTestDefs();
    const RaceFace drow = raceFace(*defs, "Drow");
    CHECK(drow.browShade < 0.1f);  // dark brows under platinum hair
    CHECK(drow.irisSize > 1.1f);   // wide irises: little white shows
    CHECK(raceFace(*defs, "Orc").irisSize == doctest::Approx(1.0f));
    CHECK(raceFace(*defs, "").irisSize == doctest::Approx(1.0f));
    CHECK(drow.own < 1.0f);
    float darkest = 2.0f;
    float lightest = 0.0f;
    for (uint32_t seed = 0; seed < 200; ++seed) {
        darkest = std::min(darkest, raceSkinShade(drow, seed));
        lightest = std::max(lightest, raceSkinShade(drow, seed));
    }
    CHECK(darkest < 0.6f);
    CHECK(lightest > 1.1f);
    CHECK(raceSkinShade(raceFace(*defs, ""), 7) == 1.0f);
    for (const bool female : {true, false}) {
        CAPTURE(female);
        const std::vector<RaceFacePreset>& presets = drow.presets[female ? 0 : 1];
        CHECK(presets.size() == 4);
        for (const RaceFacePreset& preset : presets) {
            CHECK(!preset.name.empty());
            CHECK(preset.seed > 0);
        }
        std::vector<int> mostly(presets.size(), 0);
        for (uint32_t seed = 0; seed < 400; ++seed) {
            const RaceFaceWeights own = raceOwnFace(drow, female, seed);
            float sum = 0.0f;
            for (const float weight : own) sum += weight;
            CHECK(sum == doctest::Approx(1.0f));
            const auto most = std::max_element(own.begin(), own.end());
            CHECK(*most >= 0.7f);
            ++mostly[static_cast<size_t>(most - own.begin())];
        }
        for (const int people : mostly) CHECK(people > 50);
        const RaceFaceWeights both = raceBlendFace(drow, female, 0, 2, 0.25f, 0.8f);
        CHECK(both[0] == doctest::Approx(0.6f));
        CHECK(both[2] == doctest::Approx(0.2f));
        CHECK(raceBlendFace(drow, female, -1, 99, 0.5f, 1.0f) == RaceFaceWeights{});
    }
    CHECK(raceOwnFace(raceFace(*defs, ""), true, 5) == RaceFaceWeights{});  // people have the real faces to choose from
}

TEST_CASE("Race faces: orcs have several skins and kinds of body, and each is somebody's") {
    const std::shared_ptr<const DefDatabase> defs = faceTestDefs();
    const RaceFace orc = raceFace(*defs, "Orc");
    CHECK(orc.presets[0].size() == 5);
    CHECK(orc.presets[1].size() == 4);
    CHECK(orc.uneven > 0.0f);
    for (const bool female : {true, false}) {
        CAPTURE(female);
        const size_t s = female ? 0 : 1;
        REQUIRE(orc.skins[s].size() >= 4);
        REQUIRE(orc.builds[s].size() == 5);  // usual, lean, stocky, fat, giant
        std::vector<int> bodies(orc.builds[s].size(), 0);
        float reddest = 0.0f;
        float greenest = 10.0f;
        for (uint32_t seed = 0; seed < 500; ++seed) {
            float skin[3] = {};
            REQUIRE(raceSkin(orc, female, seed, skin));
            for (const float part : skin) CHECK((part > 0.1f && part < 0.7f));
            reddest = std::max(reddest, skin[0] / skin[1]);
            greenest = std::min(greenest, skin[0] / skin[1]);
            const RaceBuild body = raceBuild(orc, female, seed);
            for (size_t i = 0; i < bodies.size(); ++i) {
                const RaceBuild& one = orc.builds[s][i].second;
                if (one.height == body.height && one.weight == body.weight && one.muscle == body.muscle) ++bodies[i];
            }
        }
        CHECK(reddest > 1.35f);   // the brown ones
        CHECK(greenest < 1.08f);  // the green and the grey
        for (const int people : bodies) CHECK(people > 25);
        std::vector<int> worn(orc.styles[s].size(), 0);
        REQUIRE(worn.size() >= 5);
        for (uint32_t seed = 0; seed < 500; ++seed) {
            const std::string style = raceHair(orc, female, seed);
            for (size_t i = 0; i < worn.size(); ++i) worn[i] += style == orc.styles[s][i].second ? 1 : 0;
            float hair[3] = {};
            CHECK(raceHairColour(orc, female, seed, hair));
        }
        for (const int people : worn) CHECK(people > 8);
        CHECK(bodies[0] > 170);
    }
    int chipped = 0;
    for (uint32_t seed = 0; seed < 500; ++seed) {
        const RaceTeeth teeth = raceTeeth(orc, seed);
        for (size_t side = 0; side < 2; ++side) {
            CHECK(std::abs(teeth.longer[side]) <= 0.9f);
            chipped += teeth.chipped[side] ? 1 : 0;
        }
    }
    CHECK(chipped > 80);
    CHECK(chipped < 220);
    // Everyone else keeps RaceArt.h's one skin and their own build.
    float none[3] = {};
    const RaceFace drow = raceFace(*defs, "Drow");
    CHECK(!raceSkin(drow, true, 3, none));
    CHECK(!raceHairColour(drow, true, 3, none));
    CHECK(raceHair(drow, true, 3).empty());
    CHECK(raceBuild(drow, true, 3).height == 1.0f);
    CHECK(raceBuild(drow, true, 3).weight == 0.0f);
    CHECK(drow.uneven == 0.0f);
}

TEST_CASE("Race faces: the two sides of a face differ a little, the same in the tools as here") {
    const float uneven7[] = {-0.8960f, -0.3459f, -0.5052f, 0.9794f, -0.0234f, 0.1549f, 0.2976f};
    const float uneven1234[] = {-0.4006f, -0.7135f, -0.1673f, 0.0150f, -0.2035f, -0.4127f, -0.0110f};
    for (size_t way = 0; way < static_cast<size_t>(kUnevenWays); ++way) {
        CHECK(unevenFace(7, 1.0f)[way] == doctest::Approx(uneven7[way]).epsilon(0.002));
        CHECK(unevenFace(1234, 1.0f)[way] == doctest::Approx(uneven1234[way]).epsilon(0.004));
    }
    CHECK(unevenFace(7, 0.0f) == UnevenWeights{});
    float usual = 0.0f;
    for (uint32_t seed = 0; seed < 400; ++seed) {
        float sum = 0.0f;
        for (const float way : unevenFace(seed, 1.0f)) sum += way * way;
        CHECK(sum <= 1.5f * 1.5f + 0.001f);
        usual += std::sqrt(sum) / 400.0f;
    }
    CHECK(usual > 0.7f);
}
