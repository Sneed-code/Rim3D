// The volcano and lava, the Sim's side (docs/design/volcano.md): where the mountain stands, the events with their warning, the ash,
// who gets out of the way, and the commands of the developer panel.
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/SpawnWish.h"
#include "ColonySim/Things.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace colony {

namespace {

constexpr float kSimVolcanoHour = 3600.0f;  // steps in a game hour

int64_t simVolcanoSteps(float seconds) { return seconds >= 0.0f ? static_cast<int64_t>(std::min(seconds, 100000.0f) * 30.0f) : -1; }

// The middle of where the colony's people are; false without any.
bool simVolcanoPeople(const entt::registry& reg, float& x, float& y) {
    float sx = 0.0f, sy = 0.0f;
    int n = 0;
    for (const auto [e, colonist, at] : reg.view<const Colonist, const Position>().each()) {
        (void)e;
        (void)colonist;
        sx += at.x;
        sy += at.y;
        ++n;
    }
    if (n == 0) {
        return false;
    }
    x = sx / static_cast<float>(n);
    y = sy / static_cast<float>(n);
    return true;
}

}  // namespace

VolcanoShape standingVolcano(int mapSize, uint64_t seed) {
    VolcanoShape v;
    v.on = true;
    v.x = v.y = 0.5f * static_cast<float>(mapSize);
    v.seed = seed;
    // Smaller on a small map (the test scenes), so that its foot is on it.
    const float scale = std::min(1.0f, 0.5f * static_cast<float>(mapSize) / v.reach());
    v.base *= scale;
    v.height *= scale;
    v.crater *= std::max(0.45f, scale);
    v.depth *= std::max(0.45f, scale);
    return v;
}

// Where the mountain stands seen from this map, once the land past the edge is known.
void Sim::placeVolcano() {
    if (settings_.volcano && settings_.land == nullptr) {
        volcano_->setShape(settings_.flatMap ? VolcanoShape{} : standingVolcano(map_.width(), map_.seed()));
        return;
    }
    if (outerLand_ == nullptr) {
        return;
    }
    if (settings_.land != nullptr) {
        // A tile of the joined world: the colony's mountain, in this map's own metres.
        VolcanoShape v = settings_.land->settings().volcano;
        v.x -= static_cast<float>(settings_.landX);
        v.y -= static_cast<float>(settings_.landY);
        v.ground -= settings_.landZ;
        volcano_->setShape(v);
        return;
    }
    const int tile = world_ && site_ ? world_->reservedTile("volcano") : -1;
    if (tile < 0 || tile == site_->tile || settings_.world.visit) {
        return;
    }
    VolcanoShape v;
    v.on = true;
    v.seed = splitMix64(site_->mapSeed ^ 0x564F4C43414E4FULL);
    int x = 0, y = 0, size = 0;
    const bool joined = tilePlace(tile, x, y, size);
    if (joined) {
        v.x = static_cast<float>(x) + 0.5f * static_cast<float>(size);
        v.y = static_cast<float>(y) + 0.5f * static_cast<float>(size);
    } else {
        // Drawn on the horizon, where that tile is drawn and as big as its distance asks for.
        const double span = outerLand_->settings().tileSpanM;
        const float grow = static_cast<float>(std::clamp(span / 1000.0, 1.0, 3.0));
        int dx = world_->tileX(tile) - world_->tileX(site_->tile);
        dx = dx > world_->width() / 2 ? dx - world_->width() : dx < -world_->width() / 2 ? dx + world_->width() : dx;
        const int dy = world_->tileY(tile) - world_->tileY(site_->tile);
        if (std::abs(dx) > 8 || std::abs(dy) > 8) {
            return;  // on the other side of the world
        }
        v.x = 0.5f * static_cast<float>(map_.width()) + static_cast<float>(dx * span);
        v.y = 0.5f * static_cast<float>(map_.height()) + static_cast<float>(dy * span);
        v.base *= grow;
        v.height *= grow;
        v.crater *= grow;
        v.depth *= grow;
    }
    const OuterLandPoint p = outerLand_->at(static_cast<double>(v.x), static_cast<double>(v.y));
    const float sea = outerLand_->seaLevel();
    v.ground = std::max(p.ground - p.rockTop, std::isnan(sea) ? -1.0e6f : sea + 3.0f);
    outerLand_->setVolcano(v);
    volcano_->setShape(v);
    if (joined) {
        volcano_->setFar(x, y, size, [this, x, y](int cx, int cy) {
            const OuterLandPoint at = outerLand_->at(static_cast<double>(x + cx), static_cast<double>(y + cy));
            LavaField::Floor f;
            f.height = at.ground;
            if (at.hasWater()) {
                f.water = at.waterLevel;
            }
            return f;
        });
    }
}

