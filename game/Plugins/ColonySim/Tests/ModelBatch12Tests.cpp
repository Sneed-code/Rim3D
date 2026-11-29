#include "ColonySim/Defs.h"

#include <doctest.h>

#include <string>
#include <vector>

using namespace colony;

// Models batch 12 (assets/codex_art.json): armour, packs, organs and folded clothes as items on the ground, every
// clothing def through ClothingBase except trousers, and five helmets that are also worn as rigid head props.
TEST_CASE("models batch 12: defs name their Codex models and helmets are head props") {
    DefDatabase db;
    std::vector<std::string> errors;
    const bool ok = DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
    for (const std::string& e : errors) MESSAGE(e);
    if (!ok) { CHECK(false); return; }

    const auto def = [&db](const char* name) { return db.find("Things", name); };
    const auto meshOf = [&def](const char* name) {
        const Def* d = def(name);
        return d != nullptr ? d->text("visual.mesh") : std::string("missing def");
    };
    const auto model = [](const std::string& m) { return "/Game/Rim3D/Generated/Buildings/" + m + "/SM_" + m + ".SM_" + m; };

    for (const char* name : {"Apparel_PlateArmor", "Apparel_MarineArmor", "Apparel_ReconArmor", "Apparel_CataphractArmor",
                             "Apparel_FlakJacket", "Apparel_FlakVest", "Apparel_FlakPants", "Apparel_ShieldBelt",
                             "Apparel_SmokepopPack", "Apparel_FirefoamPopPack", "OrganKidney", "OrganLung", "OrganStomach",
                             "OrganEye", "OrganEar"}) {
        CHECK_MESSAGE(meshOf(name) == model(name), name);
    }
    CHECK(meshOf("Apparel_TShirt") == model("ClothesFoldedTop"));
    CHECK(meshOf("Apparel_Duster") == model("ClothesFoldedTop"));
    CHECK(meshOf("Apparel_Pants") == model("ClothesFoldedPants"));
    CHECK(meshOf("Apparel_CowboyHat") == model("CowboyHat"));
    // The child's own visual keys (cuts) survive next to the inherited mesh.
    CHECK(def("Apparel_TShirt")->count("visual.cuts") == 5);

    for (const char* name : {"Apparel_MarineHelmet", "Apparel_ReconHelmet", "Apparel_CataphractHelmet", "Apparel_SimpleHelmet",
                             "Apparel_FlakHelmet"}) {
        CHECK_MESSAGE(meshOf(name) == model(name), name);
        CHECK_MESSAGE(def(name)->text("visual.headProp.mesh") == model(name), name);
        CHECK_MESSAGE(def(name)->count("visual.headProp.at") == 3, name);
    }
}
