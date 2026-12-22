// The colony attacking a settlement (docs/design/assault.md): the defenders' commander, reinforcements from the faction's
// other settlements, allied contingents and the outcome. Runs on another map of a settlement's tile (W6); the colony's sim
// forwards its events and razes a taken settlement on the world map.
#include "ColonySim/Assault.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

int assaultChebyshev(CellPos a, CellPos b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); }

float assaultDist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

// The edge (0 north, 1 east, 2 south, 3 west) nearest a point of a width x height map; ties go to the lower number.
int assaultNearestEdge(float x, float y, int width, int height) {
    const float d[4] = {y, static_cast<float>(width) - x, static_cast<float>(height) - y, x};
    int best = 0;
    for (int i = 1; i < 4; ++i) {
        if (d[i] < d[best]) {
            best = i;
        }
    }
    return best;
}

}  // namespace

const char* assaultPhaseName(AssaultPhase phase) {
    switch (phase) {
        case AssaultPhase::None: return "none";
        case AssaultPhase::UnderAttack: return "under attack";
        case AssaultPhase::Taken: return "taken";
        case AssaultPhase::Repelled: return "repelled";
        case AssaultPhase::Withdrawn: return "withdrawn";
    }
    return "?";
}

AssaultRules AssaultRules::read(const DefDatabase& defs) {
    AssaultRules r;
    const Def* d = defs.find("Rules", "AssaultRules");
    if (d == nullptr) {
        return r;
    }
    r.thinkEverySeconds = std::clamp(static_cast<int>(d->integer("thinkEverySeconds", r.thinkEverySeconds)), 1, 600);
    for (int i = 0; i < kAssaultLines; ++i) {
        r.lineRadius[i] = std::clamp(static_cast<float>(d->numberAt("lineRadius", static_cast<size_t>(i), r.lineRadius[i])), 0.0f, 1.0f);
    }
    for (int i = 0; i < kAssaultLines - 1; ++i) {
        r.fallBackBelow[i] =
            std::clamp(static_cast<float>(d->numberAt("fallBackBelow", static_cast<size_t>(i), r.fallBackBelow[i])), 0.0f, 1.0f);
    }
    r.wallInset = std::clamp(static_cast<int>(d->integer("wallInset", r.wallInset)), 0, 20);
    r.holdLeash = std::clamp(static_cast<float>(d->number("holdLeash", r.holdLeash)), 1.0f, 50.0f);
    r.breachRatio = std::max(0.1f, static_cast<float>(d->number("breachRatio", r.breachRatio)));
    r.routBelow = std::clamp(static_cast<float>(d->number("routBelow", r.routBelow)), 0.0f, 1.0f);
    r.reinforceRangeTiles = std::clamp(static_cast<int>(d->integer("reinforceRangeTiles", r.reinforceRangeTiles)), 0, 100);
    r.reinforceMaxGroups = std::clamp(static_cast<int>(d->integer("reinforceMaxGroups", r.reinforceMaxGroups)), 0, 10);
    r.reinforceHoursPerTile = std::max(0.0f, static_cast<float>(d->number("reinforceHoursPerTile", r.reinforceHoursPerTile)));
    r.reinforceMinHours = std::max(0.0f, static_cast<float>(d->number("reinforceMinHours", r.reinforceMinHours)));
    r.pointsPerDefender = std::max(1.0f, static_cast<float>(d->number("pointsPerDefender", r.pointsPerDefender)));
    r.reinforceStrength = std::max(0.0f, static_cast<float>(d->number("reinforceStrength", r.reinforceStrength)));
    r.allyGoodwillCost = std::max(0.0f, static_cast<float>(d->number("allyGoodwillCost", r.allyGoodwillCost)));
    r.allyPoints[0] = std::max(1.0f, static_cast<float>(d->numberAt("allyPoints", 0, r.allyPoints[0])));
    r.allyPoints[1] = std::max(r.allyPoints[0], static_cast<float>(d->numberAt("allyPoints", 1, r.allyPoints[1])));
    r.allyArriveHours = std::max(0.0f, static_cast<float>(d->number("allyArriveHours", r.allyArriveHours)));
    return r;
}

// ---- Allies -------------------------------------------------------------------------------------------------------

