// The colony's own starship: its dock, sections, reactor and fuel (docs/design/starship.md).
#include "ColonySim/Starship.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Ship.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

bool starshipSay(std::string* why, const std::string& text) {
    if (why != nullptr) {
        *why = text;
    }
    return false;
}

}  // namespace

const char* starshipStageName(StarshipStage stage) {
    switch (stage) {
        case StarshipStage::None: return "None";
        case StarshipStage::Building: return "Building";
        case StarshipStage::Cold: return "Cold";
        case StarshipStage::WarmingUp: return "WarmingUp";
        case StarshipStage::Ready: return "Ready";
        case StarshipStage::Jumped: return "Jumped";
    }
    return "?";
}

StarshipRules StarshipRules::read(const DefDatabase& defs) {
    StarshipRules r;
    const ShipRules warm = ShipRules::read(defs);  // RimWorld's activation, the same for every ship
    r.warmUpDays = warm.activationDays;
    r.waveFirstHours = warm.waveFirstHours;
    r.waveIntervalHours = warm.waveIntervalHours;
    r.waveFactor = warm.wavePointsFactor;
    r.waveFactions = warm.waveFactions;
    const Def* d = defs.find("Rules", "StarshipRules");
    if (d == nullptr) {
        return r;
    }
    r.craft = d->text("craft");
    r.battery = d->text("battery");
    r.dockLong = static_cast<int>(d->integer("dockLong", r.dockLong));
    r.dockShort = static_cast<int>(d->integer("dockShort", r.dockShort));
    r.lastSiegeHours = d->number("lastSiegeHours", r.lastSiegeHours);
    const auto real = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(d->number(key, value))); };
    real("lastSiegeFactor", r.lastSiegeFactor);
    real("fuelMax", r.fuelMax);
    real("fuelPerSecond", r.fuelPerSecond);
    real("fuelPerTile", r.fuelPerTile);
    real("fuelOrbit", r.fuelOrbit);
    real("fuelLanding", r.fuelLanding);
    real("fuelTakeOff", r.fuelTakeOff);
    real("grounded", r.grounded);
    real("limp", r.limp);
    real("patchPerHour", r.patchPerHour);
    real("blindRange", r.blindRange);
    real("refitHours", r.refitHours);
    real("refitHealth", r.refitHealth);
    real("gunRange", r.gunRange);
    for (size_t i = 0; i < d->count("sections"); ++i) {
        const std::string row = "sections." + std::to_string(i) + ".";
        StarshipSection s;
        s.name = d->text((row + "name").c_str());
        s.label = d->text((row + "label").c_str(), s.name.c_str());
        s.units = std::max(1, static_cast<int>(d->integer((row + "units").c_str(), 1)));
        s.attack = static_cast<float>(d->number((row + "attack").c_str(), 0.0));
        for (size_t n = 0; n < d->count((row + "needs").c_str()); ++n) {
            const std::string need = d->textAt((row + "needs").c_str(), n);
            for (size_t k = 0; k < r.sections.size(); ++k) {  // only sections listed before it
                if (r.sections[k].name == need) {
                    s.needs.push_back(k);
                }
            }
        }
        r.sections.push_back(std::move(s));
    }
    return r;
}

StarshipSystem::StarshipSystem(Things& things, RaidSystem& raids, StarPortSystem& ports, AircraftSystem& aircraft, const DefDatabase& defs,
                               const GameTime& time)
    : things_(things), raids_(raids), ports_(ports), aircraft_(aircraft), defs_(defs), time_(time), rules_(StarshipRules::read(defs)) {
    state_.done.assign(rules_.sections.size(), 0);
    craftDef_ = defs.idOf("Things", rules_.craft);
    std::string error;
    if (battery_.load(defs, rules_.battery, error)) {
        const Def& ship = *defs.find("Ships", rules_.battery);
        for (size_t i = 0; i < battery_.gunCount(); ++i) {
            pilotGuns_.push_back(ship.flag(("guns." + std::to_string(i) + ".pilot").c_str()));
            guardGuns_.push_back(ship.flag(("guns." + std::to_string(i) + ".guards").c_str()));
            gunItems_.push_back(defs.idOf("Things", defs.find("ShipGuns", battery_.kindOf(i).defName)->text("like")));
        }
    }
}

