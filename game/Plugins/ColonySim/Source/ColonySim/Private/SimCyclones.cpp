// Twisters and cyclones, the Sim's side (docs/design/cyclone.md): the events with their warning, the weather that comes with them,
// where people take shelter, and the commands of the developer panel.
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Events.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Random.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/SpawnWish.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kSimCycloneHour = 120.0f;  // real seconds in a game hour of steps, at 1x

const char* simCycloneSide(float dirX, float dirY) {
    // Where it comes from: the way it goes, turned round. y points north.
    const float x = -dirX, y = -dirY;
    const char* names[8] = {"the east", "the north-east", "the north", "the north-west", "the west", "the south-west", "the south", "the south-east"};
    const float ways[8][2] = {{1.0f, 0.0f}, {0.7071f, 0.7071f}, {0.0f, 1.0f}, {-0.7071f, 0.7071f}, {-1.0f, 0.0f}, {-0.7071f, -0.7071f}, {0.0f, -1.0f}, {0.7071f, -0.7071f}};
    int best = 0;
    for (int i = 1; i < 8; ++i) {
        if (x * ways[i][0] + y * ways[i][1] > x * ways[best][0] + y * ways[best][1]) {
            best = i;
        }
    }
    return names[best];
}

std::string simCycloneTime(float seconds) {
    const float hours = seconds / kSimCycloneHour;
    if (hours < 0.9f) {
        return "about " + std::to_string(std::max(10, static_cast<int>(hours * 6.0f + 0.5f) * 10)) + " minutes";
    }
    const int whole = std::max(1, static_cast<int>(hours + 0.5f));
    return "about " + std::to_string(whole) + (whole == 1 ? " hour" : " hours");
}

}  // namespace

