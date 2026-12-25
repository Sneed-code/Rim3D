// Executions of people on the ground (sneed 2026-12-24, docs/design/executions.md).
#include "ColonySim/Executions.h"

#include "ColonySim/Animals.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kExecStep = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);  // real seconds at 1x
constexpr float kExecPi = 3.14159265f;
constexpr float kExecHead = 0.62f;     // a lying body's middle to its head and shoulders, 1.80 m tall
constexpr float kExecFeet = 0.85f;
constexpr float kExecBeside = 0.55f;   // the killer's middle from the line of a body it walks round
constexpr float kExecCreep = 0.1f;     // how fast the clip goes on while the killer lingers
constexpr float kExecRibs = 0.45f;     // the spot low under the ribs from the lowest joint of the neck, along the back (as spear.py lays it)
constexpr float kExecFlank = 0.13f;    // and the spot beside them, from the spine toward the killer
// From the hips to the neck of someone lying down.
constexpr float kExecTorso = 0.58f;
constexpr float kExecBack = 0.20f;     // how high a back is, lying down
constexpr int kExecSettle = 12;         // steps its hips take to get there
constexpr int kExecHeld = 3;           // steps a hold lasts: renewed every step, gone soon after

float execLength(float x, float y) { return std::sqrt(x * x + y * y); }

float execClamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Distance from a point to a segment.
float execToSegment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float l2 = dx * dx + dy * dy;
    const float t = l2 > 1.0e-6f ? execClamp01(((px - ax) * dx + (py - ay) * dy) / l2) : 0.0f;
    return execLength(px - ax - dx * t, py - ay - dy * t);
}

// How near a straight walk comes to the body.
float execWalkClear(float sx, float sy, float gx, float gy, float ax, float ay, float bx, float by) {
    float best = 1.0e9f;
    for (int i = 0; i <= 8; ++i) {
        const float t = static_cast<float>(i) / 8.0f;
        best = std::min(best, execToSegment(sx + (gx - sx) * t, sy + (gy - sy) * t, ax, ay, bx, by));
    }
    return best;
}

// Where the blade lands on a neck this high (someone 1.80 m tall gives the blow).
ExecutionLanding execLanding(const std::vector<ExecutionLanding>& all, float height) {
    if (all.empty() || height <= all.front().height) {
        return all.empty() ? ExecutionLanding{} : all.front();
    }
    for (size_t i = 1; i < all.size(); ++i) {
        if (height <= all[i].height) {
            const ExecutionLanding& a = all[i - 1];
            const ExecutionLanding& b = all[i];
            const float w = (height - a.height) / std::max(1.0e-4f, b.height - a.height);
            return {height, a.at + (b.at - a.at) * w, a.ahead + (b.ahead - a.ahead) * w, a.right + (b.right - a.right) * w};
        }
    }
    return all.back();
}

// A place given from another (ahead the way it faces, right of it) on the map.
void execPlace(float bodyX, float bodyY, float headX, float headY, float ahead, float right, float& x, float& y) {
    x = bodyX + headX * ahead - headY * right;
    y = bodyY + headY * ahead + headX * right;
}

void execTurned(float headX, float headY, float degrees, float& x, float& y) {
    const float a = degrees * kExecPi / 180.0f;
    x = headX * std::cos(a) - headY * std::sin(a);
    y = headX * std::sin(a) + headY * std::cos(a);
}

// The same two always give the same answer, whatever else happens in the game.
float execShare(uint64_t seed, Entity a, Entity b, uint64_t salt) {
    const uint64_t h = splitMix64(splitMix64(seed ^ salt) ^ (static_cast<uint64_t>(entt::to_integral(a)) << 32) ^ entt::to_integral(b));
    return static_cast<float>(h >> 40) / static_cast<float>(1ULL << 24);
}

bool execPerson(const Things& things, const entt::registry& reg, Entity e) {
    const Thing* thing = reg.try_get<Thing>(e);
    return thing != nullptr && thing->def.valid() && !reg.all_of<Animal>(e) &&
           things.defs().get(thing->def).text("race.intelligence") == "Humanlike" && !things.defs().get(thing->def).flag("race.mechanical");
}

}  // namespace

