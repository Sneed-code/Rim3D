#include "doctest.h"

#include "ColonySim/Defs.h"
#include "ColonySim/GearShown.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

using GearPoints = std::vector<std::array<float, 3>>;

// A plate 60 x 76 cm whose back is at x = 0, 2 cm thick, as a grid of points.
GearPoints gearPlate(float midZ = 0.0f) {
    GearPoints points;
    for (int y = -30; y <= 30; y += 3) {
        for (int z = -38; z <= 38; z += 2) {
            points.push_back({0.0f, static_cast<float>(y), midZ + static_cast<float>(z)});
            points.push_back({2.0f, static_cast<float>(y), midZ + static_cast<float>(z)});
        }
    }
    return points;
}

// A grip bar across the arm, its outer side 9.6 cm behind the plate, `at` along y.
void gearBar(GearPoints& points, float at) {
    for (int z = -5; z <= 5; ++z) {
        points.push_back({-9.6f, at, static_cast<float>(z)});
        points.push_back({-7.2f, at, static_cast<float>(z)});
    }
}

}  // namespace

TEST_CASE("gear shown: a shield is on the arm in use, nowhere beside a two-handed weapon, never on wings") {
    GearUse use;
    CHECK(shieldPlaceFor(use) == ShieldPlace::Arm);
    use.slung = true;
    CHECK(shieldPlaceFor(use) == ShieldPlace::Hidden);
    use.armBusy = true;  // not on the back either
    CHECK(shieldPlaceFor(use) == ShieldPlace::Hidden);

    GearUse swims;
    swims.armBusy = true;
    CHECK(shieldPlaceFor(swims) == ShieldPlace::Back);
    CHECK(backGearShown(swims));
    swims.winged = true;
    CHECK(shieldPlaceFor(swims) == ShieldPlace::Hidden);
    CHECK_FALSE(backGearShown(swims));
    CHECK_FALSE(putAwayShown(swims));

    GearUse flyer;
    flyer.winged = true;
    CHECK(shieldPlaceFor(flyer) == ShieldPlace::Arm);

    for (int who = 0; who < 2; ++who) {
        GearUse body;
        (who == 0 ? body.carrying : body.carried) = true;
        CHECK(shieldPlaceFor(body) == ShieldPlace::Hidden);
        CHECK_FALSE(backGearShown(body));
        CHECK(putAwayShown(body));  // a pistol on the hip is in nobody's way
    }
    GearUse asleep;
    asleep.asleep = true;
    CHECK(shieldPlaceFor(asleep) == ShieldPlace::Hidden);
    GearUse oneArm;
    oneArm.noArm = true;
    CHECK(shieldPlaceFor(oneArm) == ShieldPlace::Hidden);
}

TEST_CASE("gear shown: a shield's own shape says where the hand and the arm go") {
    GearPoints strapped = gearPlate();
    gearBar(strapped, -9.0f);
    const ShieldFit left = shieldFitOf(strapped);
    CHECK(left.hasGrip);
    CHECK(left.mirror);  // the bar has to come to the hand's side
    CHECK(left.gripY == doctest::Approx(9.0f));
    CHECK(left.gripX == doctest::Approx(-8.4f));
    CHECK(left.plateX == doctest::Approx(0.0f));
    CHECK(left.frontX == doctest::Approx(2.0f));

    GearPoints centre = gearPlate();
    gearBar(centre, 0.0f);
    const ShieldFit round = shieldFitOf(centre);
    CHECK(round.hasGrip);
    CHECK_FALSE(round.mirror);
    CHECK(round.gripY == doctest::Approx(0.0f));

    // The plain shapes hang down from their origin and have no bar.
    const ShieldFit plain = shieldFitOf(gearPlate(-38.0f));
    CHECK_FALSE(plain.hasGrip);
    CHECK(plain.midZ == doctest::Approx(-38.0f));
    CHECK(plain.gripX == doctest::Approx(-7.0f));

    // A thin arm fits behind the plate, a thick one moves the shield out just enough, whatever the size it is drawn at.
    CHECK(shieldPushOut(left, 7.0f, 1.0f) == doctest::Approx(0.0f));
    CHECK(shieldPushOut(left, 11.0f, 1.0f) == doctest::Approx(2.6f));
    CHECK(shieldPushOut(left, 11.0f, 1.4f) == doctest::Approx(0.0f));
}

TEST_CASE("gear shown: wings are known from the lineage's genes") {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "rim3d_gear_shown";
    std::filesystem::create_directories(root / "defs" / "Genes");
    std::filesystem::create_directories(root / "defs" / "Lineages");
    std::ofstream(root / "defs" / "Genes" / "G.json")
        << R"([{"defName":"Plain","label":"a"},{"defName":"Feathered","label":"b","visual":{"wings":"Feathers"}},{"defName":"Harpy","label":"c","visual":{"harpyParts":true}}])";
    std::ofstream(root / "defs" / "Lineages" / "L.json")
        << R"([{"defName":"A","label":"a","genes":["Plain"]},{"defName":"B","label":"b","genes":["Plain","Feathered"]},{"defName":"C","label":"c","genes":["Harpy"]}])";
    DefDatabase defs;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(root.string(), defs, errors);
    const Def* a = defs.find("Lineages", "A");
    const Def* b = defs.find("Lineages", "B");
    const Def* c = defs.find("Lineages", "C");
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    CHECK(c != nullptr);
    if (a != nullptr && b != nullptr && c != nullptr) {
        CHECK_FALSE(lineageHasWings(defs, *a));
        CHECK(lineageHasWings(defs, *b));
        CHECK(lineageHasWings(defs, *c));
    }
}