int StarshipSystem::sectionIndex(const std::string& name) const {
    for (size_t i = 0; i < rules_.sections.size(); ++i) {
        if (rules_.sections[i].name == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool StarshipSystem::whole(size_t section) const { return state_.done[section] >= rules_.sections[section].units; }

bool StarshipSystem::holdsDock(float x, float y) const {
    if (state_.stage != StarshipStage::Building) {
        return false;
    }
    const float reach = static_cast<float>(rules_.dockShort) * 0.5f;
    return std::hypot(x - state_.dockX, y - state_.dockY) < reach;
}

bool StarshipSystem::isShipWork(const Recipe& recipe) {
    return !recipe.starshipSection.empty() || recipe.starshipFuel > 0.0f || recipe.starshipMend > 0.0f;
}

bool StarshipSystem::canWork(Entity bench, const Recipe& recipe, std::string* why) const {
    if (!isShipWork(recipe)) {
        return true;
    }
    StarPad pad;
    if (!ports_.padOf(bench, pad)) {
        return starshipSay(why, "no landing pad by the dock's crane");
    }
    if (recipe.starshipSection.empty()) {
        const Aircraft* ship = state_.craftMap < 0 ? aircraft_.find(state_.craft) : nullptr;
        if (ship == nullptr || ship->phase != AircraftPhase::Parked || !pad.contains(ship->x, ship->y)) {
            return starshipSay(why, "the starship isn't standing on this dock");
        }
        if (recipe.starshipFuel > 0.0f) {
            return state_.fuel + recipe.starshipFuel <= rules_.fuelMax || starshipSay(why, "its tanks are full");
        }
        return ship->hp < aircraft_.spec(ship->def)->maxHp - 0.01f || !partsWhole() || starshipSay(why, "its hull is whole");
    }
    const int index = sectionIndex(recipe.starshipSection);
    if (index < 0) {
        return starshipSay(why, "the ship has no such section");
    }
    if (state_.stage != StarshipStage::None && state_.stage != StarshipStage::Building) {
        return starshipSay(why, "the ship is built");
    }
    const int across = pad.maxX - pad.minX + 1;
    const int along = pad.maxY - pad.minY + 1;
    if (std::max(across, along) < rules_.dockLong || std::min(across, along) < rules_.dockShort) {
        return starshipSay(why, "the dock is too small: it takes " + std::to_string(rules_.dockLong) + " x " + std::to_string(rules_.dockShort) + " m of pad");
    }
    if (state_.stage == StarshipStage::Building && !pad.contains(state_.dockX, state_.dockY)) {
        return starshipSay(why, "the ship is being built on another dock");
    }
    if (state_.stage == StarshipStage::None && ports_.onPad(pad) != nullptr) {
        return starshipSay(why, "a machine is standing on the dock");
    }
    const StarshipSection& section = rules_.sections[static_cast<size_t>(index)];
    if (whole(static_cast<size_t>(index))) {
        return starshipSay(why, "the " + section.label + " is finished");
    }
    for (const size_t need : section.needs) {
        if (!whole(need)) {
            return starshipSay(why, "the " + rules_.sections[need].label + " has to be finished first");
        }
    }
    return true;
}

bool StarshipSystem::finish(Entity bench, const Recipe& recipe, std::string& error) {
    if (!canWork(bench, recipe, &error)) {
        return false;
    }
    if (recipe.starshipFuel > 0.0f) {
        state_.fuel = std::min(rules_.fuelMax, state_.fuel + recipe.starshipFuel);
        return true;
    }
    if (recipe.starshipMend > 0.0f) {
        aircraft_.repair(state_.craft, aircraft_.spec(craftDef_)->maxHp * recipe.starshipMend);
        // And the worst of what was shot up or off is put back as new, an engine before anything else.
        size_t worst = battery_.partCount();
        for (size_t i = 0; i < battery_.partCount(); ++i) {
            const auto share = [this](size_t p) { return battery_.part(p).health / battery_.part(p).maxHealth - (isEngine(p) && battery_.part(p).broken() ? 1.0 : 0.0); };
            if (share(i) < 1.0 && (worst == battery_.partCount() || share(i) < share(worst))) {
                worst = i;
            }
        }
        if (worst < battery_.partCount()) {
            battery_.setHealth(worst, battery_.part(worst).maxHealth);
            announce("part mended", static_cast<float>(worst));
        }
        return true;
    }
    if (recipe.starshipSection.empty()) {
        return true;
    }
    if (state_.stage == StarshipStage::None) {
        StarPad pad;
        ports_.padOf(bench, pad);
        state_.stage = StarshipStage::Building;
        state_.dockX = static_cast<float>(pad.minX + pad.maxX + 1) * 0.5f;
        state_.dockY = static_cast<float>(pad.minY + pad.maxY + 1) * 0.5f;
        state_.dockYaw = pad.maxX - pad.minX >= pad.maxY - pad.minY ? 0.0f : 1.5707964f;
        announce("laid down");
    }
    const size_t index = static_cast<size_t>(sectionIndex(recipe.starshipSection));
    ++state_.done[index];
    if (!whole(index)) {
        return true;
    }
    const StarshipSection& section = rules_.sections[index];
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::StarshipSectionDone;
        e.message = section.label;
        e.count = static_cast<int>(index);
        events_->push_back(std::move(e));
    }
    bool all = true;
    for (size_t i = 0; i < rules_.sections.size(); ++i) {
        all = all && whole(i);
    }
    if (all) {
        uint32_t id = 0;
        if (!aircraft_.spawn(craftDef_, state_.dockX, state_.dockY, state_.dockYaw, kPlayerFaction, id, error)) {
            return false;
        }
        state_.stage = StarshipStage::Cold;
        state_.craft = id;
        state_.craftMap = -1;
        announce("finished");
    }
    if (section.attack > 0.0f) {
        sendRaid(section.attack);  // word gets round
    }
    return true;
}

bool StarshipSystem::startReactor(std::string& error) {
    if (state_.stage == StarshipStage::None || state_.stage == StarshipStage::Building) {
        error = "the starship isn't finished";
        return false;
    }
    if (state_.stage != StarshipStage::Cold) {
        error = "its reactor is running already";
        return false;
    }
    state_.stage = StarshipStage::WarmingUp;
    state_.startedAt = time_.seconds;
    state_.waves = 0;
    state_.lastSiege = false;
    state_.nextWave = time_.seconds + static_cast<int64_t>(rules_.waveFirstHours * static_cast<double>(kSecondsPerHour));
    announce("reactor started", static_cast<float>(rules_.warmUpDays));
    return true;
}

int64_t StarshipSystem::warmUpLeft() const {
    if (state_.stage != StarshipStage::WarmingUp) {
        return 0;
    }
    return std::max<int64_t>(0, state_.startedAt + static_cast<int64_t>(rules_.warmUpDays * static_cast<double>(kSecondsPerDay)) - time_.seconds);
}

bool StarshipSystem::finishWarmUp(std::string& error) {
    if (state_.stage != StarshipStage::WarmingUp) {
        error = "its reactor is not warming up";
        return false;
    }
    state_.startedAt = time_.seconds - static_cast<int64_t>(rules_.warmUpDays * static_cast<double>(kSecondsPerDay));
    state_.lastSiege = true;
    return true;
}

std::string StarshipSystem::groundedWhy(float hullShare) const {
    if (state_.stage == StarshipStage::Cold) {
        return "the starship's reactor has never been started";
    }
    if (state_.stage != StarshipStage::Ready) {
        return "the starship's reactor is still warming up";
    }
    if (hullShare < rules_.grounded) {
        return "the starship's hull is too badly holed to fly: mend it first";
    }
    if (lostEngines() > 0) {
        return "an engine is shot off: mend it at the dock, or give its crew half a day";
    }
    if (state_.fuel < rules_.fuelTakeOff) {
        return "the starship's tanks are empty: fill them at the dock";
    }
    return std::string();
}

bool StarshipSystem::isEngine(size_t part) const { return battery_.part(part).piece == "SS_Engine"; }

int StarshipSystem::lostEngines() const {
    int lost = 0;
    for (size_t i = 0; i < battery_.partCount(); ++i) {
        lost += isEngine(i) && battery_.part(i).broken() ? 1 : 0;
    }
    return lost;
}

float StarshipSystem::sight() const {
    bool masts = false;
    for (size_t i = 0; i < battery_.partCount(); ++i) {
        if (battery_.part(i).piece == "SS_Mast") {
            masts = true;
            if (!battery_.part(i).broken()) {
                return rules_.gunRange;
            }
        }
    }
    return rules_.gunRange * (masts ? rules_.blindRange : 1.0f);
}

void StarshipSystem::partLost(size_t part) {
    const ShipHullPart& lost = battery_.part(part);
    announce(lost.gun ? "gun shot off" : isEngine(part) ? "engine shot off" : "mast shot off", static_cast<float>(part));
    if (!isEngine(part)) {
        return;
    }
    for (size_t gun = 0; gun < battery_.gunCount(); ++gun) {
        const ShipHullPart& on = battery_.part(gun);
        const double across = (on.at.x - lost.at.x) * (lost.mirror ? -1.0 : 1.0);
        const double along = on.at.y - lost.at.y;
        if (!on.broken() && across > lost.lo.x && across < lost.hi.x && along > lost.lo.y && along < lost.hi.y) {
            battery_.setHealth(gun, 0.0);
            partLost(gun);
        }
    }
}

bool StarshipSystem::partsWhole() const {
    for (size_t i = 0; i < battery_.partCount(); ++i) {
        if (battery_.part(i).health < battery_.part(i).maxHealth) {
            return false;
        }
    }
    return true;
}

void StarshipSystem::refitStep(float gameSeconds) {
    if (lostEngines() == 0) {
        state_.refit = 0.0f;
        return;
    }
    state_.refit += gameSeconds;
    if (state_.refit < rules_.refitHours * static_cast<float>(kSecondsPerHour)) {
        return;
    }
    state_.refit = 0.0f;
    for (size_t i = 0; i < battery_.partCount(); ++i) {
        if (isEngine(i) && battery_.part(i).broken()) {
            battery_.setHealth(i, battery_.part(i).maxHealth * static_cast<double>(rules_.refitHealth));
            announce("part mended", static_cast<float>(i));
            return;
        }
    }
}

bool StarshipSystem::useFuel(float amount) {
    if (state_.fuel < amount) {
        return false;
    }
    state_.fuel -= amount;
    return true;
}

void StarshipSystem::announce(const char* what, float amount) const {
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::StarshipChanged;
        e.def = craftDef_;
        e.message = what;
        e.amount = amount;
        e.count = static_cast<int>(state_.stage);
        events_->push_back(std::move(e));
    }
}

bool StarshipSystem::sendRaid(float factor) {
    const float points = raids_.threatPoints() * factor;
    for (size_t k = 0; k < rules_.waveFactions.size(); ++k) {
        std::string why;
        if (raids_.startRaid(rules_.waveFactions[(static_cast<size_t>(state_.waves) + k) % rules_.waveFactions.size()], points, -1, why)) {
            return true;
        }
    }
    return false;
}

void StarshipSystem::step() {
    if (state_.stage != StarshipStage::WarmingUp) {
        return;
    }
    const int64_t left = warmUpLeft();
    if (left == 0) {
        state_.stage = StarshipStage::Ready;
        announce("ready");
        return;
    }
    const bool last = !state_.lastSiege && left <= static_cast<int64_t>(rules_.lastSiegeHours * static_cast<double>(kSecondsPerHour));
    if (!last && time_.seconds < state_.nextWave) {
        return;
    }
    if (sendRaid(rules_.waveFactor * (last ? rules_.lastSiegeFactor : 1.0f))) {
        ++state_.waves;
        announce(last ? "last siege" : "wave", static_cast<float>(state_.waves));
    }
    state_.lastSiege = state_.lastSiege || last;
    state_.nextWave = time_.seconds + static_cast<int64_t>(rules_.waveIntervalHours * static_cast<double>(kSecondsPerHour));
}

StarshipState StarshipSystem::saved() const {
    StarshipState out = state_;
    out.guns.clear();
    for (size_t i = 0; i < battery_.gunCount(); ++i) {
        out.guns.push_back(battery_.state(i));
    }
    for (size_t i = 0; i < battery_.partCount(); ++i) {
        out.parts.push_back(battery_.part(i).health);
    }
    return out;
}

bool StarshipSystem::restore(StarshipState state, std::string& error) {
    if (state.done.empty()) {
        state.done.assign(rules_.sections.size(), 0);  // a save from before there was a starship
    }
    if (state.done.size() != rules_.sections.size()) {
        error = "the save's starship has other sections";
        return false;
    }
    if (!state.guns.empty() && !battery_.restoreGuns(state.guns)) {
        error = "the save's starship has other guns";
        return false;
    }
    if (state.parts.size() == battery_.partCount()) {
        for (size_t i = 0; i < battery_.partCount(); ++i) {
            battery_.setHealth(i, state.parts[i]);
        }
    }
    state.guns.clear();
    state.parts.clear();
    state_ = std::move(state);
    return true;
}

void StarshipSystem::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(state_.stage));
    h.add(state_.dockX);
    h.add(state_.dockY);
    for (const int n : state_.done) {
        h.add(n);
    }
    h.add(state_.startedAt);
    h.add(state_.nextWave);
    h.add(state_.waves);
    h.add(state_.fuel);
    h.add(state_.craft);
    h.add(state_.craftMap);
    h.add(static_cast<uint64_t>(state_.orbit ? 1 : 0));
    h.add(state_.escaped);
    for (size_t i = 0; i < battery_.gunCount(); ++i) {
        const ShipGunState& g = battery_.state(i);
        h.add(g.yaw);
        h.add(g.pitch);
        for (const ShipBarrelState& b : g.barrels) {
            h.add(b.wait);
        }
    }
    for (size_t i = 0; i < battery_.partCount(); ++i) {
        h.add(battery_.part(i).health);
    }
    h.add(state_.refit);
}

}  // namespace colony