int ExecutionRules::kindOf(const Def* weapon) const {
    if (weapon == nullptr) {
        return -1;
    }
    const std::string own = weapon->text("execution");
    const std::string style = weapon->text("hold.style");
    int edge = 0;  // a handle or a pommel comes first in some
    for (size_t i = 0; i < weapon->count("tools"); ++i) {
        const std::string blow = weapon->textAt(("tools." + std::to_string(i) + ".capacities").c_str(), 0);
        edge = blow.empty() || blow == "Blunt" ? edge : 1;
    }
    const int hands = weapon->flag("twoHanded") || style == "Hold_TwoHandBlade" || style == "Hold_Spear" ? 2 : 1;
    std::string label = weapon->label();
    for (char& c : label) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    const auto fits = [&](const ExecutionKind& k) { return (k.hands < 0 || k.hands == hands) && (k.edge < 0 || k.edge == edge); };
    const auto ends = [&label](const std::string& word) {
        return label.size() >= word.size() && label.compare(label.size() - word.size(), word.size(), word) == 0;
    };
    for (size_t i = 0; i < kinds.size() && !own.empty(); ++i) {
        if (kinds[i].name == own) {
            return static_cast<int>(i);
        }
    }
    for (size_t i = 0; i < kinds.size(); ++i) {
        if (fits(kinds[i]) && std::find(kinds[i].styles.begin(), kinds[i].styles.end(), style) != kinds[i].styles.end() &&
            std::none_of(kinds[i].without.begin(), kinds[i].without.end(), ends)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool ExecutionRules::pinned(const Executioner& e) const {
    if (e.phase != ExecutionPhase::Strike || e.move < 0 || static_cast<size_t>(e.move) >= moves.size()) {
        return false;
    }
    const std::vector<ExecutionBeat>& beats = moves[static_cast<size_t>(e.move)].beats;
    return std::any_of(beats.begin(), beats.begin() + std::clamp<std::ptrdiff_t>(e.beat, 0, std::ssize(beats)),
                       [](const ExecutionBeat& b) { return b.pin; });
}

bool ExecutionRules::performs(const Executioner& e) const {
    if (e.phase != ExecutionPhase::Strike || e.killed || e.move < 0 || static_cast<size_t>(e.move) >= moves.size()) {
        return false;
    }
    const ExecutionMove& m = moves[static_cast<size_t>(e.move)];
    return m.victim.valid() && static_cast<float>(e.steps) * kExecStep >= m.victimFrom;
}

bool ExecutionRules::pierced(const Executioner& e) const {
    if (e.phase != ExecutionPhase::Strike || e.move < 0 || static_cast<size_t>(e.move) >= moves.size()) {
        return false;
    }
    const std::vector<ExecutionBeat>& beats = moves[static_cast<size_t>(e.move)].beats;
    return std::any_of(beats.begin(), beats.begin() + std::clamp<std::ptrdiff_t>(e.beat, 0, std::ssize(beats)),
                       [](const ExecutionBeat& b) { return b.pierce; });
}

ExecutionRules executionRulesFrom(const DefDatabase& defs) {
    ExecutionRules r;
    const Def* def = defs.find("Rules", "ExecutionRules");
    const Def* moves = defs.find("Rules", "ExecutionMoves");
    if (def == nullptr || moves == nullptr) {
        r.enabled = false;
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, static_cast<double>(out))); };
    r.enabled = def->flag("enabled", r.enabled);
    num("reachM", r.reachM);
    num("walkSpeed", r.walkSpeed);
    num("turnSpeed", r.turnSpeed);
    num("weakPart", r.weakPart);
    num("giveUpSeconds", r.giveUpSeconds);
    num("maxBodySize", r.maxBodySize);
    num("minBodySize", r.minBodySize);
    num("aiEverySeconds", r.aiEverySeconds);
    num("aiRangeM", r.aiRangeM);
    num("aiSafeM", r.aiSafeM);
    num("aiChance", r.aiChance);
    num("aiRevengeChance", r.aiRevengeChance);
    num("aiOwnChance", r.aiOwnChance);
    num("aiOwnRevengeChance", r.aiOwnRevengeChance);
    num("aiSlow", r.aiSlow);
    num("aiRevengeSlow", r.aiRevengeSlow);
    r.aiExecutesPlayer = def->flag("aiExecutesPlayer", r.aiExecutesPlayer);
    for (size_t i = 0; i < 2; ++i) {
        r.begs[i] = static_cast<float>(def->numberAt("begs", i, static_cast<double>(r.begs[i])));
        r.defies[i] = static_cast<float>(def->numberAt("defies", i, static_cast<double>(r.defies[i])));
    }
    r.walkSpeed = std::max(0.3f, r.walkSpeed);
    r.turnSpeed = std::max(30.0f, r.turnSpeed);
    r.aiEverySeconds = std::max(kExecStep, r.aiEverySeconds);

    const size_t moveCount = moves->count("moves");
    for (size_t i = 0; i < moveCount; ++i) {
        const std::string at = "moves." + std::to_string(i);
        ExecutionMove m;
        m.name = moves->text((at + ".name").c_str());
        m.clip = defs.idOf("MotionClips", moves->text((at + ".clip").c_str()));
        const std::string part = moves->text((at + ".victim").c_str());
        m.victim = part.empty() ? DefId{} : defs.idOf("MotionClips", part);
        m.victimFrom = std::max(0.0f, static_cast<float>(moves->number((at + ".victimFrom").c_str(), 0.0)));
        m.end = std::max(0.1f, static_cast<float>(moves->number((at + ".end").c_str(), 1.0)));
        m.linger = std::max(0.0f, static_cast<float>(moves->number((at + ".linger").c_str(), 0.4)));
        m.ribs = moves->text((at + ".aim").c_str()) == "Ribs";
        const auto rows = [&](const std::string& path, size_t wide, const auto& put) {
            for (size_t k = 0; k + wide <= moves->count(path.c_str()); k += wide) {
                put([&](size_t n) { return static_cast<float>(moves->numberAt(path.c_str(), k + n)); });
            }
        };
        rows(at + ".landings", 4, [&](const auto& n) { m.landings.push_back({n(0), n(1), n(2), n(3)}); });
        rows(at + ".turns", 4, [&](const auto& n) { m.turns.push_back({n(0), n(1), n(2), n(3)}); });
        rows(at + ".room", 2, [&](const auto& n) { m.room.push_back({n(0), n(1)}); });
        rows(at + ".sweep", 2, [&](const auto& n) { m.sweep.push_back({n(0), n(1)}); });
        const size_t beats = moves->count((at + ".beats").c_str());
        for (size_t b = 0; b < beats; ++b) {
            const std::string one = at + ".beats." + std::to_string(b);
            m.beats.push_back({static_cast<float>(moves->number((one + ".after").c_str())), moves->text((one + ".cue").c_str()),
                               moves->flag((one + ".kill").c_str()), moves->flag((one + ".sever").c_str()), moves->flag((one + ".pin").c_str()),
                               moves->flag((one + ".pierce").c_str())});
        }
        r.moves.push_back(std::move(m));
    }
    const auto moveNamed = [&r](const std::string& name) {
        for (size_t i = 0; i < r.moves.size(); ++i) {
            if (r.moves[i].name == name) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    const size_t kindCount = def->count("kinds");
    for (size_t i = 0; i < kindCount; ++i) {
        const std::string at = "kinds." + std::to_string(i);
        ExecutionKind k;
        k.name = def->text((at + ".name").c_str());
        k.quick = moveNamed(def->text((at + ".quick").c_str()));
        k.slow = moveNamed(def->text((at + ".slow").c_str()));
        const std::string styles = at + ".styles";
        for (size_t s = 0; s < def->count(styles.c_str()); ++s) {
            k.styles.push_back(def->textAt(styles.c_str(), s));
        }
        const std::string words = at + ".without";
        for (size_t s = 0; s < def->count(words.c_str()); ++s) {
            k.without.push_back(def->textAt(words.c_str(), s));
        }
        k.hands = static_cast<int>(def->integer((at + ".hands").c_str(), -1));
        k.edge = static_cast<int>(def->integer((at + ".edge").c_str(), -1));
        r.kinds.push_back(std::move(k));
    }
    return r;
}

bool executionHolds(const entt::registry& reg, Entity e) {
    const ExecutionVictim* v = reg.try_get<ExecutionVictim>(e);
    return v != nullptr && v->struck;
}

Executions::Executions(Map& map, Things& things, HealthSystem& health, CombatSystem& combat)
    : map_(map), things_(things), health_(health), combat_(combat) {}

bool Executions::adults(Entity killer, Entity victim) const {
    const entt::registry& reg = things_.registry();
    for (const Entity e : {killer, victim}) {
        if (!things_.spawned(e) || !execPerson(things_, reg, e)) {
            return false;
        }
        const Colonist* who = reg.try_get<Colonist>(e);
        if (who == nullptr || who->age < kAdultAge) {
            return false;  // nobody whose age isn't known, either
        }
    }
    return true;
}

float Executions::hitPoints(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const int parts = health_.partCount(reg.get<Thing>(pawn).def);
    float sum = 0.0f;
    for (int i = 0; i < parts; ++i) {
        sum += health_.partHitPoints(pawn, i);
    }
    return sum;
}

bool Executions::can(Entity killer, Entity victim, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!rules_.enabled) {
        error = "executions are switched off";
        return false;
    }
    if (killer == victim || !adults(killer, victim)) {
        error = "there is nobody there to execute";
        return false;
    }
    if (health_.incapacitated(killer) || reg.any_of<KnockedDown, HandCarry, HandCarried, ExecutionVictim, Executioner>(killer) ||
        !reg.all_of<Position, Posture, Mover>(killer)) {
        error = "not able to now";
        return false;
    }
    if (!reg.all_of<Position, Posture, Health>(victim)) {
        error = "there is nobody there to execute";
        return false;
    }
    const Health& health = reg.get<Health>(victim);
    if (health.dead) {
        error = "already dead";
        return false;
    }
    if (!health.downed) {
        // Only knocked off its feet: fair game once a part of it is badly hurt.
        const KnockedDown* down = reg.try_get<KnockedDown>(victim);
        if (down == nullptr || down->gettingUp) {
            error = "only someone on the ground can be executed";
            return false;
        }
        const int parts = health_.partCount(reg.get<Thing>(victim).def);
        bool weak = false;
        for (int i = 0; i < parts && !weak; ++i) {
            const float most = health_.partMaxHitPoints(victim, i);
            weak = most > 0.0f && health_.partHitPoints(victim, i) <= most * rules_.weakPart;
        }
        if (!weak) {
            error = "they aren't hurt badly enough yet";
            return false;
        }
    }
    if (reg.any_of<HandCarried, ExecutionVictim, Executioner>(victim) || (busy_ && busy_(victim))) {
        error = "someone else has hold of them";
        return false;
    }
    if (!hostile_ || !hostile_(killer, victim)) {
        error = "that is no enemy";
        return false;
    }
    const float a = combat_.motion().sizeScale(killer);
    const float b = combat_.motion().sizeScale(victim);
    if (std::max(a, b) > rules_.maxBodySize || std::min(a, b) < rules_.minBodySize) {
        error = "too big or too small for that";
        return false;
    }
    if (reg.get<Position>(killer).level != reg.get<Position>(victim).level) {
        error = "too far away";
        return false;
    }
    return true;
}

namespace {

// The way its head points: a crawler's is the way it goes, anyone else's the way the body really lies.
void execHeading(const entt::registry& reg, Entity body, float& hx, float& hy) {
    const Health& health = reg.get<Health>(body);
    const BodyLies* lies = health.downed && health.crawls ? nullptr : reg.try_get<BodyLies>(body);
    const Posture& posture = reg.get<Posture>(body);
    hx = lies != nullptr ? lies->headX : posture.facingX;
    hy = lies != nullptr ? lies->headY : posture.facingY;
    const float l = execLength(hx, hy);
    hx = l > 1.0e-3f ? hx / l : 1.0f;
    hy = l > 1.0e-3f ? hy / l : 0.0f;
}

// How far a pawn's middle is from a body on the ground: from its nearest part.
float execReach(const entt::registry& reg, Entity pawn, Entity body) {
    const Position& p = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(body);
    float hx = 1.0f;
    float hy = 0.0f;
    execHeading(reg, body, hx, hy);
    return execToSegment(p.x, p.y, b.x + hx * kExecHead, b.y + hy * kExecHead, b.x - hx * kExecFeet, b.y - hy * kExecFeet);
}

}  // namespace

Entity Executions::executable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!rules_.enabled || !things_.spawned(pawn) || !reg.all_of<Position>(pawn) || busy(pawn) || moveOf(pawn, false) < 0) {
        return kNoEntity;
    }
    const Position& at = reg.get<Position>(pawn);
    std::vector<std::pair<float, Entity>> near;
    for (const auto [other, health, pos, posture] : reg.view<const Health, const Position, const Posture>().each()) {
        if (other != pawn && !health.dead && pos.level == at.level && execLength(pos.x - at.x, pos.y - at.y) < rules_.reachM + 1.0f &&
            (health.downed || reg.all_of<KnockedDown>(other))) {
            const float d = execReach(reg, pawn, other);
            if (d <= rules_.reachM) {
                near.emplace_back(d, other);
            }
        }
    }
    std::sort(near.begin(), near.end());
    for (const auto& [d, other] : near) {
        std::string why;
        if (can(pawn, other, why)) {
            return other;
        }
    }
    return kNoEntity;
}

