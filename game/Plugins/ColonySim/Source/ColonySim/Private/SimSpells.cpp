// Spells, the Sim's side (docs/design/abilities.md): what they borrow from the rest of the game, the snapshot, and the one list of
// charged attacks people can see coming, whoever makes them.
#include "ColonySim/Abilities.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Blizzard.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Gaze.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Things.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kSpellSimSteps = 30.0f;
constexpr float kWarnThrownSpeed = 5.0f;  // metres a second: a body slower than this is nothing to jump away from

}  // namespace

bool Sim::parcelStops(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t) {
    const size_t before = events_.size();
    const bool stops = shieldStops(x0, y0, z0, x1, y1, z1, by, 1.0f, 0.0f, t, FieldFlyer::Parcel);
    // Hundreds of parcels strike one dome: it is told of once in a while, not each time.
    for (size_t i = before; stops && events_.size() > before && i-- > 0 && before - i < 80;) {
        if (events_[i].type == EventType::DomeBlocked && events_[i].thing == events_.back().thing) {
            events_.resize(before);
        }
    }
    return stops;
}

void Sim::setUpSpells() {
    spells_ = std::make_unique<SpellSystem>(*things_, map_, *combat_, *health_, *abilities_, *fire_, *defs_);
    spells_->setEventLog(&events_);
    frost_ = std::make_unique<FrostSystem>(*things_, map_, *combat_, *health_, *flung_, *fire_, *defs_);
    frost_->setEventLog(&events_);
    gaze_ = std::make_unique<GazeSystem>(*things_, map_, *combat_, *health_, *fire_, *frost_, *thrown_, *defs_, time_);
    gaze_->setEventLog(&events_);
    gaze_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, float& t) {
        return shieldStops(x0, y0, z0, x1, y1, z1, by, 1.0f, damage, t);
    });
    fighters_->setGaze(gaze_.get());
    frost_->setStun([this](Entity pawn, int steps) { resonance_->stun(pawn, steps); });
    frost_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t) { return parcelStops(x0, y0, z0, x1, y1, z1, by, t); });
    spells_->setFrost(frost_.get());
    roots_ = std::make_unique<RootSystem>(*things_, map_, *combat_, *health_, *fire_, *defs_);
    roots_->setEventLog(&events_);
    roots_->setStun([this](Entity pawn, int steps) { resonance_->stun(pawn, steps); });
    spells_->setRoots(roots_.get());
    nova_ = std::make_unique<FrostNovaSystem>(*things_, map_, *combat_, *health_, *fire_, *defs_);
    nova_->setEventLog(&events_);
    nova_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t) { return parcelStops(x0, y0, z0, x1, y1, z1, by, t); });
    spells_->setNova(nova_.get());
    fighters_->setSpells(abilities_.get(), spells_.get(), nova_.get());
    blizzards_ = std::make_unique<BlizzardSystem>(*things_, map_, *combat_, *health_, *fire_, *defs_);
    blizzards_->setEventLog(&events_);
    spells_->setBlizzard([this](const SpellCast& cast, uint32_t seed) { blizzards_->open(cast.caster, cast.ability, cast.aimX, cast.aimY, cast.aimZ, cast.level, seed); });
    temperature_->setCold([this](CellPos cell, float air) { return blizzards_->airAt(cell, air); });
    spells_->setFlung(flung_.get());
    spells_->setSides([this](Entity pawn) { return fighters_->sideOf(pawn); });  // allies are of the player's side
    spells_->setFoes([this](Entity one, Entity other) { return fighters_->foes(one, other); });
    spells_->setHeld([this](Entity pawn) {
        const entt::registry& reg = things_->registry();
        return parkour_->busy(pawn) || pawnCarrier_->busy(pawn) || melee_->finisherOf(pawn) != nullptr || combat_->rollLocked(pawn) ||
               reg.get<Mover>(pawn).climbing(reg.get<Position>(pawn).level);
    });
    spells_->setMoved([this](Entity pawn) {
        coverTaker_->leave(pawn);
        const entt::registry& reg = things_->registry();
        if (reg.all_of<Fighter>(pawn)) {
            fighters_->replan(pawn);
        } else if (!reg.all_of<PlayerControl>(pawn)) {
            jobs_->interrupt(pawn, "blinked");
        }
    });
    spells_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, bool bolt, float& t) {
        return shieldStops(x0, y0, z0, x1, y1, z1, by, 1.0f, damage, t, bolt ? FieldFlyer::Shot : FieldFlyer::Burst);
    });
    spells_->setStun([this](Entity pawn, int steps) { resonance_->stun(pawn, steps); });
    spells_->setMachineStun([this](float x, float y, float z, int level, float radius, int steps) {
        empBurst(x, y, z, level, radius, steps, kNoEntity, kPlayerFaction, true);
    });
    dread_ = std::make_unique<DreadSystem>(*things_, *combat_, *health_, *abilities_, *defs_);
    dread_->setEventLog(&events_);
    dread_->setFoes([this](Entity one, Entity other) { return fighters_->foes(one, other); });
    dread_->setSensitivity([this](Entity pawn) { return resonance_->sensitivity(pawn); });
    dread_->setClear([this](float x, float y, float z, int level, Entity from, Entity to, float tx, float ty, float tz) {
        return spells_->chainClear(x, y, z, level, from, to, tx, ty, tz);
    });
    dread_->setStun([this](Entity pawn, int steps) { resonance_->stun(pawn, steps); });
    dread_->setShaken([this](Entity pawn, Entity by) {
        coverTaker_->leave(pawn);
        combat_->setStance(pawn, Stance::Standing);
        fighters_->shaken(pawn, by);
    });
    dread_->setRun([this](Entity pawn, float x, float y, float most, float turn) {
        const Terrified* t = dread_->of(pawn);
        return things_->registry().all_of<Animal>(pawn) ? animals_->frighten(pawn, x, y, most, t != nullptr ? t->stepsLeft : 30) : fighters_->bolt(pawn, x, y, most, turn);
    });
    dread_->setOver([this](Entity pawn) { fighters_->replan(pawn); });
    spells_->setDread(dread_.get());
    abilities_->setBusy([this](Entity pawn) { return spells_->castOf(pawn) != nullptr || resonance_->casting(pawn); });
    fighters_->setWarnings([this](std::vector<GrenadeDanger>& out, std::vector<FighterSystem::FlyingThing>& flying) {
        spells_->warn(out);
        gaze_->warn(out);
        gravity_->warn(out);
        meteors_->warn(out);
        waves_->warn(out);
        if (cityDamage_) {
            cityDamage_->dangers(out);
        }
        // A twister on its way: out of its path, whoever sees it coming (cyclone.md).
        for (const CycloneStorm& c : cyclones_->storms()) {
            if (c.kind != CycloneKind::Twister || c.wait > 0 || c.fade > 0) {
                continue;
            }
            GrenadeDanger d;
            d.thrower = c.caster;
            d.charged = true;
            d.x = c.x + c.dirX * (c.core + c.travel);
            d.y = c.y + c.dirY * (c.core + c.travel);
            d.z = map_.heightAt(std::clamp(d.x, 0.5f, static_cast<float>(map_.width()) - 0.5f), std::clamp(d.y, 0.5f, static_cast<float>(map_.height()) - 0.5f), 0);
            d.level = 0;
            d.radius = cyclone::reachOf(c, cyclones_->rules().staggerSpeed);
            d.stepsToBlast = 45;
            d.age = 60;
            d.seeX = c.x;
            d.seeY = c.y;
            d.seeZ = d.z + 3.0f;
            out.push_back(d);
        }
        const entt::registry& reg = things_->registry();
        // Telekinesis: something held up and aimed at them, and whatever has left the grip.
        for (const MindGrip& g : abilities_->grips()) {
            const AbilityDef* a = abilities_->find(g.ability);
            if (a == nullptr || (g.phase != GripPhase::Hold && g.phase != GripPhase::Wind) || !reg.valid(g.caster) || !reg.all_of<Position>(g.caster)) {
                continue;
            }
            const ThrowPath p = abilities_->path(g, g.aimX, g.aimY, g.aimZ, g.open, g.lock);
            if (!p.lands) {
                continue;
            }
            const FlungBody* body = flung_->find(g.what);
            GrenadeDanger d;
            d.grenade = g.what;
            d.thrower = g.caster;
            d.charged = true;
            d.mustSee = true;
            d.x = p.x;
            d.y = p.y;
            d.z = p.z;
            d.level = body != nullptr ? body->level : reg.get<Position>(g.caster).level;
            d.radius = 0.6f + (body != nullptr ? std::max(body->hx, std::max(body->hy, body->hz)) : 0.6f);
            d.stepsToBlast = std::max(1, static_cast<int>(p.points.size()) + a->windUp);
            d.age = g.phase == GripPhase::Wind ? 60 : g.step;
            d.seeX = g.x;
            d.seeY = g.y;
            d.seeZ = g.z;
            out.push_back(d);
        }
        // A shadowbolt is there to be stepped out of the way of.
        for (const SpellBall& b : spells_->balls()) {
            const AbilityDef* a = abilities_->find(b.ability);
            const SpellNumbers* n = a != nullptr && a->kind == AbilityKind::Shadowbolt ? spells_->numbers(b.ability) : nullptr;
            if (n != nullptr) {
                FighterSystem::FlyingThing f{kNoEntity, b.caster, b.x, b.y, b.z, b.vx / kSpellSimSteps, b.vy / kSpellSimSteps, b.vz / kSpellSimSteps, b.level, b.age + n->throwSteps, spells_->ballOf(*n, b.power)};
                f.falls = false;
                flying.push_back(f);
            }
        }
        for (const FlungBody& b : flung_->bodies()) {
            if (b.held || b.vx * b.vx + b.vy * b.vy < kWarnThrownSpeed * kWarnThrownSpeed) {
                continue;
            }
            flying.push_back(FighterSystem::FlyingThing{b.thing, b.by, b.x, b.y, b.z, b.vx / kSpellSimSteps, b.vy / kSpellSimSteps, b.vz / kSpellSimSteps, b.level,
                                                        b.steps, std::max(b.hx, std::max(b.hy, b.hz))});
        }
        for (const auto [body, t, at] : reg.view<const Thrown, const Position>().each()) {
            if (std::hypot(t.vx, t.vy) * kSpellSimSteps >= kWarnThrownSpeed) {
                flying.push_back(FighterSystem::FlyingThing{body, t.by, at.x, at.y, t.z, t.vx, t.vy, t.vz, at.level, t.steps, 0.4f});
            }
        }
        std::sort(flying.begin(), flying.end(), [](const FighterSystem::FlyingThing& l, const FighterSystem::FlyingThing& r) { return l.thing < r.thing; });
        // War machines that wind up in plain sight: a cannon aimed at one spot, a slam all round (mech-moves.md).
        const size_t own = out.size();
        for (const auto [machine, move, thing, at] : reg.view<const MechMove, const Thing, const Position>().each()) {
            if (move.move < 0) {
                continue;
            }
            const MechMoveSet& set = mechMovesOf(thing.def);
            if (move.move >= static_cast<int>(set.moves.size())) {
                continue;
            }
            const MechMoveSpec& m = set.moves[static_cast<size_t>(move.move)];
            const auto next = std::find_if(m.strikes.begin(), m.strikes.end(), [&](int s) { return s > move.step; });
            if (next == m.strikes.end() || (m.kind != MechMoveKind::Shell && m.kind != MechMoveKind::Area)) {
                continue;
            }
            GrenadeDanger d;
            d.grenade = machine;
            d.thrower = machine;
            d.charged = true;
            d.mustSee = true;
            d.level = at.level;
            d.stepsToBlast = *next - move.step;
            d.age = move.step;
            d.seeX = at.x;
            d.seeY = at.y;
            d.seeZ = map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + 1.4f;
            if (m.kind == MechMoveKind::Shell) {
                d.x = move.aimX;
                d.y = move.aimY;
                d.z = move.aimZ;
                const std::string shell = m.weapon.valid() ? defs_->get(m.weapon).text("verbs.0.defaultProjectile") : std::string();
                const DefId id = shell.empty() ? DefId{} : defs_->idOf("Projectiles", shell);
                d.radius = id.valid() ? static_cast<float>(defs_->get(id).number("explosion.radius", 1.0)) : 1.0f;
            } else {
                d.x = at.x;
                d.y = at.y;
                d.z = map_.heightAt(at.x, at.y, Map::footLevel(at.level));
                d.radius = m.radius + 0.3f;
                d.blow = true;
            }
            out.push_back(d);
        }
        std::sort(out.begin() + static_cast<std::ptrdiff_t>(own), out.end(), [](const GrenadeDanger& l, const GrenadeDanger& r) { return l.grenade < r.grenade; });
    });
}