void Sim::setUpCyclones(uint64_t seed) {
    cyclones_ = std::make_unique<CycloneSystem>(*things_, map_, *combat_, *flung_, *thrown_, *plants_, *rooms_, *defs_, time_);
    cyclones_->setEventLog(&events_);
    jobs_->setGale([this](CellPos cell) { return cyclones_->gale(cell) || volcano_->threatens(cell); },
                   [this](CellPos cell, bool strong) {
                       // From lava to anywhere well clear of it (volcano.md); from a storm under a roof.
                       if (!volcano_->safe(cell)) {
                           return false;
                       }
                       if (!cyclones_->weatherOn()) {
                           return true;
                       }
                       if (map_.roof(cell) == Roof::None) {
                           return false;
                       }
                       const RoomId room = rooms_->roomAtLast(cell);
                       return room != kNoRoom && !rooms_->room(room).outdoors() && (!strong || cyclones_->roofBears(cell) >= cyclones_->rules().roofLeast * 1.8f);
                   });
    spells_->setTwister([this](const SpellCast& cast, const SpellNumbers& n) {
        const Position& at = things_->registry().get<Position>(cast.caster);
        CycloneStorm c;
        c.kind = CycloneKind::Twister;
        c.x = cast.aimX;
        c.y = cast.aimY;
        c.dirX = cast.aimX - at.x;
        c.dirY = cast.aimY - at.y;
        c.core = n.stormCore;
        c.outer = n.stormOuter;
        c.peak = n.stormPeak;
        c.travel = n.stormTravel;
        c.life = n.life;
        c.caster = cast.caster;
        c.seed = static_cast<uint32_t>(splitMix64(static_cast<uint64_t>(time_.steps) ^ (static_cast<uint64_t>(entt::to_integral(cast.caster)) << 32)));
        cyclones_->start(c);
    });
    // Singularities pull with the same rules for what flies and what stands (abilities.md "Singularity").
    gravity_ = std::make_unique<GravitySystem>(*things_, map_, *combat_, *health_, *flung_, *thrown_, *cyclones_, *plants_, *rooms_, *defs_, time_);
    gravity_->setEventLog(&events_);
    gravity_->setUnseat([this](Entity pawn) { riding_->throwOff(pawn); });
    spells_->setGravity([this](const SpellCast& cast, const SpellNumbers& n) {
        GravityWell w;
        w.x = cast.aimX;
        w.y = cast.aimY;
        w.level = cast.level;
        w.core = n.stormCore;
        w.reach = n.stormOuter;
        w.peak = n.stormPeak;
        w.life = n.life;
        w.caster = cast.caster;
        w.seed = static_cast<uint32_t>(splitMix64(static_cast<uint64_t>(time_.steps) ^ (static_cast<uint64_t>(entt::to_integral(cast.caster)) << 32) ^ 0x57454C4CULL));
        gravity_->open(w);
    });
    // Shockwaves, blast waves and dragon's breath push by the same rules (abilities.md "Shockwave").
    surge_ = std::make_unique<SurgeSystem>(*things_, map_, *combat_, *health_, *flung_, *thrown_, *cyclones_, *fire_, *plants_, *defs_, time_);
    surge_->setEventLog(&events_);
    surge_->setUnseat([this](Entity pawn) { riding_->throwOff(pawn); });
    surge_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t) { return parcelStops(x0, y0, z0, x1, y1, z1, by, t); });
    surge_->setOwn([this](Entity caster, Entity thing) {
        const entt::registry& reg = things_->registry();
        if (reg.valid(caster) && reg.get<Thing>(thing).category == ThingCategory::Pawn) {
            return fighters_->sideOf(caster) == fighters_->sideOf(thing);
        }
        return !(reg.valid(caster) && fighters_->foes(caster, thing)) && (towns_ == nullptr || towns_->ownerOf(static_cast<uint64_t>(entt::to_integral(thing))) == 0);
    });
    surge_->setOwnGround([this](Entity, CellPos cell) {
        // Fire spreads: none is laid within two metres of anything of theirs.
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const CellPos near{cell.x + dx, cell.y + dy, cell.level};
                if (map_.inBounds(near) && (map_.buildingAt(near) != kNoEntity || !things_->itemsAt(near).empty())) {
                    return true;
                }
            }
        }
        return false;
    });
    spells_->setSurge(surge_.get());
    // Meteors go through what people built and burst on the ground (abilities.md "Meteor").
    meteors_ = std::make_unique<MeteorSystem>(*things_, map_, *combat_, *health_, *flung_, *thrown_, *fire_, *floors_, *rooms_, *roofCollapse_, *plants_, *defs_, time_);
    meteors_->setEventLog(&events_);
    meteors_->setUnseat([this](Entity pawn) { riding_->throwOff(pawn); });
    meteors_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, float& t) {
        return shieldStops(x0, y0, z0, x1, y1, z1, by, 1.0f, damage, t, FieldFlyer::Shell);
    });
    spells_->setMeteor(
        [this](const SpellCast& cast, const SpellNumbers& n) {
            const Position* at = things_->exists(cast.caster) ? things_->registry().try_get<Position>(cast.caster) : nullptr;
            const uint32_t roll = static_cast<uint32_t>(splitMix64(static_cast<uint64_t>(time_.steps) ^ (static_cast<uint64_t>(entt::to_integral(cast.caster)) << 32) ^ 0x4D455445ULL));
            meteors_->call(cast.caster, cast.aimX, cast.aimY, cast.level, at != nullptr ? cast.aimX - at->x : 0.0f, at != nullptr ? cast.aimY - at->y : 0.0f,
                           static_cast<float>(n.life) / meteor::kStepsASecond, n.radius[1], n.damage[1], n.damageType.valid() ? defs_->get(n.damageType).defName() : std::string(), roll);
        },
        [this](float x, float y, int& level, float& z, std::string& why) { return meteors_->canCall(x, y, level, z, why); });
    for (const CycloneKind kind : {CycloneKind::Twister, CycloneKind::Cyclone}) {
        const std::string name = kind == CycloneKind::Twister ? "Twister" : "Cyclone";
        narrator_->setWorker(name, [this, seed, kind](IncidentFiring& f) {
            if (disasters_->isActive(DisasterKind::Cyclone)) {
                f.error = "one is on already";
                return false;
            }
            cyclones_->endWeather();  // one that was cleared this moment dies down beside the new one
            // It comes for the colony, and misses by a little: over the middle of where its people are.
            float mx = 0.0f, my = 0.0f;
            int people = 0;
            for (const auto [e, colonist, at] : things_->registry().view<const Colonist, const Position>().each()) {
                (void)e;
                (void)colonist;
                mx += at.x;
                my += at.y;
                ++people;
            }
            if (people == 0) {
                f.error = "there is no colony";
                return false;
            }
            mx /= static_cast<float>(people);
            my /= static_cast<float>(people);
            // Its own rolls, from the time: it changes no other roll in the game.
            const uint64_t mix = splitMix64(seed ^ static_cast<uint64_t>(time_.steps) ^ 0x43594C4F4E45ULL);
            const auto unit = [mix](int shift) { return static_cast<float>((mix >> shift) & 0xFFFu) / 4095.0f; };
            const CycloneRules& rules = cyclones_->rules();
            CycloneSize size = kind == CycloneKind::Twister ? rules.twister : rules.cyclone;
            const SpawnWish* wish = narrator_->wish();
            const std::string way = wish != nullptr ? wish->way : std::string();
            const float* scale = way == "SmallStorm" ? rules.small : way == "GreatStorm" ? rules.great : nullptr;
            const float grow = scale != nullptr ? scale[0] : 0.8f + 0.4f * unit(0);
            const float blow = scale != nullptr ? scale[1] : 0.9f + 0.2f * unit(12);
            CycloneStorm c;
            c.kind = kind;
            c.core = size.core * grow;
            c.outer = size.outer * grow;
            c.peak = size.peak * blow;
            c.travel = size.travel;
            c.crosses = true;
            c.weather = true;
            c.spin = 1.0f;
            c.seed = static_cast<uint32_t>(mix >> 32);
            const int edge = wish != nullptr && wish->edge >= 0 ? wish->edge : static_cast<int>(mix % 4u);
            const float lean = unit(24) - 0.5f;  // up to 27 degrees off straight across
            const float from[4][2] = {{0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {-1.0f, 0.0f}};  // north, east, south, west
            float dx = -from[edge][0] - from[edge][1] * lean, dy = -from[edge][1] + from[edge][0] * lean;
            const float len = std::sqrt(dx * dx + dy * dy);
            dx /= len;
            dy /= len;
            if (wish != nullptr && wish->hasCell) {
                mx = static_cast<float>(wish->cell.x) + 0.5f;
                my = static_cast<float>(wish->cell.y) + 0.5f;
            } else {
                // The hard wind passes over, the eye beside them: at most two cores off.
                const float miss = (unit(36) - 0.5f) * 4.0f * c.core;
                mx -= dy * miss;
                my += dx * miss;
            }
            // Back along its course until the whole of it is off the map.
            const float w = static_cast<float>(map_.width()), h = static_cast<float>(map_.height());
            float back = 0.0f;
            while (back < 4000.0f && mx - dx * back > -c.outer && my - dy * back > -c.outer && mx - dx * back < w + c.outer && my - dy * back < h + c.outer) {
                back += 5.0f;
            }
            c.x = mx - dx * back;
            c.y = my - dy * back;
            c.dirX = dx;
            c.dirY = dy;
            c.wait = static_cast<int>(size.warnHours * kSimCycloneHour * 30.0f);
            const float first = std::max(0.0f, back - c.outer) / std::max(0.5f, c.travel) + static_cast<float>(c.wait) / 30.0f;
            const float across = (back + std::sqrt(w * w + h * h) + 2.0f * c.outer) / std::max(0.5f, c.travel) + static_cast<float>(c.wait) / 30.0f;
            if (cyclones_->start(c) == 0) {
                f.error = "there are too many storms already";
                return false;
            }
            disasters_->begin(DisasterKind::Cyclone, static_cast<double>(across / kSimCycloneHour) + 1.0);
            const int kmh = static_cast<int>(c.peak * 3.6f / 10.0f + 0.5f) * 10;
            const std::string side = simCycloneSide(dx, dy);
            if (kind == CycloneKind::Twister) {
                f.text = "A twister is coming down from " + side + ", winds of " + std::to_string(kmh) + " km/h in a funnel " + std::to_string(static_cast<int>(2.0f * c.core + 0.5f)) +
                         " metres wide. It is " + simCycloneTime(first) + " off. Get out of its way: it picks up whatever isn't nailed down, and thin walls with it.";
            } else {
                f.text = "A cyclone is coming from " + side + ", winds of " + std::to_string(kmh) + " km/h. The first of it is " + simCycloneTime(first) +
                         " off. It takes roofs first, then wooden walls. Get everybody under a stone or steel roof, and bring in whatever lies about. When it goes quiet that is only the eye: the other side of the storm is still to come.";
            }
            f.hasCell = true;
            f.cell = CellPos{std::clamp(static_cast<int>(mx), 0, map_.width() - 1), std::clamp(static_cast<int>(my), 0, map_.height() - 1), 0};
            return true;
        });
    }
}