Executions::Neck Executions::neckOf(Entity victim, bool ribs) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(victim);
    const float scale = combat_.motion().sizeScale(victim);
    const BodyLies* told = reg.try_get<BodyLies>(victim);
    const Health& health = reg.get<Health>(victim);
    Neck n;
    execHeading(reg, victim, n.headX, n.headY);
    BodyLies rough;
    if (health.downed && health.crawls) {
        rough.height = 0.35f;  // on its elbows, the neck is higher
    }
    const float unit = told != nullptr ? 1.0f : scale;
    const BodyLies& lies = told != nullptr ? *told : rough;
    execPlace(at.x, at.y, n.headX, n.headY, lies.ahead * unit, lies.right * unit, n.x, n.y);
    n.height = lies.height * unit;
    if (ribs) {
        n.x -= n.headX * kExecRibs * scale;
        n.y -= n.headY * kExecRibs * scale;
        n.height = kExecBack * scale;
    }
    return n;
}

float Executions::crawlSpeed(Entity victim) const {
    const entt::registry& reg = things_.registry();
    const Health& health = reg.get<Health>(victim);
    const Mover* mover = reg.try_get<Mover>(victim);
    const Posture& posture = reg.get<Posture>(victim);
    if (mover == nullptr || !health.downed || !health.crawls || mover->arrived()) {
        return 0.0f;
    }
    return std::max(0.0f, mover->vx * posture.facingX + mover->vy * posture.facingY);
}