void Sim::refreshAllies() {
    std::vector<FactionId> allies;
    const std::vector<std::string>& factions = raids_->state().factions;
    for (size_t i = 0; i < factions.size(); ++i) {
        const std::string& faction = factions[i];
        const bool called = std::find(assault_.alliesCalled.begin(), assault_.alliesCalled.end(), faction) != assault_.alliesCalled.end();
        if (called || trade_->relation(faction) == Relation::Ally) {
            allies.push_back(static_cast<FactionId>(i + 2));  // RaidState: faction id = index + 2
        }
    }
    for (const std::string& faction : assault_.alliesCalled) {
        allies.push_back(raids_->factionId(faction));  // called before any of its pawns came: give it its id now
    }
    std::sort(allies.begin(), allies.end());
    allies.erase(std::unique(allies.begin(), allies.end()), allies.end());
    if (allies != fighters_->allies()) {
        fighters_->setAllies(std::move(allies));
    }
}

// ---- The world map --------------------------------------------------------------------------------------------------

bool Sim::settlementRazed(int tile) const { return std::binary_search(razedTiles_.begin(), razedTiles_.end(), tile); }

void Sim::razeSettlement(int tile) {
    if (settlementRazed(tile)) {
        return;
    }
    razedTiles_.insert(std::upper_bound(razedTiles_.begin(), razedTiles_.end(), tile), tile);
    for (OtherMap& m : otherMaps_) {
        m.sim->razedTiles_ = razedTiles_;
    }
}

void Sim::noteAssaults(OtherMap& map) {
    for (const Event& e : map.sim->events()) {
        if (e.type != EventType::AssaultStarted && e.type != EventType::AssaultLineFell && e.type != EventType::AssaultArrived &&
            e.type != EventType::AssaultEnded) {
            continue;
        }
        events_.push_back(e);  // the colony hears how the fight there goes (`amount` the tile)
        if (e.type == EventType::AssaultEnded && e.message == assaultPhaseName(AssaultPhase::Taken)) {
            razeSettlement(map.tile);
        }
    }
}

// ---- Commands -------------------------------------------------------------------------------------------------------

void Sim::addAssaultHoldPoint(CellPos cell, int line) {
    if (!map_.inBounds(cell) || line < 0 || line >= kAssaultLines) {
        return;
    }
    assault_.extraPoints.push_back(AssaultHoldPoint{cell, static_cast<uint8_t>(line)});
}

void Sim::addAssaultDefenders(const std::vector<Entity>& pawns) {
    for (const Entity p : pawns) {
        auto at = std::lower_bound(assault_.extraDefenders.begin(), assault_.extraDefenders.end(), p);
        if (at == assault_.extraDefenders.end() || *at != p) {
            assault_.extraDefenders.insert(at, p);
        }
    }
}

const Visit* Sim::assaultSettlement() const {
    for (const Visit& v : trade_->state().visits) {
        if (v.kind == VisitKind::Settlement) {
            return &v;
        }
    }
    return nullptr;
}

