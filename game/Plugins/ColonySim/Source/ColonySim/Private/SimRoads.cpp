// Built roads in the sim (docs/design/roads.md, sneed 2026-12-15): RoadCommand, planning a road's floors (and bridges
// over water) for colonists to lay, and each step's blasts, relaid cells and fading scorch.
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Sim.h"

#include <string>
#include <vector>

namespace colony {

void Sim::applyRoadCommand(const RoadCommand& command, uint64_t id) {
    std::string error;
    switch (command.action) {
        case RoadAction::Plan: {
            const DefId kind = roads_->kindByName(command.kind);
            if (!kind.valid()) {
                commandFailed(id, "no road kind '" + command.kind + "'");
                return;
            }
            const DefId surface = command.surface.empty() ? roads_->defaultSurface(kind) : roads_->surfaceByName(command.surface);
            const DefId pavement = command.pavement == "none" ? DefId{}
                                   : command.pavement.empty() ? roads_->defaultPavement(kind)
                                                              : roads_->surfaceByName(command.pavement);
            if (!surface.valid() || (!pavement.valid() && !command.pavement.empty() && command.pavement != "none")) {
                commandFailed(id, "no road surface '" + (surface.valid() ? command.pavement : command.surface) + "'");
                return;
            }
            std::vector<RoadVec> points;
            for (size_t i = 0; i + 1 < command.points.size(); i += 2) {
                points.push_back(RoadVec{command.points[i], command.points[i + 1]});
            }
            if (roads_->add(kind, surface, pavement, points, error) < 0) {
                commandFailed(id, error);
                return;
            }
            planRoadFloors();
            return;
        }
        case RoadAction::Remove: {
            if (roads_->segment(command.segment) == nullptr) {
                commandFailed(id, "no such road");
                return;
            }
            const std::vector<int> cells = roads_->cellsOf(command.segment);
            roads_->remove(command.segment);
            bool marked = false;
            for (const int i : cells) {
                const CellPos c = map_.cellAt(i);
                if (roads_->zoneAt(c) != RoadZone::None) continue;  // still part of another road
                const Entity site = construction_->siteAt(c);
                if (site != kNoEntity && construction_->isFloorPlan(site)) {
                    std::string ignored;
                    construction_->cancel(site, ignored);
                } else if (floors_->at(c).valid()) {
                    marked = designations_->set(c, DesignationKind::RemoveFloor) || marked;
                }
            }
            if (marked) {
                Event changed;
                changed.type = EventType::DesignationsChanged;
                events_.push_back(std::move(changed));
            }
            planRoadFloors();  // a junction that is now a plain road again
            return;
        }
        case RoadAction::Crossing:
            if (!roads_->addCrossing(command.segment, RoadVec{command.x, command.y}, error)) {
                commandFailed(id, error);
            }
            return;
        case RoadAction::Repair: {
            if (roads_->segment(command.segment) == nullptr) {
                commandFailed(id, "no such road");
                return;
            }
            // Craters and cells cracked past a quarter are dug up and laid again.
            for (const int i : roads_->needingRepair(command.segment, 64)) {
                const CellPos c = map_.cellAt(i);
                if (floors_->at(c).valid()) {
                    floors_->set(c, DefId{});
                }
                roads_->markDug(c);
            }
            planRoadFloors(command.segment);
            return;
        }
        case RoadAction::AutoRepair:
            if (roads_->segment(command.segment) == nullptr) {
                commandFailed(id, "no such road");
                return;
            }
            roads_->setAutoRepair(command.segment, command.on);
            if (command.on) planRoadFloors();
            return;
    }
}

int Sim::planRoadFloors(int repairing) {
    int planned = 0;
    const DefId bridge = defs_->idOf("Things", "Bridge");
    const DefId heavyBridge = defs_->idOf("Things", "HeavyBridge");
    bool designated = false;
    for (const int i : roads_->cells()) {
        const CellPos c = map_.cellAt(i);
        const RoadSegment* s = roads_->segment(roads_->segmentAt(c));
        if (s == nullptr) continue;
        if (roads_->crateredAt(c) && !s->autoRepair && s->id != repairing) continue;  // left broken until repaired
        if (construction_->siteAt(c) != kNoEntity) continue;    // planned already (or something else is)
        const Terrain t = map_.terrain(c);
        if (t == Terrain::Water || t == Terrain::ShallowWater) {
            // Over water the road runs on a bridge: a heavy one over deep water.
            if (map_.hasDeck(c)) continue;
            const DefId def = t == Terrain::Water ? heavyBridge : bridge;
            std::string error;
            if (def.valid() && construction_->placeBlueprint(def, DefId{}, c, Rot4::North, error) != kNoEntity) ++planned;
            continue;
        }
        DefId stuff;
        const DefId floor = roads_->floorWanted(c, &stuff);
        if (!floor.valid() || (floors_->at(c) == floor && floors_->stuffAt(c) == stuff)) continue;
        std::string error;
        const Entity plan = construction_->placeFloorPlan(floor, stuff, c, error);
        if (plan == kNoEntity) continue;
        ++planned;
        if (construction_->waitingForFloorRemoval(plan)) {
            designated = designations_->set(c, DesignationKind::RemoveFloor) || designated;
        }
    }
    if (designated) {
        Event changed;
        changed.type = EventType::DesignationsChanged;
        events_.push_back(std::move(changed));
    }
    return planned;
}

void Sim::stepRoads(size_t eventsFrom) {
    if (!roads_->any()) return;
    // Blasts: scorch, cracks, and a bomb's crater, whose floor goes at once.
    bool broke = false;
    for (size_t e = eventsFrom; e < events_.size(); ++e) {
        const Event& ev = events_[e];
        if (ev.type != EventType::Explosion || ev.cell.level != 0) continue;
        const bool cratering = ev.def.valid() && ev.def.value < defs_->size() && defs_->get(ev.def).has("explosion");
        const uint32_t seed = static_cast<uint32_t>(splitMix64(settings_.seed ^ static_cast<uint64_t>(time_.steps) ^ (e * 0x9E3779B9ULL)));
        for (const CellPos& c : roads_->blast(ev.x, ev.y, ev.amount, cratering, seed)) {
            const Entity site = construction_->siteAt(c);
            if (site != kNoEntity && construction_->isFloorPlan(site)) {
                std::string ignored;
                construction_->cancel(site, ignored);
            }
            if (floors_->at(c).valid()) floors_->set(c, DefId{});
            broke = true;
        }
    }
    if (broke) planRoadFloors();  // roads with repair on get their craters planned again
    // Floors laid: count what is built, and clear the cells laid again after a crater or a repair.
    // (A road planned or taken away counts as well: what is laid on a broken cell may be just what the new road wants.)
    const uint64_t seen = floors_->changes() + roads_->changes();  // both only grow
    if (seen != roadFloorsSeen_ || broke) {
        roadFloorsSeen_ = seen;
        for (const int i : roads_->brokenCells()) {
            const CellPos c = map_.cellAt(i);
            const DefId want = roads_->floorWanted(c);
            if (want.valid() && floors_->at(c) == want) roads_->relaid(c);
        }
        roads_->refreshBuilt([&](int i) {
            const CellPos c = map_.cellAt(i);
            if (map_.hasDeck(c)) return true;
            const DefId want = roads_->floorWanted(c);
            return want.valid() && floors_->at(c) == want;
        });
    }
    if (time_.steps % 2500 == 0) {
        roads_->weather();  // scorch fades, a little each game hour
    }
}

}  // namespace colony