int Executions::moveOf(Entity killer, bool slow) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(killer);
    const Entity weapon = gear != nullptr ? gear->weapon : kNoEntity;
    const int kind = weapon != kNoEntity && reg.valid(weapon) ? rules_.kindOf(&things_.defs().get(reg.get<Thing>(weapon).def)) : -1;
    if (kind < 0) {
        return -1;
    }
    const ExecutionKind& k = rules_.kinds[static_cast<size_t>(kind)];
    return slow && k.slow >= 0 ? k.slow : k.quick >= 0 ? k.quick : k.slow;
}

// The clip's own hit point laid on the neck, for every way round the body the feet leave free: the spot soonest reached wins.
bool Executions::planFor(Entity killer, Entity victim, const ExecutionMove& move, const Plan* held, Plan& out) const {
    const entt::registry& reg = things_.registry();
    const Position& me = reg.get<Position>(killer);
    const Posture& stands = reg.get<Posture>(killer);
    const MotionClip* clip = combat_.motion().clip(move.clip);
    if (clip == nullptr || move.landings.empty() || move.turns.empty()) {
        return false;
    }
    const float size = combat_.motion().sizeScale(killer);
    const Neck neck = neckOf(victim, move.ribs);
    const float high = neck.height / std::max(0.1f, size);
    const ExecutionLanding land = execLanding(move.landings, high);
    float until = land.at;  // a crawler goes on until the blade lands, or a foot holds it down
    for (const ExecutionBeat& beat : move.beats) {
        until = beat.pin ? std::min(until, land.at + beat.after) : until;
    }
    until = move.victim.valid() ? std::min(until, move.victimFrom) : until;
    const float lead = crawlSpeed(victim) * until / kExecStep;
    const float flank = move.ribs ? kExecFlank * combat_.motion().sizeScale(victim) : 0.0f;
    const float nx = neck.x + neck.headX * lead;
    const float ny = neck.y + neck.headY * lead;
    const float down = std::atan2(-neck.headY, -neck.headX) * 180.0f / kExecPi;  // from the neck to the feet
    const auto open = [&](float ax, float ay, float bx, float by) {
        const int n = std::max(1, static_cast<int>(std::ceil(execLength(bx - ax, by - ay) / 0.2f)));
        for (int i = 1; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            if (!pawnFitsAt(map_, ax + (bx - ax) * t, ay + (by - ay) * t, kPawnRadius * 0.9f, me.level)) {
                return false;
            }
        }
        return true;
    };
    bool wide = true;
    const auto fits = [&](const Plan& p) {
        float x = 0.0f;
        float y = 0.0f;
        for (int i = 0; i <= 4; ++i) {  // where the clip carries it
            float f = 0.0f;
            float r = 0.0f;
            float turn = 0.0f;
            clip->sample(move.end * static_cast<float>(i) / 4.0f, f, r, turn);
            execPlace(p.x, p.y, p.faceX, p.faceY, f * size, r * size, x, y);
            if (!pawnFitsAt(map_, x, y, kPawnRadius, me.level)) {
                return false;
            }
        }
        for (const ExecutionPoint& w : wide ? move.sweep : move.room) {
            execPlace(p.x, p.y, p.faceX, p.faceY, w.ahead * size, w.right * size, x, y);
            if (!pawnFitsAt(map_, x, y, 0.05f, me.level)) {
                return false;
            }
        }
        // Straight there, or round by its feet or past its head.
        if (open(me.x, me.y, p.x, p.y)) {
            return true;
        }
        const Position& body = reg.get<Position>(victim);
        for (const float along : {kExecHead + 0.6f, -(kExecFeet + 0.5f)}) {
            const float cx = body.x + neck.headX * along;
            const float cy = body.y + neck.headY * along;
            if (open(me.x, me.y, cx, cy) && open(cx, cy, p.x, p.y)) {
                return true;
            }
        }
        return false;
    };
    float best = 1.0e9f;
    const auto weigh = [&](float turn, float less) {
        const float a = (down - turn) * kExecPi / 180.0f;
        Plan p;
        p.faceX = std::cos(a);
        p.faceY = std::sin(a);
        p.hit = land.at;
        // Beside the spine, on the killer's side of it.
        const float bx = -(p.faceX * land.ahead - p.faceY * land.right);  // from the spot back to where it stands
        const float by = -(p.faceY * land.ahead + p.faceX * land.right);
        const float along = bx * neck.headX + by * neck.headY;
        const float sx = bx - neck.headX * along;
        const float sy = by - neck.headY * along;
        const float l = std::max(0.01f, execLength(sx, sy));
        execPlace(nx + sx / l * flank, ny + sy / l * flank, p.faceX, p.faceY, -land.ahead * size, -land.right * size, p.x, p.y);
        const float d = execLength(p.x - me.x, p.y - me.y);
        const float cost = d + 0.25f * (1.0f - (p.faceX * stands.facingX + p.faceY * stands.facingY)) - less;
        if (cost < best && fits(p)) {
            best = cost;
            out = p;
        }
    };
    // First where a wall is out of the way of the whole swing, else at least of the blade coming down.
    for (wide = true;; wide = false) {
        if (held != nullptr) {
            const float was = std::remainder(down - std::atan2(held->faceY, held->faceX) * 180.0f / kExecPi, 360.0f);
            for (const std::array<float, 4>& range : move.turns) {
                if (high > range[2] && high <= range[3] && was >= range[0] - 1.0f && was <= range[1] + 1.0f) {
                    weigh(was, 0.4f);
                }
            }
        }
        for (const std::array<float, 4>& range : move.turns) {
            if (high <= range[2] || high > range[3]) {
                continue;
            }
            const int n = std::max(1, static_cast<int>(std::ceil((range[1] - range[0]) / 7.0f)));
            for (int i = 0; i <= n; ++i) {
                weigh(range[0] + (range[1] - range[0]) * static_cast<float>(i) / static_cast<float>(n), 0.0f);
            }
        }
        if (best < 1.0e8f || !wide) {
            break;
        }
    }
    return best < 1.0e8f;
}

