// The commander above the squads (docs/design/commander.md): splits an army into groups, picks where to attack, keeps some
// back, sends them where the fight goes badly and pulls out when it is beaten. It gives squad orders (Squads.cpp) and nothing
// else; every shot, spot and step is still the fighter AI's.
#include "ColonySim/Commander.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr float kCmdStepsPerSecond = 30.0f;  // steps in a real second at 1x (the rules' seconds are real ones)
constexpr int kCmdTurn = 24;                 // 15 degree steps in a full turn
constexpr int kCmdWidest = 8;                // an attack comes from at most this many steps round (120 degrees)
constexpr float kCmdContactSeconds = 10.0f;  // an enemy seen this long ago still counts
constexpr float kCmdTurretWeight = 2.0f;     // a turret counts as two fighters

// Cosine and sine of each 15 degree step, written out so that every machine turns a bearing the same way.
constexpr float kCmdCos[kCmdTurn] = {1.0f,          0.9659258f,  0.8660254f,  0.70710678f, 0.5f,  0.25881905f, 0.0f,  -0.25881905f,
                                     -0.5f,         -0.70710678f, -0.8660254f, -0.9659258f, -1.0f, -0.9659258f, -0.8660254f, -0.70710678f,
                                     -0.5f,         -0.25881905f, 0.0f,        0.25881905f, 0.5f,  0.70710678f, 0.8660254f, 0.9659258f};

int cmdWrap(int bearing) {
    return ((bearing % kCmdTurn) + kCmdTurn) % kCmdTurn;
}

// (x, y) turned by `bearing` steps.
void cmdTurn(float x, float y, int bearing, float& outX, float& outY) {
    const float c = kCmdCos[cmdWrap(bearing)];
    const float s = kCmdCos[cmdWrap(bearing - 6)];
    outX = x * c - y * s;
    outY = x * s + y * c;
}

float cmdDist(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

float cmdMid(int v) {
    return static_cast<float>(v) + 0.5f;
}

CellPos cmdCell(float x, float y) {
    return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
}

bool cmdJobFromName(const std::string& name, ArmyJob& out) {
    for (int i = 0; i < kArmyJobCount; ++i) {
        if (name == armyJobName(static_cast<ArmyJob>(i))) {
            out = static_cast<ArmyJob>(i);
            return true;
        }
    }
    return false;
}

void cmdReadRules(const DefDatabase& defs, CommanderRules& r) {
    if (const Def* def = defs.find("Rules", "CommanderRules")) {
        const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
        const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->integer(key, out)); };
        r.raids = def->flag("raids", r.raids);
        whole("raidMin", r.raidMin);
        whole("groupMin", r.groupMin);
        whole("thinkEvery", r.thinkEvery);
        num("standOff", r.standOff);
        num("feintOff", r.feintOff);
        whole("arcStep", r.arcStep);
        num("arrive", r.arrive);
        num("formUpSeconds", r.formUpSeconds);
        num("flankSeconds", r.flankSeconds);
        num("probeSeconds", r.probeSeconds);
        num("engageShare", r.engageShare);
        num("nearRange", r.nearRange);
        num("reserveGap", r.reserveGap);
        num("reserveDrift", r.reserveDrift);
        num("helpRatio", r.helpRatio);
        num("helpLost", r.helpLost);
        num("sendSeconds", r.sendSeconds);
        num("pressSeconds", r.pressSeconds);
        num("withdrawRatio", r.withdrawRatio);
        whole("withdrawLooks", r.withdrawLooks);
        num("retarget", r.retarget);
        num("angleCost", r.angleCost);
        num("threatCost", r.threatCost);
        num("blockedCost", r.blockedCost);
        num("bearingRoll", r.bearingRoll);
        num("postRadius", r.postRadius);
        num("quietSeconds", r.quietSeconds);
        whole("smallRaidMin", r.smallRaidMin);
        whole("smallGroupMin", r.smallGroupMin);
        whole("regroups", r.regroups);
        num("regroupLost", r.regroupLost);
        num("regroupRatio", r.regroupRatio);
        num("regroupSeconds", r.regroupSeconds);
        num("spotDays", r.spotDays);
        num("gunReach", r.gunReach);
        num("fallenReach", r.fallenReach);
        num("gunCost", r.gunCost);
        num("fallenCost", r.fallenCost);
        num("wayRoll", r.wayRoll);
        whole("wayTries", r.wayTries);
        num("seeRange", r.seeRange);
        static const char* const kCmdUnitKeys[kArmyUnitCount] = {"unitJobs.Foot", "unitJobs.Rider", "unitJobs.Vehicle", "unitJobs.Drone",
                                                                "unitJobs.Mech"};
        for (size_t i = 0; i < r.unitJobs.size(); ++i) {
            cmdJobFromName(def->text(kCmdUnitKeys[i]), r.unitJobs[i]);
        }
        const auto factors = [&](const std::string& path, std::vector<std::pair<std::string, float>>& out) {
            for (const std::string& key : def->keys(path.c_str())) {
                out.emplace_back(key, static_cast<float>(def->number((path + "." + key).c_str(), 1.0)));
            }
        };
        for (size_t i = 0; i < def->count("styles"); ++i) {
            const std::string base = "styles." + std::to_string(i);
            CommanderRules::Style style;
            style.name = def->text((base + ".name").c_str());
            style.says = def->text((base + ".says").c_str());
            style.weight = std::max(0.0f, static_cast<float>(def->number((base + ".weight").c_str(), 1.0)));
            style.minSize = static_cast<int>(def->integer((base + ".minSize").c_str(), 0));
            style.commitSeconds = static_cast<float>(def->number((base + ".commitSeconds").c_str(), style.commitSeconds));
            style.breakLost = static_cast<float>(def->number((base + ".breakLost").c_str(), style.breakLost));
            factors(base + ".byFaction", style.byFaction);
            factors(base + ".byTech", style.byTech);
            for (size_t p = 0; p < def->count((base + ".parts").c_str()); ++p) {
                const std::string at = base + ".parts." + std::to_string(p);
                CommanderRules::Part part;
                cmdJobFromName(def->text((at + ".job").c_str()), part.job);
                part.share = static_cast<float>(def->number((at + ".share").c_str(), 0.0));
                part.bearing = static_cast<int>(def->integer((at + ".bearing").c_str(), 0));
                style.parts.push_back(part);
            }
            if (!style.name.empty() && !style.parts.empty()) {
                r.styles.push_back(std::move(style));
            }
        }
    }
    if (r.styles.empty()) {
        CommanderRules::Style plain;
        plain.name = "Hammer";
        plain.parts = {CommanderRules::Part{ArmyJob::Main, 0.85f, 0}, CommanderRules::Part{ArmyJob::Reserve, 0.15f, 0}};
        r.styles.push_back(std::move(plain));
    }
    r.raidMin = std::max(2, r.raidMin);
    r.groupMin = std::max(1, r.groupMin);
    r.smallRaidMin = std::max(2, r.smallRaidMin);
    r.smallGroupMin = std::max(1, r.smallGroupMin);
    r.thinkEvery = std::max(1, r.thinkEvery);
    r.arcStep = std::clamp(r.arcStep, 1, 6);
    r.standOff = std::max(5.0f, r.standOff);
}

}  // namespace

const char* armyJobName(ArmyJob job) {
    switch (job) {
        case ArmyJob::Main: return "Main";
        case ArmyJob::Flank: return "Flank";
        case ArmyJob::Scout: return "Scout";
        case ArmyJob::Feint: return "Feint";
        case ArmyJob::Reserve: return "Reserve";
    }
    return "";
}

