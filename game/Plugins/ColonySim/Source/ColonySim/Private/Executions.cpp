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

ExecutionKey execAt(const std::vector<ExecutionKey>& keys, float t) {
    if (keys.empty()) {
        return {};
    }
    if (t <= keys.front().t) {
        return keys.front();
    }
    for (size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].t) {
            const ExecutionKey& a = keys[i - 1];
            const ExecutionKey& b = keys[i];
            const float w = b.t > a.t ? (t - a.t) / (b.t - a.t) : 1.0f;
            return {t, a.ahead + (b.ahead - a.ahead) * w, a.right + (b.right - a.right) * w, a.turn + (b.turn - a.turn) * w};
        }
    }
    return keys.back();
}

// A place given beside the body (ahead towards its head, right of it) on the map.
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

void execKeys(const Def& def, const std::string& path, std::vector<ExecutionKey>& out) {
    const size_t n = def.count(path.c_str());  // t, ahead, right, turn, and again
    for (size_t i = 0; i + 3 < n; i += 4) {
        const auto at = [&](size_t k) { return static_cast<float>(def.numberAt(path.c_str(), i + k)); };
        out.push_back({at(0), at(1), at(2), at(3)});
    }
}

}  // namespace

int ExecutionRules::kindOf(const Def* weapon, bool gun) const {
    if (weapon == nullptr) {
        return fists;
    }
    const std::string own = weapon->text("execution");
    const std::string style = weapon->text("hold.style");
    const std::string blow = weapon->textAt("tools.0.capacities", 0);
    const int edge = blow == "Blunt" || blow.empty() ? 0 : 1;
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
        if (fits(kinds[i]) && std::any_of(kinds[i].words.begin(), kinds[i].words.end(), ends)) {
            return static_cast<int>(i);
        }
    }
    for (size_t i = 0; i < kinds.size(); ++i) {
        if (fits(kinds[i]) && std::find(kinds[i].styles.begin(), kinds[i].styles.end(), style) != kinds[i].styles.end()) {
            return static_cast<int>(i);
        }
    }
    return gun ? guns : -1;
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
    num("dragSpeed", r.dragSpeed);
    num("grabSeconds", r.grabSeconds);
    num("releaseSeconds", r.releaseSeconds);
    num("dragMaxM", r.dragMaxM);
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
    r.dragSpeed = std::max(0.2f, r.dragSpeed);
    r.turnSpeed = std::max(30.0f, r.turnSpeed);
    r.aiEverySeconds = std::max(kExecStep, r.aiEverySeconds);
    for (size_t i = 0; i < 2; ++i) {
        r.grab[i] = defs.idOf("Motions", def->textAt("grab", i));
        r.drag[i] = defs.idOf("Motions", def->textAt("drag", i));
        r.dragArm[i] = static_cast<float>(def->numberAt("dragArm", i, static_cast<double>(r.dragArm[i])));
    }

    const size_t moveCount = moves->count("moves");
    for (size_t i = 0; i < moveCount; ++i) {
        const std::string at = "moves." + std::to_string(i);
        ExecutionMove m;
        m.name = moves->text((at + ".name").c_str());
        m.motion = defs.idOf("Motions", moves->text((at + ".motion").c_str()));
        m.seconds = std::max(0.1f, static_cast<float>(moves->number((at + ".seconds").c_str(), 1.0)));
        execKeys(*moves, at + ".killer", m.killer);
        execKeys(*moves, at + ".victim", m.victim);
        const size_t beats = moves->count((at + ".beats").c_str());
        for (size_t b = 0; b < beats; ++b) {
            const std::string one = at + ".beats." + std::to_string(b);
            m.beats.push_back({static_cast<float>(moves->number((one + ".at").c_str())), moves->text((one + ".cue").c_str()),
                               moves->flag((one + ".kill").c_str()), moves->flag((one + ".sever").c_str())});
        }
        const std::string room = at + ".room";
        const size_t points = moves->count(room.c_str());
        for (size_t p = 0; p + 1 < points; p += 2) {
            m.room.push_back({static_cast<float>(moves->numberAt(room.c_str(), p)), static_cast<float>(moves->numberAt(room.c_str(), p + 1))});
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
    const auto kindNamed = [&r](const std::string& name) {
        for (size_t i = 0; i < r.kinds.size(); ++i) {
            if (r.kinds[i].name == name) {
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
        const std::string words = at + ".words";
        for (size_t s = 0; s < def->count(words.c_str()); ++s) {
            k.words.push_back(def->textAt(words.c_str(), s));
        }
        k.hands = static_cast<int>(def->integer((at + ".hands").c_str(), -1));
        k.edge = static_cast<int>(def->integer((at + ".edge").c_str(), -1));
        r.kinds.push_back(std::move(k));
    }
    r.fists = kindNamed(def->text("fists"));
    r.guns = kindNamed(def->text("guns"));
    return r;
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

float Executions::scaleOf(Entity killer, Entity victim) const {
    return (combat_.motion().sizeScale(killer) + combat_.motion().sizeScale(victim)) * 0.5f;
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
        // Only knocked off its feet or stunned: fair game once a part of it is badly hurt.
        if (!reg.any_of<KnockedDown, Stunned>(victim)) {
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

// How far a pawn's middle is from a body on the ground: from its nearest part.
float execReach(const entt::registry& reg, Entity pawn, Entity body) {
    const Position& p = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(body);
    const BodyLies* lies = reg.try_get<BodyLies>(body);
    const Posture& posture = reg.get<Posture>(body);
    const float hx = lies != nullptr ? lies->headX : posture.facingX;
    const float hy = lies != nullptr ? lies->headY : posture.facingY;
    return execToSegment(p.x, p.y, b.x + hx * kExecHead, b.y + hy * kExecHead, b.x - hx * kExecFeet, b.y - hy * kExecFeet);
}

}  // namespace

Entity Executions::executable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!rules_.enabled || !things_.spawned(pawn) || !reg.all_of<Position>(pawn) || busy(pawn)) {
        return kNoEntity;
    }
    const Position& at = reg.get<Position>(pawn);
    std::vector<std::pair<float, Entity>> near;
    for (const auto [other, health, pos, posture] : reg.view<const Health, const Position, const Posture>().each()) {
        if (other != pawn && !health.dead && pos.level == at.level && execLength(pos.x - at.x, pos.y - at.y) < rules_.reachM + 1.0f &&
            (health.downed || reg.any_of<KnockedDown, Stunned>(other))) {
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

bool Executions::roomFor(const ExecutionMove& move, float scale, float bodyX, float bodyY, float headX, float headY, int level) const {
    const auto clear = [&](float ahead, float right, float radius) {
        float x = 0.0f;
        float y = 0.0f;
        execPlace(bodyX, bodyY, headX, headY, ahead * scale, right * scale, x, y);
        return pawnFitsAt(map_, x, y, radius, level);
    };
    for (const float along : {kExecHead + 0.25f, kExecHead * 0.5f, 0.0f, -kExecFeet * 0.5f, -kExecFeet}) {
        if (!clear(along, 0.0f, 0.18f)) {
            return false;
        }
    }
    for (const ExecutionKey& k : move.killer) {
        if (!clear(k.ahead, k.right, kPawnRadius) || !clear(k.ahead * 0.5f, k.right * 0.5f, 0.1f)) {
            return false;  // it stands there, with nothing between it and the body
        }
    }
    for (const ExecutionKey& k : move.victim) {
        if (!clear(k.ahead, k.right, 0.18f)) {
            return false;
        }
    }
    for (const ExecutionPoint& p : move.room) {
        if (!clear(p.ahead, p.right, 0.06f)) {
            return false;
        }
    }
    return true;
}

bool Executions::planFor(Entity killer, Entity victim, const ExecutionMove& move, Plan& out) const {
    const entt::registry& reg = things_.registry();
    const Position& me = reg.get<Position>(killer);
    const Position& it = reg.get<Position>(victim);
    const BodyLies* lies = reg.try_get<BodyLies>(victim);
    float hx = lies != nullptr ? lies->headX : reg.get<Posture>(victim).facingX;
    float hy = lies != nullptr ? lies->headY : reg.get<Posture>(victim).facingY;
    const float hl = execLength(hx, hy);
    if (hl < 1.0e-3f) {
        hx = 1.0f;
        hy = 0.0f;
    } else {
        hx /= hl;
        hy /= hl;
    }
    const float scale = scaleOf(killer, victim);
    const auto straight = [&](float ax, float ay, float bx, float by) {
        const int n = std::max(1, static_cast<int>(std::ceil(execLength(bx - ax, by - ay) / 0.15f)));
        for (int i = 1; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            if (!pawnFitsAt(map_, ax + (bx - ax) * t, ay + (by - ay) * t, kPawnRadius * 0.9f, me.level)) {
                return false;
            }
        }
        return true;
    };
    const auto reached = [&](float fromX, float fromY, float bx, float by, float headX, float headY) {
        float gx = 0.0f;
        float gy = 0.0f;
        const ExecutionKey first = execAt(move.killer, 0.0f);
        execPlace(bx, by, headX, headY, first.ahead * scale, first.right * scale, gx, gy);
        return straight(fromX, fromY, gx, gy);
    };
    out.bodyX = it.x;
    out.bodyY = it.y;
    out.headX = hx;
    out.headY = hy;
    out.drag = false;
    out.feet = false;
    const bool turned = lies != nullptr && lies->onBack;  // it lies on its back: rolled over by the shoulder first
    if (roomFor(move, scale, it.x, it.y, hx, hy, me.level) && reached(me.x, me.y, it.x, it.y, hx, hy)) {
        if (turned) {  // there is room: by the arm if its head can be got at, else its own first moments bring it over
            execPlace(it.x, it.y, hx, hy, rules_.dragArm[0] * scale, 0.0f, out.grabX, out.grabY);
            out.drag = pawnFitsAt(map_, out.grabX, out.grabY, kPawnRadius * 0.9f, me.level) && straight(me.x, me.y, out.grabX, out.grabY);
        }
        out.letX = out.grabX;
        out.letY = out.grabY;
        return true;
    }
    // A wall is in the way of the blow or of where the killer would stand. So the body comes to where there is room: held by the
    // wrists, or by the ankles when only its feet can be got at, it swings in behind like a trailer.
    float best = 1.0e9f;
    for (const bool feet : {false, true}) {
        const float arm = rules_.dragArm[feet ? 1 : 0] * scale;
        const float sign = feet ? -1.0f : 1.0f;
        float gx = 0.0f;
        float gy = 0.0f;
        execPlace(it.x, it.y, hx, hy, sign * arm, 0.0f, gx, gy);
        if (!pawnFitsAt(map_, gx, gy, kPawnRadius * 0.9f, me.level) || !straight(me.x, me.y, gx, gy)) {
            continue;
        }
        constexpr int kWays = 24;
        for (int w = 0; w < kWays; ++w) {
            const float a = 2.0f * kExecPi * static_cast<float>(w) / static_cast<float>(kWays);
            const float dx = std::cos(a);
            const float dy = std::sin(a);
            float bx = it.x;
            float by = it.y;
            float kx = gx;
            float ky = gy;
            if (dx * sign * hx + dy * sign * hy < -0.1f) {
                continue;  // it pulls, it doesn't walk over the body
            }
            constexpr float kPull = 0.1f;
            for (float gone = kPull; gone <= rules_.dragMaxM; gone += kPull) {
                kx += dx * kPull;
                ky += dy * kPull;
                if (!pawnFitsAt(map_, kx, ky, kPawnRadius * 0.9f, me.level)) {
                    break;
                }
                const float rx = kx - bx;
                const float ry = ky - by;
                const float r = std::max(0.05f, execLength(rx, ry));
                if (r > arm) {
                    bx += rx * (1.0f - arm / r);
                    by += ry * (1.0f - arm / r);
                }
                const float fx = sign * rx / r;
                const float fy = sign * ry / r;
                if (!pawnFitsAt(map_, bx, by, 0.15f, me.level)) {
                    break;
                }
                // Both ways round it may be done, by the ankles a little less gladly.
                const float cost = gone + (feet ? 0.5f : 0.0f);
                if (gone < 0.35f || cost >= best || !roomFor(move, scale, bx, by, fx, fy, me.level) || !reached(kx, ky, bx, by, fx, fy)) {
                    continue;
                }
                best = cost;
                out.drag = true;
                out.feet = feet;
                out.bodyX = bx;
                out.bodyY = by;
                out.headX = fx;
                out.headY = fy;
                out.grabX = gx;
                out.grabY = gy;
                out.letX = kx;
                out.letY = ky;
                break;
            }
        }
    }
    return best < 1.0e8f;
}

void Executions::hold(Entity killer, Entity victim) {
    entt::registry& reg = things_.registry();
    for (const Entity e : {killer, victim}) {
        if (!reg.valid(e) || health_.incapacitated(e)) {
            continue;
        }
        Stunned& held = reg.get_or_emplace<Stunned>(e);
        held.stepsLeft = std::max(held.stepsLeft, kExecHeld);
        if (KnockedDown* down = e == victim ? reg.try_get<KnockedDown>(e) : nullptr) {
            down->stepsLeft = std::max(down->stepsLeft, kExecHeld);  // held down
            down->gettingUp = false;
        }
    }
    for (const Entity e : {killer, victim}) {
        if (Mover* mover = reg.valid(e) ? reg.try_get<Mover>(e) : nullptr) {
            mover->path.clear();
            mover->next = 0;
            mover->vx = 0.0f;
            mover->vy = 0.0f;
        }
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
    const Gear* gear = reg.try_get<Gear>(killer);
    const Entity weapon = gear != nullptr ? gear->weapon : kNoEntity;
    const Def* weaponDef = weapon != kNoEntity && reg.valid(weapon) ? &things_.defs().get(reg.get<Thing>(weapon).def) : nullptr;
    const int kind = rules_.kindOf(weaponDef, weaponDef != nullptr && combat_.isGun(weaponDef->id()));
    if (kind < 0) {
        error = "not with that weapon";
        return false;
    }
    const ExecutionKind& k = rules_.kinds[static_cast<size_t>(kind)];
    // A long one that doesn't fit where they are is done quickly, sooner than not at all.
    Plan plan;
    int chosen = -1;
    for (const int one : {slow ? k.slow : k.quick, slow ? k.quick : k.slow}) {
        if (one >= 0 && planFor(killer, victim, rules_.moves[static_cast<size_t>(one)], plan)) {
            chosen = one;
            break;
        }
    }
    if (chosen < 0) {
        error = "there is no room for it here";
        return false;
    }
    combat_.cancelAim(killer);
    combat_.motion().stop(killer);
    Executioner e;
    e.victim = victim;
    e.move = chosen;
    e.slow = chosen == k.slow;
    e.revenge = hasGrudge(killer, victim);
    e.bodyX = plan.bodyX;
    e.bodyY = plan.bodyY;
    e.headX = plan.headX;
    e.headY = plan.headY;
    e.grabX = plan.grabX;
    e.grabY = plan.grabY;
    e.dragX = plan.letX;
    e.dragY = plan.letY;
    e.dragged = !plan.drag;
    e.feet = plan.feet;
    e.hurt = hitPoints(killer);
    const ExecutionTemper temper = temperOf(victim);
    reg.emplace_or_replace<Executioner>(killer, e);
    reg.emplace_or_replace<ExecutionVictim>(victim, ExecutionVictim{killer, temper});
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
        if (Posture* posture = reg.try_get<Posture>(victim); posture != nullptr && e->dragged) {
            reg.emplace_or_replace<BodyLies>(victim, BodyLies{posture->facingX, posture->facingY, false});
        }
    }
    reg.remove<Executioner>(killer);
}

void Executions::stop(Entity killer) {
    const Executioner* e = of(killer);
    if (e == nullptr) {
        return;
    }
    const Position* at = things_.registry().try_get<Position>(killer);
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

bool Executions::walkTo(Entity killer, Executioner& e, float x, float y, float faceX, float faceY) {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(killer);
    Posture& posture = reg.get<Posture>(killer);
    Mover& mover = reg.get<Mover>(killer);
    const Position& body = reg.get<Position>(e.victim);
    const Posture& lies = reg.get<Posture>(e.victim);
    const float ax = body.x + lies.facingX * kExecHead;
    const float ay = body.y + lies.facingY * kExecHead;
    const float bx = body.x - lies.facingX * kExecFeet;
    const float by = body.y - lies.facingY * kExecFeet;
    float gx = x;
    float gy = y;
    // Round the body, past its head or its feet, instead of over it.
    if (execWalkClear(at.x, at.y, x, y, ax, ay, bx, by) < kExecBeside * 0.6f &&
        std::min(execToSegment(at.x, at.y, ax, ay, bx, by), execToSegment(x, y, ax, ay, bx, by)) > 0.12f) {
        const float side = -(at.x - body.x) * lies.facingY + (at.y - body.y) * lies.facingX;
        const float goal = -(x - body.x) * lies.facingY + (y - body.y) * lies.facingX;
        const float along = (at.x - body.x) * lies.facingX + (at.y - body.y) * lies.facingY;
        if (side * goal < 0.0f) {
            float best = 1.0e9f;
            for (const float past : {kExecHead + 0.55f, -(kExecFeet + 0.45f)}) {
                const bool there = past > 0.0f ? along >= past - 0.12f : along <= past + 0.12f;
                float cx = 0.0f;
                float cy = 0.0f;
                execPlace(body.x, body.y, lies.facingX, lies.facingY, past, there ? goal : side, cx, cy);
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
    const float wantX = near || d < 1.0e-3f ? faceX : dx / d;
    const float wantY = near || d < 1.0e-3f ? faceY : dy / d;
    const float cross = posture.facingX * wantY - posture.facingY * wantX;
    const float dot = posture.facingX * wantX + posture.facingY * wantY;
    const float off = std::atan2(cross, dot) * 180.0f / kExecPi;
    const float most = rules_.turnSpeed * kExecStep;
    float fx = 0.0f;
    float fy = 0.0f;
    execTurned(posture.facingX, posture.facingY, std::clamp(off, -most, most), fx, fy);
    posture.facingX = fx;
    posture.facingY = fy;
    return left < 0.02f && std::fabs(off) < 6.0f;
}

void Executions::strike(Entity killer, Executioner& e, const ExecutionBeat& beat) {
    entt::registry& reg = things_.registry();
    const Entity victim = e.victim;
    const Position at = reg.get<Position>(victim);
    const Posture lies = reg.get<Posture>(victim);
    if (beat.kill && !e.killed) {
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
    tell(beat.cue.c_str(), killer, victim, at.x + lies.facingX * kExecHead, at.y + lies.facingY * kExecHead, beat.at, beat.kill ? 4 : e.killed ? 8 : 0);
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
        const bool there = things_.spawned(killer) && reg.valid(e.victim) && things_.spawned(e.victim) && reg.all_of<ExecutionVictim>(e.victim);
        const float now = there ? hitPoints(killer) : 0.0f;
        const bool hurt = there && now < e.hurt - 0.05f;
        if (!there || hurt || health_.incapacitated(killer) || reg.all_of<KnockedDown>(killer) || combat_.staggeredFor(killer) > 0 ||
            (reg.get<Health>(e.victim).dead && !e.killed) || e.move < 0 || static_cast<size_t>(e.move) >= rules_.moves.size()) {
            stop(killer);  // hit, felled, or the victim died of something else: broken off, and the player has its body back at once
            continue;
        }
        e.hurt = now;
        const ExecutionMove& move = rules_.moves[static_cast<size_t>(e.move)];
        const float scale = scaleOf(killer, e.victim);
        hold(killer, e.victim);
        Position& at = reg.get<Position>(killer);
        Posture& posture = reg.get<Posture>(killer);
        Position& body = reg.get<Position>(e.victim);
        Posture& lies = reg.get<Posture>(e.victim);
        ++e.steps;
        const float t = static_cast<float>(e.steps) * kExecStep;
        const auto next = [&e](ExecutionPhase phase) {
            e.phase = phase;
            e.steps = 0;
        };
        switch (e.phase) {
            case ExecutionPhase::Walk: {
                if (t > rules_.giveUpSeconds) {
                    stop(killer);
                    continue;
                }
                if (e.steps == 1 && !e.dragged) {
                    if (const BodyLies* real = reg.try_get<BodyLies>(e.victim)) {
                        lies.facingX = real->headX;
                        lies.facingY = real->headY;
                    }
                } else if (e.steps == 1) {
                    lies.facingX = e.headX;
                    lies.facingY = e.headY;
                }
                if (!e.dragged) {
                    const float dx = body.x - e.grabX;
                    const float dy = body.y - e.grabY;
                    const float d = std::max(0.01f, execLength(dx, dy));
                    if (walkTo(killer, e, e.grabX, e.grabY, dx / d, dy / d)) {
                        next(ExecutionPhase::Grab);
                        tell("grab", killer, e.victim, body.x, body.y, 0.0f);
                    }
                    break;
                }
                const ExecutionKey first = execAt(move.killer, 0.0f);
                float gx = 0.0f;
                float gy = 0.0f;
                float fx = 0.0f;
                float fy = 0.0f;
                execPlace(e.bodyX, e.bodyY, e.headX, e.headY, first.ahead * scale, first.right * scale, gx, gy);
                execTurned(e.headX, e.headY, first.turn, fx, fy);
                if (walkTo(killer, e, gx, gy, fx, fy)) {
                    next(ExecutionPhase::Strike);
                }
                break;
            }
            case ExecutionPhase::Grab:
                if (t >= rules_.grabSeconds) {
                    next(execLength(e.dragX - e.grabX, e.dragY - e.grabY) > 0.05f ? ExecutionPhase::Drag : ExecutionPhase::Release);
                }
                break;
            case ExecutionPhase::Drag: {
                const float dx = e.dragX - at.x;
                const float dy = e.dragY - at.y;
                const float d = execLength(dx, dy);
                const float go = std::min(d, rules_.dragSpeed * kExecStep * std::min(1.0f, t / 0.4f));
                const float rope = rules_.dragArm[e.feet ? 1 : 0] * scale;
                if (d > 1.0e-4f) {
                    at.x += dx / d * go;
                    at.y += dy / d * go;
                }
                const float rx = at.x - body.x;
                const float ry = at.y - body.y;
                const float r = std::max(0.05f, execLength(rx, ry));
                if (r > rope) {
                    body.x += rx * (1.0f - rope / r);
                    body.y += ry * (1.0f - rope / r);
                }
                // The end it is held by comes round to the one who pulls.
                const float sign = e.feet ? -1.0f : 1.0f;
                const float off = std::atan2((lies.facingX * ry - lies.facingY * rx) * sign, (lies.facingX * rx + lies.facingY * ry) * sign) * 180.0f / kExecPi;
                const float turn = std::clamp(off, -120.0f * kExecStep, 120.0f * kExecStep);
                float hx = 0.0f;
                float hy = 0.0f;
                execTurned(lies.facingX, lies.facingY, turn, hx, hy);
                lies.facingX = hx;
                lies.facingY = hy;
                posture.facingX = -rx / r;
                posture.facingY = -ry / r;
                if (d <= go + 1.0e-4f) {
                    e.bodyX = body.x;
                    e.bodyY = body.y;
                    e.headX = lies.facingX;
                    e.headY = lies.facingY;
                    next(ExecutionPhase::Release);
                }
                break;
            }
            case ExecutionPhase::Release:
                if (t >= rules_.releaseSeconds) {
                    e.dragged = true;
                    next(ExecutionPhase::Walk);
                    if (BodyLies* real = reg.try_get<BodyLies>(e.victim)) {
                        *real = BodyLies{lies.facingX, lies.facingY, false};
                    }
                }
                break;
            case ExecutionPhase::Strike: {
                const ExecutionKey k = execAt(move.killer, t);
                const ExecutionKey v = execAt(move.victim, t);
                execPlace(e.bodyX, e.bodyY, e.headX, e.headY, k.ahead * scale, k.right * scale, at.x, at.y);
                execTurned(e.headX, e.headY, k.turn, posture.facingX, posture.facingY);
                execPlace(e.bodyX, e.bodyY, e.headX, e.headY, v.ahead * scale, v.right * scale, body.x, body.y);
                execTurned(e.headX, e.headY, v.turn, lies.facingX, lies.facingY);
                while (static_cast<size_t>(e.beat) < move.beats.size() && move.beats[static_cast<size_t>(e.beat)].at <= t) {
                    strike(killer, e, move.beats[static_cast<size_t>(e.beat)]);
                    ++e.beat;
                }
                if (t >= move.seconds) {
                    tell("done", killer, e.victim, body.x, body.y, 0.0f);
                    end(killer);
                }
                break;
            }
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
            if (execShare(seed_, killer, victim, 0xE8ECULL) >= chance || !can(killer, victim, why) || !idle_(killer, rules_.aiSafeM)) {
                continue;
            }
            const bool slow = execShare(seed_, killer, victim, 0x510ULL) < (revenge ? rules_.aiRevengeSlow : rules_.aiSlow);
            if (begin(killer, victim, slow, why)) {
                break;
            }
        }
    }
}

bool Executions::view(Entity killer, ExecutionView& out) const {
    const Executioner* e = of(killer);
    const entt::registry& reg = things_.registry();
    if (e == nullptr || e->phase == ExecutionPhase::Walk || !reg.valid(e->victim) || !reg.all_of<Position, Posture>(e->victim) || e->move < 0 ||
        static_cast<size_t>(e->move) >= rules_.moves.size()) {
        return false;
    }
    const Position& at = reg.get<Position>(killer);
    const Posture& posture = reg.get<Posture>(killer);
    const Position& body = reg.get<Position>(e->victim);
    const Posture& lies = reg.get<Posture>(e->victim);
    out.motion = e->phase == ExecutionPhase::Strike ? rules_.moves[static_cast<size_t>(e->move)].motion
                 : (e->phase == ExecutionPhase::Drag ? rules_.drag : rules_.grab)[e->feet ? 1 : 0];
    out.seconds = static_cast<float>(e->steps) * kExecStep;
    out.killerX = at.x;
    out.killerY = at.y;
    out.killerFaceX = posture.facingX;
    out.killerFaceY = posture.facingY;
    out.victimX = body.x;
    out.victimY = body.y;
    out.victimFaceX = lies.facingX;
    out.victimFaceY = lies.facingY;
    return true;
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
        h.add(e.bodyX);
        h.add(e.bodyY);
    }
}

}  // namespace colony