// The killer does nothing else meanwhile, and one only knocked down stays down. The victim's own crawl goes on until the blow.
void Executions::hold(Entity killer, Entity victim) {
    entt::registry& reg = things_.registry();
    Stunned& held = reg.get_or_emplace<Stunned>(killer);
    held.stepsLeft = std::max(held.stepsLeft, kExecHeld);
    if (Mover* mover = reg.try_get<Mover>(killer)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    if (KnockedDown* down = reg.valid(victim) ? reg.try_get<KnockedDown>(victim) : nullptr) {
        down->stepsLeft = std::max(down->stepsLeft, kExecHeld);
        down->gettingUp = false;
    }
}

bool Executions::begin(Entity killer, Entity victim, bool slow, std::string& error) {
    if (!can(killer, victim, error)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (execReach(reg, killer, victim) > std::max(rules_.reachM, rules_.aiRangeM)) {
        error = "too far away";
        return false;
    }
    const int chosen = moveOf(killer, slow);
    if (chosen < 0) {
        error = "not with that weapon";
        return false;
    }
    Plan plan;
    if (!planFor(killer, victim, rules_.moves[static_cast<size_t>(chosen)], nullptr, plan)) {
        error = "there is no room for it here";
        return false;
    }
    combat_.cancelAim(killer);
    combat_.motion().stop(killer);
    Executioner e;
    e.victim = victim;
    e.move = chosen;
    e.slow = slow;
    e.revenge = hasGrudge(killer, victim);
    e.standX = plan.x;
    e.standY = plan.y;
    e.faceX = plan.faceX;
    e.faceY = plan.faceY;
    e.hit = plan.hit;
    e.hurt = hitPoints(killer);
    const ExecutionTemper temper = temperOf(victim);
    reg.emplace_or_replace<Executioner>(killer, e);
    reg.emplace_or_replace<ExecutionVictim>(victim, ExecutionVictim{killer, temper, false});
    hold(killer, victim);
    const Position& at = reg.get<Position>(victim);
    tell("begin", killer, victim, at.x, at.y, 0.0f);
    if (temper != ExecutionTemper::Silent) {
        tell(temper == ExecutionTemper::Begs ? "plead" : "defy", killer, victim, at.x, at.y, 0.0f);
    }
    return true;
}

ExecutionTemper Executions::temperOf(Entity victim) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.try_get<Health>(victim);
    if (health != nullptr && health->downed && !health_.downedAwake(victim)) {
        return ExecutionTemper::Silent;  // knocked out
    }
    const Colonist* who = reg.try_get<Colonist>(victim);
    const size_t sex = who != nullptr && who->female ? 0 : 1;
    const float share = execShare(seed_, victim, victim, 0xB56ULL);
    return share < rules_.begs[sex]                         ? ExecutionTemper::Begs
           : share < rules_.begs[sex] + rules_.defies[sex] ? ExecutionTemper::Defies
                                                            : ExecutionTemper::Silent;
}

void Executions::end(Entity killer) {
    entt::registry& reg = things_.registry();
    const Executioner* e = reg.valid(killer) ? reg.try_get<Executioner>(killer) : nullptr;
    if (e == nullptr) {
        return;
    }
    const Entity victim = e->victim;
    if (reg.valid(victim)) {
        reg.remove<ExecutionVictim>(victim);
    }
    reg.remove<Executioner>(killer);
}

void Executions::stop(Entity killer) {
    const Executioner* e = of(killer);
    if (e == nullptr) {
        return;
    }
    const Position* at = things_.registry().try_get<Position>(killer);
    // Already run through: letting go of the spear doesn't save it.
    if (!e->killed && rules_.pierced(*e) && things_.registry().valid(e->victim) && things_.registry().all_of<Health>(e->victim) &&
        !things_.registry().get<Health>(e->victim).dead) {
        combat_.noteHurt(e->victim, killer);
        const Entity victim = e->victim;
        if (health_.kill(victim, DeathCause::PutToDeath)) {
            things_.registry().get<Executioner>(killer).killed = true;
            tell("died", killer, victim, at != nullptr ? at->x : 0.0f, at != nullptr ? at->y : 0.0f, 0.0f);
        }
        e = of(killer);
        if (e == nullptr) {
            return;
        }
    }
    if (e->phase == ExecutionPhase::Strike) {
        combat_.motion().stop(killer);
        if (rules_.performs(*e)) {
            combat_.motion().stop(e->victim);  // let go: it is again what it was, out cold or crawling
        }
    }
    tell(e->killed ? "cut" : "broken", killer, e->victim, at != nullptr ? at->x : 0.0f, at != nullptr ? at->y : 0.0f, 0.0f);
    end(killer);
}

const Executioner* Executions::of(Entity killer) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(killer) ? reg.try_get<Executioner>(killer) : nullptr;
}