const char* armyTaskName(ArmyTask task) {
    switch (task) {
        case ArmyTask::March: return "March";
        case ArmyTask::Ready: return "Ready";
        case ArmyTask::Attack: return "Attack";
        case ArmyTask::Wait: return "Wait";
        case ArmyTask::Help: return "Help";
        case ArmyTask::Regroup: return "Regroup";
        case ArmyTask::Post: return "Post";
    }
    return "";
}

const char* armyPhaseName(ArmyPhase phase) {
    switch (phase) {
        case ArmyPhase::FormUp: return "FormUp";
        case ArmyPhase::Fight: return "Fight";
        case ArmyPhase::Withdraw: return "Withdraw";
    }
    return "";
}

CommanderSystem::CommanderSystem(Things& things, Map& map, FighterSystem& fighters, HealthSystem& health, SquadSystem& squads,
                                 RaidSystem& raids, const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things), map_(map), fighters_(fighters), health_(health), squads_(squads), raids_(raids), defs_(defs), time_(time), seed_(seed) {
    cmdReadRules(defs, rules_);
    state_.raidsOn = rules_.raids;
}

int64_t CommanderSystem::now() const {
    return time_.steps;
}

int64_t CommanderSystem::steps(float seconds) const {
    return static_cast<int64_t>(std::lround(seconds * kCmdStepsPerSecond));
}

const Army* CommanderSystem::find(uint32_t id) const {
    for (const Army& a : state_.armies) {
        if (a.id == id) {
            return &a;
        }
    }
    return nullptr;
}

uint32_t CommanderSystem::armyOfSquad(uint32_t squad) const {
    const CommandSquad* s = squad != 0 ? squads_.find(squad) : nullptr;
    return s != nullptr ? s->army : 0;
}

bool CommanderSystem::commandsRaid(uint32_t raid) const {
    return raid != 0 && std::any_of(state_.armies.begin(), state_.armies.end(), [&](const Army& a) { return a.raid == raid; });
}

void CommanderSystem::say(const Army& army, std::string message, CellPos cell) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::ArmyOrder;
    e.squad = army.raid;
    e.count = able_;
    e.cell = cell;
    e.message = std::move(message);
    events_->push_back(std::move(e));
}

// ---- Setting an army up ----------------------------------------------------------------------

void CommanderSystem::setRaids(bool on, FactionId side) {
    if (side == 0) {
        state_.raidsOn = on;
        state_.without.clear();
    } else {
        const auto it = std::lower_bound(state_.without.begin(), state_.without.end(), side);
        const bool listed = it != state_.without.end() && *it == side;
        if (on && listed) {
            state_.without.erase(it);
        } else if (!on && !listed) {
            state_.without.insert(it, side);
        }
    }
    if (!on) {
        for (Army& a : state_.armies) {
            if (a.raid != 0 && (side == 0 || a.side == side)) {
                dissolve(a, false);
            }
        }
    }
}

const CommanderRules::Style& CommanderSystem::styleOf(const Army& army) const {
    for (const CommanderRules::Style& s : rules_.styles) {
        if (s.name == army.style) {
            return s;
        }
    }
    return rules_.styles.front();
}

const CommanderRules::Style& CommanderSystem::pickStyle(const Army& army, const std::string& faction) const {
    const Def* def = faction.empty() ? nullptr : defs_.find("Factions", faction);
    const std::string tech = def != nullptr ? def->text("techLevel") : std::string();
    const auto factor = [](const std::vector<std::pair<std::string, float>>& list, const std::string& key) {
        for (const auto& [name, by] : list) {
            if (name == key) {
                return by;
            }
        }
        return 1.0f;
    };
    std::vector<float> weights;
    float total = 0.0f;
    for (const CommanderRules::Style& s : rules_.styles) {
        const float w = army.started >= s.minSize ? s.weight * factor(s.byFaction, faction) * factor(s.byTech, tech) : 0.0f;
        weights.push_back(w);
        total += w;
    }
    // Its own roll, off the world's seed: the sim's stream of random numbers stays as it was for everything else.
    Rng rng(splitMix64(seed_ ^ 0xA4A1ULL ^ (static_cast<uint64_t>(army.id) << 32) ^ static_cast<uint64_t>(now())));
    float pick = rng.unit() * total;
    size_t last = 0;
    for (size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] <= 0.0f) {
            continue;
        }
        last = i;
        if (pick < weights[i]) {
            break;
        }
        pick -= weights[i];
    }
    return rules_.styles[last];
}

// A cell someone from `from` can walk to and stand on, `radius` cells from `at` at most, the nearest.
bool CommanderSystem::openNear(CellPos at, CellPos from, int radius, CellPos& out) const {
    Regions& regions = map_.regions();
    for (int r = 0; r <= radius; ++r) {
        bool found = false;
        int bestD = 0;
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{at.x + dx, at.y + dy, at.level};
                const int d = dx * dx + dy * dy;
                if ((found && d >= bestD) || !map_.walkable(c) || map_.obstacleDm(c) > 0 || map_.isDoor(c) || !regions.canReach(from, c)) {
                    continue;
                }
                out = c;
                bestD = d;
                found = true;
            }
        }
        if (found) {
            return true;
        }
    }
    return false;
}

bool CommanderSystem::placeAt(const Army& army, int bearing, float off, CellPos from, CellPos& out) const {
    float dx = 0.0f;
    float dy = 0.0f;
    cmdTurn(army.frontX, army.frontY, bearing, dx, dy);
    // Nearer in when the map ends or the ground there can't be stood on.
    for (const float share : {1.0f, 0.75f, 0.55f}) {
        CellPos at = cmdCell(cmdMid(army.objective.x) + dx * off * share, cmdMid(army.objective.y) + dy * off * share);
        at.level = army.objective.level;
        if (map_.inBounds(at) && openNear(at, from, 6, out)) {
            return true;
        }
    }
    return false;
}

int CommanderSystem::chooseBearing(const Army& army, CellPos from) const {
    Rng rng(splitMix64(seed_ ^ 0xBEA2ULL ^ (static_cast<uint64_t>(army.id) << 32) ^ static_cast<uint64_t>(now())));
    const float ox = cmdMid(army.objective.x);
    const float oy = cmdMid(army.objective.y);
    int best = 0;
    float bestCost = 0.0f;
    bool any = false;
    for (int k = -kCmdWidest; k <= kCmdWidest; k += 2) {
        const float roll = rng.unit() * rules_.bearingRoll;
        CellPos place;
        if (!placeAt(army, k, rules_.standOff, from, place)) {
            continue;
        }
        float dx = 0.0f;
        float dy = 0.0f;
        cmdTurn(army.frontX, army.frontY, k, dx, dy);
        float cost = roll + rules_.angleCost * static_cast<float>(std::abs(k));
        for (const Foe& foe : foes_) {
            const float ex = foe.x - ox;
            const float ey = foe.y - oy;
            const float d = std::sqrt(ex * ex + ey * ey);
            if (d > 1.0f) {
                cost += rules_.threatCost * foe.weight * std::max(0.0f, (ex * dx + ey * dy) / d);
            }
        }
        if (army.raid != 0) {
            // The guns they know of from before, and where theirs fell.
            for (const Squad& s : raids_.state().squads) {
                if (s.id == army.raid) {
                    CellPos start = cmdCell(ox + dx * rules_.standOff * 1.4f, oy + dy * rules_.standOff * 1.4f);
                    start.level = army.objective.level;
                    cost += 4.0f * rules_.threatCost * danger(s.faction, start, army.objective);
                }
            }
        }
        // The straight way in: how much of it is walls, rock or water.
        const int length = static_cast<int>(rules_.standOff);
        int blocked = 0;
        for (int i = 2; i < length; ++i) {
            CellPos c = cmdCell(ox + dx * static_cast<float>(i), oy + dy * static_cast<float>(i));
            c.level = army.objective.level;
            blocked += map_.walkable(c) ? 0 : 1;
        }
        cost += rules_.blockedCost * static_cast<float>(blocked) / static_cast<float>(std::max(1, length));
        if (!any || cost < bestCost) {
            any = true;
            best = k;
            bestCost = cost;
        }
    }
    return best;
}