bool Sim::assaultCommand(const std::string& action, const std::string& faction, std::string& error) {
    const Visit* settlement = assaultSettlement();
    if (!settings_.world.visit || settlement == nullptr) {
        error = "there is no settlement on that map";
        return false;
    }
    if (assault_.phase == AssaultPhase::Taken) {
        error = "the settlement has already fallen";
        return false;
    }
    if (action == "attack") {
        // Attacking a settlement at peace with the colony makes its faction an enemy (ours: goodwill falls to the hostile
        // line, as an arrest does); its people take up arms at the trade system's next look and the assault begins.
        if (trade_->hostile(settlement->faction)) {
            error = "the " + settlement->faction + " are already at war with the colony";
            return false;
        }
        const float drop = std::min(0.0f, trade_->rules().hostileAtOrBelow - trade_->goodwill(settlement->faction));
        return trade_->adjustGoodwill(settlement->faction, drop, error, "attacked their settlement");
    }
    if (action == "allies") {
        const AssaultRules rules = AssaultRules::read(*defs_);
        if (assault_.phase != AssaultPhase::UnderAttack) {
            error = "military aid comes only while the colony attacks the settlement";
            return false;
        }
        if (defs_->find("Factions", faction) == nullptr) {
            error = "no Factions def '" + faction + "'";
            return false;
        }
        if (faction == assault_.faction || trade_->relation(faction) != Relation::Ally) {
            error = "the " + faction + " are not the colony's allies";
            return false;
        }
        if (std::find(assault_.alliesCalled.begin(), assault_.alliesCalled.end(), faction) != assault_.alliesCalled.end()) {
            error = "the " + faction + " have already been asked to help";
            return false;
        }
        if (!trade_->adjustGoodwill(faction, -rules.allyGoodwillCost, error, "asked for military aid")) {
            return false;
        }
        assault_.alliesCalled.push_back(faction);  // on the player's side from now on, whatever the goodwill (refreshAllies)
        refreshAllies();
        AssaultArrival a;
        a.faction = faction;
        a.points = rng_.range(rules.allyPoints[0], rules.allyPoints[1]);
        a.at = time_.seconds + static_cast<int64_t>(rules.allyArriveHours * static_cast<float>(kSecondsPerHour));
        a.edge = assault_.attackEdge;
        a.ally = true;
        assault_.coming.insert(std::upper_bound(assault_.coming.begin(), assault_.coming.end(), a,
                                                [](const AssaultArrival& x, const AssaultArrival& y) { return x.at < y.at; }),
                               std::move(a));
        return true;
    }
    error = "no assault action '" + action + "' (attack or allies)";
    return false;
}

// ---- The commander --------------------------------------------------------------------------------------------------

void Sim::assaultEvent(EventType type, int count, std::string message) {
    Event e;
    e.type = type;
    e.count = count;
    e.amount = static_cast<float>(settings_.world.startTile);
    e.cell = assault_.centre;
    e.message = std::move(message);
    events_.push_back(std::move(e));
}

CellPos Sim::assaultSpot(CellPos want, int search) const {
    // The nearest open cell to `want`, one beside a wall or a building (cover) if there is one this near.
    CellPos fallback = want;
    bool haveFallback = false;
    for (int r = 0; r <= search; ++r) {
        CellPos best;
        int bestCover = -1;
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{want.x + dx, want.y + dy, want.level};
                if (!map_.walkable(c)) {
                    continue;
                }
                int cover = 0;
                for (int ny = -1; ny <= 1; ++ny) {
                    for (int nx = -1; nx <= 1; ++nx) {
                        const CellPos n{c.x + nx, c.y + ny, c.level};
                        cover += (nx != 0 || ny != 0) && map_.inBounds(n) && !map_.walkable(n) ? 1 : 0;
                    }
                }
                if (cover > bestCover) {
                    best = c;
                    bestCover = cover;
                }
            }
        }
        if (bestCover > 0) {
            return best;
        }
        if (bestCover == 0 && !haveFallback) {
            fallback = best;
            haveFallback = true;
        }
    }
    return fallback;
}

void Sim::planAssaultPoints(const AssaultRules& rules) {
    assault_.points.clear();
    static constexpr int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    static constexpr int kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    for (int line = 0; line < kAssaultLines; ++line) {
        bool given = false;
        for (const AssaultHoldPoint& p : assault_.extraPoints) {
            if (p.line == line) {
                assault_.points.push_back(p);
                given = true;
            }
        }
        if (given) {
            continue;  // the town's own posts for this line
        }
        int r = static_cast<int>(std::lround(rules.lineRadius[line] * static_cast<float>(assault_.radius)));
        if (line == 0) {
            r = std::max(4, r - rules.wallInset);
        }
        std::vector<CellPos> want;
        if (r <= 1) {  // the keep: its middle and four cells round it
            want.push_back(assault_.centre);
            for (int i = 0; i < 8; i += 2) {
                want.push_back(CellPos{assault_.centre.x + kDx[i] * 2, assault_.centre.y + kDy[i] * 2, assault_.centre.level});
            }
        } else {
            r = std::max(3, r);
            for (int i = 0; i < 8; ++i) {
                want.push_back(CellPos{assault_.centre.x + kDx[i] * r, assault_.centre.y + kDy[i] * r, assault_.centre.level});
            }
        }
        for (const CellPos w : want) {
            const CellPos at = assaultSpot(w, 3);
            if (!map_.walkable(at)) {
                continue;
            }
            const bool dup = std::any_of(assault_.points.begin(), assault_.points.end(), [&](const AssaultHoldPoint& p) { return p.cell == at; });
            if (!dup) {
                assault_.points.push_back(AssaultHoldPoint{at, static_cast<uint8_t>(line)});
            }
        }
    }
}