bool Executions::busy(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.any_of<Executioner, ExecutionVictim>(pawn);
}

void Executions::noteHurt(Entity victim, Entity attacker) {
    entt::registry& reg = things_.registry();
    if (attacker == kNoEntity || attacker == victim || !reg.valid(victim) || !reg.valid(attacker) || !reg.all_of<Colonist>(victim)) {
        return;
    }
    Grudges& g = reg.get_or_emplace<Grudges>(victim);
    const auto known = std::find(g.by.begin(), g.by.end(), attacker);
    std::rotate(g.by.begin(), known == g.by.end() ? g.by.end() - 1 : known, known == g.by.end() ? g.by.end() : known + 1);
    g.by.front() = attacker;
}

bool Executions::hasGrudge(Entity pawn, Entity against) const {
    const entt::registry& reg = things_.registry();
    const Grudges* g = reg.valid(pawn) ? reg.try_get<Grudges>(pawn) : nullptr;
    return g != nullptr && against != kNoEntity && std::find(g->by.begin(), g->by.end(), against) != g->by.end();
}

void Executions::tell(const char* cue, Entity killer, Entity victim, float x, float y, float amount, int more) const {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    Event e;
    e.type = EventType::Execution;
    e.thing = killer;
    e.target = victim;
    e.message = cue;
    e.amount = amount;
    e.x = x;
    e.y = y;
    if (const Position* at = reg.try_get<Position>(killer)) {
        e.cell = cellOf(*at);
    }
    if (const Gear* gear = reg.try_get<Gear>(killer); gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon)) {
        e.def = reg.get<Thing>(gear->weapon).def;
    }
    if (const Executioner* it = reg.try_get<Executioner>(killer)) {
        e.count = (it->slow ? 1 : 0) + (it->revenge ? 2 : 0) + more;
    }
    events_->push_back(std::move(e));
}

bool Executions::walkTo(Entity killer, const Executioner& e) {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(killer);
    Posture& posture = reg.get<Posture>(killer);
    Mover& mover = reg.get<Mover>(killer);
    const Position& body = reg.get<Position>(e.victim);
    float hx = 1.0f;
    float hy = 0.0f;
    execHeading(reg, e.victim, hx, hy);
    const float x = e.standX;
    const float y = e.standY;
    const float ax = body.x + hx * kExecHead;
    const float ay = body.y + hy * kExecHead;
    const float bx = body.x - hx * kExecFeet;
    const float by = body.y - hy * kExecFeet;
    float gx = x;
    float gy = y;
    // Round the body, past its head or its feet, instead of over it.
    if (execWalkClear(at.x, at.y, x, y, ax, ay, bx, by) < kExecBeside * 0.6f &&
        std::min(execToSegment(at.x, at.y, ax, ay, bx, by), execToSegment(x, y, ax, ay, bx, by)) > 0.12f) {
        const float side = -(at.x - body.x) * hy + (at.y - body.y) * hx;
        const float goal = -(x - body.x) * hy + (y - body.y) * hx;
        const float along = (at.x - body.x) * hx + (at.y - body.y) * hy;
        if (side * goal < 0.0f) {
            float best = 1.0e9f;
            for (const float past : {kExecHead + 0.55f, -(kExecFeet + 0.45f)}) {
                const bool there = past > 0.0f ? along >= past - 0.12f : along <= past + 0.12f;
                float cx = 0.0f;
                float cy = 0.0f;
                execPlace(body.x, body.y, hx, hy, past, there ? goal : side, cx, cy);
                const float far = execLength(cx - at.x, cy - at.y) + execLength(x - cx, y - cy);
                if (far < best && pawnFitsAt(map_, cx, cy, kPawnRadius * 0.9f, at.level) &&
                    pawnFitsAt(map_, (cx + at.x) * 0.5f, (cy + at.y) * 0.5f, kPawnRadius * 0.9f, at.level)) {
                    best = far;
                    gx = cx;
                    gy = cy;
                }
            }
        }
    }
    const float dx = gx - at.x;
    const float dy = gy - at.y;
    const float d = execLength(dx, dy);
    const float left = execLength(x - at.x, y - at.y);
    const float pace = rules_.walkSpeed * kExecStep * std::clamp(left / 0.35f, 0.45f, 1.0f);
    const float go = std::min(d, pace);
    if (d > 1.0e-4f) {
        const float nx = at.x + dx / d * go;
        const float ny = at.y + dy / d * go;
        if (pawnFitsAt(map_, nx, ny, kPawnRadius * 0.8f, at.level)) {
            at.x = nx;
            at.y = ny;
            mover.vx = dx / d * go;
            mover.vy = dy / d * go;
        }
    }
    // It looks where it walks, and turns to its work over the last steps.
    const bool near = left < 0.5f;
    const float wantX = near || d < 1.0e-3f ? e.faceX : dx / d;
    const float wantY = near || d < 1.0e-3f ? e.faceY : dy / d;
    const float cross = posture.facingX * wantY - posture.facingY * wantX;
    const float dot = posture.facingX * wantX + posture.facingY * wantY;
    const float off = std::atan2(cross, dot) * 180.0f / kExecPi;
    const float most = rules_.turnSpeed * kExecStep;
    float fx = 0.0f;
    float fy = 0.0f;
    execTurned(posture.facingX, posture.facingY, std::clamp(off, -most, most), fx, fy);
    posture.facingX = fx;
    posture.facingY = fy;
    return left < 0.03f && std::fabs(off) < 6.0f;
}

