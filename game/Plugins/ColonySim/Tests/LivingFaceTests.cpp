#include "ColonySim/Defs.h"
#include "ColonySim/LivingFace.h"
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
    REQUIRE(rules.lopsidedWays[9]);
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
        REQUIRE(rules.presets[s].size() >= 6);
        for (const RealFacePreset& preset : rules.presets[s]) CHECK_FALSE(preset.name.empty());
    }
}

TEST_CASE("Body frames: a number is always the same build, people differ, none is far out") {
    const auto defs = faceTestDefs();
    const RealFaceRules rules = RealFaceRules::read(*defs);
    for (int s = 0; s < 2; ++s) {
        REQUIRE(rules.frames[s].size() >= 5);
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
