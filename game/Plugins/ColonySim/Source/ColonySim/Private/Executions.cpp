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
// From the hips to the neck of someone lying down.
constexpr float kExecTorso = 0.58f;
constexpr float kExecWait = 0.15f;     // a part held back goes on this slowly: the body still breathes and stirs
constexpr float kExecRest = 0.12f;     // ...and that long before its clip would end
constexpr int kExecSettle = 12;         // steps its hips take to get there
constexpr int kExecPull = 27;           // steps: someone beside a wall is pulled clear of it, over most of a second
constexpr float kExecPullM = 0.6f;      // no further than this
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
        const auto fists = std::find_if(kinds.begin(), kinds.end(), [](const ExecutionKind& k) { return k.bare; });
        return fists != kinds.end() ? static_cast<int>(fists - kinds.begin()) : -1;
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
    const auto ends = [&label](const std::string& word) {
        return label.size() >= word.size() && label.compare(label.size() - word.size(), word.size(), word) == 0;
    };
    for (size_t i = 0; i < kinds.size() && !own.empty(); ++i) {
        if (kinds[i].name == own) {
            return static_cast<int>(i);
        }
    }
    for (size_t i = 0; i < kinds.size(); ++i) {
        const ExecutionKind& k = kinds[i];
        if ((k.hands < 0 || k.hands == hands) && (k.edge < 0 || k.edge == edge) && std::find(k.styles.begin(), k.styles.end(), style) != k.styles.end() &&
            (k.named.empty() || std::any_of(k.named.begin(), k.named.end(), ends))) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool ExecutionRules::performs(const Executioner& e) const {
    if (e.killed || e.move < 0 || static_cast<size_t>(e.move) >= moves.size()) {
        return false;
    }
    const float t = static_cast<float>(e.steps) * kExecStep;
    return e.turned || (e.phase == ExecutionPhase::Turn && t >= turn.victimFrom) ||
           (e.phase == ExecutionPhase::Strike && t >= moves[static_cast<size_t>(e.move)].victimFrom);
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
    r.aiExecutesPlayer = def->flag("aiExecutesPlayer", r.aiExecutesPlayer);
    for (size_t i = 0; i < 2; ++i) {
        r.begs[i] = static_cast<float>(def->numberAt("begs", i, static_cast<double>(r.begs[i])));
        r.defies[i] = static_cast<float>(def->numberAt("defies", i, static_cast<double>(r.defies[i])));
    }
    r.walkSpeed = std::max(0.3f, r.walkSpeed);
    r.turnSpeed = std::max(30.0f, r.turnSpeed);
    r.aiEverySeconds = std::max(kExecStep, r.aiEverySeconds);

    const auto clipAt = [&](const std::string& path) {
        const std::string name = moves->text(path.c_str());
        return name.empty() ? DefId{} : defs.idOf("MotionClips", name);
    };
    const auto numAt = [&](const std::string& path, double otherwise) { return static_cast<float>(moves->number(path.c_str(), otherwise)); };
    const auto pointAt = [&](const std::string& path, size_t k) {
        return ExecutionPoint{static_cast<float>(moves->numberAt(path.c_str(), k)), static_cast<float>(moves->numberAt(path.c_str(), k + 1))};
    };
    const auto standAt = [&](const std::string& at) {
        ExecutionStand stand;
        stand.at = pointAt(at + ".stand", 0);
        stand.spot = pointAt(at + ".spot", 0);
        stand.weapon = pointAt(at + ".weapon", 0);
        stand.turn = numAt(at + ".turn", 0.0);
        return stand;
    };
    const auto beatsAt = [&](const std::string& at) {
        std::vector<ExecutionBeat> beats;
        const size_t count = moves->count((at + ".beats").c_str());
        for (size_t b = 0; b < count; ++b) {
            const std::string one = at + ".beats." + std::to_string(b);
            beats.push_back({numAt(one + ".at", 0.0), moves->text((one + ".cue").c_str()), moves->flag((one + ".kill").c_str()),
                             moves->flag((one + ".sever").c_str()), moves->flag((one + ".pierce").c_str())});
        }
        return beats;
    };
    const size_t moveCount = moves->count("moves");
    for (size_t i = 0; i < moveCount; ++i) {
        const std::string at = "moves." + std::to_string(i);
        ExecutionMove m;
        m.name = moves->text((at + ".name").c_str());
        m.clip = clipAt(at + ".clip");
        m.victim = clipAt(at + ".victim");
        m.push = clipAt(at + ".push");
        m.victimFrom = std::max(0.0f, numAt(at + ".victimFrom", 0.0));
        m.joinBack = numAt(at + ".joinBack", -1.0);
        m.end = std::max(0.1f, numAt(at + ".end", 1.0));
        m.stand = standAt(at);
        m.beats = beatsAt(at);
        const std::string room = at + ".room";
        for (size_t k = 0; k + 2 <= moves->count(room.c_str()); k += 2) {
            m.room.push_back(pointAt(room, k));
        }
        r.moves.push_back(std::move(m));
    }
    r.turn.victim = clipAt("turn.victim");
    r.turn.victimFrom = std::max(0.0f, numAt("turn.victimFrom", 0.0));
    r.turn.end = std::max(0.1f, numAt("turn.end", 2.0));
    r.turn.stand = standAt("turn");
    r.turn.beats = beatsAt("turn");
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
        k.move = moveNamed(def->text((at + ".move").c_str()));
        k.bare = def->flag((at + ".bare").c_str());
        const std::string styles = at + ".styles";
        for (size_t s = 0; s < def->count(styles.c_str()); ++s) {
            k.styles.push_back(def->textAt(styles.c_str(), s));
        }
        const std::string words = at + ".named";
        for (size_t s = 0; s < def->count(words.c_str()); ++s) {
            k.named.push_back(def->textAt(words.c_str(), s));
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

bool executionPair(const entt::registry& reg, Entity a, Entity b) {
    const Executioner* one = reg.try_get<Executioner>(a);
    const Executioner* other = reg.try_get<Executioner>(b);
    return (one != nullptr && one->victim == b) || (other != nullptr && other->victim == a);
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
    if (!rules_.enabled || !things_.spawned(pawn) || !reg.all_of<Position>(pawn) || busy(pawn) || moveOf(pawn) < 0) {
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

Executions::Lying Executions::lyingOf(Entity victim) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(victim);
    const float scale = combat_.motion().sizeScale(victim);
    const BodyLies* told = reg.try_get<BodyLies>(victim);
    Lying n;
    execHeading(reg, victim, n.headX, n.headY);
    const BodyLies rough;
    const float unit = told != nullptr ? 1.0f : scale;
    const BodyLies& lies = told != nullptr ? *told : rough;
    execPlace(at.x, at.y, n.headX, n.headY, lies.ahead * unit, lies.right * unit, n.neckX, n.neckY);
    n.onBack = lies.onBack && !(reg.get<Health>(victim).downed && reg.get<Health>(victim).crawls);
    n.hipX = n.neckX - n.headX * kExecTorso * scale;
    n.hipY = n.neckY - n.headY * kExecTorso * scale;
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

int Executions::moveOf(Entity killer) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(killer);
    const Entity weapon = gear != nullptr ? gear->weapon : kNoEntity;
    const int kind = rules_.kindOf(weapon != kNoEntity && reg.valid(weapon) ? &things_.defs().get(reg.get<Thing>(weapon).def) : nullptr);
    return kind >= 0 ? rules_.kinds[static_cast<size_t>(kind)].move : -1;
}

bool Executions::pushesFirst(const Executioner& e, const ExecutionMove& move) const {
    return !e.turned && move.joinBack < 0.0f && move.push.valid() && rules_.turn.victim.valid() && lyingOf(e.victim).onBack;
}

Executions::Plan Executions::standOf(Entity killer, Entity victim, const ExecutionStand& stand, float hipX, float hipY, float headX, float headY) const {
    const float mine = combat_.motion().sizeScale(killer);
    const float theirs = combat_.motion().sizeScale(victim);
    // From the spot on this body back along the weapon to the hands, and from there to the killer's own middle.
    const auto from = [&](float ExecutionPoint::*axis) {
        return stand.spot.*axis * theirs - stand.weapon.*axis - (stand.spot.*axis - stand.weapon.*axis - stand.at.*axis) * mine;
    };
    Plan p;
    execPlace(hipX, hipY, headX, headY, from(&ExecutionPoint::ahead), from(&ExecutionPoint::right), p.x, p.y);
    execTurned(headX, headY, stand.turn, p.faceX, p.faceY);
    return p;
}

// Room for the body all along its clip, as BodyMotion will ask for it on the way: a trunk or a corner would hold it up, and the weapon
// would come down beside its mark.
bool Executions::fits(Entity body, const Plan& plan, DefId clip, float seconds) const {
    const MotionClip* path = combat_.motion().clip(clip);
    const int level = things_.registry().get<Position>(body).level;
    const float size = combat_.motion().sizeScale(body);
    if (path == nullptr) {
        return false;
    }
    const int looks = std::max(1, static_cast<int>(std::ceil(seconds / 0.1f)));
    float lastX = 1.0e9f;
    float lastY = 1.0e9f;
    for (int i = 0; i <= looks; ++i) {
        float f = 0.0f;
        float r = 0.0f;
        float turn = 0.0f;
        float x = 0.0f;
        float y = 0.0f;
        path->sample(seconds * static_cast<float>(i) / static_cast<float>(looks), f, r, turn);
        execPlace(plan.x, plan.y, plan.faceX, plan.faceY, f * size, r * size, x, y);
        if (execLength(x - lastX, y - lastY) < 0.02f) {
            continue;  // it hardly moved
        }
        lastX = x;
        lastY = y;
        if (!pawnFitsAt(map_, x, y, kPawnRadius, level) || !clearOfTrunks(map_, x, y, kTrunkBodyRadius, level)) {
            return false;
        }
    }
    return true;
}

// A straight way there, or round by its feet or past its head.
bool Executions::reaches(Entity killer, Entity victim, const Plan& plan) const {
    const Position& me = things_.registry().get<Position>(killer);
    const auto open = [&](float ax, float ay, float bx, float by) {
        const int n = std::max(1, static_cast<int>(std::ceil(execLength(bx - ax, by - ay) / 0.2f)));
        for (int i = 1; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            if (!pawnFitsAt(map_, ax + (bx - ax) * t, ay + (by - ay) * t, kPawnRadius * 0.8f, me.level)) {
                return false;
            }
        }
        return true;
    };
    if (open(me.x, me.y, plan.x, plan.y)) {
        return true;
    }
    const Lying body = lyingOf(victim);
    for (const float along : {kExecHead + 0.6f, -(kExecFeet + 0.5f)}) {
        const float cx = body.hipX + body.headX * along;
        const float cy = body.hipY + body.headY * along;
        if (open(me.x, me.y, cx, cy) && open(cx, cy, plan.x, plan.y)) {
            return true;
        }
    }
    return false;
}

bool Executions::planFor(Entity killer, const Executioner& e, Plan& out) const {
    const ExecutionMove& move = rules_.moves[static_cast<size_t>(e.move)];
    const MotionClip* part = combat_.motion().clip(move.victim);
    if (part == nullptr) {
        return false;
    }
    const float theirs = combat_.motion().sizeScale(e.victim);
    Lying lies = lyingOf(e.victim);
    const bool pushes = pushesFirst(e, move);
    if (e.turned) {  // it has done that part of its own: its hips are where the sim has them
        const Position& at = things_.registry().get<Position>(e.victim);
        const Posture& way = things_.registry().get<Posture>(e.victim);
        lies.hipX = at.x;
        lies.hipY = at.y;
        lies.headX = way.facingX;
        lies.headY = way.facingY;
    } else if (!pushes && lies.onBack && move.joinBack > 0.0f) {
        // It comes in where its part has it on its back: from there the scene's own beginning is found again.
        float f = 0.0f;
        float r = 0.0f;
        float turn = 0.0f;
        part->sample(move.joinBack, f, r, turn);
        execPlace(lies.hipX, lies.hipY, lies.headX, lies.headY, -f * theirs, -r * theirs, lies.hipX, lies.hipY);
    } else if (!pushes) {
        const float lead = crawlSpeed(e.victim) * move.victimFrom / kExecStep;
        lies.hipX += lies.headX * lead;
        lies.hipY += lies.headY * lead;
    }
    const auto tries = [&](float px, float py) {
        out = standOf(killer, e.victim, pushes ? rules_.turn.stand : move.stand, lies.hipX + px, lies.hipY + py, lies.headX, lies.headY);
        out.pullX = px;
        out.pullY = py;
        if (!fits(killer, out, pushes ? move.push : move.clip, pushes ? rules_.turn.end : move.end) || !reaches(killer, e.victim, out)) {
            return false;
        }
        Plan theirWay;
        theirWay.x = lies.hipX + px;
        theirWay.y = lies.hipY + py;
        theirWay.faceX = lies.headX;
        theirWay.faceY = lies.headY;
        if (!fits(e.victim, theirWay, pushes ? rules_.turn.victim : move.victim, part->seconds)) {
            return false;
        }
        const int level = things_.registry().get<Position>(killer).level;
        const auto open = [&](const ExecutionPoint& p) {
            float x = 0.0f;
            float y = 0.0f;
            execPlace(lies.hipX + px, lies.hipY + py, lies.headX, lies.headY, p.ahead * theirs, p.right * theirs, x, y);
            return pawnFitsAt(map_, x, y, 0.05f, level);
        };
        return (px == 0.0f && py == 0.0f ? true : open({0.0f, 0.0f}) && open({0.6f, 0.0f}) && open({-0.6f, 0.0f})) &&
               (pushes || std::all_of(move.room.begin(), move.room.end(), open));
    };
    // Where it lies; or, beside a wall, pulled clear of it as the two come together: no further than it takes, and the same way as
    // the step before, so that nobody walks to and fro.
    if ((e.phase == ExecutionPhase::Walk && (e.slideX != 0.0f || e.slideY != 0.0f) && tries(e.slideX, e.slideY)) || tries(0.0f, 0.0f)) {
        return true;
    }
    for (const float far : {0.2f, 0.4f, kExecPullM}) {
        for (int way = 0; way < 8; ++way) {
            const float a = static_cast<float>(way) * kExecPi / 4.0f;
            if (tries(std::cos(a) * far, std::sin(a) * far)) {
                return true;
            }
        }
    }
    return false;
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

bool Executions::begin(Entity killer, Entity victim, std::string& error) {
    if (!can(killer, victim, error)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (execReach(reg, killer, victim) > std::max(rules_.reachM, rules_.aiRangeM)) {
        error = "too far away";
        return false;
    }
    Executioner e;
    e.victim = victim;
    e.move = moveOf(killer);
    if (e.move < 0) {
        error = "not with that weapon";
        return false;
    }
    Plan plan;
    if (!planFor(killer, e, plan)) {
        error = "there is no room for it here";
        return false;
    }
    combat_.cancelAim(killer);
    combat_.motion().stop(killer);
    e.revenge = hasGrudge(killer, victim);
    e.standX = plan.x;
    e.standY = plan.y;
    e.faceX = plan.faceX;
    e.faceY = plan.faceY;
    e.hurt = hitPoints(killer);
    const ExecutionTemper temper = temperOf(victim);
    reg.emplace_or_replace<Executioner>(killer, e);
    reg.emplace_or_replace<ExecutionVictim>(victim, ExecutionVictim{killer, temper, false});
    hold(killer, victim);
    const Position& at = reg.get<Position>(victim);
    tell("begin", killer, victim, at.x, at.y, 0.0f);
    if (temper == ExecutionTemper::Begs && health_.downedAwake(victim)) {
        tell("fear", killer, victim, at.x, at.y, 0.0f);
    }
    return true;
}

ExecutionTemper Executions::temperOf(Entity victim) const {
    const entt::registry& reg = things_.registry();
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
    const bool performed = rules_.performs(*e);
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
    if (e->phase != ExecutionPhase::Walk) {
        combat_.motion().stop(killer);
    }
    if (performed) {
        combat_.motion().stop(e->victim);  // let go: it is again what it was, out cold or crawling
    }
    tell(e->killed ? "left" : "broken", killer, e->victim, at != nullptr ? at->x : 0.0f, at != nullptr ? at->y : 0.0f, 0.0f);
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
        e.count = (it->revenge ? 2 : 0) + more;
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

void Executions::rouse(Entity killer, Executioner& e, DefId clip, float from) {
    entt::registry& reg = things_.registry();
    const Entity victim = e.victim;
    // Its part is played about the hips: they ease over from where the sim has it to where the drawn body has them, and clear of a wall.
    const bool pulled = e.slideX != 0.0f || e.slideY != 0.0f;
    e.slide = e.slideOver = pulled ? kExecPull : kExecSettle;
    if (!e.turned) {
        const Lying lies = lyingOf(victim);
        const Position& at = reg.get<Position>(victim);
        e.slideX += lies.hipX - at.x;
        e.slideY += lies.hipY - at.y;
        Posture& posture = reg.get<Posture>(victim);
        posture.facingX = lies.headX;
        posture.facingY = lies.headY;
    }
    reg.remove<BodyLies>(victim);
    e.speed = 0.0f;
    const Posture& lies = reg.get<Posture>(victim);
    if (Mover* mover = reg.try_get<Mover>(victim)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    if (combat_.motion().play(victim, clip, lies.facingX, lies.facingY) && from > 0.0f) {
        // Somewhere into it: from there on it is carried along, not from the beginning.
        BodyMotion& m = reg.get<BodyMotion>(victim);
        m.time = from;
        combat_.motion().clip(clip)->sample(from, m.doneF, m.doneR, m.doneYaw);
    }
    const bool out = !e.turned && !health_.downedAwake(victim);
    if (out) {
        const Position& at = reg.get<Position>(victim);
        tell("wake", killer, victim, at.x, at.y, 0.0f);
    }
}

// One already on its back begins a little before the moment it waits for, so that it stirs meanwhile.
void Executions::begins(Entity killer, Executioner& e, DefId clip, const ExecutionMove& move) {
    rouse(killer, e, clip, e.joined ? std::max(0.0f, move.joinBack - kExecRest) : 0.0f);
}

// The victim's clip waits for the killer's where one is ahead: pushed over it lies there until the killer has come round, and one
// that was on its back all along stirs there until the scene has got that far.
void Executions::pace(Executioner& e, float t, const ExecutionMove& move) {
    entt::registry& reg = things_.registry();
    BodyMotion* m = reg.try_get<BodyMotion>(e.victim);
    if (e.killed || m == nullptr) {
        return;
    }
    if (e.phase == ExecutionPhase::Strike && m->clip == move.victim) {
        m->rate = e.joined && t < move.joinBack ? kExecWait * std::min(1.0f, std::max(0.0f, move.joinBack - m->time) / kExecRest) : 1.0f;
    } else if (const MotionClip* c = combat_.motion().clip(m->clip); c != nullptr && m->time > c->seconds - kExecRest) {
        m->rate = kExecWait * std::max(0.0f, c->seconds - 0.02f - m->time) / kExecRest;
    }
}

void Executions::strike(Entity killer, Executioner& e, const ExecutionBeat& beat) {
    entt::registry& reg = things_.registry();
    const Entity victim = e.victim;
    if (!reg.valid(victim) || !reg.all_of<Position, Posture, Health>(victim)) {
        return;
    }
    const Position at = reg.get<Position>(victim);
    const float torso = kExecTorso * combat_.motion().sizeScale(victim);
    const Posture lies = reg.get<Posture>(victim);
    const float x = at.x + lies.facingX * torso;
    const float y = at.y + lies.facingY * torso;
    if (beat.cue == "beg") {
        const ExecutionTemper temper = reg.get<ExecutionVictim>(victim).temper;
        if (temper != ExecutionTemper::Silent) {
            tell(temper == ExecutionTemper::Begs ? "plead" : "defy", killer, victim, x, y, 0.0f);
        }
        return;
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
    tell(beat.cue.c_str(), killer, victim, x, y, beat.at, beat.kill ? 4 : e.killed ? 8 : 0);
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
        if (e.slide > 0) {
            Position& body = reg.get<Position>(e.victim);
            // Gently off, gently on.
            const float u = 1.0f - (static_cast<float>(e.slide) - 0.5f) / static_cast<float>(e.slideOver);
            const float share = 6.0f * u * (1.0f - u) / static_cast<float>(e.slideOver);
            body.x += e.slideX * share;
            body.y += e.slideY * share;
            --e.slide;
        }
        if (e.phase == ExecutionPhase::Walk) {
            Plan plan;
            if (t > rules_.giveUpSeconds || !planFor(killer, e, plan)) {
                stop(killer);
                continue;
            }
            e.slideX = plan.pullX;
            e.slideY = plan.pullY;
            e.slide = 0;
            e.standX = plan.x;
            e.standY = plan.y;
            e.faceX = plan.faceX;
            e.faceY = plan.faceY;
            pace(e, t, move);
            const bool pushes = pushesFirst(e, move);
            if (walkTo(killer, e) && combat_.motion().play(killer, pushes ? move.push : move.clip, e.faceX, e.faceY)) {
                Posture& posture = reg.get<Posture>(killer);
                posture.facingX = e.faceX;
                posture.facingY = e.faceY;
                e.joined = !pushes && !e.turned && move.joinBack > 0.0f && lyingOf(e.victim).onBack;
                e.speed = pushes || e.turned || e.joined ? 0.0f : crawlSpeed(e.victim);
                e.phase = pushes ? ExecutionPhase::Turn : ExecutionPhase::Strike;
                e.steps = 0;
                e.beat = 0;
                reg.get<ExecutionVictim>(e.victim).struck = true;
                // Both parts begin at once, but where the victim's waits a little.
                if ((pushes ? rules_.turn.victimFrom : move.victimFrom) <= 0.0f) {
                    begins(killer, e, pushes ? rules_.turn.victim : move.victim, move);
                }
            }
            continue;
        }
        const bool pushing = e.phase == ExecutionPhase::Turn;
        const float from = pushing ? rules_.turn.victimFrom : move.victimFrom;
        if (!e.killed && t >= from && t - kExecStep < from) {
            begins(killer, e, pushing ? rules_.turn.victim : move.victim, move);
        }
        pace(e, t, move);
        if (!e.killed && !rules_.performs(e)) {
            // Out cold it lies there; a crawler goes straight on at its pace until its part begins.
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
        const std::vector<ExecutionBeat>& beats = pushing ? rules_.turn.beats : move.beats;
        while (static_cast<size_t>(e.beat) < beats.size() && beats[static_cast<size_t>(e.beat)].at <= t + kExecStep * 0.5f) {
            strike(killer, e, beats[static_cast<size_t>(e.beat)]);
            ++e.beat;
        }
        if (pushing && t >= rules_.turn.end) {
            combat_.motion().stop(killer);
            e.turned = true;
            e.phase = ExecutionPhase::Walk;
            e.steps = 0;
            e.beat = 0;
        } else if (!pushing && t >= move.end) {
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
            if (moveOf(killer) < 0 || execShare(seed_, killer, victim, 0xE8ECULL) >= chance || !can(killer, victim, why) || !idle_(killer, rules_.aiSafeM)) {
                continue;
            }
            if (begin(killer, victim, why)) {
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
        h.add(e.turned);
        h.add(e.joined);
        h.add(e.slide);
        h.add(e.slideOver);
        h.add(e.slideX);
        h.add(e.slideY);
        h.add(e.standX);
        h.add(e.standY);
    }
}

}  // namespace colony
