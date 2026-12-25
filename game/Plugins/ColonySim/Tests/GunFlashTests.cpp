// The one rule for muzzle flashes (docs/design/gun-flash.md), on the real defs.
#include "doctest.h"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "ColonySim/Defs.h"
#include "ColonySim/GunFlash.h"

using namespace colony;
using namespace colony::draw;

namespace {

const DefDatabase& flashDefs() {
    static const std::unique_ptr<DefDatabase> defs = [] {
        auto db = std::make_unique<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return *defs;
}

GunFlashLook flashOfGun(const char* name, bool friendly = true) {
    const DefId id = flashDefs().idOf("Things", name);
    REQUIRE_MESSAGE(id.valid(), name);
    return gunFlashOf(flashDefs(), id, friendly);
}

// How bright a grey wall shows, times mid grey, with this light on it.
float flashOnWall(const GunFlashLook& look, float ev, float metres) {
    const float grey = 0.18f * 1.2f * std::pow(2.0f, ev);
    return flashCandelas(look, ev) / (metres * metres) * 0.3f / 3.14159265f / grey;
}

}  // namespace

TEST_CASE("Every gun in the game has a flash that fits it; bows and thrown spears have none") {
    int guns = 0;
    for (const DefId id : flashDefs().idsOfKind("Things")) {
        const Def& def = flashDefs().get(id);
        if (def.text("verbs.0.defaultProjectile").empty()) {
            continue;
        }
        ++guns;
        const GunFlashLook look = gunFlashOf(flashDefs(), id, true);
        MESSAGE(def.defName() << " kind " << static_cast<int>(look.kind) << " cm " << look.sizeCm << " light " << look.light);
        const bool quiet = def.has("throw") || def.text("hold.style") == "Hold_Bow";
        CHECK((look.kind == FlashKind::None) == quiet);
        if (!quiet) {
            CHECK(look.sizeCm >= 16.0f);
            CHECK(look.sizeCm <= 120.0f);
            CHECK(look.light >= 0.3f);
        }
    }
    CHECK(guns > 40);
    CHECK(flashOfGun("Gun_MachinePistol").sizeCm < flashOfGun("Gun_AssaultRifle").sizeCm);
    CHECK(flashOfGun("Gun_Autopistol").sizeCm < flashOfGun("Gun_AssaultRifle").sizeCm);
    CHECK(flashOfGun("Gun_AssaultRifle").sizeCm < flashOfGun("Gun_PumpShotgun").sizeCm);
    CHECK(flashOfGun("Gun_AssaultRifle").sizeCm < flashOfGun("Gun_SniperRifle").sizeCm);
    CHECK(flashOfGun("Gun_SniperRifle").sizeCm < flashOfGun("Gun_UraniumSlugTurret").sizeCm);
}

TEST_CASE("Energy weapons flash in their own colour") {
    CHECK(flashOfGun("Gun_AssaultRifle").kind == FlashKind::Powder);
    const GunFlashLook charge = flashOfGun("Gun_ChargeRifle");
    CHECK(charge.kind == FlashKind::Energy);
    CHECK(charge.b > charge.r);
    const GunFlashLook ours = flashOfGun("Gun_PulseLaser", true);
    const GunFlashLook theirs = flashOfGun("Gun_PulseLaser", false);
    CHECK(ours.g > ours.r);
    CHECK(theirs.r > theirs.g);
    CHECK(flashOfGun("Gun_SearerBeam").kind == FlashKind::Energy);
}

TEST_CASE("The light shows in the dark, at any exposure, and is modest in daylight") {
    const GunFlashLook rifle = flashOfGun("Gun_AssaultRifle");
    for (float ev = -2.0f; ev <= 11.0f; ev += 0.5f) {
        CHECK(flashOnWall(rifle, ev, 2.5f) > 0.7f);   // near mid grey or over it: a lit wall
        CHECK(flashOnWall(rifle, ev, 5.0f) > 0.18f);  // across a room it still reads
        CHECK(flashOnWall(rifle, ev, 2.5f) < 6.0f);   // and doesn't burn the picture out
    }
    CHECK(flashOnWall(rifle, 15.0f, 2.5f) < 0.45f);
    CHECK(flashOnWall(rifle, 15.0f, 2.5f) > 0.15f);
    // The old fixed 2,500 cd in a room by day: under a tenth of mid grey, which is why nobody saw it.
    const float grey = 0.18f * 1.2f * std::pow(2.0f, 10.0f);
    CHECK(2500.0f / (2.5f * 2.5f) * 0.3f / 3.14159265f / grey < 0.2f);
    CHECK(flashReach(rifle) > 8.0f);
    CHECK(flashReach(powderFlash(450.0f)) <= 24.0f);
}

TEST_CASE("A flash is drawn in at least two frames at any frame rate, and is soon over") {
    for (const float fps : {8.0f, 15.0f, 30.0f, 60.0f, 144.0f}) {
        int drawn = 0;
        float age = 0.0f;
        while (flashStrength(age, drawn) > 0.0f && drawn < 100) {
            if (drawn == 0) {
                CHECK(flashStrength(age, drawn) == doctest::Approx(1.0f));
            }
            ++drawn;
            age += 1.0f / fps;
        }
        CHECK(drawn >= kFlashFrames);
        CHECK(drawn <= kFlashFrames + static_cast<int>(kFlashSeconds * fps) + 1);
    }
}

TEST_CASE("Few lights serve many guns") {
    std::vector<FlashSlot> slots(3);
    CHECK(pickFlashLight(slots, 7, 10.0f) == 0);
    slots[0] = {7, true, 10.0f};
    CHECK(pickFlashLight(slots, 8, 20.0f) == 1);
    slots[1] = {8, true, 20.0f};
    slots[2] = {9, true, 30.0f};
    CHECK(pickFlashLight(slots, 8, 90.0f) == 1);   // its own again
    CHECK(pickFlashLight(slots, 10, 15.0f) == 2);  // nearer than the farthest
    CHECK(pickFlashLight(slots, 10, 40.0f) == -1);
    CHECK(pickFlashLight(slots, 0, 5.0f) == 2);    // nobody known never matches an unused slot's 0
    CHECK(pickFlashLight({}, 1, 1.0f) == -1);
}
