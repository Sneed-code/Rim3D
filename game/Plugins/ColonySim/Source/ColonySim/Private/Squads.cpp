// The RTS command layer (sneed 2026-12-21, docs/design/squads.md): squads, control groups, formations, general goals and
// squad morale on top of the fighter AI (Fighters.cpp), which still decides every shot, spot and step.
#include "ColonySim/Squads.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

namespace colony {

namespace {

constexpr float kSquadStepsPerSecond = 30.0f;  // steps in a real second at 1x (the rules' seconds and paces are real ones)

float squadDist(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

float squadCellCentre(int v) {
    return static_cast<float>(v) + 0.5f;
}

uint64_t squadCellKey(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) ^ (static_cast<uint64_t>(static_cast<uint32_t>(c.y)) << 24) ^
           static_cast<uint64_t>(static_cast<uint32_t>(c.x));
}

bool squadAttacker(SquadGoal goal) {
    return goal == SquadGoal::Move || goal == SquadGoal::AttackMove;
}

void squadReadRules(const DefDatabase& defs, SquadRules& r) {
    const Def* def = defs.find("Rules", "SquadRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->integer(key, out)); };
    const auto yes = [&](const char* key, bool& out) { out = def->flag(key, out); };
    yes("startOn", r.startOn);
    whole("thinkEvery", r.thinkEvery);
    num("spacing", r.spacing);
    num("rowGap", r.rowGap);
    whole("lineWidth", r.lineWidth);
    whole("columnWidth", r.columnWidth);
    num("looseFactor", r.looseFactor);
    num("looseJitter", r.looseJitter);
    whole("slotSearch", r.slotSearch);
    num("pace", r.pace);
    num("regroupLag", r.regroupLag);
    yes("moveTogether", r.moveTogether);
    num("slotFollow", r.slotFollow);
    num("moveLeash", r.moveLeash);
    num("attackLeash", r.attackLeash);
    num("holdRadius", r.holdRadius);
    num("holdMinLeash", r.holdMinLeash);
    num("guardRing", r.guardRing);
    num("guardLeash", r.guardLeash);
    num("guardFollow", r.guardFollow);
    num("fallBackLeash", r.fallBackLeash);
    yes("morale", r.morale);
    num("contactSeconds", r.contactSeconds);
    num("moraleHysteresis", r.moraleHysteresis);
    num("pinRatio", r.pinRatio);
    num("pinLost", r.pinLost);
    num("breakRatio", r.breakRatio);
    num("breakLost", r.breakLost);
    num("defendRatio", r.defendRatio);
    num("defendLost", r.defendLost);
    num("fallBackDistance", r.fallBackDistance);
    num("regroupSeconds", r.regroupSeconds);
    num("arrivedRadius", r.arrivedRadius);
    r.thinkEvery = std::max(1, r.thinkEvery);
    r.lineWidth = std::max(1, r.lineWidth);
    r.columnWidth = std::max(1, r.columnWidth);
    r.slotSearch = std::clamp(r.slotSearch, 0, 12);
    r.spacing = std::max(0.5f, r.spacing);
    r.rowGap = std::max(0.5f, r.rowGap);
}

}  // namespace

SquadSystem::SquadSystem(Things& things, Map& map, FighterSystem& fighters, HealthSystem& health, const DefDatabase& defs,
                         const GameTime& time)
    : things_(things), map_(map), fighters_(fighters), health_(health), time_(time) {
    squadReadRules(defs, rules_);
    state_.enabled = rules_.startOn;
}

int64_t SquadSystem::now() const {
    return time_.steps;
}

const CommandSquad* SquadSystem::find(uint32_t id) const {
    for (const CommandSquad& s : state_.squads) {
        if (s.id == id) {
            return &s;
        }
    }
    return nullptr;
}

CommandSquad* SquadSystem::findMutable(uint32_t id) {
    return const_cast<CommandSquad*>(static_cast<const SquadSystem*>(this)->find(id));
}

uint32_t SquadSystem::squadOf(Entity pawn) const {
    for (const CommandSquad& s : state_.squads) {
        if (std::find(s.members.begin(), s.members.end(), pawn) != s.members.end()) {
            return s.id;
        }
    }
    return 0;
}

// ---- Formations -----------------------------------------------------------------------------

void SquadSystem::offsets(const SquadRules& rules, Formation formation, float spacing, int count, std::vector<float>& xy) {
    xy.assign(static_cast<size_t>(std::max(0, count)) * 2, 0.0f);
    if (count <= 0) {
        return;
    }
    const float s = spacing > 0.0f ? spacing : rules.spacing;
    const auto grid = [&](int cols, float across, float back) {
        for (int i = 0; i < count; ++i) {
            const int row = i / cols;
            const int inRow = std::min(cols, count - row * cols);
            const int col = i % cols;
            xy[static_cast<size_t>(i) * 2] = (static_cast<float>(col) - static_cast<float>(inRow - 1) * 0.5f) * across;
            xy[static_cast<size_t>(i) * 2 + 1] = -static_cast<float>(row) * back;
        }
    };
    switch (formation) {
        case Formation::Line: grid(std::min(count, rules.lineWidth), s, rules.rowGap); break;
        case Formation::Column: grid(std::min(count, rules.columnWidth), s, rules.rowGap); break;
        case Formation::Box: grid(static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count)))), s, s); break;
        case Formation::Wedge: {
            // A filled arrowhead: one at the tip, then rows one wider on each side.
            int i = 0;
            for (int row = 0; i < count; ++row) {
                for (int j = 0; j <= 2 * row && i < count; ++j, ++i) {
                    xy[static_cast<size_t>(i) * 2] = static_cast<float>(j - row) * s;
                    xy[static_cast<size_t>(i) * 2 + 1] = -static_cast<float>(row) * rules.rowGap;
                }
            }
            break;
        }
        case Formation::Loose: {
            const float wide = s * rules.looseFactor;
            grid(static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count)))), wide, wide);
            for (int i = 0; i < count; ++i) {
                // Fixed per place, so a blob doesn't shuffle as it walks.
                const uint64_t h = splitMix64(0x5157AD5ULL + static_cast<uint64_t>(i));
                const float jx = static_cast<float>(h & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
                const float jy = static_cast<float>((h >> 16) & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
                xy[static_cast<size_t>(i) * 2] += jx * rules.looseJitter * wide;
                xy[static_cast<size_t>(i) * 2 + 1] += jy * rules.looseJitter * wide;
            }
            break;
        }
    }
    // The formation's middle on the squad's middle.
    float mx = 0.0f;
    float my = 0.0f;
    for (int i = 0; i < count; ++i) {
        mx += xy[static_cast<size_t>(i) * 2];
        my += xy[static_cast<size_t>(i) * 2 + 1];
    }
    mx /= static_cast<float>(count);
    my /= static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        xy[static_cast<size_t>(i) * 2] -= mx;
        xy[static_cast<size_t>(i) * 2 + 1] -= my;
    }
}