void Sim::assaultGarrison(std::vector<Entity>& all, std::vector<Entity>& able) const {
    const entt::registry& reg = things_->registry();
    all.clear();
    able.clear();
    if (const Visit* v = assaultSettlement()) {
        all = v->members;
    }
    all.insert(all.end(), assault_.extraDefenders.begin(), assault_.extraDefenders.end());
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](Entity e) {
                                 if (!things_->spawned(e) || !reg.all_of<Fighter>(e)) {
                                     return true;
                                 }
                                 const Health* h = reg.try_get<Health>(e);
                                 return h != nullptr && h->dead;
                             }),
              all.end());
    for (const Entity e : all) {
        if (!health_->incapacitated(e) && reg.get<Fighter>(e).mode != FightMode::Flee) {
            able.push_back(e);
        }
    }
}

void Sim::startAssault(const Visit& settlement, const AssaultRules& rules) {
    AssaultState next;
    next.phase = AssaultPhase::UnderAttack;
    next.faction = settlement.faction;
    next.visit = settlement.id;
    next.centre = settlement.spot;
    next.radius = std::max(4, settlement.range);
    next.startedAt = time_.seconds;
    next.nextThink = time_.seconds;
    next.extraPoints = std::move(assault_.extraPoints);
    next.extraDefenders = std::move(assault_.extraDefenders);
    next.squads = std::move(assault_.squads);  // groups of an earlier try may still be about
    assault_ = std::move(next);
    planAssaultPoints(rules);

    std::vector<Entity> all;
    std::vector<Entity> able;
    assaultGarrison(all, able);
    assault_.defendersAtStart = static_cast<int>(able.size());
    assault_.lineStrength = assault_.defendersAtStart;

    // The attackers' side: where they mostly are now.
    float ax = 0.0f;
    float ay = 0.0f;
    const int attackers = assaultAttackers(ax, ay);
    assault_.attackEdge = attackers > 0 ? assaultNearestEdge(ax, ay, map_.width(), map_.height()) : -1;
    assaultEvent(EventType::AssaultStarted, assault_.defendersAtStart, assault_.faction);

    // Reinforcements: each other settlement of the faction near enough on the world map sends a group, the nearest first.
    if (world_ != nullptr && !world_->empty() && rules.reinforceMaxGroups > 0) {
        const int here = settings_.world.startTile;
        const int hx = world_->tileX(here);
        const int hy = world_->tileY(here);
        struct Source {
            int dist;
            int tile;
            int dx;
            int dy;
        };
        std::vector<Source> sources;
        for (const WorldSettlement& s : world_->settlements()) {
            if (s.tile == here || s.faction != assault_.faction || settlementRazed(s.tile)) {
                continue;
            }
            int dx = world_->tileX(s.tile) - hx;
            const int w = world_->width();
            if (dx > w / 2) {
                dx -= w;  // east and west wrap
            } else if (dx < -w / 2) {
                dx += w;
            }
            const int dy = world_->tileY(s.tile) - hy;
            const int dist = std::max(std::abs(dx), std::abs(dy));
            if (dist <= rules.reinforceRangeTiles) {
                sources.push_back(Source{dist, s.tile, dx, dy});
            }
        }
        std::sort(sources.begin(), sources.end(), [](const Source& a, const Source& b) { return a.dist != b.dist ? a.dist < b.dist : a.tile < b.tile; });
        const float points = static_cast<float>(std::max(1, assault_.defendersAtStart)) * rules.pointsPerDefender * rules.reinforceStrength;
        for (const Source& s : sources) {
            if (assault_.reinforcementsCalled >= rules.reinforceMaxGroups) {
                break;
            }
            AssaultArrival a;
            a.faction = assault_.faction;
            a.points = points;
            const float hours = std::max(rules.reinforceMinHours, static_cast<float>(s.dist) * rules.reinforceHoursPerTile);
            a.at = time_.seconds + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour));
            // In from the side its home lies on (world y grows southward, as the map's does).
            a.edge = std::abs(s.dx) >= std::abs(s.dy) ? (s.dx > 0 ? 1 : 3) : (s.dy > 0 ? 2 : 0);
            assault_.coming.push_back(std::move(a));
            ++assault_.reinforcementsCalled;
        }
        std::stable_sort(assault_.coming.begin(), assault_.coming.end(), [](const AssaultArrival& x, const AssaultArrival& y) { return x.at < y.at; });
    }
}

