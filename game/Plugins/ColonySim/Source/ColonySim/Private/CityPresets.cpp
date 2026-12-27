// The city's pre-made buildings (CityGround::presets): raised once, when the map is made, as finished buildings of nobody's colony. After
// that they are things like any other and are saved with the map.
#include "ColonySim/Blueprints.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>

namespace colony {

bool Sim::raiseCityPresets(std::string& error) {
    for (const CityPreset& p : city_->presets) {
        std::ifstream file(defs_->dataRoot() + "/blueprints/" + p.blueprint + ".json", std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        SavedBlueprint plan;
        std::string why;
        if (!blueprintFromJson(text, plan, why)) {
            error = "the city's " + p.id + ": " + why;
            return false;
        }
        plan = turnBlueprint(plan, p.turns);
        // Storey by storey: the floors first, then what stands on them, last the windows in the walls.
        std::stable_sort(plan.parts.begin(), plan.parts.end(), [](const BlueprintPart& a, const BlueprintPart& b) {
            return a.level != b.level ? a.level < b.level : a.floor && !b.floor;
        });
        for (const BlueprintPart& part : plan.parts) {
            const CellPos cell{p.corner.x + part.x, p.corner.y + part.y, part.level};
            if (part.floor) {
                if (const DefId floor = defs_->idOf("Terrain", part.def); floor.valid() && floors_->isFloorDef(floor)) {
                    floors_->set(cell, floor);
                    continue;
                }
            }
            const DefId def = defs_->idOf("Things", part.def);
            if (!def.valid() || !construction_->buildable(def)) {
                continue;
            }
            DefId stuff = part.stuff.empty() ? DefId{} : defs_->idOf("Things", part.stuff);
            for (const char* const other : {"", "BlocksGranite", "Steel", "WoodLog"}) {
                if (construction_->stuffFits(def, stuff)) {
                    break;
                }
                stuff = *other == '\0' ? DefId{} : defs_->idOf("Things", other);
            }
            const Entity site = construction_->placeBlueprint(def, stuff, cell, part.rot, why);
            if (site == kNoEntity) {
                continue;
            }
            for (const Construction::Cost& cost : construction_->costOf(def, stuff)) {
                construction_->deliver(site, cost.item, cost.count);
            }
            if (const Entity done = construction_->complete(site); done != kNoEntity) {
                if (Fuel* const fuel = things_->registry().try_get<Fuel>(done)) {
                    fuel->amount = readFuelSpec(*defs_, defs_->get(def)).capacity;
                }
            }
        }
    }
    return true;
}

}  // namespace colony