// Who goes with whom: special units to the job the rules name for them, the hindmost to the reserve, the rest from one side
// of the army to the other so each group is made of those already nearest its way.
void CommanderSystem::split(Army& army, const CommanderRules::Style& style, int bearing) {
    struct Want {
        ArmyJob job;
        int bearing;
        int count;
        std::vector<Entity> who;
    };
    const entt::registry& reg = things_.registry();
    const int n = static_cast<int>(army.members.size());
    std::vector<Want> wants;
    int given = 0;
    size_t mainAt = 0;
    // The mirror image half of the time, so a hook doesn't always come from the same side.
    Rng rng(splitMix64(seed_ ^ 0x51DEULL ^ (static_cast<uint64_t>(army.id) << 32) ^ static_cast<uint64_t>(now())));
    const int mirror = rng.below(2) == 0 ? 1 : -1;
    for (const CommanderRules::Part& part : style.parts) {
        const int count = static_cast<int>(std::lround(part.share * static_cast<float>(n)));
        if (part.job != ArmyJob::Main && count < groupMinOf(army)) {
            continue;  // too few to be a group: they stay with the main one
        }
        if (part.job == ArmyJob::Main && (wants.empty() || wants[mainAt].job != ArmyJob::Main)) {
            mainAt = wants.size();
        }
        wants.push_back(Want{part.job, bearing + mirror * part.bearing, count, {}});
        given += count;
    }
    if (wants.empty()) {
        wants.push_back(Want{ArmyJob::Main, bearing, 0, {}});
    }
    wants[mainAt].count = std::max(0, wants[mainAt].count + n - given);

    struct Man {
        Entity pawn;
        float back;   // how far behind, along the front
        float turn;   // how far round to one side
    };
    std::vector<Man> men;
    for (const Entity m : army.members) {
        const Position& p = reg.get<Position>(m);
        const float dx = p.x - cmdMid(army.objective.x);
        const float dy = p.y - cmdMid(army.objective.y);
        men.push_back(Man{m, dx * army.frontX + dy * army.frontY, dy * army.frontX - dx * army.frontY});
    }
    if (sorter_) {
        for (size_t i = 0; i < men.size();) {
            const ArmyUnit unit = sorter_(men[i].pawn);
            bool placed = false;
            if (unit != ArmyUnit::Foot) {
                for (Want& w : wants) {
                    if (w.job == rules_.unitJobs[static_cast<size_t>(unit)] && static_cast<int>(w.who.size()) < w.count) {
                        w.who.push_back(men[i].pawn);
                        placed = true;
                        break;
                    }
                }
            }
            if (placed) {
                men.erase(men.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }
    std::sort(men.begin(), men.end(), [](const Man& a, const Man& b) { return a.back != b.back ? a.back > b.back : a.pawn < b.pawn; });
    size_t next = 0;
    for (Want& w : wants) {
        while (w.job == ArmyJob::Reserve && static_cast<int>(w.who.size()) < w.count && next < men.size()) {
            w.who.push_back(men[next++].pawn);
        }
    }
    men.erase(men.begin(), men.begin() + static_cast<std::ptrdiff_t>(next));
    std::sort(men.begin(), men.end(), [](const Man& a, const Man& b) { return a.turn != b.turn ? a.turn < b.turn : a.pawn < b.pawn; });
    std::vector<size_t> order(wants.size());
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return wants[a].bearing < wants[b].bearing; });
    next = 0;
    for (const size_t i : order) {
        Want& w = wants[i];
        while (w.job != ArmyJob::Reserve && static_cast<int>(w.who.size()) < w.count && next < men.size()) {
            w.who.push_back(men[next++].pawn);
        }
    }
    while (next < men.size()) {
        wants[mainAt].who.push_back(men[next++].pawn);
    }

    for (const Want& w : wants) {
        if (w.who.empty()) {
            continue;
        }
        ArmyGroup g;
        g.job = w.job;
        g.task = w.job == ArmyJob::Reserve ? ArmyTask::Wait : ArmyTask::March;
        g.taskSince = now();
        g.bearing = std::clamp(w.bearing, -11, 11);
        std::string why;
        const CellPos here = cellOf(reg.get<Position>(w.who.front()));
        if (!squads_.order(w.who, SquadGoal::None, here, false, CellPos{}, 0.0f, kNoEntity, Formation::Loose, 0.0f, why, army.id)) {
            continue;
        }
        g.squad = squads_.squadOf(w.who.front());
        g.cell = here;
        army.groups.push_back(g);
    }
}

bool CommanderSystem::begin(Army army, std::string& error) {
    const entt::registry& reg = things_.registry();
    float cx = 0.0f;
    float cy = 0.0f;
    for (const Entity m : army.members) {
        const Position& p = reg.get<Position>(m);
        cx += p.x;
        cy += p.y;
    }
    cx /= static_cast<float>(army.members.size());
    cy /= static_cast<float>(army.members.size());
    const CellPos from = cellOf(reg.get<Position>(army.members.front()));
    CellPos open;
    if (!openNear(army.objective, from, 6, open)) {
        error = "there is no way there";
        return false;
    }
    army.id = state_.nextId++;
    army.started = static_cast<int>(army.members.size());
    army.rallyX = cx;
    army.rallyY = cy;
    army.phaseSince = now();
    army.nextThink = now() + rules_.thinkEvery;
    // Attacking, the front looks back the way it came; defending, out from the middle of the map unless an enemy is known.
    float fx = cx - cmdMid(army.objective.x);
    float fy = cy - cmdMid(army.objective.y);
    foes_.clear();
    const bool defend = army.stance == ArmyStance::Defend;
    if (defend) {
        // (An army that defends has nothing to look at yet.)
        fx = cmdMid(army.objective.x) - 0.5f * static_cast<float>(map_.width());
        fy = cmdMid(army.objective.y) - 0.5f * static_cast<float>(map_.height());
    }
    const float d = std::sqrt(fx * fx + fy * fy);
    army.frontX = d > 1.0f ? fx / d : 0.0f;
    army.frontY = d > 1.0f ? fy / d : -1.0f;
    able_ = army.started;
    if (defend) {
        CommanderRules::Style line;
        line.parts = {CommanderRules::Part{ArmyJob::Main, 0.4f, 0}, CommanderRules::Part{ArmyJob::Flank, 0.175f, -5},
                      CommanderRules::Part{ArmyJob::Flank, 0.175f, 5}, CommanderRules::Part{ArmyJob::Reserve, 0.25f, 0}};
        army.style = "Defend";
        army.phase = ArmyPhase::Fight;
        split(army, line, 0);
        for (size_t i = 0; i < army.groups.size(); ++i) {
            holdBack(army, i);
        }
    } else {
        const Squad* raid = nullptr;
        for (const Squad& s : raids_.state().squads) {
            raid = s.id == army.raid && army.raid != 0 ? &s : raid;
        }
        if (army.style.empty()) {
            army.style = pickStyle(army, raid != nullptr ? raid->faction : std::string()).name;
        }
        const CommanderRules::Style& style = styleOf(army);
        // Too near already to go round: straight in from here.
        const bool near = d < rules_.standOff + 10.0f;
        split(army, style, near ? 0 : chooseBearing(army, from));
        army.phase = near ? ArmyPhase::Fight : ArmyPhase::FormUp;
        army.probed = near || std::none_of(army.groups.begin(), army.groups.end(), [](const ArmyGroup& g) { return g.job == ArmyJob::Scout; });
        look(army);  // the reserve waits behind the main group: where that stands, not what the last army looked like
        for (size_t i = 0; i < army.groups.size(); ++i) {
            const ArmyJob job = army.groups[i].job;
            if (job == ArmyJob::Reserve) {
                holdBack(army, i);
            } else if (job == ArmyJob::Scout || (near && job == ArmyJob::Main)) {
                attack(army, i);
            } else {
                march(army, i);
            }
        }
        say(army, style.says, army.objective);
    }
    ++stats_.armies;
    state_.armies.push_back(std::move(army));
    return true;
}

bool CommanderSystem::start(const std::vector<Entity>& pawns, ArmyStance stance, CellPos cell, const std::string& style, std::string& error) {
    if (!map_.inBounds(cell)) {
        error = "that is off the map";
        return false;
    }
    if (!style.empty() && std::none_of(rules_.styles.begin(), rules_.styles.end(), [&](const CommanderRules::Style& s) { return s.name == style; })) {
        error = "there is no way of fighting called '" + style + "'";
        return false;
    }
    Army army;
    std::vector<Entity> who(pawns.begin(), pawns.end());
    std::sort(who.begin(), who.end());
    who.erase(std::unique(who.begin(), who.end()), who.end());
    std::string why = "nobody to command";
    for (const Entity p : who) {
        FactionId side = 0;
        if (!squads_.canCommand(p, side, why)) {
            continue;
        }
        if (army.side == 0) {
            army.side = side;
        } else if (army.side != side) {
            why = "an army is all of one side";
            continue;
        }
        army.members.push_back(p);
    }
    if (army.members.empty()) {
        error = why;
        return false;
    }
    army.stance = stance;
    army.objective = cell;
    army.style = style;
    CellPos open;
    if (!openNear(cell, cellOf(things_.registry().get<Position>(army.members.front())), 6, open)) {
        error = "there is no way there";
        return false;
    }
    // Out of the armies they were in, and out of their raid.
    std::string ignored;
    stop(army.members, ignored);
    entt::registry& reg = things_.registry();
    for (const Entity m : army.members) {
        if (Raider* raider = reg.try_get<Raider>(m)) {
            raider->squad = 0;
        }
    }
    return begin(std::move(army), error);
}

bool CommanderSystem::stop(const std::vector<Entity>& pawns, std::string& error) {
    bool any = false;
    for (Army& a : state_.armies) {
        const bool theirs = std::any_of(pawns.begin(), pawns.end(), [&](Entity p) { return std::binary_search(a.members.begin(), a.members.end(), p); });
        if (theirs && a.id != 0) {
            dissolve(a, false);
            any = true;
        }
    }
    state_.armies.erase(std::remove_if(state_.armies.begin(), state_.armies.end(), [](const Army& a) { return a.id == 0; }), state_.armies.end());
    if (!any) {
        error = "none of them is under a commander";
    }
    return any;
}

// The army is over: its id goes to 0 and the next step (or stop) takes it off the list.
void CommanderSystem::dissolve(Army& army, bool keep) {
    if (army.id != 0) {
        squads_.releaseArmy(army.id, keep);
    }
    army.id = 0;
    army.raid = 0;
    army.groups.clear();
}

void CommanderSystem::releaseRaid(uint32_t raid) {
    for (Army& a : state_.armies) {
        if (raid != 0 && a.raid == raid) {
            dissolve(a, false);
        }
    }
}

// Raids big enough that attack on foot get a commander: assaults, and sieges once they come in. Drop pods land in the middle
// of things and the others are after something else. One with no way to the colony stays as it was (it breaks in first).
void CommanderSystem::adoptRaids() {
    if (!state_.raidsOn) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (const Squad& squad : raids_.state().squads) {
        const int least = raidMinOf(squad.faction);
        const bool assaults = squad.strategy == RaidStrategy::Assault || squad.strategy == RaidStrategy::Frenzy ||
                              (squad.strategy == RaidStrategy::Siege && squad.siege.stage == SiegeStage::Assault);
        if (!assaults || squad.aboard > 0 || squad.started < least || squad.state == SquadState::Rout || !squad.hasTarget || squad.hasBreach ||
            (!squad.members.empty() && reg.valid(squad.members.front()) && reg.all_of<DevApart>(squad.members.front())) ||
            squad.standDown || commandsRaid(squad.id) || std::binary_search(state_.without.begin(), state_.without.end(), squad.side)) {
            continue;
        }
        Army army;
        army.side = squad.side;
        army.raid = squad.id;
        army.objective = squad.target;
        for (const Entity m : squad.members) {
            const Fighter* f = reg.valid(m) ? reg.try_get<Fighter>(m) : nullptr;
            const Raider* r = f != nullptr ? reg.try_get<Raider>(m) : nullptr;
            if (r != nullptr && things_.spawned(m) && !health_.incapacitated(m) && !r->cornered && r->loot == kNoEntity && f->mode != FightMode::Flee) {
                army.members.push_back(m);
            }
        }
        if (static_cast<int>(army.members.size()) < least) {
            continue;
        }
        std::string why;
        begin(std::move(army), why);
    }
}

// ---- Orders ----------------------------------------------------------------------------------

bool CommanderSystem::give(Army& army, size_t i, ArmyTask task, uint8_t goal, CellPos cell, float radius) {
    ArmyGroup& g = army.groups[i];
    const CommandSquad* squad = squads_.find(g.squad);
    if (squad == nullptr) {
        return false;
    }
    std::vector<Entity> who;
    for (const Entity m : squad->members) {
        if (!health_.incapacitated(m)) {
            who.push_back(m);
        }
    }
    if (who.empty()) {
        return false;
    }
    const uint32_t before = g.squad;
    const float backX = squad->rallyX;
    const float backY = squad->rallyY;
    const bool inFight = g.task == ArmyTask::Attack || g.task == ArmyTask::Help;
    std::string why;
    // Marching and waiting groups face the enemy.
    if (!squads_.order(who, static_cast<SquadGoal>(goal), cell, true, army.objective, radius, kNoEntity, Formation::Loose, 0.0f, why, army.id)) {
        return false;
    }
    g.squad = squads_.squadOf(who.front());
    if (inFight && static_cast<SquadGoal>(goal) != SquadGoal::FallBack) {
        squads_.setRally(g.squad, backX, backY);  // if it breaks it goes back to where it formed up, not to here
    }
    for (ArmyGroup& other : army.groups) {
        other.helps = other.helps == before ? g.squad : other.helps;
    }
    g.task = task;
    g.taskSince = now();
    g.cell = cell;
    if (hook_) {
        hook_(ArmyOrder{army.id, army.side, g.squad, g.job, task, cell});
    }
    return true;
}

void CommanderSystem::attack(Army& army, size_t i) {
    const CommandSquad* squad = squads_.find(army.groups[i].squad);
    CellPos cell;
    if (squad != nullptr && !squad->members.empty() &&
        openNear(army.objective, cellOf(things_.registry().get<Position>(squad->members.front())), 6, cell)) {
        army.groups[i].helps = 0;
        give(army, i, ArmyTask::Attack, static_cast<uint8_t>(SquadGoal::AttackMove), cell);
    }
}

void CommanderSystem::march(Army& army, size_t i) {
    ArmyGroup& g = army.groups[i];
    const CommandSquad* squad = squads_.find(g.squad);
    if (squad == nullptr || squad->members.empty()) {
        return;
    }
    const CellPos from = cellOf(things_.registry().get<Position>(squad->members.front()));
    const float off = g.job == ArmyJob::Feint ? rules_.feintOff : rules_.standOff;
    CellPos cell;
    // One leg on, over places that can't be reached to the next that can.
    while (g.at != g.bearing) {
        const int next = g.at == kArmyNoBearing ? std::clamp(g.bearing, -rules_.arcStep, rules_.arcStep)
                                                : g.at + std::clamp(g.bearing - g.at, -rules_.arcStep, rules_.arcStep);
        g.at = next;
        if (placeAt(army, next, next == g.bearing ? off : rules_.standOff, from, cell)) {
            // Nobody stops for a fight on the way round; the main group does.
            const SquadGoal goal = g.job == ArmyJob::Flank ? SquadGoal::Move : SquadGoal::AttackMove;
            give(army, i, ArmyTask::March, static_cast<uint8_t>(goal), cell);
            return;
        }
    }
    g.task = ArmyTask::Ready;
    g.taskSince = now();
}

// A reserve waits behind the main group (a defending one behind the line), a defender goes to its post.
void CommanderSystem::holdBack(Army& army, size_t i) {
    ArmyGroup& g = army.groups[i];
    const CommandSquad* squad = squads_.find(g.squad);
    if (squad == nullptr || squad->members.empty()) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const CellPos from = cellOf(reg.get<Position>(squad->members.front()));
    CellPos cell = from;
    ArmyTask task = ArmyTask::Wait;
    if (army.stance == ArmyStance::Defend) {
        if (g.job == ArmyJob::Reserve) {
            if (!openNear(army.objective, from, 6, cell)) {
                return;
            }
        } else {
            task = ArmyTask::Post;
            if (!placeAt(army, g.bearing, rules_.postRadius, from, cell)) {
                return;
            }
        }
    } else {
        // Behind the biggest main group, away from the enemy.
        int best = -1;
        for (size_t k = 0; k < army.groups.size() && k < looks_.size(); ++k) {
            const ArmyGroup& other = army.groups[k];
            if (k != i && other.task != ArmyTask::Wait && other.task != ArmyTask::Regroup && looks_[k].able > 0 &&
                (best < 0 || (other.job == ArmyJob::Main) > (army.groups[static_cast<size_t>(best)].job == ArmyJob::Main) ||
                 ((other.job == ArmyJob::Main) == (army.groups[static_cast<size_t>(best)].job == ArmyJob::Main) &&
                  looks_[k].able > looks_[static_cast<size_t>(best)].able))) {
                best = static_cast<int>(k);
            }
        }
        if (best >= 0) {
            const GroupLook& front = looks_[static_cast<size_t>(best)];
            float dx = front.x - cmdMid(army.objective.x);
            float dy = front.y - cmdMid(army.objective.y);
            const float d = std::sqrt(dx * dx + dy * dy);
            dx = d > 5.0f ? dx / d : army.frontX;
            dy = d > 5.0f ? dy / d : army.frontY;
            CellPos at = cmdCell(front.x + dx * rules_.reserveGap, front.y + dy * rules_.reserveGap);
            at.x = std::clamp(at.x, 2, std::max(2, map_.width() - 3));
            at.y = std::clamp(at.y, 2, std::max(2, map_.height() - 3));
            if (!openNear(at, from, 8, cell)) {
                cell = from;
            }
        }
    }
    if (g.task == task && squad->goal == SquadGoal::Hold) {
        if (cmdDist(cmdMid(cell.x), cmdMid(cell.y), cmdMid(g.cell.x), cmdMid(g.cell.y)) >= rules_.reserveDrift) {
            squads_.aim(g.squad, cell);  // moves up without everyone stopping to think
            g.cell = cell;
            if (hook_) {
                hook_(ArmyOrder{army.id, army.side, g.squad, g.job, task, cell});
            }
        }
        return;
    }
    give(army, i, task, static_cast<uint8_t>(SquadGoal::Hold), cell);
}

// ---- Thinking --------------------------------------------------------------------------------

void CommanderSystem::step() {
    if (now() % 15 == 0) {
        watchRaids();
        adoptRaids();
    }
    if (state_.armies.empty()) {
        return;
    }
    for (Army& a : state_.armies) {
        if (a.id != 0 && now() >= a.nextThink) {
            a.nextThink = now() + rules_.thinkEvery;
            think(a);
        }
    }
    state_.armies.erase(std::remove_if(state_.armies.begin(), state_.armies.end(), [](const Army& a) { return a.id == 0; }), state_.armies.end());
}

// How each group stands and which able enemies the army knows of, each counted against the group nearest to it.
void CommanderSystem::look(Army& army) {
    const entt::registry& reg = things_.registry();
    stampNow_ += 2;  // this value: looked at; one more: an able enemy
    looks_.assign(army.groups.size(), GroupLook{});
    foes_.clear();
    able_ = 0;
    const int64_t since = now() - steps(kCmdContactSeconds);
    const auto mark = [&](Entity e) {
        const size_t at = static_cast<size_t>(entt::to_entity(e));
        if (at >= stamp_.size()) {
            stamp_.resize(at + 1, 0);
        }
        if (stamp_[at] >= stampNow_) {
            return false;
        }
        stamp_[at] = stampNow_;
        return true;
    };
    for (size_t i = 0; i < army.groups.size(); ++i) {
        const CommandSquad* squad = squads_.find(army.groups[i].squad);
        if (squad == nullptr) {
            continue;
        }
        GroupLook& look = looks_[i];
        look.started = squad->started;
        for (const Entity m : squad->members) {
            const Fighter* f = reg.valid(m) ? reg.try_get<Fighter>(m) : nullptr;
            if (f == nullptr || !things_.spawned(m) || !mark(m)) {
                continue;
            }
            ++look.members;
            if (health_.incapacitated(m)) {
                continue;
            }
            const Position& p = reg.get<Position>(m);
            look.lead = look.able == 0 ? m : look.lead;
            ++look.able;
            look.x += p.x;
            look.y += p.y;
            for (const KnownEnemy& k : f->known) {
                if (k.seenAt < since) {
                    continue;
                }
                if (!mark(k.pawn)) {
                    // Seen already, by this group or another.
                    look.engaged = look.engaged || stamp_[static_cast<size_t>(entt::to_entity(k.pawn))] == stampNow_ + 1;
                    continue;
                }
                if (!things_.spawned(k.pawn) || health_.incapacitated(k.pawn)) {
                    continue;
                }
                const Fighter* theirs = reg.try_get<Fighter>(k.pawn);
                if (theirs != nullptr && theirs->mode == FightMode::Flee) {
                    continue;  // running: no threat
                }
                look.engaged = true;
                stamp_[static_cast<size_t>(entt::to_entity(k.pawn))] = stampNow_ + 1;
                foes_.push_back(Foe{k.pawn, k.x, k.y, reg.all_of<Turret>(k.pawn) ? kCmdTurretWeight : 1.0f});
            }
        }
        if (look.able > 0) {
            look.x /= static_cast<float>(look.able);
            look.y /= static_cast<float>(look.able);
        }
        able_ += look.able;
    }
    for (const Foe& foe : foes_) {
        int best = -1;
        float bestD = rules_.nearRange;
        for (size_t i = 0; i < looks_.size(); ++i) {
            if (looks_[i].able == 0 || army.groups[i].task == ArmyTask::Wait) {
                continue;
            }
            const float d = cmdDist(foe.x, foe.y, looks_[i].x, looks_[i].y);
            if (d < bestD) {
                best = static_cast<int>(i);
                bestD = d;
            }
        }
        if (best >= 0) {
            looks_[static_cast<size_t>(best)].facing += foe.weight;
        }
    }
    // Those who never break (a frenzied pack) don't count what is against them: their groups neither go to ground nor fall back.
    const bool reckless = !army.style.empty() && styleOf(army).breakLost > 1.0f;
    for (size_t i = 0; i < looks_.size(); ++i) {
        squads_.setAgainst(army.groups[i].squad, reckless ? -1.0f : looks_[i].facing);
    }
    // Those the player took out of it (still on their feet, in none of its groups) are no loss and no part of it.
    army.members.erase(std::remove_if(army.members.begin(), army.members.end(),
                                      [&](Entity m) {
                                          if (!things_.spawned(m) || health_.incapacitated(m)) {
                                              return false;
                                          }
                                          const size_t at = static_cast<size_t>(entt::to_entity(m));
                                          if (at < stamp_.size() && stamp_[at] == stampNow_) {
                                              return false;
                                          }
                                          --army.started;
                                          return true;
                                      }),
                       army.members.end());
}

void CommanderSystem::think(Army& army) {
    if (army.raid != 0) {
        const Squad* raid = nullptr;
        for (const Squad& s : raids_.state().squads) {
            raid = s.id == army.raid ? &s : raid;
        }
        if (raid == nullptr || raid->state == SquadState::Rout) {
            dissolve(army, false);
            return;
        }
        // Its target moves with the colony's people.
        if (cmdDist(cmdMid(raid->target.x), cmdMid(raid->target.y), cmdMid(army.objective.x), cmdMid(army.objective.y)) >= rules_.retarget) {
            army.objective = raid->target;
            for (ArmyGroup& g : army.groups) {
                const CommandSquad* squad = squads_.find(g.squad);
                CellPos cell;
                if (g.task == ArmyTask::Attack && squad != nullptr && !squad->members.empty() &&
                    openNear(army.objective, cellOf(things_.registry().get<Position>(squad->members.front())), 6, cell)) {
                    squads_.aim(g.squad, cell);
                    g.cell = cell;
                }
            }
        }
    }
    look(army);
    if (army.phase != ArmyPhase::Withdraw) {
        // Shut out (a wall went up): a raid goes back to finding its own way in, an army ends where it stands.
        const auto first = std::find_if(looks_.begin(), looks_.end(), [](const GroupLook& l) { return l.lead != kNoEntity; });
        CellPos open;
        if (first != looks_.end() && !openNear(army.objective, cellOf(things_.registry().get<Position>(first->lead)), 6, open)) {
            dissolve(army, squads_.enabled() && army.raid == 0);
            return;
        }
    }
    for (size_t i = army.groups.size(); i-- > 0;) {
        if (looks_[i].able == 0) {
            army.groups.erase(army.groups.begin() + static_cast<std::ptrdiff_t>(i));
            looks_.erase(looks_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    if (army.groups.empty()) {
        dissolve(army, false);
        return;
    }
    if (std::any_of(looks_.begin(), looks_.end(), [](const GroupLook& l) { return l.engaged; })) {
        army.lastContact = now();
        army.contactAt = army.contactAt == 0 ? now() : army.contactAt;
    }

    if (army.phase == ArmyPhase::Withdraw && army.raid != 0) {
        thinkRegroup(army);
        return;
    }
    if (army.phase == ArmyPhase::Withdraw) {
        // Back and quiet: the squads steady by themselves and hold there.
        if (std::all_of(army.groups.begin(), army.groups.end(), [&](const ArmyGroup& g) {
                const CommandSquad* s = squads_.find(g.squad);
                return s == nullptr || s->goal == SquadGoal::Hold;
            })) {
            dissolve(army, squads_.enabled());
        }
        return;
    }
    if (army.stance == ArmyStance::Defend) {
        thinkDefend(army);
        return;
    }

    // Beaten: too many down, or outmatched for a while with nothing left to send.
    const CommanderRules::Style& style = styleOf(army);
    const float lost = static_cast<float>(army.started - able_) / static_cast<float>(std::max(1, army.started));
    float against = 0.0f;
    for (const Foe& foe : foes_) {
        against += foe.weight;
    }
    const bool reserve = std::any_of(army.groups.begin(), army.groups.end(), [](const ArmyGroup& g) { return g.task == ArmyTask::Wait; });
    army.beaten = !reserve && against >= rules_.withdrawRatio * static_cast<float>(able_) ? army.beaten + 1 : 0;
    // Losing people without getting anywhere: better to break off in good time and try another side than to be ground down.
    if (lost >= rules_.regroupLost && style.breakLost <= 1.0f && lost < style.breakLost && against >= 0.5f * static_cast<float>(able_) && regroup(army, against)) {
        return;
    }
    if (lost >= style.breakLost || army.beaten >= rules_.withdrawLooks) {
        if (style.breakLost > 1.0f) {
            army.beaten = 0;  // they don't know the word (a frenzied pack)
        } else if (lost < style.breakLost && regroup(army, against)) {
            return;
        } else {
            withdraw(army);
            return;
        }
    }
    if (army.phase == ArmyPhase::FormUp) {
        thinkFormUp(army);
    } else {
        thinkFight(army);
    }
}

void CommanderSystem::withdraw(Army& army) {
    ++stats_.pulledOut;
    say(army, "pulling out", army.objective);
    if (army.raid != 0) {
        raids_.withdraw(army.raid);  // it runs for the edge at its next look, and its army ends with that
        return;
    }
    army.phase = ArmyPhase::Withdraw;
    army.phaseSince = now();
    for (size_t i = 0; i < army.groups.size(); ++i) {
        give(army, i, ArmyTask::Regroup, static_cast<uint8_t>(SquadGoal::FallBack), cmdCell(army.rallyX, army.rallyY));
    }
}

void CommanderSystem::thinkFormUp(Army& army) {
    bool met = false;  // the enemy has come to the main group: no more waiting
    for (size_t i = 0; i < army.groups.size(); ++i) {
        ArmyGroup& g = army.groups[i];
        const GroupLook& l = looks_[i];
        if (g.task == ArmyTask::March) {
            const float able = static_cast<float>(l.able);
            if (g.job == ArmyJob::Flank && l.facing >= able) {
                attack(army, i);
            } else if (g.job != ArmyJob::Flank && l.facing >= rules_.engageShare * able && l.facing > 0.0f) {
                g.task = ArmyTask::Ready;  // it fights from here (its squad stopped already)
                g.taskSince = now();
            } else if (cmdDist(l.x, l.y, cmdMid(g.cell.x), cmdMid(g.cell.y)) <= rules_.arrive) {
                march(army, i);
            }
        } else if (g.task == ArmyTask::Wait) {
            holdBack(army, i);
        }
        met = met || (g.job == ArmyJob::Main && l.facing > 0.0f && l.facing >= rules_.engageShare * static_cast<float>(l.able));
    }
    const int64_t waited = now() - army.phaseSince;
    if (!army.probed) {
        // The scouts find out where the enemy is strong; then the main attack is aimed at the other side.
        const bool found = army.contactAt != 0 && now() - army.contactAt >= steps(rules_.probeSeconds);
        if (!found && !met && waited < steps(2.0f * rules_.formUpSeconds)) {
            return;
        }
        army.probed = true;
        army.phaseSince = now();
        for (size_t i = 0; i < army.groups.size() && !met; ++i) {
            ArmyGroup& g = army.groups[i];
            if (g.job != ArmyJob::Main) {
                continue;
            }
            const int bearing = chooseBearing(army, cellOf(things_.registry().get<Position>(looks_[i].lead)));
            if (g.at != kArmyNoBearing && std::abs(bearing - g.at) >= 2) {
                g.bearing = bearing;
                march(army, i);
            }
        }
    }
    const bool everyone = std::none_of(army.groups.begin(), army.groups.end(), [](const ArmyGroup& g) { return g.task == ArmyTask::March; });
    if (!everyone && !met && now() - army.phaseSince < steps(rules_.formUpSeconds)) {
        return;
    }
    // The word is given: everyone goes but a feint, and a flank still on its way, which finishes it first.
    army.phase = ArmyPhase::Fight;
    army.phaseSince = now();
    army.contactAt = met ? now() : 0;  // the clock for the reserve starts with the real fight
    for (size_t i = 0; i < army.groups.size(); ++i) {
        const ArmyGroup& g = army.groups[i];
        const bool late = g.job == ArmyJob::Flank && g.task == ArmyTask::March;
        if (g.task != ArmyTask::Attack && g.task != ArmyTask::Wait && g.task != ArmyTask::Regroup && g.job != ArmyJob::Feint && !late) {
            attack(army, i);
        }
    }
}

// The group worst off that is worth helping, -1 for none.
int CommanderSystem::worst(const Army& army, size_t except) const {
    int best = -1;
    float bestScore = 0.0f;
    for (size_t i = 0; i < army.groups.size(); ++i) {
        const ArmyGroup& g = army.groups[i];
        const GroupLook& l = looks_[i];
        if (i == except || g.task == ArmyTask::Wait || g.task == ArmyTask::Regroup || !l.engaged || l.facing <= 0.0f) {
            continue;
        }
        const CommandSquad* squad = squads_.find(g.squad);
        const float ratio = l.facing / static_cast<float>(std::max(1, l.able));
        const float down = static_cast<float>(l.started - l.able) / static_cast<float>(std::max(1, l.started));
        const bool trouble = ratio >= rules_.helpRatio || down >= rules_.helpLost || (squad != nullptr && squad->mood != SquadMood::Steady);
        // Helped already: the next one goes elsewhere first.
        const bool helped = std::any_of(army.groups.begin(), army.groups.end(), [&](const ArmyGroup& o) { return o.task == ArmyTask::Help && o.helps == g.squad; });
        const float score = ratio + 2.0f * down - (helped ? 2.0f : 0.0f);
        if (trouble && score > 0.0f && (best < 0 || score > bestScore)) {
            best = static_cast<int>(i);
            bestScore = score;
        }
    }
    return best;
}

void CommanderSystem::thinkFight(Army& army) {
    const CommanderRules::Style& style = styleOf(army);
    const bool contact = army.contactAt != 0;
    const bool fightOn = contact && now() - army.contactAt >= steps(style.commitSeconds);
    for (size_t i = 0; i < army.groups.size(); ++i) {
        ArmyGroup& g = army.groups[i];
        const GroupLook& l = looks_[i];
        const CommandSquad* squad = squads_.find(g.squad);
        if (squad == nullptr) {
            continue;
        }
        if (g.task != ArmyTask::Regroup && squad->goal == SquadGoal::FallBack) {
            g.task = ArmyTask::Regroup;  // it broke by itself
            g.taskSince = now();
            continue;
        }
        switch (g.task) {
            case ArmyTask::March:
                // A flank on its way round: it turns in when it is there, too late, or has run into them.
                if (now() - army.phaseSince >= steps(rules_.flankSeconds) && contact) {
                    attack(army, i);
                } else if (l.facing >= static_cast<float>(l.able)) {
                    attack(army, i);
                } else if (cmdDist(l.x, l.y, cmdMid(g.cell.x), cmdMid(g.cell.y)) <= rules_.arrive) {
                    march(army, i);
                    if (g.task == ArmyTask::Ready) {
                        attack(army, i);
                    }
                }
                break;
            case ArmyTask::Ready:
                // A feint shoots from where it shows itself until the real attack has bitten.
                if (g.job != ArmyJob::Feint || fightOn) {
                    attack(army, i);
                }
                break;
            case ArmyTask::Attack:
                // Pinned, but not outnumbered any more: on with it.
                if (squad->mood == SquadMood::Pinned && l.facing <= static_cast<float>(l.able) && now() - g.taskSince >= steps(rules_.pressSeconds)) {
                    attack(army, i);
                }
                break;
            case ArmyTask::Help:
                if (cmdDist(l.x, l.y, cmdMid(g.cell.x), cmdMid(g.cell.y)) <= rules_.arrive || now() - g.taskSince >= steps(rules_.flankSeconds)) {
                    attack(army, i);
                }
                break;
            case ArmyTask::Regroup:
                if (squad->goal != SquadGoal::FallBack) {
                    ++stats_.rejoined;
                    g.job = ArmyJob::Reserve;
                    holdBack(army, i);
                }
                break;
            case ArmyTask::Wait: holdBack(army, i); break;
            case ArmyTask::Post: break;
        }
    }

    // Where help is needed: a reserve first, else a group with nobody in front of it.
    if (now() - army.lastSent >= steps(rules_.sendSeconds)) {
        int sender = -1;
        for (size_t i = 0; i < army.groups.size(); ++i) {
            const ArmyGroup& g = army.groups[i];
            if (g.task == ArmyTask::Wait) {
                sender = static_cast<int>(i);
                break;
            }
            if (sender < 0 && g.task == ArmyTask::Attack && !looks_[i].engaged && contact && now() - g.taskSince >= steps(rules_.pressSeconds)) {
                sender = static_cast<int>(i);
            }
        }
        const int needy = sender >= 0 ? worst(army, static_cast<size_t>(sender)) : -1;
        if (needy >= 0) {
            const GroupLook& there = looks_[static_cast<size_t>(needy)];
            const size_t s = static_cast<size_t>(sender);
            CellPos cell;
            if (openNear(cmdCell(there.x, there.y), cellOf(things_.registry().get<Position>(looks_[s].lead)), 8, cell)) {
                const bool held = army.groups[s].task == ArmyTask::Wait;
                army.groups[s].helps = army.groups[static_cast<size_t>(needy)].squad;
                if (give(army, s, ArmyTask::Help, static_cast<uint8_t>(SquadGoal::AttackMove), cell)) {
                    army.lastSent = now();
                    ++stats_.helped;
                    say(army, held ? "sending in reserves" : "sending help", cell);
                }
            }
        } else if (sender >= 0 && fightOn && army.groups[static_cast<size_t>(sender)].task == ArmyTask::Wait) {
            // Nobody needs it and the fight has set: it goes in to finish it.
            attack(army, static_cast<size_t>(sender));
            army.lastSent = now();
            ++stats_.committed;
            say(army, "sending in reserves", army.objective);
        }
    }

    // An army that is no raid and has taken the place holds it.
    if (army.raid == 0 && now() - std::max(army.lastContact, army.phaseSince) >= steps(rules_.quietSeconds)) {
        const bool there = std::all_of(looks_.begin(), looks_.end(), [&](const GroupLook& l) {
            return cmdDist(l.x, l.y, cmdMid(army.objective.x), cmdMid(army.objective.y)) <= 2.0f * rules_.postRadius + rules_.reserveGap;
        });
        if (there) {
            army.stance = ArmyStance::Defend;
            army.contactAt = 0;
            army.frontX = -army.frontX;  // on beyond what it took, where the enemy was
            army.frontY = -army.frontY;
            say(army, "holding", army.objective);
            int flank = 5;
            for (size_t i = 0; i < army.groups.size(); ++i) {
                ArmyGroup& g = army.groups[i];
                if (g.job != ArmyJob::Reserve && g.job != ArmyJob::Main) {
                    g.job = ArmyJob::Flank;
                    g.bearing = flank;
                    flank = -flank;
                } else {
                    g.bearing = 0;
                }
                holdBack(army, i);
            }
        }
    }
}

void CommanderSystem::thinkDefend(Army& army) {
    const bool quiet = now() - army.lastContact >= steps(rules_.quietSeconds);
    // The line turns to where the enemy comes from, while its middle isn't fighting yet.
    if (!foes_.empty()) {
        float ex = 0.0f;
        float ey = 0.0f;
        for (const Foe& foe : foes_) {
            ex += foe.x - cmdMid(army.objective.x);
            ey += foe.y - cmdMid(army.objective.y);
        }
        const float d = std::sqrt(ex * ex + ey * ey);
        const bool busy = std::any_of(looks_.begin(), looks_.end(), [](const GroupLook& l) { return l.facing > 0.0f; });
        if (d > 1.0f && !busy && (ex * army.frontX + ey * army.frontY) / d < kCmdCos[2]) {
            army.frontX = ex / d;
            army.frontY = ey / d;
            for (size_t i = 0; i < army.groups.size(); ++i) {
                ArmyGroup& g = army.groups[i];
                if (g.task == ArmyTask::Post) {
                    holdBack(army, i);
                }
            }
        }
    }
    for (size_t i = 0; i < army.groups.size(); ++i) {
        ArmyGroup& g = army.groups[i];
        const CommandSquad* squad = squads_.find(g.squad);
        if (squad == nullptr) {
            continue;
        }
        if (g.task != ArmyTask::Regroup && squad->goal == SquadGoal::FallBack) {
            g.task = ArmyTask::Regroup;
            g.taskSince = now();
        } else if (g.task == ArmyTask::Regroup && squad->goal != SquadGoal::FallBack) {
            ++stats_.rejoined;
            g.job = ArmyJob::Reserve;
            holdBack(army, i);
        } else if (g.task == ArmyTask::Help && quiet) {
            holdBack(army, i);
        }
    }
    if (now() - army.lastSent < steps(rules_.sendSeconds)) {
        return;
    }
    for (size_t i = 0; i < army.groups.size(); ++i) {
        if (army.groups[i].task != ArmyTask::Wait) {
            continue;
        }
        const int needy = worst(army, i);
        if (needy < 0) {
            return;
        }
        // Beside it, a little nearer to what they defend.
        const GroupLook& there = looks_[static_cast<size_t>(needy)];
        CellPos cell;
        if (openNear(cmdCell(there.x * 0.75f + cmdMid(army.objective.x) * 0.25f, there.y * 0.75f + cmdMid(army.objective.y) * 0.25f),
                     cellOf(things_.registry().get<Position>(looks_[i].lead)), 8, cell)) {
            army.groups[i].helps = army.groups[static_cast<size_t>(needy)].squad;
            if (give(army, i, ArmyTask::Help, static_cast<uint8_t>(SquadGoal::Hold), cell)) {
                army.lastSent = now();
                ++stats_.helped;
                say(army, "sending in reserves", cell);
            }
        }
        return;
    }
}

// ---- Saves -----------------------------------------------------------------------------------

bool CommanderSystem::restore(CommanderState state, std::string& error) {
    for (const Army& a : state.armies) {
        for (const ArmyGroup& g : a.groups) {
            const CommandSquad* s = squads_.find(g.squad);
            if (s != nullptr && s->army != a.id) {
                error = "the save has a commander giving orders to someone else's squad";
                return false;
            }
        }
    }
    state_ = std::move(state);
    return true;
}

void CommanderSystem::hashState(StateHasher& h) const {
    // Never used: nothing added, so the hashes of games from before stay as they were.
    if (!state_.memories.empty() || !state_.notes.empty() || !state_.planning) {
        h.add(state_.planning);
        const auto spots = [&](const std::vector<WarSpot>& list) {
            h.add(static_cast<uint64_t>(list.size()));
            for (const WarSpot& s : list) {
                h.add(static_cast<int>(s.kind));
                h.add(s.x);
                h.add(s.y);
                h.add(s.weight);
                h.add(s.at);
            }
        };
        for (const WarMemory& m : state_.memories) {
            h.add(m.faction.data(), m.faction.size());
            h.add(m.people);
            h.add(m.raids);
            h.add(m.beaten);
            h.add(static_cast<int>(m.lesson));
            h.add(m.scoutedAt);
            h.add(m.lastRaid);
            spots(m.spots);
        }
        for (const RaidNotes& n : state_.notes) {
            h.add(n.raid);
            h.add(n.told);
            h.add(n.done);
            h.add(n.people);
            h.add(n.guns);
            h.add(static_cast<uint64_t>(n.fallen.size()));
            spots(n.spots);
        }
    }
    if (state_.nextId == 1 && state_.raidsOn == rules_.raids && state_.without.empty()) {
        return;
    }
    h.add(state_.nextId);
    h.add(state_.raidsOn);
    for (const FactionId f : state_.without) {
        h.add(f);
    }
    h.add(static_cast<uint64_t>(state_.armies.size()));
    for (const Army& a : state_.armies) {
        h.add(a.id);
        h.add(a.side);
        h.add(a.raid);
        h.add(static_cast<int>(a.stance));
        h.add(static_cast<int>(a.phase));
        h.add(a.started);
        h.add(static_cast<uint64_t>(a.members.size()));
        h.add(a.objective.x);
        h.add(a.objective.y);
        h.add(a.objective.level);
        h.add(a.frontX);
        h.add(a.frontY);
        h.add(a.rallyX);
        h.add(a.rallyY);
        h.add(a.phaseSince);
        h.add(a.contactAt);
        h.add(a.lastContact);
        h.add(a.lastSent);
        h.add(a.probed);
        h.add(a.beaten);
        h.add(a.tries);
        h.add(a.nextThink);
        for (const ArmyGroup& g : a.groups) {
            h.add(g.squad);
            h.add(static_cast<int>(g.job));
            h.add(static_cast<int>(g.task));
            h.add(g.taskSince);
            h.add(g.bearing);
            h.add(g.at);
            h.add(g.helps);
            h.add(g.cell.x);
            h.add(g.cell.y);
        }
    }
}

}  // namespace colony
