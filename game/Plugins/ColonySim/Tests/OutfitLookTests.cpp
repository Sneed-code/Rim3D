// Looks in outfits (docs/design/casual-clothes.md "Looks"): what is drawn may differ from what is worn, and nothing else.
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/OutfitLook.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> outfitLookDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> outfitLookSim() {
    SimSettings settings;
    settings.seed = 31;
    settings.mapSize = 96;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, outfitLookDefs());
}

Entity outfitLookPerson(Sim& sim, int x, bool female) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, 10, 0});
    sim.jobs().addWorker(pawn);
    Colonist colonist;
    colonist.female = female;
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    return pawn;
}

Entity outfitLookWear(Sim& sim, Entity pawn, const char* name, const char* stuff = "Cloth") {
    const DefId def = sim.defs().idOf("Things", name);
    const bool stuffed = sim.defs().get(def).flag("stuffRequired");
    const Entity item = sim.apparel().make(def, stuffed ? sim.defs().idOf("Things", stuff) : DefId{}, 2, CellPos{4, 4, 0});
    std::string why;
    if (item == kNoEntity || !sim.apparel().putOn(pawn, item, why)) {
        FAIL_CHECK("could not put on ", name, ": ", why);
    }
    return item;
}

OutfitLook outfitLookOf(const char* upper, const char* lower, const char* outer = "", uint8_t colour = 0) {
    OutfitLook look;
    look.picks[0] = {upper, colour};
    look.picks[1] = {lower, 0};
    look.picks[2] = {outer, 0};
    return look;
}

// The cuts drawn, in words: "piece:look" with "+" for the second garment of a one-piece.
std::string outfitLookDrawn(const std::vector<const char*>& worn, const OutfitLook& look) {
    const DefDatabase& defs = *outfitLookDefs();
    std::vector<DefId> ids;
    for (const char* name : worn) {
        ids.push_back(defs.idOf("Things", name));
        CHECK(ids.back().valid());
    }
    std::string out;
    for (const DrawnGarment& g : drawnGarments(defs, ids, lookView(defs, look))) {
        out += (out.empty() ? "" : " ") + std::to_string(g.piece) + (g.second ? "+" : ":") + (g.look.valid() ? defs.get(g.look).defName().substr(5) : std::string("self"));
    }
    return out;
}

