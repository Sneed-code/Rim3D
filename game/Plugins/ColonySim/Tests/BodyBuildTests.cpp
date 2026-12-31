#include "ColonySim/BodyBuild.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Random.h"

#include "TestDefs.h"

#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using namespace colony;

namespace {

float bodyBuildWeight(const BodySliders& s, const char* name) {
    for (const BodyMorph& m : bodyMorphs(s)) {
        if (std::strcmp(m.name, name) == 0) {
            return m.weight;
        }
    }
    CHECK_MESSAGE(false, name);
    return 0.0f;
}

}  // namespace

TEST_CASE("a build within the old sliders is drawn exactly as before builds came in") {
    for (float weight = -1.0f; weight <= 1.0f; weight += 0.25f) {
        for (float muscle = -1.0f; muscle <= 1.0f; muscle += 0.25f) {
            BodySliders s;
            s.weight = weight;
            s.muscle = muscle;
            for (const BodyMorph& m : bodyMorphs(s)) {
                const std::string name = m.name;
                const float old = name == "Heavy"      ? std::max(weight, 0.0f)
                                  : name == "Thin"     ? std::max(-weight, 0.0f)
                                  : name == "Muscular" ? std::max(muscle, 0.0f)
                                  : name == "Soft"     ? std::max(-muscle, 0.0f)
                                                       : 0.0f;
                CHECK(m.weight == doctest::Approx(old));
            }
            CHECK_FALSE(bodyPose(s).changes());
            CHECK(bodyGirth(s) == doctest::Approx(weight));
            CHECK(clothBend(s) == doctest::Approx(1.0f));
        }
    }
}

TEST_CASE("the new ends take over from the old ones without a jump") {
    BodySliders s;
    float before = 0.0f;
    for (int i = 0; i <= 200; ++i) {
        s.weight = 0.01f * static_cast<float>(i);
        const float size = bodyBuildWeight(s, "Heavy") + 2.0f * bodyBuildWeight(s, "Obese");
        CHECK(size >= before - 1e-5f);
        CHECK(size - before < 0.03f);
        before = size;
    }
    CHECK(bodyBuildWeight(s, "Obese") == doctest::Approx(1.0f));
    CHECK(bodyBuildWeight(s, "Heavy") == doctest::Approx(0.0f));
    s.muscle = 2.0f;
    CHECK(bodyBuildWeight(s, "Massive") < 1.0f);
    CHECK(bodyBuildWeight(s, "Obese") < 1.0f);
}

TEST_CASE("where fat and muscle sit needs some to be there, and taking away does less than adding") {
    BodySliders s;
    s.fatBelly = 1.0f;
    s.weight = -0.8f;
    CHECK(bodyBuildWeight(s, "FatBelly") == doctest::Approx(0.0f));
    s.weight = 2.0f;
    CHECK(bodyBuildWeight(s, "FatBelly") == doctest::Approx(1.0f));
    s.fatBelly = -1.0f;
    CHECK(bodyBuildWeight(s, "FatBelly") == doctest::Approx(-0.6f));
}

TEST_CASE("a big build stands wider, with bigger hands, and a petite one the other way") {
    BodySliders giant;
    giant.muscle = 2.0f;
    BodySliders petite;
    petite.frame = -1.0f;
    const BodyPose big = bodyPose(giant);
    const BodyPose small = bodyPose(petite);
    CHECK(big.arm > 0.03f);
    CHECK(big.hand > 1.1f);
    CHECK(big.foot > 1.0f);
    CHECK(big.armClear > 10.0f);
    CHECK(small.arm < 0.0f);
    CHECK(small.hand < 0.95f);
    CHECK(small.armClear == doctest::Approx(0.0f));
}

TEST_CASE("muscle draws its lines, fat covers them, veins only on the lean") {
    BodySliders s;
    CHECK(muscleDefinition(s) == doctest::Approx(0.0f));
    s.muscle = 2.0f;
    CHECK(muscleDefinition(s) > 0.95f);
    CHECK(veins(s) > 0.5f);
    s.weight = 2.0f;
    CHECK(muscleDefinition(s) < 0.05f);
    CHECK(veins(s) == doctest::Approx(0.0f));
    s.weight = 0.0f;
    s.definition = -1.0f;
    CHECK(muscleDefinition(s) == doctest::Approx(0.0f));
}

TEST_CASE("the random mix is mostly ordinary people, with every build now and then") {
    Rng rng(20261223, 5);
    int obese = 0, fat = 0, strong = 0, giants = 0;
    const int n = 20000;
    for (int i = 0; i < n; ++i) {
        BodySliders s;
        s.female = i % 2 == 0;
        rollBuild(s, [&rng]() { return rng.unit(); });
        CHECK(s.weight <= 2.0f);
        CHECK(s.muscle <= 2.0f);
        CHECK(std::abs(s.frame) <= 1.0f);
        fat += s.weight >= 1.0f ? 1 : 0;
        obese += s.weight >= 1.6f ? 1 : 0;
        strong += s.muscle >= 1.0f ? 1 : 0;
        giants += s.muscle >= 1.7f ? 1 : 0;
    }
    const auto share = [n](int count) { return static_cast<double>(count) / n; };
    CHECK(share(fat) == doctest::Approx(0.07).epsilon(0.15));
    CHECK(share(obese) > 0.005);
    CHECK(share(obese) < 0.02);
    CHECK(share(strong) > 0.015);
    CHECK(share(strong) < 0.04);
    CHECK(share(giants) > 0.001);
    CHECK(share(giants) < 0.01);
}

TEST_CASE("a physique of 0 changes nothing; muscle hits harder, carries more and eats more") {
    PhysiqueRules r;
    r.meleePerMuscle = 0.15f;
    r.carryPerMuscle = 0.2f;
    r.hungerPerMuscle = 0.08f;
    Needs n;
    CHECK(r.melee(&n) == 1.0f);
    CHECK(r.carry(&n) == 1.0f);
    CHECK(r.hunger(&n) == 1.0f);
    CHECK(r.melee(nullptr) == 1.0f);
    n.muscle = -0.02f;  // a day's drift counts for nothing
    CHECK(r.carry(&n) == 1.0f);
    n.muscle = 0.5f;
    CHECK(r.melee(&n) > 1.0f);
    CHECK(r.carry(&n) > 1.0f);
    CHECK(r.hunger(&n) > 1.0f);
}

TEST_CASE("with the new builds switched off nothing of them is left") {
    BodySliders s;
    s.weight = 2.0f;
    s.muscle = 1.7f;
    s.fatBelly = 1.0f;
    s.muscleArms = -1.0f;
    s.definition = 1.0f;
    s.frame = 1.0f;
    const BodySliders old = withoutBuilds(s);
    CHECK(old.weight == 1.0f);
    CHECK(old.muscle == 1.0f);
    CHECK_FALSE(bodyPose(old).changes());
    CHECK(clothBend(old) == 1.0f);
    for (const char* name : {"Obese", "Massive", "Petite", "BigBoned"}) {
        CHECK(bodyBuildWeight(old, name) == 0.0f);
    }
}
