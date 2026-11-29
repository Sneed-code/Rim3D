#include "ColonySim/Defs.h"

#include <doctest.h>

#include <string>

using namespace colony;

// Models batch 13 (assets/codex_art.json): arrows, the pila, rockets, the mortar shell and hand grenades are drawn in
// flight as their own models (a Projectiles def's visual.mesh); the arrows say how far their point is ahead of the
// model's origin (visual.tip), and their parent's sounds survive next to the child's own visual keys.
TEST_CASE("models batch 13: projectiles name their models") {
    DefDatabase db;
    std::vector<std::string> errors;
    const bool ok = DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
    for (const std::string& e : errors) MESSAGE(e);
    if (!ok) { CHECK(false); return; }

    const auto def = [&db](const char* name) { return db.find("Projectiles", name); };
    const auto meshOf = [&def](const char* name) {
        const Def* d = def(name);
        return d != nullptr ? d->text("visual.mesh") : std::string("missing def");
    };
    const auto model = [](const std::string& m) { return "/Game/Rim3D/Generated/Buildings/" + m + "/SM_" + m + ".SM_" + m; };

    CHECK(meshOf("Arrow_Short") == model("Arrow_Short"));
    CHECK(meshOf("Arrow_Recurve") == model("Arrow_Recurve"));
    CHECK(meshOf("Arrow_Great") == model("Arrow_Great"));
    CHECK(meshOf("Spear_Pila") == model("PilaFlight"));
    for (const char* name : {"Arrow_Short", "Arrow_Recurve", "Arrow_Great", "Spear_Pila"}) {
        CHECK_MESSAGE(def(name)->number("visual.tip", 0.0) > 0.1, name);
        CHECK_MESSAGE(def(name)->text("visual.sound.flyby") == "Flyby_Arrow", name);
    }
    CHECK(meshOf("Rocket_Triple") == model("Rocket_Triple"));
    CHECK(meshOf("Rocket_Doomsday") == model("Rocket_Doomsday"));
    CHECK(meshOf("Bullet_Rocketswarm") == model("Rocket_Swarm"));
    CHECK(def("Bullet_Rocketswarm")->text("visual.trail") == "rocket");
    CHECK(meshOf("Bullet_Shell_HighExplosive") == model("Shell_HighExplosive"));
    CHECK(meshOf("Proj_GrenadeFrag") == model("Grenade_Frag"));
    CHECK(meshOf("Proj_GrenadeEMP") == model("Grenade_EMP"));
    CHECK(meshOf("Proj_GrenadeMolotov") == model("Molotov"));
}