void Sim::stepCyclones() {
    const bool before = cyclones_->weatherOn();
    if (before && !disasters_->isActive(DisasterKind::Cyclone)) {
        cyclones_->endWeather();  // cleared from the developer menu
    }
    if (before && time_.steps % 30 == 0) {
        // Its own rain and cloud, from when it sets off.
        const bool near = std::any_of(cyclones_->storms().begin(), cyclones_->storms().end(), [](const CycloneStorm& c) { return c.weather && c.wait == 0 && c.fade == 0; });
        if (near && time_.steps % 9000 == 0) {
            weather_->force("RainyThunderstorm", 6.0);
        } else if (near && weather_->current().valid() && defs_->get(weather_->current()).defName() != "RainyThunderstorm") {
            weather_->force("RainyThunderstorm", 6.0);
        }
    }
    cyclones_->step(rng_);
    gravity_->step(rng_);
    surge_->step(rng_);
    meteors_->step(rng_);
    if (before && !cyclones_->weatherOn()) {
        disasters_->endNow(DisasterKind::Cyclone);
    }
}

void Sim::applyCycloneCommand(const CycloneCommand& command, uint64_t id) {
    if (!std::isfinite(command.x + command.y + command.dirX + command.dirY + command.core + command.peak + command.travel + command.seconds)) {
        commandFailed(id, "that is no storm");
        return;
    }
    if (command.action == CycloneAction::End) {
        bool any = false;
        const std::vector<CycloneStorm> on = cyclones_->storms();
        for (const CycloneStorm& c : on) {
            if (command.id == 0 || c.id == command.id) {
                any = cyclones_->end(c.id) || any;
            }
        }
        if (!any) {
            commandFailed(id, "there is no such storm");
        }
        return;
    }
    if (command.action == CycloneAction::Change) {
        if (!cyclones_->change(command.id, command.core, command.peak, command.travel, command.dirX, command.dirY)) {
            commandFailed(id, "there is no such storm");
        }
        return;
    }
    if (command.kind < 0 || command.kind > static_cast<int>(CycloneKind::Cyclone)) {
        commandFailed(id, "that is no storm");
        return;
    }
    const CycloneKind kind = static_cast<CycloneKind>(command.kind);
    const CycloneSize& size = kind == CycloneKind::Twister ? cyclones_->rules().twister : cyclones_->rules().cyclone;
    CycloneStorm c;
    c.kind = kind;
    c.core = command.core >= 0.0f ? command.core : size.core;
    c.outer = std::max(1.5f * c.core, size.outer * c.core / std::max(0.1f, size.core));
    c.peak = command.peak >= 0.0f ? command.peak : size.peak;
    c.travel = command.travel >= 0.0f ? command.travel : size.travel;
    c.life = static_cast<int>((command.seconds >= 0.0f ? std::min(command.seconds, 3600.0f) : std::max(20.0f, size.seconds)) * 30.0f);
    c.crosses = command.crosses;
    c.x = command.x;
    c.y = command.y;
    c.dirX = command.dirX;
    c.dirY = command.dirY;
    c.seed = static_cast<uint32_t>(splitMix64(static_cast<uint64_t>(time_.steps) ^ (id << 32)));
    if (cyclones_->start(c) == 0) {
        commandFailed(id, "there are too many storms already");
    }
}

void Sim::writeCyclones(Snapshot& out) const {
    out.cyclones = cyclones_->storms();
    out.wells = gravity_->wells();
    surge_->write(out.surges);
    out.meteors = meteors_->all();
}

}  // namespace colony