// Each member's place now: the formation (or a ring round the guarded thing) round the squad's middle, each on a free
// cell its member can walk to.
void SquadSystem::layOut(CommandSquad& squad) {
    entt::registry& reg = things_.registry();
    const int n = static_cast<int>(squad.members.size());
    squad.slots.assign(static_cast<size_t>(n), CellPos{});
    if (squad.goal == SquadGoal::Guard) {
        const float s = squad.spacing > 0.0f ? squad.spacing : rules_.spacing;
        const float ring = std::max(rules_.guardRing, static_cast<float>(n) * s / 6.2831853f);
        scratch_.assign(static_cast<size_t>(n) * 2, 0.0f);
        for (int i = 0; i < n; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(std::max(1, n));
            scratch_[static_cast<size_t>(i) * 2] = ring * std::sin(a);      // across
            scratch_[static_cast<size_t>(i) * 2 + 1] = ring * std::cos(a);  // forward
        }
    } else {
        offsets(rules_, squad.formation, squad.spacing, n, scratch_);
    }
    const float rx = squad.faceY;  // the formation's right
    const float ry = -squad.faceX;
    std::unordered_set<uint64_t> taken;
    taken.reserve(static_cast<size_t>(n) * 2);
    Regions& regions = map_.regions();
    for (int i = 0; i < n; ++i) {
        const Entity m = squad.members[static_cast<size_t>(i)];
        const float ox = scratch_[static_cast<size_t>(i) * 2];
        const float oy = scratch_[static_cast<size_t>(i) * 2 + 1];
        const float px = squad.centreX + rx * ox + squad.faceX * oy;
        const float py = squad.centreY + ry * ox + squad.faceY * oy;
        const CellPos base{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), squad.level};
        const Position* pos = reg.valid(m) ? reg.try_get<Position>(m) : nullptr;
        const CellPos from = pos != nullptr ? cellOf(*pos) : base;
        const bool able = pos != nullptr && !health_.incapacitated(m);
        bool found = false;
        CellPos best = from;
        for (int r = 0; r <= rules_.slotSearch && !found; ++r) {
            float bestD = 0.0f;
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) {
                        continue;  // the ring at r only
                    }
                    const CellPos c{base.x + dx, base.y + dy, base.level};
                    if (!map_.walkable(c) || map_.isDoor(c) || map_.obstacleDm(c) > 0 || taken.count(squadCellKey(c)) != 0) {
                        continue;
                    }
                    if (able && !regions.canReach(from, c)) {
                        continue;
                    }
                    const float d = squadDist(squadCellCentre(c.x), squadCellCentre(c.y), px, py);
                    if (!found || d < bestD) {
                        best = c;
                        bestD = d;
                        found = true;
                    }
                }
            }
        }
        taken.insert(squadCellKey(best));
        squad.slots[static_cast<size_t>(i)] = best;
    }
}

