// On foot from one district of Thalassa into the next (docs/design/city-estates.md "From one district to the next"). In a joined world
// the maps lie side by side and crossTiles does it. In any other game each district is a map of its own, and whoever the player steers
// over the line down the middle of the boulevard comes out at the same place of the same boulevard on the next map.
#include "ColonySim/Sim.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

namespace {

constexpr int kCityLineSteps = 5;      // how often it looks: six times a real second at 1x
constexpr float kCityLineNear = 1.6f;  // metres from the map's side where one goes over
constexpr float kCityLineIn = 4.0f;    // and how far inside the next one comes out: not at once back again

}  // namespace

void Sim::stepCityLines() {
    if (settings_.world.visit || world_ == nullptr || time_.steps % kCityLineSteps != 0) {
        return;
    }
    Traveller t;
    district::LinkAsk::Next to;
    float x = 0.0f;
    float y = 0.0f;
    float size = 0.0f;
    for (const OtherMap& m : otherMaps_) {
        const Sim& map = *m.sim;
        const CityGround* const city = map.city_.get();
        if (city == nullptr || city->links.next.empty() || map.settings_.world.joined) {
            continue;
        }
        size = static_cast<float>(map.map_.width());
        const entt::registry& reg = map.things_->registry();
        for (const auto [e, pos] : reg.view<const PlayerControl, const Position>().each()) {
            if (map.health_->incapacitated(e) || map.riding_->of(e) != nullptr || map.aircraft_->ridden(e) != nullptr) {
                continue;
            }
            // One step on, over the side it stands at: whose tile is that?
            const float over = kCityLineNear;
            const float px = pos.x + (pos.x < over ? -over : pos.x > size - over ? over : 0.0f) - size * 0.5f;
            const float py = pos.y + (pos.y < over ? -over : pos.y > size - over ? over : 0.0f) - size * 0.5f;
            for (const district::LinkAsk::Next& n : city->links.next) {
                const float lx = px - static_cast<float>(n.x);
                const float ly = py - static_cast<float>(n.y);
                if (std::fabs(lx) < size * 0.5f && std::fabs(ly) < size * 0.5f) {
                    t = Traveller{m.sim.get(), m.tile, e};
                    to = n;
                    x = std::clamp(lx + size * 0.5f, kCityLineIn, size - kCityLineIn);
                    y = std::clamp(ly + size * 0.5f, kCityLineIn, size - kCityLineIn);
                }
            }
        }
    }
    std::string why;
    if (t.from == nullptr || !freeTraveller(t, why)) {
        return;
    }
    OtherMap* const made = makeOtherMap(to.tile, why);
    if (made == nullptr) {
        return;
    }
    Sim& map = *made->sim;
    CellPos spot;
    if (!map.freeSpotNear(CellPos{static_cast<int>(x), static_cast<int>(y), 0}, spot)) {
        return;
    }
    t.from->applyCommand(ControlPawnCommand{kNoEntity}, 0);
    const Entity arrived = enterMap(t, map, to.tile, spot, why);
    if (arrived == kNoEntity) {
        return;
    }
    map.putAt(arrived, spot);
    map.applyCommand(ControlPawnCommand{arrived}, 0);
}

}  // namespace colony
