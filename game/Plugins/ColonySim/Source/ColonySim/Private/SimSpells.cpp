// Spells, the Sim's side (docs/design/abilities.md): what they borrow from the rest of the game, the snapshot, and the one list of
// charged attacks people can see coming, whoever makes them.
#include "ColonySim/Abilities.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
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

void Sim::setUpSpells() {
    spells_ = std::make_unique<SpellSystem>(*things_, map_, *combat_, *health_, *abilities_, *fire_, *defs_);
    spells_->setEventLog(&events_);
    spells_->setDomes([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, float& t) {
        return shieldStops(x0, y0, z0, x1, y1, z1, by, 1.0f, damage, t);
    });
    spells_->setStun([this](Entity pawn, int steps) { resonance_->stun(pawn, steps); });
    spells_->setMachineStun([this](float x, float y, float z, int level, float radius, int steps) {
        empBurst(x, y, z, level, radius, steps, kNoEntity, kPlayerFaction, true);
    });
    abilities_->setBusy([this](Entity pawn) { return spells_->castOf(pawn) != nullptr || resonance_->casting(pawn); });
    fighters_->setWarnings([this](std::vector<GrenadeDanger>& out, std::vector<FighterSystem::FlyingThing>& flying) {
        spells_->warn(out);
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
        const int whole = bolt || c.phase == SpellPhase::Charge ? n->charge : c.phase == SpellPhase::Hold ? n->hold : n->throwSteps;
        const int done = bolt ? c.since : c.step;
        view.phaseT = c.phase == SpellPhase::Hands ? 0.0f : std::clamp(static_cast<float>(done) / static_cast<float>(whole), 0.0f, 1.0f);
        view.secondsLeft = static_cast<float>(std::max(0, whole - done)) / kSpellSimSteps;
        view.ball = bolt || c.phase == SpellPhase::Hands ? 0.0f : spells_->ballOf(*n, c.power);
        view.radius = spells_->radiusOf(*n, c.power);
        spells_->hand(c.caster, 0.0f, 0.0f, false, view.x, view.y, view.z);
        view.spotX = c.aimX;
        view.spotY = c.aimY;
        view.spotZ = c.aimZ;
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
}

}  // namespace colony