void Sim::setUpVolcano(uint64_t seed) {
    volcano_ = std::make_unique<VolcanoSystem>(*things_, map_, *combat_, *fire_, *plants_, *floors_, *defs_, time_);
    volcano_->setEventLog(&events_);
    narrator_->setWorker("VolcanoErupts", [this, seed](IncidentFiring& f) {
        if (!volcano_->shape().on) {
            f.error = "there is no volcano near here";
            return false;
        }
        if (volcano_->state().phase != VolcanoPhase::Quiet || disasters_->isActive(DisasterKind::Eruption)) {
            f.error = "it is awake already";
            return false;
        }
        const uint64_t mix = splitMix64(seed ^ static_cast<uint64_t>(time_.steps) ^ 0x455255505453ULL);
        const auto unit = [mix](int shift) { return static_cast<float>((mix >> shift) & 0xFFFu) / 4095.0f; };
        const SpawnWish* wish = narrator_->wish();
        const std::string way = wish != nullptr ? wish->way : std::string();
        // Most of them are middling; one in eight is a great one.
        const VolcanoRules& rules = volcano_->rules();
        const float power = way == "SmallEruption" ? rules.small : way == "GreatEruption" ? rules.great : unit(0) > 0.875f ? rules.great : 0.6f + 0.7f * unit(12);
        if (!volcano_->erupt(power, -1, -1, static_cast<uint32_t>(mix >> 32))) {
            f.error = "it stays asleep";
            return false;
        }
        const VolcanoState& s = volcano_->state();
        disasters_->begin(DisasterKind::Eruption, static_cast<double>(static_cast<float>(s.left + s.erupts) / kSimVolcanoHour) + 1.0);
        const int hours = std::max(1, static_cast<int>(static_cast<float>(s.left) / kSimVolcanoHour + 0.5f));
        f.text = "The mountain has started to rumble, and there is smoke over the crater that wasn't there yesterday. Going by the shaking it will blow in about " +
                 std::to_string(hours) + (hours == 1 ? " hour" : " hours") +
                 ". Lava runs downhill and stops for nothing that burns, so anybody on or below the mountain should be somewhere else by then. Here it will rain ash: " +
                 "get people under a roof" + (power >= 1.5f ? ", a solid one. This is going to be a big one, and big ones throw rocks." : ".");
        f.hasCell = false;
        return true;
    });
    narrator_->setWorker("LavaFissure", [this, seed](IncidentFiring& f) {
        float x = 0.0f, y = 0.0f;
        const uint64_t mix = splitMix64(seed ^ static_cast<uint64_t>(time_.steps) ^ 0x464953535552ULL);
        const auto unit = [mix](int shift) { return static_cast<float>((mix >> shift) & 0xFFFu) / 4095.0f; };
        const SpawnWish* wish = narrator_->wish();
        const std::string way = wish != nullptr ? wish->way : std::string();
        const float grow = way == "SmallEruption" ? 0.5f : way == "GreatEruption" ? 3.0f : 1.0f;
        if (wish != nullptr && wish->hasCell) {
            x = static_cast<float>(wish->cell.x) + 0.5f;
            y = static_cast<float>(wish->cell.y) + 0.5f;
        } else {
            if (!simVolcanoPeople(things_->registry(), x, y)) {
                f.error = "there is no colony";
                return false;
            }
            const float turn = unit(0) * 6.2831853f, out = 45.0f + 30.0f * unit(12);
            x = std::clamp(x + std::cos(turn) * out, 6.0f, static_cast<float>(map_.width()) - 6.0f);
            y = std::clamp(y + std::sin(turn) * out, 6.0f, static_cast<float>(map_.height()) - 6.0f);
        }
        const VolcanoRules& rules = volcano_->rules();
        LavaVent v;
        v.x = x;
        v.y = y;
        v.dirX = std::cos(unit(24) * 3.1415927f);
        v.dirY = std::sin(unit(24) * 3.1415927f);
        v.length = rules.fissureLength * std::sqrt(grow);
        v.rate = rules.fissureRate * grow;
        v.left = static_cast<int64_t>((rules.fissureHours[0] + (rules.fissureHours[1] - rules.fissureHours[0]) * unit(36)) * kSimVolcanoHour);
        if (volcano_->openVent(v) == 0) {
            f.error = "the ground holds there";
            return false;
        }
        f.text = "The ground has split open and lava is coming out of it. It goes downhill, burns what burns and leaves rock behind. Stone walls hold it off for a while. Wooden ones don't.";
        f.hasCell = true;
        f.cell = CellPos{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
        return true;
    });
}

void Sim::stepVolcano() {
    const VolcanoPhase before = volcano_->state().phase;
    const bool own = !settings_.world.visit;
    if (own && volcano_->awake() && before == VolcanoPhase::Restless && !disasters_->isActive(DisasterKind::Eruption)) {
        disasters_->begin(DisasterKind::Eruption, static_cast<double>(static_cast<float>(volcano_->state().left + volcano_->state().erupts) / kSimVolcanoHour) + 1.0);
    }
    if (own && volcano_->awake() && before == VolcanoPhase::Erupting && !disasters_->isActive(DisasterKind::Eruption)) {
        volcano_->end();  // cleared from the developer menu
    }
    volcano_->setFarOn(own && world_ && otherMap(world_->reservedTile("volcano")) == nullptr);
    volcano_->step(rng_);
    const VolcanoState& s = volcano_->state();
    if (own && before == VolcanoPhase::Restless && s.phase == VolcanoPhase::Erupting) {
        // It rains ash wherever the colony looks at it from, for longer than it erupts.
        const VolcanoRules& rules = volcano_->rules();
        const float share = std::clamp((s.power - 0.4f) / 1.6f, 0.0f, 1.0f);
        disasters_->begin(DisasterKind::VolcanicAsh, static_cast<double>(24.0f * (rules.ashDays[0] + (rules.ashDays[1] - rules.ashDays[0]) * share)));
        if (s.power >= 1.8f) {
            disasters_->begin(DisasterKind::VolcanicWinter, static_cast<double>(24.0f * rules.winterDays));
        }
    }
    if (own && s.phase == VolcanoPhase::Erupting && s.power >= 1.5f && !volcano_->here()) {
        // A great one throws rocks as far as the colony, a shower of them every couple of hours.
        const int64_t every = std::max<int64_t>(600, static_cast<int64_t>(volcano_->rules().debrisEveryHours * kSimVolcanoHour));
        float x = 0.0f, y = 0.0f;
        if ((s.erupts - s.left) % every == 900 && simVolcanoPeople(things_->registry(), x, y)) {
            const int* n = volcano_->rules().debris;
            volcano_->debris(x, y, n[0] + static_cast<int>(rng_.below(static_cast<uint32_t>(n[1] - n[0] + 1))), rng_);
        }
    }
    if (own && before != VolcanoPhase::Quiet && !volcano_->awake()) {
        disasters_->endNow(DisasterKind::Eruption);
    }
}

void Sim::applyVolcanoCommand(const VolcanoCommand& c, uint64_t id) {
    if (!std::isfinite(c.power + c.lava + c.bombs + c.ash + c.warn + c.seconds + c.x + c.y + c.dirX + c.dirY + c.length)) {
        commandFailed(id, "that is no eruption");
        return;
    }
    switch (c.action) {
        case VolcanoAction::Erupt: {
            const uint32_t seed = static_cast<uint32_t>(splitMix64(static_cast<uint64_t>(time_.steps) ^ (id << 32)));
            if (!volcano_->erupt(c.power >= 0.0f ? c.power : 1.0f, simVolcanoSteps(c.warn), simVolcanoSteps(c.seconds), seed)) {
                commandFailed(id, volcano_->shape().on ? "it is awake already" : "there is no volcano near here");
                return;
            }
            volcano_->change(-1.0f, c.lava, c.bombs, c.ash);
            return;
        }
        case VolcanoAction::Change:
            if (!volcano_->change(c.power, c.lava, c.bombs, c.ash)) {
                commandFailed(id, "the volcano is asleep");
            }
            return;
        case VolcanoAction::End:
            if (!volcano_->end()) {
                commandFailed(id, "the volcano is asleep");
            }
            return;
        case VolcanoAction::Fissure: {
            const VolcanoRules& rules = volcano_->rules();
            LavaVent v;
            v.x = c.x;
            v.y = c.y;
            v.dirX = c.dirX;
            v.dirY = c.dirY;
            v.length = c.length >= 0.0f ? c.length : rules.fissureLength;
            v.rate = c.lava >= 0.0f ? c.lava : rules.fissureRate;
            v.left = c.seconds >= 0.0f ? simVolcanoSteps(c.seconds) : static_cast<int64_t>(rules.fissureHours[0] * kSimVolcanoHour);
            if (volcano_->openVent(v) == 0) {
                commandFailed(id, "the ground holds there");
            }
            return;
        }
        case VolcanoAction::Freeze:
            volcano_->closeVent(0);
            volcano_->freeze();
            return;
    }
}

void Sim::writeVolcano(Snapshot& out) const {
    out.volcanoShape = volcano_->shape();
    out.volcano = volcano_->state();
    out.lavaVents = volcano_->vents();
    out.lavaBombs = volcano_->bombs();
}

}  // namespace colony