void Sim::writeSpells(Snapshot& out) const {
    out.spellCasts.clear();
    out.spellBalls.clear();
    for (const SpellCast& c : spells_->casts()) {
        const AbilityDef* a = abilities_->find(c.ability);
        const SpellNumbers* n = spells_->numbers(c.ability);
        if (a == nullptr || n == nullptr) {
            continue;
        }
        SpellCastView view;
        view.caster = c.caster;
        view.ability = a->def;
        view.kind = static_cast<uint8_t>(a->kind);
        view.phase = static_cast<uint8_t>(c.phase);
        view.power = c.power;
        const bool bolt = a->kind == AbilityKind::Thunderbolt;
        const bool cold = a->kind == AbilityKind::ColdCone || spellSurges(a->kind);
        const int whole = bolt || c.phase == SpellPhase::Charge ? n->charge : c.phase == SpellPhase::Hold ? n->hold : n->throwSteps;
        const int done = bolt ? c.since : c.step;
        view.phaseT = c.phase == SpellPhase::Hands ? 0.0f : std::clamp(static_cast<float>(done) / static_cast<float>(whole), 0.0f, 1.0f);
        view.secondsLeft = static_cast<float>(std::max(0, whole - done)) / kSpellSimSteps;
        const bool holds = a->kind == AbilityKind::Fireball || a->kind == AbilityKind::Frostbolt || a->kind == AbilityKind::Shadowbolt;
        view.ball = !holds || c.phase == SpellPhase::Hands ? 0.0f : spells_->ballOf(*n, c.power);
        view.shot = c.shot;
        if (a->kind == AbilityKind::Knell && c.phase == SpellPhase::Throw) {
            view.phaseT = std::clamp(static_cast<float>(c.step) / static_cast<float>((n->shots - 1) * n->gap + n->throwSteps), 0.0f, 1.0f);
            view.sinceShot = static_cast<float>(c.step - std::max(0, c.shot - 1) * n->gap) / kSpellSimSteps;
        }
        view.marks = c.marks;
        view.radius = spells_->radiusOf(*n, c.power);
        spells_->hand(c.caster, 0.0f, 0.0f, false, view.x, view.y, view.z);
        view.spotX = c.aimX;
        view.spotY = c.aimY;
        view.spotZ = c.aimZ;
        if (cold) {
            // Between the hands; the spot: the way it will go.
            spells_->bothHands(c, view.x, view.y, view.z, view.spotX, view.spotY, view.spotZ);
            view.radius = n->wide;
        }
        if (a->kind == AbilityKind::PsychicScream) {
            // Between the eyes; the spot: the way it will go.
            spells_->brow(c, view.x, view.y, view.z, view.spotX, view.spotY, view.spotZ);
            view.radius = a->range;
        }
        out.spellCasts.push_back(view);
    }
    for (const SpellBall& b : spells_->balls()) {
        const AbilityDef* a = abilities_->find(b.ability);
        const SpellNumbers* n = spells_->numbers(b.ability);
        if (a == nullptr || n == nullptr) {
            continue;
        }
        SpellBallView view;
        view.id = b.id;
        view.caster = b.caster;
        view.ability = a->def;
        view.power = b.power;
        view.ball = spells_->ballOf(*n, b.power);
        view.x = b.x;
        view.y = b.y;
        view.z = b.z;
        view.vx = b.vx;
        view.vy = b.vy;
        view.vz = b.vz;
        view.age = static_cast<float>(b.age) / kSpellSimSteps;
        out.spellBalls.push_back(view);
    }
    out.rifts.clear();
    for (const Rift& rift : rifts_->all()) {
        RiftView view;
        view.id = rift.id;
        view.def = defs_->idOf("Rifts", rift.def);
        view.caster = rift.caster;
        view.x = rift.x;
        view.y = rift.y;
        view.z = rift.z;
        view.level = rift.level;
        view.hole = rift.hole;
        view.reach = rift.reach;
        view.open = rifts_->openness(rift);
        view.age = static_cast<float>(rift.age) / kSpellSimSteps;
        view.shutting = rift.shutAt < 0 ? -1.0f : static_cast<float>(rift.age - rift.shutAt) / kSpellSimSteps;
        if (const RiftSpec* spec = rifts_->spec(rift.def)) {
            std::copy(std::begin(spec->light), std::end(spec->light), std::begin(view.light));
        }
        out.rifts.push_back(view);
    }
    out.darkZones.clear();
    out.blinks.clear();
    for (const DarkZone& zone : spells_->zones()) {
        const AbilityDef* a = abilities_->find(zone.ability);
        const SpellNumbers* n = spells_->numbers(zone.ability);
        if (a == nullptr || n == nullptr) {
            continue;
        }
        DarkZoneView view;
        view.id = zone.id;
        view.caster = zone.caster;
        view.ability = a->def;
        view.x = zone.x;
        view.y = zone.y;
        view.z = zone.z;
        view.radius = zone.radius;
        view.level = zone.level;
        view.age = static_cast<float>(zone.age) / kSpellSimSteps;
        view.life = static_cast<float>(n->life) / kSpellSimSteps;
        view.half = zone.half();
        view.cells = zone.cells;
        out.darkZones.push_back(std::move(view));
    }
    for (const BlinkSeen& seen : spells_->blinks()) {
        BlinkView view;
        view.id = seen.id;
        view.caster = seen.caster;
        view.age = static_cast<float>(seen.age) / kSpellSimSteps;
        for (const BlinkWay::Point& p : seen.way.points) {
            view.way.push_back(BlinkView::Point{p.x, p.y, p.z});
        }
        out.blinks.push_back(std::move(view));
    }
    out.chains.clear();
    for (const ChainSeen& seen : spells_->chains()) {
        ChainView view;
        view.id = seen.id;
        view.caster = seen.caster;
        view.age = static_cast<float>(seen.age) / kSpellSimSteps;
        for (const ChainSeen::Point& p : seen.points) {
            view.points.push_back(ChainView::Point{p.thing, p.x, p.y, p.z, p.damage});
        }
        out.chains.push_back(std::move(view));
    }
    out.rooted = roots_->rooted();
    out.blizzards = blizzards_->storms();
    out.chilled = blizzards_->chilled();
    out.novas = nova_->rings();
    out.frozenFeet = nova_->feet();
    out.waves = waves_->all();
    out.screams.clear();
    for (const DreadWave& w : dread_->waves()) {
        const AbilityDef* a = abilities_->find(w.ability);
        const DreadNumbers* n = dread_->numbers(w.ability);
        if (a == nullptr || n == nullptr) {
            continue;
        }
        ScreamView view;
        view.id = w.id;
        view.caster = w.caster;
        view.ability = a->def;
        view.x = w.x;
        view.y = w.y;
        view.z = w.z;
        view.dx = w.dx;
        view.dy = w.dy;
        view.dz = w.dz;
        view.reach = n->reach;
        view.angle = n->angle;
        view.speed = n->speed;
        view.age = static_cast<float>(w.age) / kSpellSimSteps;
        out.screams.push_back(view);
    }
    out.coldBlasts.clear();
    out.frozen.clear();
    const FrostSystem::Saved now = frost_->blasts().empty() ? FrostSystem::Saved{} : frost_->save();
    for (size_t i = 0; i < now.blasts.size(); ++i) {
        const ColdBlast& b = frost_->blasts()[i];
        const AbilityDef* a = abilities_->find(b.ability);
        if (a == nullptr) {
            continue;
        }
        const FrostNumbers n = FrostSystem::read(defs_->get(a->def));
        ColdBlastView view;
        view.id = b.id;
        view.caster = b.caster;
        view.ability = a->def;
        view.age = static_cast<float>(b.age) / kSpellSimSteps;
        view.x = now.blasts[i].mouth.x;
        view.y = now.blasts[i].mouth.y;
        view.z = now.blasts[i].mouth.z;
        view.dx = b.stream.way().x;
        view.dy = b.stream.way().y;
        view.dz = b.stream.way().z;
        view.reach = n.flow.reach;
        view.mouth = n.flow.mouth;
        view.wide = n.flow.wide;
        view.speed = n.flow.speed;
        view.seconds = n.flow.seconds;
        view.blowing = b.blowing && b.stream.age() < n.flow.seconds;
        view.strikes.reserve(b.strikes.size());
        for (const cold::Strike& s : b.strikes) {
            view.strikes.push_back(ColdBlastView::Strike{s.at.x, s.at.y, s.at.z, s.normal.x, s.normal.y, s.normal.z, s.way.x, s.way.y, s.way.z, s.cold, s.hard, s.thing, s.pawn});
        }
        out.coldBlasts.push_back(std::move(view));
    }
    for (const Frozen& f : frost_->frozen()) {
        if (f.stepsLeft > 0) {
            out.frozen.push_back(FrozenView{f.thing, static_cast<float>(f.stepsLeft) / kSpellSimSteps, static_cast<float>(f.stepsMost) / kSpellSimSteps, f.wayX, f.wayY, f.wayZ, f.seed});
        }
    }
}