void Executions::rouse(Entity killer, Executioner& e, const ExecutionMove& move) {
    entt::registry& reg = things_.registry();
    const Entity victim = e.victim;
    const Neck neck = neckOf(victim, false);
    // Its part is played about the hips: the neck stays where it is, and the hips ease over to where they are in the clip.
    const Position& at = reg.get<Position>(victim);
    const float torso = kExecTorso * combat_.motion().sizeScale(victim);
    const float dx = neck.x - neck.headX * torso - at.x;
    const float dy = neck.y - neck.headY * torso - at.y;
    reg.remove<BodyLies>(victim);
    Posture& posture = reg.get<Posture>(victim);
    posture.facingX = neck.headX;
    posture.facingY = neck.headY;
    e.speed = 0.0f;
    if (combat_.motion().play(victim, move.victim, neck.headX, neck.headY)) {
        combat_.motion().shiftClip(victim, dx * neck.headX + dy * neck.headY, dy * neck.headX - dx * neck.headY, kExecSettle, false);
    }
    if (!health_.downedAwake(victim)) {
        tell("wake", killer, victim, neck.x, neck.y, 0.0f);
    }
}

void Executions::strike(Entity killer, Executioner& e, const ExecutionBeat& beat) {
    entt::registry& reg = things_.registry();
    const Entity victim = e.victim;
    if (!reg.valid(victim) || !reg.all_of<Position, Posture, Health>(victim)) {
        return;
    }
    const Position at = reg.get<Position>(victim);
    const Neck neck = neckOf(victim, rules_.moves[static_cast<size_t>(e.move)].ribs);
    if (beat.pin) {
        e.speed = 0.0f;
    }
    if (beat.kill && !e.killed) {
        if (rules_.performs(e)) {
            combat_.motion().stop(victim);  // limp from here on
        }
        combat_.noteHurt(victim, killer);  // the kill is the killer's
        const std::vector<BodyPartInfo> parts = health_.bodyParts(reg.get<Thing>(victim).def);
        int head = -1;
        for (size_t i = 0; i < parts.size() && head < 0; ++i) {
            head = parts[i].def == "Head" ? static_cast<int>(i) : -1;
        }
        // Dead by a wound, as any killing blow: what comes off comes off first, while Health still sees a living body bleed.
        e.killed = health_.kill(victim, DeathCause::PutToDeath);
        if (e.killed && beat.sever && head >= 0) {
            health_.severAt(victim, head);
        }
        if (e.killed) {
            tell("died", killer, victim, at.x, at.y, 0.0f);
        }
    }
    tell(beat.cue.c_str(), killer, victim, neck.x, neck.y, beat.after, beat.kill ? 4 : e.killed ? 8 : 0);
}