int Sim::assaultAttackers(float& mx, float& my) const {
    const entt::registry& reg = things_->registry();
    int n = 0;
    mx = 0.0f;
    my = 0.0f;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || reg.all_of<Animal>(e) || reg.all_of<Visitor>(e) || reg.all_of<Prisoner>(e) ||
            fighters_->sideOf(e) != kPlayerFaction || health_->incapacitated(e)) {
            continue;
        }
        mx += pos.x;
        my += pos.y;
        ++n;
    }
    if (n > 0) {
        mx /= static_cast<float>(n);
        my /= static_cast<float>(n);
    }
    return n;
}

void Sim::endAssault(AssaultPhase outcome) {
    assault_.phase = outcome;
    assault_.endedAt = time_.seconds;
    assault_.posts.clear();
    assault_.coming.clear();  // nobody else comes to a fight that is over
    assaultEvent(EventType::AssaultEnded, assault_.defendersAtStart, assaultPhaseName(outcome));
}

void Sim::stepAssault() {
    if (!settings_.world.visit || time_.seconds < assault_.nextThink || assault_.phase == AssaultPhase::Taken) {
        return;
    }
    const AssaultRules rules = AssaultRules::read(*defs_);
    assault_.nextThink = time_.seconds + rules.thinkEverySeconds;
    const Visit* settlement = assaultSettlement();
    if (settlement == nullptr && assault_.phase != AssaultPhase::UnderAttack) {
        return;
    }
    entt::registry& reg = things_->registry();

    // The colony's people on this map, and how many of them still stand.
    int colonists = 0;
    int ableColonists = 0;
    for (const auto [e, colonist] : reg.view<const Colonist>().each()) {
        (void)colonist;
        if (!things_->spawned(e) || fighters_->factionOf(e) != kPlayerFaction) {
            continue;
        }
        const Health* h = reg.try_get<Health>(e);
        if (h != nullptr && h->dead) {
            continue;
        }
        ++colonists;
        ableColonists += health_->incapacitated(e) ? 0 : 1;
    }

    if (assault_.phase != AssaultPhase::UnderAttack) {
        // A settlement at war with the colony is under attack as soon as the colony's people stand on its map.
        if (settlement != nullptr && settlement->phase == VisitPhase::Defending && ableColonists > 0) {
            startAssault(*settlement, rules);
        }
        return;
    }

    // Raid squads it brought that are gone (routed off, all dead) are forgotten.
    {
        const auto& squads = raids_->state().squads;
        assault_.squads.erase(std::remove_if(assault_.squads.begin(), assault_.squads.end(),
                                             [&](uint32_t id) {
                                                 return std::none_of(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == id; });
                                             }),
                              assault_.squads.end());
    }

    // Groups whose time has come walk in.
    while (!assault_.coming.empty() && assault_.coming.front().at <= time_.seconds) {
        AssaultArrival a = std::move(assault_.coming.front());
        assault_.coming.erase(assault_.coming.begin());
        std::string why;
        const uint32_t before = raids_->state().nextSquad;
        bool ok = raids_->startRaid(a.faction, a.points, a.edge, RaidStrategy::Assault, -1.0f, why);
        if (!ok && a.edge != -1) {
            ok = raids_->startRaid(a.faction, a.points, -1, RaidStrategy::Assault, -1.0f, why);
        }
        if (ok && raids_->state().nextSquad != before && !raids_->state().squads.empty()) {
            const Squad& s = raids_->state().squads.back();
            assault_.squads.insert(std::upper_bound(assault_.squads.begin(), assault_.squads.end(), s.id), s.id);
            assaultEvent(EventType::AssaultArrived, static_cast<int>(s.members.size()), (a.ally ? "allies: " : "reinforcements: ") + a.faction);
        }
    }

    // The outcome.
    if (colonists == 0) {
        endAssault(AssaultPhase::Withdrawn);
        return;
    }
    if (ableColonists == 0) {
        endAssault(AssaultPhase::Repelled);
        return;
    }
    std::vector<Entity> all;
    std::vector<Entity> able;
    assaultGarrison(all, able);
    bool reinforcing = std::any_of(assault_.coming.begin(), assault_.coming.end(), [](const AssaultArrival& a) { return !a.ally; });
    for (const Squad& s : raids_->state().squads) {
        if (s.faction != assault_.faction || !std::binary_search(assault_.squads.begin(), assault_.squads.end(), s.id) ||
            s.state == SquadState::Rout) {
            continue;
        }
        reinforcing = reinforcing || std::any_of(s.members.begin(), s.members.end(),
                                                 [&](Entity m) { return things_->spawned(m) && !health_->incapacitated(m); });
    }
    if (able.empty() && !reinforcing) {
        endAssault(AssaultPhase::Taken);
        return;
    }

    float tx = 0.0f;
    float ty = 0.0f;
    const int attackers = assaultAttackers(tx, ty);

    // Those running make for the edge; one there leaves the map.
    for (const Entity e : all) {
        const Fighter& f = reg.get<Fighter>(e);
        if (f.mode != FightMode::Flee || health_->incapacitated(e)) {
            continue;
        }
        const CellPos at = cellOf(reg.get<Position>(e));
        if (at.x <= 2 || at.y <= 2 || at.x >= map_.width() - 3 || at.y >= map_.height() - 3) {
            raids_->leaveMap(e);
        }
    }
    if (assault_.routed) {
        return;
    }

    // Too few left and no help coming: the rest run, away from the attackers.
    if (static_cast<float>(able.size()) < rules.routBelow * static_cast<float>(assault_.defendersAtStart) && !reinforcing) {
        assault_.routed = true;
        const int away = (assaultNearestEdge(tx, ty, map_.width(), map_.height()) + 2) % 4;
        const int w = map_.width();
        const int h = map_.height();
        const CellPos exits[4] = {{w / 2, 1, 0}, {w - 2, h / 2, 0}, {w / 2, h - 2, 0}, {1, h / 2, 0}};
        const CellPos exit = assaultSpot(exits[away], 12);
        for (const Entity e : able) {
            Fighter& f = reg.get<Fighter>(e);
            f.mode = FightMode::Flee;
            f.hasGoal = true;
            f.goal = exit;
            f.anchor = exit;
            f.leash = 0.0f;
            fighters_->replan(e);
        }
        assault_.posts.clear();
        assaultEvent(EventType::AssaultLineFell, kAssaultLines, "routed");
        return;
    }

    // The line breaks when too many of its defenders are down or the attackers are inside it in strength.
    if (assault_.line < kAssaultLines - 1 && attackers > 0) {
        int inner = 0;
        int ring = static_cast<int>(std::lround(rules.lineRadius[assault_.line] * static_cast<float>(assault_.radius)));
        if (assault_.line == 0) {
            ring = std::max(4, ring - rules.wallInset);
        }
        for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
            if (thing.category == ThingCategory::Pawn && !reg.all_of<Animal>(e) && !reg.all_of<Visitor>(e) && !reg.all_of<Prisoner>(e) &&
                fighters_->sideOf(e) == kPlayerFaction && !health_->incapacitated(e) && assaultChebyshev(cellOf(pos), assault_.centre) <= ring) {
                ++inner;
            }
        }
        const float ableCount = static_cast<float>(able.size());
        const bool thinned = ableCount < rules.fallBackBelow[assault_.line] * static_cast<float>(assault_.lineStrength);
        const bool breached = inner > 0 && static_cast<float>(inner) >= rules.breachRatio * std::max(1.0f, ableCount);
        if (thinned || breached) {
            ++assault_.line;
            assault_.lineStrength = static_cast<int>(able.size());
            assaultEvent(EventType::AssaultLineFell, assault_.line, thinned ? "thinned" : "breached");
        }
    }

    // Hold points of the line, those facing the attackers first.
    std::vector<int> pts;
    for (int i = 0; i < static_cast<int>(assault_.points.size()); ++i) {
        if (assault_.points[static_cast<size_t>(i)].line == assault_.line) {
            pts.push_back(i);
        }
    }
    if (pts.empty()) {
        return;
    }
    if (attackers > 0) {
        std::stable_sort(pts.begin(), pts.end(), [&](int a, int b) {
            const CellPos& pa = assault_.points[static_cast<size_t>(a)].cell;
            const CellPos& pb = assault_.points[static_cast<size_t>(b)].cell;
            return assaultDist2(static_cast<float>(pa.x), static_cast<float>(pa.y), tx, ty) <
                   assaultDist2(static_cast<float>(pb.x), static_cast<float>(pb.y), tx, ty);
        });
    }
    const size_t used = assault_.line == kAssaultLines - 1
                            ? pts.size()
                            : std::min(pts.size(), std::max<size_t>(2, (able.size() + 1) / 2));
    pts.resize(used);
    std::vector<int> load(assault_.points.size(), 0);
    std::vector<AssaultPost> posts;
    std::vector<Entity> unposted;
    for (const Entity e : able) {  // keep a post that is still in use
        const auto old = std::lower_bound(assault_.posts.begin(), assault_.posts.end(), e,
                                          [](const AssaultPost& p, Entity x) { return p.pawn < x; });
        if (old != assault_.posts.end() && old->pawn == e && std::find(pts.begin(), pts.end(), old->point) != pts.end()) {
            posts.push_back(*old);
            ++load[static_cast<size_t>(old->point)];
        } else {
            unposted.push_back(e);
        }
    }
    for (const Entity e : unposted) {  // the rest to the least held point, the nearest of equals
        const Position& at = reg.get<Position>(e);
        int best = pts.front();
        for (const int p : pts) {
            const CellPos& c = assault_.points[static_cast<size_t>(p)].cell;
            const CellPos& b = assault_.points[static_cast<size_t>(best)].cell;
            if (load[static_cast<size_t>(p)] < load[static_cast<size_t>(best)] ||
                (load[static_cast<size_t>(p)] == load[static_cast<size_t>(best)] &&
                 assaultDist2(static_cast<float>(c.x), static_cast<float>(c.y), at.x, at.y) <
                     assaultDist2(static_cast<float>(b.x), static_cast<float>(b.y), at.x, at.y))) {
                best = p;
            }
        }
        ++load[static_cast<size_t>(best)];
        posts.push_back(AssaultPost{e, best});
        Fighter& f = reg.get<Fighter>(e);
        const CellPos cell = assault_.points[static_cast<size_t>(best)].cell;
        f.mode = FightMode::Fight;
        f.hasGoal = true;
        f.goal = cell;
        f.anchor = cell;
        f.leash = rules.holdLeash;
        f.advances = false;
        fighters_->replan(e);
    }
    std::sort(posts.begin(), posts.end(), [](const AssaultPost& a, const AssaultPost& b) { return a.pawn < b.pawn; });
    assault_.posts = std::move(posts);
}

void Sim::hashAssault(StateHasher& h) const {
    h.add(static_cast<uint64_t>(assault_.phase));
    h.add(assault_.faction.data(), assault_.faction.size());
    h.add(assault_.visit);
    h.add(assault_.nextThink);
    h.add(static_cast<int64_t>(assault_.line));
    h.add(static_cast<int64_t>(assault_.defendersAtStart));
    h.add(static_cast<int64_t>(assault_.lineStrength));
    h.add(assault_.routed);
    h.add(static_cast<uint64_t>(assault_.points.size()));
    for (const AssaultPost& p : assault_.posts) {
        h.add(static_cast<uint64_t>(entt::to_integral(p.pawn)));
        h.add(static_cast<int64_t>(p.point));
    }
    for (const AssaultArrival& a : assault_.coming) {
        h.add(a.faction.data(), a.faction.size());
        h.add(a.points);
        h.add(a.at);
    }
    for (const uint32_t s : assault_.squads) {
        h.add(s);
    }
    for (const std::string& f : assault_.alliesCalled) {
        h.add(f.data(), f.size());
    }
    for (const int t : razedTiles_) {
        h.add(static_cast<int64_t>(t));
    }
}

}  // namespace colony