const ThingView* outfitLookFind(const Snapshot& snapshot, Entity pawn) {
    for (const ThingView& view : snapshot.things) {
        if (view.id == pawn) {
            return &view;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Outfit looks: a chosen look stands in for the top, the legwear or the coat, never for armour or bare skin") {
    const OutfitLook none;
    CHECK(outfitLookDrawn({"Apparel_Pants", "Apparel_TShirt"}, none) == "0:self 1:self");
    const OutfitLook sporty = outfitLookOf("Look_SportsBra", "Look_Leggings");
    CHECK(outfitLookDrawn({"Apparel_Pants", "Apparel_TShirt"}, sporty) == "0:Leggings 1:SportsBra");
    CHECK(outfitLookDrawn({"Apparel_TShirt"}, sporty) == "0:SportsBra");  // nothing on the legs, nothing drawn there
    CHECK(outfitLookDrawn({}, sporty).empty());
    // Hats, armour and coats without a look of their own stay as they are.
    CHECK(outfitLookDrawn({"Apparel_Pants", "Apparel_TShirt", "Apparel_CowboyHat", "Apparel_FlakVest", "Apparel_Duster"}, sporty) ==
          "0:Leggings 1:SportsBra 2:self 3:self 4:self");
    CHECK(outfitLookDrawn({"Apparel_MarineArmor", "Apparel_TShirt"}, sporty) == "0:self 1:SportsBra");
    CHECK(outfitLookDrawn({"Apparel_TShirt", "Apparel_Duster"}, outfitLookOf("", "", "Look_Hoodie")) == "0:self 1:Hoodie");
    CHECK(outfitLookDrawn({"Apparel_TShirt", "Apparel_Duster"}, outfitLookOf("", "", "Look_NoCoat")) == "0:self");
}

TEST_CASE("Outfit looks: a dress is one garment, a worn one-piece can be drawn as two") {
    const OutfitLook dress = outfitLookOf("Look_SunDress", "Look_Leggings");
    CHECK(outfitLookDrawn({"Apparel_Pants", "Apparel_TShirt"}, dress) == "1:SunDress");
    CHECK(outfitLookDrawn({"Apparel_Pants"}, dress) == "0:SunDress");  // no shirt: still never half dressed
    CHECK(outfitLookDrawn({"Apparel_Tribalwear"}, dress) == "0:SunDress");
    CHECK(outfitLookDrawn({"Apparel_Dress"}, outfitLookOf("Look_CropTee", "Look_DenimSkirt")) == "0:CropTee 0+DenimSkirt");
    CHECK(outfitLookDrawn({"Apparel_Dress"}, outfitLookOf("Look_CropTee", "")) == "0:self");  // half of it would leave the legs bare
}

TEST_CASE("Outfit looks: only a look cut for them, in its own place, in a colour that exists") {
    const DefDatabase& defs = *outfitLookDefs();
    std::string why;
    CHECK(lookValid(defs, outfitLookOf("Look_SunDress", "Look_DenimSkirt"), true, why));
    CHECK_FALSE(lookValid(defs, outfitLookOf("Look_SunDress", ""), false, why));
    CHECK_FALSE(lookValid(defs, outfitLookOf("Look_Henley", ""), true, why));
    CHECK_FALSE(lookValid(defs, outfitLookOf("Look_DenimSkirt", ""), true, why));
    CHECK_FALSE(lookValid(defs, outfitLookOf("Look_Nothing", ""), true, why));
    CHECK_FALSE(lookValid(defs, outfitLookOf("", "", "Look_CropTee"), true, why));
    CHECK(lookColourCount(defs) >= 12);
    CHECK(lookValid(defs, outfitLookOf("Look_CropTee", "", "", static_cast<uint8_t>(lookColourCount(defs))), true, why));
    CHECK_FALSE(lookValid(defs, outfitLookOf("Look_CropTee", "", "", static_cast<uint8_t>(lookColourCount(defs) + 1)), true, why));
}

TEST_CASE("Outfit looks: every ready-made set and outfit fits the sex it is for, and every look has something to draw") {
    const DefDatabase& defs = *outfitLookDefs();
    int women = 0;
    int men = 0;
    for (const DefId id : defs.idsOfKind("LookSets")) {
        const Def& set = defs.get(id);
        const bool female = set.text("sex") == "Female";
        (female ? women : men) += 1;
        std::string why;
        CHECK_MESSAGE(lookOfSet(set).any(), set.defName());
        CHECK_MESSAGE(lookValid(defs, lookOfSet(set), female, why), set.defName(), ": ", why);
    }
    CHECK(women >= 5);
    CHECK(men >= 3);
    for (const DefId id : defs.idsOfKind("ClothingLooks")) {
        const Def& look = defs.get(id);
        CHECK_MESSAGE((look.count("visual.cuts") > 0 || look.flag("bare", false)), look.defName());
    }
    const auto sim = outfitLookSim();
    int ready = 0;
    for (const OutfitPolicy& outfit : sim->apparel().outfits()) {
        std::string why;
        CHECK_MESSAGE(lookValid(defs, outfit.women, true, why), outfit.name, ": ", why);
        CHECK_MESSAGE(lookValid(defs, outfit.men, false, why), outfit.name, ": ", why);
        ready += outfit.women.any() && outfit.men.any() ? 1 : 0;
    }
    CHECK(ready >= 4);
    CHECK_FALSE(sim->apparel().outfits().front().women.any());  // the outfit everybody starts with changes nothing
}

TEST_CASE("Outfit looks: the outfit's look shows on who follows it, by sex, and changes nothing about what is worn") {
    const auto sim = outfitLookSim();
    const Entity woman = outfitLookPerson(*sim, 10, true);
    const Entity man = outfitLookPerson(*sim, 14, false);
    for (const Entity pawn : {woman, man}) {
        outfitLookWear(*sim, pawn, "Apparel_Pants");
        outfitLookWear(*sim, pawn, "Apparel_TShirt");
    }
    const std::vector<Entity> wornBefore = sim->apparel().worn(woman);
    const auto warmth = [&sim](Entity pawn) {
        float cold = 0.0f;
        float heat = 0.0f;
        sim->apparel().insulation(pawn, cold, heat);
        return cold;
    };
    const float warmBefore = warmth(woman);
    const uint32_t outfit = sim->apparel().outfitOf(woman);
    sim->submit(SetOutfitLookCommand{outfit, true, outfitLookOf("Look_SunDress", "", "", 3)});
    sim->submit(SetOutfitLookCommand{outfit, false, outfitLookOf("Look_SunDress", "")});  // refused: not cut for men
    sim->step();
    CHECK(sim->apparel().outfit(outfit)->women.picks[0].look == "Look_SunDress");
    CHECK_FALSE(sim->apparel().outfit(outfit)->men.any());
    Snapshot snapshot;
    sim->writeSnapshot(snapshot);
    const ThingView* her = outfitLookFind(snapshot, woman);
    const ThingView* him = outfitLookFind(snapshot, man);
    if (her == nullptr || him == nullptr) {
        FAIL_CHECK("they are not in the snapshot");
        return;
    }
    CHECK(her->look.looks[0] == sim->defs().idOf("ClothingLooks", "Look_SunDress"));
    CHECK(her->look.colours[0] == 3);
    CHECK_FALSE(him->look.any());
    CHECK(her->apparelCount == 2);
    CHECK(sim->apparel().worn(woman) == wornBefore);
    CHECK(warmth(woman) == doctest::Approx(warmBefore));
}

TEST_CASE("Outfit looks: saved, replayed and part of the game's fingerprint") {
    const auto sim = outfitLookSim();
    const uint32_t outfit = sim->apparel().outfits().front().id;
    const auto other = outfitLookSim();
    CHECK(sim->stateHash() == other->stateHash());
    const OutfitLook look = outfitLookOf("Look_Camisole", "Look_PleatedSkirt", "Look_Cardigan", 5);
    sim->submit(SetOutfitLookCommand{outfit, true, look});
    sim->step();
    other->step();
    CHECK(sim->stateHash() != other->stateHash());

    const SaveLoadResult result = loadSim(saveSim(*sim), outfitLookDefs());
    const Sim* loaded = result.sim.get();
    if (loaded == nullptr) {
        FAIL_CHECK("the save did not load: ", result.error);
        return;
    }
    CHECK(loaded->apparel().outfit(outfit)->women == look);
    CHECK_FALSE(loaded->apparel().outfit(outfit)->men.any());
    CHECK(loaded->stateHash() == sim->stateHash());

    // The same words come back from a replay file, and the commands window knows the order's name.
    std::string error;
    Command back;
    const Command sent = SetOutfitLookCommand{outfit, true, look};
    if (!commandFromText(commandToText(sent), back, error)) {
        FAIL_CHECK("the replay line was not read: ", error);
        return;
    }
    const SetOutfitLookCommand* read = std::get_if<SetOutfitLookCommand>(&back);
    CHECK((read != nullptr && read->outfit == outfit && read->female && read->look == look));
}

TEST_CASE("Outfit looks: skirts and dresses are cut for women; shorts and sports tops for everybody") {
    const auto sim = outfitLookSim();
    const Entity woman = outfitLookPerson(*sim, 10, true);
    const Entity man = outfitLookPerson(*sim, 14, false);
    const auto make = [&sim](const char* name) {
        return sim->apparel().make(sim->defs().idOf("Things", name), sim->defs().idOf("Things", "Cloth"), 2, CellPos{4, 4, 0});
    };
    std::string why;
    CHECK_FALSE(sim->apparel().putOn(man, make("Apparel_Dress"), why));
    CHECK_FALSE(sim->apparel().putOn(man, make("Apparel_Skirt"), why));
    CHECK(why == "that is cut for women");
    CHECK(sim->apparel().putOn(man, make("Apparel_Shorts"), why));
    CHECK(sim->apparel().putOn(man, make("Apparel_SportsTop"), why));
    CHECK(sim->apparel().putOn(woman, make("Apparel_Dress"), why));
}