void Executions::step(int64_t steps) {
    if (!rules_.enabled) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const Entity k : reg.view<Executioner>()) {
        all.push_back(k);
    }
    std::sort(all.begin(), all.end());
    for (const Entity killer : all) {
        Executioner& e = reg.get<Executioner>(killer);
        const bool alone = !things_.spawned(killer) || health_.incapacitated(killer) || reg.all_of<KnockedDown>(killer) || combat_.staggeredFor(killer) > 0;
        const bool there = reg.valid(e.victim) && things_.spawned(e.victim) && reg.all_of<ExecutionVictim, Health>(e.victim);
        const float now = alone ? 0.0f : hitPoints(killer);
        const bool known = e.move >= 0 && static_cast<size_t>(e.move) < rules_.moves.size();
        // Hit, felled, or the victim gone or dead of something else: broken off, and the player has its body back at once. Once
        // it has killed, the blow swings out whatever becomes of the body.
        if (alone || !known || now < e.hurt - 0.05f || (!e.killed && (!there || reg.get<Health>(e.victim).dead))) {
            stop(killer);
            continue;
        }
        e.hurt = now;
        const ExecutionMove& move = rules_.moves[static_cast<size_t>(e.move)];
        hold(killer, e.victim);
        ++e.steps;
        const float t = static_cast<float>(e.steps) * kExecStep;
        if (e.phase == ExecutionPhase::Walk) {
            Plan held;
            held.faceX = e.faceX;
            held.faceY = e.faceY;
            Plan plan;
            if (t > rules_.giveUpSeconds || !planFor(killer, e.victim, move, &held, plan)) {
                stop(killer);
                continue;
            }
            e.standX = plan.x;
            e.standY = plan.y;
            e.faceX = plan.faceX;
            e.faceY = plan.faceY;
            e.hit = plan.hit;
            if (walkTo(killer, e) && combat_.motion().play(killer, move.clip, e.faceX, e.faceY)) {
                Posture& posture = reg.get<Posture>(killer);
                posture.facingX = e.faceX;
                posture.facingY = e.faceY;
                e.speed = crawlSpeed(e.victim);
                e.phase = ExecutionPhase::Strike;
                e.steps = 0;
                reg.get<ExecutionVictim>(e.victim).struck = true;
            }
            continue;
        }
        if (move.victim.valid() && rules_.performs(e) && static_cast<float>(e.steps - 1) * kExecStep < move.victimFrom) {
            rouse(killer, e, move);
        }
        if (!e.killed && !rules_.performs(e)) {
            // Out cold it lies there; a crawler goes straight on at its pace, as the blow was aimed.
            Position& body = reg.get<Position>(e.victim);
            const Posture& lies = reg.get<Posture>(e.victim);
            const float bx = body.x + lies.facingX * e.speed;
            const float by = body.y + lies.facingY * e.speed;
            const bool goes = e.speed > 0.0f && pawnFitsAt(map_, bx, by, kPawnRadius * 0.8f, body.level);
            if (goes) {
                body.x = bx;
                body.y = by;
            }
            if (Mover* mover = reg.try_get<Mover>(e.victim)) {
                mover->path.clear();
                mover->next = 0;
                mover->vx = goes ? lies.facingX * e.speed : 0.0f;
                mover->vy = goes ? lies.facingY * e.speed : 0.0f;
            }
        }
        while (static_cast<size_t>(e.beat) < move.beats.size() && e.hit + move.beats[static_cast<size_t>(e.beat)].after <= t + kExecStep * 0.5f) {
            strike(killer, e, move.beats[static_cast<size_t>(e.beat)]);
            ++e.beat;
        }
        if (BodyMotion* blow = reg.try_get<BodyMotion>(killer); blow != nullptr && blow->time >= move.end - 1.0e-4f) {
            blow->rate = std::max(kExecCreep, blow->rate - 0.3f);  // it comes to rest over the body, never stock still
        }
        if (t >= move.end + move.linger) {
            combat_.motion().stop(killer);
            const Position& at = reg.get<Position>(killer);
            tell("done", killer, e.victim, at.x, at.y, 0.0f);
            end(killer);
        }
    }
    aiStep(steps);
}

void Executions::aiStep(int64_t steps) {
    const int64_t every = std::max<int64_t>(1, static_cast<int64_t>(std::lround(rules_.aiEverySeconds / kExecStep)));
    if (steps % every != 0 || !idle_ || !own_) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> downed;
    for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
        if (health.downed && !health.dead && reg.all_of<Colonist, Posture>(e) && !reg.any_of<HandCarried, ExecutionVictim>(e)) {
            downed.push_back(e);
        }
    }
    if (downed.empty()) {
        return;
    }
    std::sort(downed.begin(), downed.end());
    std::vector<Entity> killers;
    for (const auto [e, who, gear, pos] : reg.view<const Colonist, const Gear, const Position>().each()) {
        if (!reg.any_of<PlayerControl, Executioner, ExecutionVictim, KnockedDown, Stunned>(e)) {
            killers.push_back(e);
        }
    }
    std::sort(killers.begin(), killers.end());
    for (const Entity killer : killers) {
        const Position& at = reg.get<Position>(killer);
        for (const Entity victim : downed) {
            const Position& pos = reg.get<Position>(victim);
            if (pos.level != at.level || execLength(pos.x - at.x, pos.y - at.y) > rules_.aiRangeM || reg.all_of<ExecutionVictim>(victim)) {
                continue;
            }
            const Colonist& who = reg.get<Colonist>(victim);
            if (!rules_.aiExecutesPlayer && (who.protagonist || reg.all_of<PlayerControl>(victim))) {
                continue;
            }
            // Made up once for the two of them, not rolled over and over while it lies there.
            const bool revenge = hasGrudge(killer, victim);
            const float chance = own_(killer) ? (revenge ? rules_.aiOwnRevengeChance : rules_.aiOwnChance)
                                              : (revenge ? rules_.aiRevengeChance : rules_.aiChance);
            std::string why;
            if (moveOf(killer, false) < 0 || execShare(seed_, killer, victim, 0xE8ECULL) >= chance || !can(killer, victim, why) || !idle_(killer, rules_.aiSafeM)) {
                continue;
            }
            const bool slow = execShare(seed_, killer, victim, 0x510ULL) < (revenge ? rules_.aiRevengeSlow : rules_.aiSlow);
            if (begin(killer, victim, slow, why)) {
                break;
            }
        }
    }
}

void Executions::hash(StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const Entity k : reg.view<Executioner>()) {
        all.push_back(k);
    }
    std::sort(all.begin(), all.end());
    for (const Entity k : all) {
        const Executioner& e = reg.get<Executioner>(k);
        h.add(static_cast<uint32_t>(entt::to_integral(k)));
        h.add(static_cast<uint32_t>(entt::to_integral(e.victim)));
        h.add(e.move);
        h.add(static_cast<int>(e.phase));
        h.add(e.steps);
        h.add(e.beat);
        h.add(e.killed);
        h.add(e.standX);
        h.add(e.standY);
    }
}

}  // namespace colony
