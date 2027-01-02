// Dimensional doors, the Sim's side (docs/design/abilities.md "Dimensional door"): what they ask of the rest of the game.
#include "ColonySim/Animals.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Portals.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spells.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Things.h"

#include <cmath>
#include <memory>
#include <vector>

namespace colony {

namespace {

constexpr float kSimPortalPace = 0.13f;  // metres a step: whoever has no other way hurries
constexpr float kSimPortalBeast = 1.6f;  // metres an animal of body size 1 stands

}  // namespace

void Sim::setUpPortals() {
    portals_ = std::make_unique<PortalSystem>(
        PortalSystem::Parts{*things_, map_, *combat_, *health_, *levitate_, *parkour_, *flung_, *spells_, *flood_, pathfinder_, *defs_, time_});
    portals_->setEventLog(&events_);
    portals_->setHeld([this](Entity pawn) {
        const entt::registry& reg = things_->registry();
        const MartialMove* move = martial_->moveOf(pawn);
        return parkour_->busy(pawn) || pawnCarrier_->busy(pawn) || melee_->finisherOf(pawn) != nullptr ||
               reg.any_of<Executioner, ExecutionVictim>(pawn) ||  // the two of an execution stay on one side
               (move != nullptr && move->phase == MartialPhase::Go && martial_->carries(pawn) && move->ability != "Dash") ||
               (reg.all_of<Mover, Position>(pawn) && reg.get<Mover>(pawn).climbing(reg.get<Position>(pawn).level));
    });
    portals_->setSize([this](Entity pawn) { return animals_->body(pawn).side; }, [this](Entity pawn) {
        // An animal's back, higher than what water reckons with: a cow 2.5 m with its head, an elephant 3.2.
        const float size = animals_->bodySize(pawn);
        return size > 0.0f ? kSimPortalBeast * std::sqrt(size) : bodyHeightM(pawn);
    });
    portals_->setMoved([this](Entity pawn, bool way) {
        coverTaker_->leave(pawn);
        if (way) {
            return;  // on along the path they planned through it
        }
        const entt::registry& reg = things_->registry();
        if (reg.all_of<Fighter>(pawn)) {
            fighters_->replan(pawn);
        } else if (!reg.all_of<PlayerControl>(pawn)) {
            jobs_->interrupt(pawn, "went through a door in the air");
        }
    });
    portals_->setSeats([this] { riding_->sync(); });
    spells_->setPortals(portals_.get());
    spells_->setDarks([this](std::vector<DarkBall>& darks) { portals_->addDarks(darks); });
    combat_->setDoorway([this](float& x, float& y, float& z, float nx, float ny, float nz, float most, int& level) {
        return !portals_->pairs().empty() && portals_->carry(x, y, z, nx, ny, nz, most, level);
    });
    pathfinder_.setDoorway([this](CellPos start, CellPos goal, std::vector<CellPos>& out) {
        return !portals_->pairs().empty() && portals_->wayThrough(start, goal, kSimPortalPace, out);
    });
}

}  // namespace colony