void Sim::showGaze(Entity entity, ThingView& view) const {
    const Gazer* g = gaze_->of(entity);
    const GazeSpec* spec = g != nullptr && !g->eyes.empty() ? gaze_->specOf(entity) : nullptr;
    if (spec == nullptr) {
        return;
    }
    for (const GazeEye& e : g->eyes) {
        ThingView::Look look;
        look.eye = static_cast<uint8_t>(e.stalk);
        look.kind = static_cast<uint8_t>(e.kind);
        look.burns = e.phase == GazePhase::Beam;
        if (look.burns && (e.step < 1 || e.step > spec->beamSteps)) {
            continue;
        }
        look.share = std::min(1.0f, static_cast<float>(e.step) / static_cast<float>(look.burns ? spec->beamSteps : spec->aimSteps));
        look.x = look.burns ? e.endX : e.x;
        look.y = look.burns ? e.endY : e.y;
        look.z = look.burns ? e.endZ : e.z;
        view.gazes.push_back(look);
    }
}

void Sim::showClimber(Entity entity, ThingView& view) const {
    const RiftClimber* c = things_->registry().try_get<RiftClimber>(entity);
    if (c == nullptr) {
        return;
    }
    view.rising.share = rifts_->shareOf(entity);
    view.rising.rift = c->rift;
    view.rising.x = c->x;
    view.rising.y = c->y;
    view.rising.dx = c->dx;
    view.rising.dy = c->dy;
    view.rising.away = c->away;
    view.rising.way = c->way;
    view.rising.floats = c->floats;
    view.rising.falls = c->falls;
    for (const Rift& rift : rifts_->all()) {
        view.rising.hole = rift.id == c->rift ? rift.hole : view.rising.hole;
    }
}

}  // namespace colony
