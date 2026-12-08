#include "ColonySim/BodyMass.h"
#include "ColonySim/Defs.h"

#include <doctest.h>

#include <string>
#include <vector>

using namespace colony;

TEST_CASE("Body mass: every creature has a real weight (body-weights.md)") {
    DefDatabase db;
    std::vector<std::string> errors;
    CHECK(DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors));
    const auto kg = [&](const char* name) {
        const Def* d = db.find("Things", name);
        CHECK(d != nullptr);
        return d != nullptr ? bodyMassKg(*d) : 0.0f;
    };
    CHECK(kg("Human") == doctest::Approx(70.0f));
    CHECK(kg("Mech_Centipede") > 1000.0f);         // a steel machine the size of a car
    CHECK(kg("Mech_Scyther") > kg("Human") * 2.0f);  // steel, not flesh
    CHECK(kg("Elephant") > kg("Muffalo"));
    CHECK(kg("Hare") < 10.0f);
    // A body drawn 10% taller weighs a third more.
    const Def* human = db.find("Things", "Human");
    if (human == nullptr) {
        CHECK(false);
        return;
    }
    CHECK(bodyMassKg(*human, 1.1f) == doctest::Approx(70.0f * 1.331f).epsilon(0.001));
    // Every race has its own weight, none from the fallback.
    for (const DefId id : db.idsOfKind("Things")) {
        const Def& d = db.get(id);
        if (d.has("race.intelligence")) {
            INFO(d.defName());
            CHECK(d.number("race.massKg", 0.0) > 0.0);
        }
    }
}