// ---- Commands -------------------------------------------------------------------------------

void SquadSystem::setEnabled(bool on) {
    if (!on) {
        // The other sides' commanders keep theirs: only the player's layer goes off.
        const auto goes = [](const CommandSquad& s) { return s.army == 0 || s.side == kPlayerFaction; };
        for (const CommandSquad& s : state_.squads) {
            if (goes(s)) {
                for (const Entity m : s.members) {
                    letGo(m);
                }
            }
        }
        state_.squads.erase(std::remove_if(state_.squads.begin(), state_.squads.end(), goes), state_.squads.end());
    }
    state_.enabled = on;
}

bool SquadSystem::canCommand(Entity pawn, FactionId& side, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Mover>(pawn)) {
        error = "that isn't a pawn on the map";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "that pawn is downed or dead";
        return false;
    }
    side = fighters_.factionOf(pawn);
    const Fighter* f = reg.try_get<Fighter>(pawn);
    if (side == kPlayerFaction && (f == nullptr || (!f->drafted && f->defending))) {
        return fighters_.draft(pawn, true, error);  // the player's own: drafted (or taken over from the alarm)
    }
    if (f == nullptr) {
        error = "that pawn isn't a fighter";
        return false;
    }
    return true;
}

void SquadSystem::removeFromSquads(Entity pawn) {
    for (CommandSquad& s : state_.squads) {
        const auto it = std::find(s.members.begin(), s.members.end(), pawn);
        if (it != s.members.end()) {
            const size_t i = static_cast<size_t>(it - s.members.begin());
            s.members.erase(it);
            if (i < s.slots.size()) {
                s.slots.erase(s.slots.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }
}

void SquadSystem::dropEmpty() {
    state_.squads.erase(std::remove_if(state_.squads.begin(), state_.squads.end(), [](const CommandSquad& s) { return s.members.empty(); }),
                        state_.squads.end());
}

void SquadSystem::letGo(Entity pawn) {
    entt::registry& reg = things_.registry();
    Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (f == nullptr) {
        return;
    }
    f->moveOrdered = false;
    f->retreat = false;
    if (const Position* pos = reg.try_get<Position>(pawn)) {
        f->anchor = cellOf(*pos);
    }
    if (f->drafted) {
        f->leash = fighters_.rules().draftLeash;  // as if drafted where it stands
        f->advances = false;
    } else {
        f->leash = 0.0f;  // another side's fighter: back to going for its enemies
        f->advances = true;
    }
    fighters_.replan(pawn);
}

void SquadSystem::release(Entity pawn) {
    if (squadOf(pawn) == 0) {
        return;
    }
    removeFromSquads(pawn);
    dropEmpty();
    letGo(pawn);
}

void SquadSystem::disband(const std::vector<Entity>& pawns) {
    for (const Entity p : pawns) {
        release(p);
    }
}

void SquadSystem::releaseArmy(uint32_t army, bool keep) {
    for (CommandSquad& s : state_.squads) {
        if (army == 0 || s.army != army) {
            continue;
        }
        if (keep) {
            s.army = 0;
            s.against = 0.0f;
            continue;
        }
        const std::vector<Entity> members = std::move(s.members);
        s.members.clear();
        for (const Entity m : members) {
            letGo(m);
        }
    }
    dropEmpty();
}

void SquadSystem::aim(uint32_t id, CellPos cell) {
    CommandSquad* s = findMutable(id);
    if (s == nullptr || !map_.walkable(cell) || (s->goal != SquadGoal::Move && s->goal != SquadGoal::AttackMove && s->goal != SquadGoal::Hold)) {
        return;
    }
    s->target = cell;
    if (s->goal == SquadGoal::Hold) {
        s->centreX = squadCellCentre(cell.x);
        s->centreY = squadCellCentre(cell.y);
        s->level = cell.level;
    }
}

void SquadSystem::setRally(uint32_t id, float x, float y) {
    if (CommandSquad* s = findMutable(id)) {
        s->rallyX = x;
        s->rallyY = y;
    }
}

void SquadSystem::setAgainst(uint32_t id, float enemies) {
    if (CommandSquad* s = findMutable(id)) {
        s->against = enemies;
    }
}

bool SquadSystem::setGroup(int group, const std::vector<Entity>& pawns, std::string& error) {
    if (group < 1 || group > 9) {
        error = "control groups are 1 to 9";
        return false;
    }
    std::vector<Entity>& g = state_.groups[static_cast<size_t>(group)];
    g.clear();
    for (const Entity p : pawns) {
        if (things_.spawned(p) && std::find(g.begin(), g.end(), p) == g.end()) {
            g.push_back(p);
        }
    }
    std::sort(g.begin(), g.end());
    return true;
}

bool SquadSystem::setFormation(const std::vector<Entity>& pawns, Formation formation, float spacing, std::string& error) {
    bool any = false;
    for (const Entity p : pawns) {
        if (CommandSquad* s = findMutable(squadOf(p))) {
            s->formation = formation;
            s->spacing = std::max(0.0f, spacing);
            s->nextThink = now();
            any = true;
        }
    }
    if (!any) {
        error = "none of them is in a squad";
    }
    return any;
}

bool SquadSystem::order(const std::vector<Entity>& pawns, SquadGoal goal, CellPos cell, bool hasFacing, CellPos facing, float radius,
                        Entity guard, Formation formation, float spacing, std::string& error, uint32_t army) {
    if (!state_.enabled && army == 0) {
        error = "squad command is off";
        return false;
    }
    entt::registry& reg = things_.registry();
    if ((goal == SquadGoal::Move || goal == SquadGoal::AttackMove || goal == SquadGoal::Hold) && !map_.walkable(cell)) {
        error = "nobody can stand there";
        return false;
    }
    if (goal == SquadGoal::Guard && (!things_.spawned(guard) || !reg.all_of<Position>(guard))) {
        error = "there is nothing there to guard";
        return false;
    }
    // Who: each pawn once, in id order, all of one side (the first's).
    std::vector<Entity> who(pawns.begin(), pawns.end());
    std::sort(who.begin(), who.end());
    who.erase(std::unique(who.begin(), who.end()), who.end());
    std::vector<Entity> members;
    FactionId side = 0;
    std::string why;
    for (const Entity p : who) {
        if (p == guard) {
            continue;
        }
        FactionId mine = 0;
        if (!canCommand(p, mine, why)) {
            continue;
        }
        if (side == 0) {
            side = mine;
        } else if (mine != side) {
            why = "a squad is all of one side";
            continue;
        }
        members.push_back(p);
    }
    if (members.empty()) {
        error = why.empty() ? "nobody to order" : why;
        return false;
    }

    // The same pawns as a squad already: that squad takes the order (it keeps its id and where it was ordered from).
    CommandSquad* squad = nullptr;
    if (const uint32_t first = squadOf(members.front()); first != 0) {
        CommandSquad* s = findMutable(first);
        std::vector<Entity> had = s->members;
        std::sort(had.begin(), had.end());
        if (had == members && s->army == army) {
            squad = s;
        }
    }
    float cx = 0.0f;
    float cy = 0.0f;
    int level = 0;
    for (const Entity m : members) {
        const Position& p = reg.get<Position>(m);
        cx += p.x;
        cy += p.y;
        level = p.level;
    }
    cx /= static_cast<float>(members.size());
    cy /= static_cast<float>(members.size());
    if (squad == nullptr) {
        for (const Entity m : members) {
            removeFromSquads(m);
        }
        dropEmpty();
        CommandSquad fresh;
        fresh.id = state_.nextId++;
        fresh.side = side;
        fresh.army = army;
        fresh.members = members;
        fresh.rallyX = cx;
        fresh.rallyY = cy;
        fresh.faceX = 0.0f;
        fresh.faceY = 1.0f;
        state_.squads.push_back(std::move(fresh));
        squad = &state_.squads.back();
    } else if (goal != SquadGoal::FallBack) {
        squad->rallyX = cx;
        squad->rallyY = cy;
    }
    // Pawns of another side leave whatever their own side had them do.
    for (const Entity m : members) {
        if (Raider* raider = reg.try_get<Raider>(m); raider != nullptr && army == 0) {  // a raid's commander keeps it one raid
            raider->squad = 0;
        }
        Fighter& f = reg.get<Fighter>(m);
        if (f.mode == FightMode::Flee || f.mode == FightMode::Seize) {
            f.mode = FightMode::Fight;
        }
        f.hasGoal = false;
        f.retreat = false;
        fighters_.replan(m);
    }

    squad->goal = goal;
    squad->formation = formation;
    squad->spacing = std::max(0.0f, spacing);
    squad->level = level;
    squad->guard = goal == SquadGoal::Guard ? guard : kNoEntity;
    squad->mood = goal == SquadGoal::FallBack ? SquadMood::FallingBack : SquadMood::Steady;
    squad->moodSince = now();
    squad->started = static_cast<int>(members.size());
    squad->engaged = false;
    squad->nextThink = now();
    squad->centreX = cx;
    squad->centreY = cy;
    squad->radius = 0.0f;
    const auto face = [&](float fx, float fy) {
        const float d = std::sqrt(fx * fx + fy * fy);
        if (d > 0.5f) {
            squad->faceX = fx / d;
            squad->faceY = fy / d;
        }
    };
    switch (goal) {
        case SquadGoal::Move:
        case SquadGoal::AttackMove:
            squad->target = cell;
            face(squadCellCentre(cell.x) - cx, squadCellCentre(cell.y) - cy);
            if (!rules_.moveTogether) {
                squad->centreX = squadCellCentre(cell.x);
                squad->centreY = squadCellCentre(cell.y);
            }
            break;
        case SquadGoal::Hold:
            squad->target = cell;
            squad->radius = radius > 0.0f ? radius : rules_.holdRadius;
            if (hasFacing) {
                face(squadCellCentre(facing.x) - squadCellCentre(cell.x), squadCellCentre(facing.y) - squadCellCentre(cell.y));
            } else {
                face(squadCellCentre(cell.x) - cx, squadCellCentre(cell.y) - cy);
            }
            squad->centreX = squadCellCentre(cell.x);
            squad->centreY = squadCellCentre(cell.y);
            squad->level = cell.level;
            break;
        case SquadGoal::Guard: {
            const Position& g = reg.get<Position>(guard);
            squad->centreX = g.x;
            squad->centreY = g.y;
            squad->level = g.level;
            squad->target = cellOf(g);
            break;
        }
        case SquadGoal::FallBack:
            if (army != 0) {
                squad->rallyX = squadCellCentre(cell.x);
                squad->rallyY = squadCellCentre(cell.y);
            }
            squad->target = CellPos{static_cast<int>(std::floor(squad->rallyX)), static_cast<int>(std::floor(squad->rallyY)), level};
            squad->centreX = squad->rallyX;
            squad->centreY = squad->rallyY;
            break;
        case SquadGoal::None: break;
    }

    // Who stands where: the places at the end, each taken by the nearest member still without one (fewer cross paths).
    {
        const float keepX = squad->centreX;
        const float keepY = squad->centreY;
        if (goal == SquadGoal::Move || goal == SquadGoal::AttackMove) {
            squad->centreX = squadCellCentre(cell.x);
            squad->centreY = squadCellCentre(cell.y);
        }
        layOut(*squad);
        std::vector<Entity> left = squad->members;
        std::vector<Entity> ordered;
        ordered.reserve(left.size());
        for (const CellPos& slot : squad->slots) {
            size_t best = 0;
            float bestD = 0.0f;
            for (size_t i = 0; i < left.size(); ++i) {
                const Position& p = reg.get<Position>(left[i]);
                const float d = squadDist(p.x, p.y, squadCellCentre(slot.x), squadCellCentre(slot.y));
                if (i == 0 || d < bestD) {
                    best = i;
                    bestD = d;
                }
            }
            ordered.push_back(left[best]);
            left.erase(left.begin() + static_cast<std::ptrdiff_t>(best));
        }
        squad->members = std::move(ordered);
        squad->centreX = keepX;
        squad->centreY = keepY;
    }
    std::sort(state_.squads.begin(), state_.squads.end(), [](const CommandSquad& a, const CommandSquad& b) { return a.id < b.id; });
    return true;
}

// ---- Thinking ------------------------------------------------------------------------------

void SquadSystem::step() {
    if (state_.squads.empty()) {  // (off, only the other sides' commanders have any)
        return;
    }
    bool any = false;
    for (CommandSquad& s : state_.squads) {
        if (now() >= s.nextThink) {
            think(s);
            any = true;
        }
    }
    if (any) {
        dropEmpty();
    }
}

void SquadSystem::dropGone() {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> gone;
    for (const CommandSquad& s : state_.squads) {
        for (const Entity m : s.members) {
            if (!reg.valid(m)) {
                gone.push_back(m);
            }
        }
    }
    for (const Entity m : gone) {
        removeFromSquads(m);
    }
    if (!gone.empty()) {
        dropEmpty();
    }
    for (std::vector<Entity>& g : state_.groups) {
        std::erase_if(g, [&](Entity e) { return !reg.valid(e); });
    }
}

void SquadSystem::think(CommandSquad& squad) {
    ++thinks_;
    squad.nextThink = now() + rules_.thinkEvery;
    entt::registry& reg = things_.registry();
    // Gone, dead, let go by the player (undrafted) or gone over to another side: out of the squad.
    for (size_t i = squad.members.size(); i-- > 0;) {
        const Entity m = squad.members[i];
        const Health* h = reg.valid(m) ? reg.try_get<Health>(m) : nullptr;
        if (!things_.spawned(m) || !reg.all_of<Fighter>(m) || (h != nullptr && h->dead) || fighters_.factionOf(m) != squad.side) {
            squad.members.erase(squad.members.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    for (std::vector<Entity>& g : state_.groups) {
        g.erase(std::remove_if(g.begin(), g.end(), [&](Entity e) { return !things_.spawned(e); }), g.end());
    }
    if (squad.members.empty()) {
        return;
    }

    // Who is still on its feet, and the able enemies its members know of (seen lately).
    const int64_t contact = static_cast<int64_t>(std::lround(rules_.contactSeconds * kSquadStepsPerSecond));
    int able = 0;
    std::vector<Entity> enemies;
    for (const Entity m : squad.members) {
        if (health_.incapacitated(m)) {
            continue;
        }
        ++able;
        for (const KnownEnemy& k : reg.get<Fighter>(m).known) {
            if (k.seenAt >= now() - contact && things_.spawned(k.pawn) && !health_.incapacitated(k.pawn)) {
                enemies.push_back(k.pawn);
            }
        }
    }
    std::sort(enemies.begin(), enemies.end());
    enemies.erase(std::unique(enemies.begin(), enemies.end()), enemies.end());
    squad.able = able;
    squad.enemies = static_cast<int>(enemies.size());
    squad.engaged = !enemies.empty();
    if (squad.engaged) {
        squad.lastContact = now();
    }

    // Average distance of the able members from their places (how strung out the squad is).
    const auto lag = [&]() {
        float sum = 0.0f;
        int count = 0;
        for (size_t i = 0; i < squad.members.size() && i < squad.slots.size(); ++i) {
            const Entity m = squad.members[i];
            if (health_.incapacitated(m)) {
                continue;
            }
            const Position& p = reg.get<Position>(m);
            sum += squadDist(p.x, p.y, squadCellCentre(squad.slots[i].x), squadCellCentre(squad.slots[i].y));
            ++count;
        }
        return count > 0 ? sum / static_cast<float>(count) : 0.0f;
    };

    // Morale: attackers that are beaten go to ground, then fall back; defenders fall back to a second line.
    const float started = static_cast<float>(std::max(1, squad.started));
    const float lost = std::max(0.0f, (started - static_cast<float>(able)) / started);
    // Under a commander only its own share of the enemy counts, not all that its army is up against.
    const float against = squad.army != 0 ? squad.against : static_cast<float>(squad.enemies);
    const float ratio = able > 0 ? against / static_cast<float>(able) : 99.0f;
    const auto fallBack = [&](bool attacker) {
        squad.mood = SquadMood::FallingBack;
        squad.moodSince = now();
        float tx = squad.rallyX;
        float ty = squad.rallyY;
        if (!attacker) {
            // A second line behind the area (or the guarded thing), away from the way it faces.
            tx = squad.centreX - squad.faceX * rules_.fallBackDistance;
            ty = squad.centreY - squad.faceY * rules_.fallBackDistance;
        }
        CellPos t{static_cast<int>(std::floor(tx)), static_cast<int>(std::floor(ty)), squad.level};
        if (!map_.walkable(t)) {
            t = CellPos{static_cast<int>(std::floor(squad.rallyX)), static_cast<int>(std::floor(squad.rallyY)), squad.level};
        }
        squad.goal = SquadGoal::FallBack;
        squad.target = t;
        squad.centreX = squadCellCentre(t.x);
        squad.centreY = squadCellCentre(t.y);
        squad.guard = kNoEntity;
    };
    if (squad.mood == SquadMood::FallingBack || squad.goal == SquadGoal::FallBack) {
        // There and quiet for a while: it steadies and holds where it fell back to.
        const int64_t calm = static_cast<int64_t>(std::lround(rules_.regroupSeconds * kSquadStepsPerSecond));
        if (lag() <= rules_.arrivedRadius && now() - squad.lastContact >= calm) {
            squad.mood = SquadMood::Steady;
            squad.moodSince = now();
            squad.goal = SquadGoal::Hold;
            squad.radius = rules_.holdRadius;
            squad.started = able;
            squad.centreX = squadCellCentre(squad.target.x);
            squad.centreY = squadCellCentre(squad.target.y);
        }
    } else if (rules_.morale && able > 0 && against >= 0.0f) {  // (below 0: its commander says nothing breaks it)
        const bool attacker = squadAttacker(squad.goal);
        const float h = rules_.moraleHysteresis;
        if (attacker) {
            if (lost >= rules_.breakLost || (squad.engaged && ratio >= rules_.breakRatio)) {
                fallBack(true);
            } else {
                const float pinAt = rules_.pinRatio * (squad.mood == SquadMood::Pinned ? 1.0f - h : 1.0f + h);
                const bool pinned = squad.engaged && (ratio >= pinAt || lost >= rules_.pinLost);
                const SquadMood next = pinned ? SquadMood::Pinned : SquadMood::Steady;
                if (next != squad.mood) {
                    squad.mood = next;
                    squad.moodSince = now();
                }
            }
        } else if (lost >= rules_.defendLost || (squad.engaged && ratio >= rules_.defendRatio)) {
            fallBack(false);
        }
    }

    // Moving together: the formation's middle goes on at the squad's pace while its members keep up, and stops while an
    // attack-moving squad (or a pinned one) is in a fight.
    if (squadAttacker(squad.goal) && squad.mood == SquadMood::Steady && !(squad.goal == SquadGoal::AttackMove && squad.engaged)) {
        const float tx = squadCellCentre(squad.target.x);
        const float ty = squadCellCentre(squad.target.y);
        const float d = squadDist(squad.centreX, squad.centreY, tx, ty);
        if (d > 0.01f && (!rules_.moveTogether || squad.slots.empty() || lag() <= rules_.regroupLag)) {
            const float stepLen = rules_.moveTogether ? rules_.pace / kSquadStepsPerSecond * static_cast<float>(rules_.thinkEvery) : d;
            const float go = std::min(stepLen, d);
            if (d > 1.0f) {
                squad.faceX = (tx - squad.centreX) / d;
                squad.faceY = (ty - squad.centreY) / d;
            }
            squad.centreX += (tx - squad.centreX) / d * go;
            squad.centreY += (ty - squad.centreY) / d * go;
        }
    }
    if (squad.goal == SquadGoal::Guard) {
        // A guarded pawn that walks off takes its guards along; a guarded thing that is gone leaves them holding.
        if (const Position* g = things_.spawned(squad.guard) ? reg.try_get<Position>(squad.guard) : nullptr) {
            if (squadDist(g->x, g->y, squad.centreX, squad.centreY) >= rules_.guardFollow) {
                const float d = squadDist(g->x, g->y, squad.centreX, squad.centreY);
                squad.faceX = (g->x - squad.centreX) / d;
                squad.faceY = (g->y - squad.centreY) / d;
                squad.centreX = g->x;
                squad.centreY = g->y;
                squad.level = g->level;
            }
        } else {
            squad.goal = SquadGoal::Hold;
            squad.radius = rules_.holdRadius;
            squad.target = CellPos{static_cast<int>(std::floor(squad.centreX)), static_cast<int>(std::floor(squad.centreY)), squad.level};
            squad.guard = kNoEntity;
        }
    }
    layOut(squad);
    apply(squad);
}

// Each member's fighter is told where it belongs and how far it may go from there; the fighter AI does the rest.
void SquadSystem::apply(CommandSquad& squad) {
    entt::registry& reg = things_.registry();
    const bool fallingBack = squad.mood == SquadMood::FallingBack || squad.goal == SquadGoal::FallBack;
    for (size_t i = 0; i < squad.members.size() && i < squad.slots.size(); ++i) {
        const Entity m = squad.members[i];
        if (health_.incapacitated(m)) {
            continue;
        }
        Fighter& f = reg.get<Fighter>(m);
        const CellPos slot = squad.slots[i];
        float leash = rules_.holdMinLeash;
        switch (squad.goal) {
            case SquadGoal::Move: leash = rules_.moveLeash; break;
            case SquadGoal::AttackMove: leash = rules_.attackLeash; break;
            case SquadGoal::Hold: {
                const float out = squadDist(squadCellCentre(slot.x), squadCellCentre(slot.y), squad.centreX, squad.centreY);
                leash = std::max(rules_.holdMinLeash, squad.radius - out);
                break;
            }
            case SquadGoal::Guard: leash = rules_.guardLeash; break;
            case SquadGoal::FallBack: leash = rules_.fallBackLeash; break;
            case SquadGoal::None: break;
        }
        const bool newRetreat = fallingBack;
        const bool moved = !f.moveOrdered || f.anchor.level != slot.level ||
                           squadDist(squadCellCentre(f.anchor.x), squadCellCentre(f.anchor.y), squadCellCentre(slot.x), squadCellCentre(slot.y)) >=
                               rules_.slotFollow;
        if (moved) {
            f.anchor = slot;
        }
        const bool changed = f.retreat != newRetreat;
        f.moveOrdered = true;
        f.hasGoal = false;
        f.leash = std::max(0.0f, leash);
        f.retreat = newRetreat;
        f.advances = squad.goal == SquadGoal::AttackMove && squad.mood == SquadMood::Steady;
        if (changed) {
            fighters_.replan(m);  // a squad that breaks runs now, not at the next plan
        }
    }
}

// ---- Saves ---------------------------------------------------------------------------------

bool SquadSystem::restore(SquadLayerState state, std::string& error) {
    const entt::registry& reg = things_.registry();
    for (const CommandSquad& s : state.squads) {
        for (const Entity m : s.members) {
            if (!reg.valid(m)) {
                error = "the save has a squad with a pawn that isn't there";
                return false;
            }
        }
    }
    for (std::vector<Entity>& g : state.groups) {
        g.erase(std::remove_if(g.begin(), g.end(), [&](Entity e) { return !reg.valid(e); }), g.end());
    }
    state_ = std::move(state);
    return true;
}

void SquadSystem::hashState(StateHasher& h) const {
    // Never used: nothing added, so the hashes of games and replays from before the layer stay as they were.
    const bool used = state_.enabled || !state_.squads.empty() || state_.nextId != 1 ||
                      std::any_of(state_.groups.begin(), state_.groups.end(), [](const std::vector<Entity>& g) { return !g.empty(); });
    if (!used) {
        return;
    }
    h.add(state_.enabled);
    h.add(state_.nextId);
    h.add(static_cast<uint64_t>(state_.squads.size()));
    for (const CommandSquad& s : state_.squads) {
        h.add(s.id);
        h.add(s.side);
        h.add(static_cast<uint64_t>(s.members.size()));
        for (const Entity m : s.members) {
            h.add(static_cast<uint32_t>(entt::to_integral(m)));
        }
        h.add(s.started);
        h.add(static_cast<int>(s.goal));
        h.add(static_cast<int>(s.formation));
        h.add(s.spacing);
        h.add(s.target.x);
        h.add(s.target.y);
        h.add(s.target.level);
        h.add(s.radius);
        h.add(static_cast<uint32_t>(entt::to_integral(s.guard)));
        h.add(s.faceX);
        h.add(s.faceY);
        h.add(s.centreX);
        h.add(s.centreY);
        h.add(s.level);
        h.add(s.rallyX);
        h.add(s.rallyY);
        h.add(static_cast<int>(s.mood));
        h.add(s.moodSince);
        h.add(s.engaged);
        h.add(s.lastContact);
        h.add(s.nextThink);
        if (s.army != 0) {
            h.add(s.army);
            h.add(s.against);
        }
    }
    for (const std::vector<Entity>& g : state_.groups) {
        h.add(static_cast<uint64_t>(g.size()));
        for (const Entity e : g) {
            h.add(static_cast<uint32_t>(entt::to_integral(e)));
        }
    }
}

}  // namespace colony
