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
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace colony {

namespace {

bool cityPresetPlan(const DefDatabase& defs, const CityPreset& p, SavedBlueprint& plan, std::string& why) {
    std::ifstream file(defs.dataRoot() + "/blueprints/" + p.blueprint + ".json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (!blueprintFromJson(text, plan, why)) {
        return false;
    }
    plan = turnBlueprint(plan, p.turns);
    return true;
}

}  // namespace

// Who works in the pre-made buildings. Read from the plan alone, so a map that is loaded again gives the same posts.
void cityPresetPosts(const DefDatabase& defs, const Map& map, CityGround& out) {
    const CityRules rules = CityRules::read(defs);
    const auto listed = [](const std::vector<std::string>& in, const std::string& name) { return std::find(in.begin(), in.end(), name) != in.end(); };
    for (const CityPreset& p : out.presets) {
        SavedBlueprint plan;
        std::string why;
        if (!cityPresetPlan(defs, p, plan, why)) {
            continue;  // raiseCityPresets says so
        }
        const auto taken = [&](const CellPos& c) {
            return std::any_of(plan.parts.begin(), plan.parts.end(), [&](const BlueprintPart& o) {
                return !o.floor && o.level == 0 && c.x >= o.x && c.y >= o.y && c.x < o.x + o.sizeX && c.y < o.y + o.sizeY;
            });
        };
        for (const BlueprintPart& part : plan.parts) {
            const bool behind = listed(rules.workBehind, part.def);
            if (part.floor || part.level != 0 || (!behind && !listed(rules.workAt, part.def))) {
                continue;
            }
            const CellRect rect{part.x, part.y, part.sizeX, part.sizeY, 0};
            const Rot4 back = static_cast<Rot4>((static_cast<int>(part.rot) + 2) % 4);
            CellPos at = Construction::workSpotOf(rect, behind ? back : part.rot);
            if (taken(at)) {
                at = Construction::workSpotOf(rect, behind ? part.rot : back);
            }
            CrowdPlace post;
            post.cell = CellPos{p.corner.x + at.x, p.corner.y + at.y, 0};
            if (at.x < 0 || at.y < 0 || at.x >= plan.sizeX || at.y >= plan.sizeY || taken(at) || !map.inBounds(post.cell) ||
                std::any_of(out.posts.begin(), out.posts.end(), [&](const CrowdPlace& o) { return o.cell == post.cell; })) {
                continue;  // walled in, or one person already does both
            }
            post.x = static_cast<float>(post.cell.x) + 0.5f;
            post.y = static_cast<float>(post.cell.y) + 0.5f;
            const float dx = at.x < part.x ? 1.0f : at.x >= part.x + part.sizeX ? -1.0f : 0.0f;  // straight at the piece
            const float dy = at.y < part.y ? 1.0f : at.y >= part.y + part.sizeY ? -1.0f : 0.0f;
            post.yaw = std::atan2(dy, dx) * 57.29578f + 90.0f;  // the rules' people look along their own -Y
            post.action = "keeper";
            out.posts.push_back(std::move(post));
        }
    }
}

bool Sim::raiseCityPresets(std::string& error) {
    for (const CityPreset& p : city_->presets) {
        SavedBlueprint plan;
        std::string why;
        if (!cityPresetPlan(*defs_, p, plan, why)) {
            error = "the city's " + p.id + ": " + why;
            return false;
        }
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
