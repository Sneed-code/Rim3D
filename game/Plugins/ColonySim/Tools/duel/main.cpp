// Plays melee moves through the real sim and writes, step by step, where both bodies are and which clip each one plays
// (docs/design/melee-film.md). tools/melee/film.py draws it the way the game does, tools/melee/review.py measures it.
//
//   duel --weapon Melee_Gladius --gap 1.6 --play "L L L wait30 H" --out light.json
//
// Presses: L light, H heavy, T thrust, RL running light, RH running heavy, J jump, JH jump heavy, B block (held 20
// steps), rollF rollB rollL rollR, P parry (Pn: once the other one's blow is n steps from landing), walkF walkB (20 steps), waitN. Each is sent as soon as the last blow has landed (the
// way a player chains), waitN counts steps with nothing pressed first. --foe-play the same for the other one.
// Martial arts (docs/design/martial-arts.md): DASH, LEAP, WHIRL, STEEL, FLURRY, GUARD, each with @x,y for where it is aimed, metres
// from where the first one began (x the way they face, y to their right); walk@x,y sets off for there under what comes
// next. --crowd "x,y,weapon;..." puts more enemies in, --wall x,stuff a wall across the way, --loose "x,y,Thing;..." goods that lie about. --hitstop 0 turns the short stop of heavy blows off.
#include "ColonySim/Abilities.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

namespace {

struct Player {
    Entity pawn = kNoEntity;
    std::vector<std::string> presses;
    size_t next = 0;
    int wait = 0;
    int hold = 0;       // steps a held press (block, walk) still goes on
    std::string held;
    float x0 = 0.0f, y0 = 0.0f;   // where it all began
    bool walks = false;           // on its way to walkX, walkY, whatever else it does
    float walkX = 0.0f, walkY = 0.0f;
};

// "NAME@x,y": the point, from where it all began.
bool aimOf(const std::string& w, const Player& p, float& x, float& y) {
    const size_t at = w.find('@');
    if (at == std::string::npos) {
        return false;
    }
    const size_t comma = w.find(',', at);
    x = p.x0 + std::strtof(w.c_str() + at + 1, nullptr);
    y = p.y0 + (comma == std::string::npos ? 0.0f : std::strtof(w.c_str() + comma + 1, nullptr));
    return true;
}

const char* martialOf(const std::string& w) {
    const std::string name = w.substr(0, w.find('@'));
    return name == "DASH" ? "Dash" : name == "LEAP" ? "HeroicLeap" : name == "WHIRL" ? "Whirlwind" : name == "STEEL" ? "SteelWindStrike" : name == "FLURRY" ? "Flurry" : name == "GUARD" ? "Guard" : nullptr;
}

std::vector<std::string> words(const std::string& text) {
    std::istringstream in(text);
    std::vector<std::string> out;
    for (std::string w; in >> w;) {
        out.push_back(w);
    }
    return out;
}

Entity spawn(Sim& sim, float x, float y, const std::string& weapon, bool shield) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != "none") {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    if (shield) {
        const Entity item = sim.apparel().make(sim.defs().idOf("Things", "Apparel_ShieldMedium"), sim.defs().idOf("Things", "Steel"), -1, cellOf(pos));
        std::string why;
        if (!sim.apparel().putOn(pawn, item, why)) {
            std::fprintf(stderr, "no shield: %s\n", why.c_str());
        }
    }
    return pawn;
}

void act(Sim& sim, Player& p, Entity foe) {
    entt::registry& reg = sim.things().registry();
    const Posture& way = reg.get<Posture>(p.pawn);
    const Position& at = reg.get<Position>(p.pawn);
    if (p.walks) {
        const float dx = p.walkX - at.x;
        const float dy = p.walkY - at.y;
        const float far = std::sqrt(dx * dx + dy * dy);
        const float step = std::min(far, 2.2f / 30.0f);
        p.walks = far > 0.05f;
        if (p.walks && !sim.martial().carries(p.pawn)) {
            sim.submit(DirectMoveCommand{p.pawn, at.x + dx / far * step, at.y + dy / far * step});
        }
    }
    if (p.hold > 0) {
        --p.hold;
        if (p.held == "B") {
            sim.melee().block(p.pawn);
        } else {
            const float step = (p.held == "walkB" ? -1.4f : 1.4f) / 30.0f;
            sim.submit(DirectMoveCommand{p.pawn, at.x + way.facingX * step, at.y + way.facingY * step});
        }
        return;
    }
    if (p.wait > 0) {
        --p.wait;
        return;
    }
    if (p.next >= p.presses.size()) {
        return;
    }
    const std::string& w = p.presses[p.next];
    if (w.rfind("wait", 0) == 0) {
        p.wait = std::atoi(w.c_str() + 4);
        ++p.next;
        return;
    }
    if (w.rfind("walk@", 0) == 0) {
        p.walks = aimOf(w, p, p.walkX, p.walkY);
        ++p.next;
        return;
    }
    if (const char* move = martialOf(w)) {
        if (sim.martial().moveOf(p.pawn) != nullptr || !sim.melee().ready(p.pawn)) {
            return;  // one after the other
        }
        AbilityCommand c;
        c.action = AbilityAction::Cast;
        c.pawn = p.pawn;
        c.key = move;
        c.aimX = at.x + way.facingX * 6.0f;
        c.aimY = at.y + way.facingY * 6.0f;
        (void)aimOf(w, p, c.aimX, c.aimY);
        c.aimZ = sim.map().heightAt(c.aimX, c.aimY) + 1.0f;
        sim.submit(c);
        p.wait = 2;
        ++p.next;
        return;
    }
    if (w == "B" || w.rfind("walk", 0) == 0) {
        p.held = w;
        p.hold = 20;
        ++p.next;
        return;
    }
    std::string why;
    if (w.rfind("roll", 0) == 0) {
        const char d = w.back();
        const float f = d == 'F' ? 1.0f : d == 'B' ? -1.0f : 0.0f;
        const float r = d == 'R' ? 1.0f : d == 'L' ? -1.0f : 0.0f;
        // Right of the facing (x east, y south): (-y, x).
        if (sim.combat().dodgeRoll(p.pawn, way.facingX * f - way.facingY * r, way.facingY * f + way.facingX * r, &why)) {
            ++p.next;
        }
        return;
    }
    if (w[0] == 'P') {
        const Melee* blow = reg.valid(foe) ? reg.try_get<Melee>(foe) : nullptr;
        const int lead = std::atoi(w.c_str() + 1);
        if (lead > 0 && (blow == nullptr || blow->phase != MeleePhase::Windup || blow->stepsLeft > lead)) {
            return;
        }
        if (sim.melee().parry(p.pawn, &why)) {
            ++p.next;
        }
        return;
    }
    const Melee* now = reg.try_get<Melee>(p.pawn);
    if (now != nullptr && (now->phase == MeleePhase::Windup || now->buffered != SoulsAttack::None)) {
        return;  // chained as the blow lands, not mashed
    }
    SoulsPress press;
    press.heavy = w.find('H') != std::string::npos;
    press.running = w[0] == 'R';
    press.jumping = w[0] == 'J';
    press.thrust = w == "T";
    if (press.running) {
        // Pressed at a sprint, as in the game: the blow takes the run's speed over.
        Mover& run = reg.get_or_emplace<Mover>(p.pawn);
        const Posture& ahead = reg.get<Posture>(p.pawn);
        constexpr float kDuelRun = 5.5f / static_cast<float>(kStepsPerRealSecondAt1x);
        run.vx = ahead.facingX * kDuelRun;
        run.vy = ahead.facingY * kDuelRun;
    }
    if (sim.melee().soulsAttack(p.pawn, foe, reg.all_of<PlayerControl>(p.pawn), press, &why)) {
        ++p.next;
    }
}

void write(std::FILE* out, Sim& sim, Entity pawn) {
    const entt::registry& reg = sim.things().registry();
    const Position& at = reg.get<Position>(pawn);
    const Posture& way = reg.get<Posture>(pawn);
    const BodyMotion* bm = reg.try_get<BodyMotion>(pawn);
    const Melee* m = reg.try_get<Melee>(pawn);
    const MotionClip* clip = bm != nullptr ? sim.combat().motion().clip(bm->clip) : nullptr;
    // How high the feet are (a leap) or the middle of a thrown body is, and how far round a whirl has it.
    const float ground = sim.map().heightAt(at.x, at.y);
    const Traverse* over = reg.try_get<Traverse>(pawn);
    const Thrown* thrown = reg.try_get<Thrown>(pawn);
    const MartialMove* art = sim.martial().moveOf(pawn);
    const bool whirls = art != nullptr && art->ability == "Whirlwind" && art->phase == MartialPhase::Go;
    const double high = static_cast<double>(over != nullptr ? over->zNow - ground : thrown != nullptr ? std::max(0.0f, thrown->z - ground - 0.95f) : 0.0f);  // the feet
    char round[32] = "null";
    if (whirls) {
        std::snprintf(round, sizeof round, "%.4f", static_cast<double>(std::atan2(art->dy, art->dx) + art->angle));
    }
    char more[200];
    float kicks = 0.0f;  // how far the last kick of a flurry is on its way to the head
    std::vector<MartialView> arts;
    if (art != nullptr) {
        sim.martial().write(arts);
    }
    for (const MartialView& v : arts) {
        kicks = v.pawn == pawn ? v.kicks : kicks;
    }
    const ParryView parry = sim.melee().parryView(pawn);
    std::snprintf(more, sizeof more, "%.4f,%s,%d,%d,%d,%d,%.3f,%d,%d,%.1f,%.3f,%d", high, round, thrown != nullptr ? thrown->steps + 1 : 0, parry.in, parry.since, parry.part ? 1 : 0,
                  static_cast<double>(art != nullptr ? art->kick : 0.0f), sim.combat().handsFree(pawn) ? 1 : 0, art != nullptr ? 1 + static_cast<int>(art->phase) : 0,
                  static_cast<double>(art != nullptr ? art->left : 0.0f), static_cast<double>(kicks), sim.things().struckStill(pawn) ? 1 : 0);  // the last: stood still for a blow (docs/design/hitstop.md)
    std::fprintf(out, "[%.4f,%.4f,%.4f,%.4f,\"%s\",%.4f,%.4f,%d,%d,%d,%d,%d,%s]", static_cast<double>(at.x), static_cast<double>(at.y),
                 static_cast<double>(way.facingX), static_cast<double>(way.facingY), clip != nullptr ? clip->name.c_str() : (bm != nullptr ? "push" : ""),
                 bm != nullptr ? static_cast<double>(bm->time) : 0.0, bm != nullptr ? static_cast<double>(bm->rate) : 0.0,
                 bm != nullptr && bm->upper ? 1 : 0, bm != nullptr && bm->freeFeet ? 1 : 0, m != nullptr ? static_cast<int>(m->phase) : 0,
                 m != nullptr ? static_cast<int>(m->kind) : 255, reg.all_of<Blocking>(pawn) ? 1 : 0, more);
}

}  // namespace

int main(int argc, char** argv) {
    std::string weapon = "Melee_Gladius";
    std::string foeWeapon = "Melee_Gladius";
    std::string play = "L L L";
    std::string foePlay;
    std::string path = "duel.json";
    std::string data = COLONY_DATA_DIR;
    float gap = 1.6f;
    int steps = 0;
    uint64_t seed = 1;
    bool shield = false;
    bool foeShield = false;
    bool noFoe = false;
    std::vector<std::pair<std::string, double>> parryRules;  // --parry name=value, as the tuning menu does
    bool frail = false;
    float hitStop = 1.0f;
    bool still = false;
    std::string crowd;
    std::string wall;
    std::string loose;
    std::string shots;  // step,x,y,bullet;... each at the hero's chest from there
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--shield") {
            shield = true;
        } else if (a == "--foe-shield") {
            foeShield = true;
        } else if (a == "--no-foe") {
            noFoe = true;
        } else if (a == "--still") {
            still = true;  // the crowd stands its ground and strikes nobody
        } else if (a == "--no-heal") {
            frail = true;
        } else {
            ++i;
            if (a == "--weapon") {
                weapon = v;
            } else if (a == "--foe-weapon") {
                foeWeapon = v;
            } else if (a == "--play") {
                play = v;
            } else if (a == "--foe-play") {
                foePlay = v;
            } else if (a == "--out") {
                path = v;
            } else if (a == "--crowd") {
                crowd = v;
            } else if (a == "--wall") {
                wall = v;
            } else if (a == "--loose") {
                loose = v;
            } else if (a == "--shots") {
                shots = v;
            } else if (a == "--data") {
                data = v;
            } else if (a == "--gap") {
                gap = std::strtof(v, nullptr);
            } else if (a == "--parry") {
                const std::string rule = v;
                const size_t eq = rule.find('=');
                parryRules.emplace_back(rule.substr(0, eq), eq == std::string::npos ? 1.0 : std::atof(rule.c_str() + eq + 1));
            } else if (a == "--steps") {
                steps = std::atoi(v);
            } else if (a == "--hitstop") {
                hitStop = static_cast<float>(std::atof(v));  // times its usual length, 0 none
            } else if (a == "--seed") {
                seed = std::strtoull(v, nullptr, 10);
            } else {
                std::fprintf(stderr, "what is %s?\n", a.c_str());
                return 2;
            }
        }
    }
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(data, *defs, errors);
    if (!errors.empty()) {
        std::fprintf(stderr, "%s\n", errors.front().c_str());
        return 1;
    }
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    Sim sim(settings, defs);
    entt::registry& reg = sim.things().registry();
    sim.combat().setHitStop(hitStop);
    for (const auto& [name, value] : parryRules) {
        if (!sim.melee().setParryRule(name, value)) {
            std::fprintf(stderr, "no parry number %s\n", name.c_str());
            return 2;
        }
    }
    Player hero;
    Player foe;
    hero.pawn = spawn(sim, 30.5f, 30.5f, weapon, shield);
    reg.emplace<Colonist>(hero.pawn);
    sim.jobs().addWorker(hero.pawn);
    sim.submit(ControlPawnCommand{hero.pawn});
    foe.pawn = spawn(sim, noFoe ? 50.5f : 30.5f + gap, 30.5f, foeWeapon, foeShield);
    hero.x0 = 30.5f;
    hero.y0 = 30.5f;
    foe.x0 = 30.5f;
    foe.y0 = 30.5f;
    // The rest of them, who stand there till something hits them.
    std::vector<Entity> all{hero.pawn, foe.pawn};
    std::vector<std::string> weapons{weapon, foeWeapon};
    std::istringstream each(crowd);
    for (std::string one; std::getline(each, one, ';');) {
        std::istringstream in(one);
        std::string x, y, w;
        std::getline(in, x, ',');
        std::getline(in, y, ',');
        std::getline(in, w, ',');
        weapons.push_back(w.empty() ? "none" : w);
        all.push_back(spawn(sim, 30.5f + std::strtof(x.c_str(), nullptr), 30.5f + std::strtof(y.c_str(), nullptr), weapons.back(), false));
        sim.submit(SetFactionCommand{all.back(), 3});
    }
    std::vector<Entity> goods;
    std::istringstream lies(loose);
    for (std::string one; std::getline(lies, one, ';');) {
        std::istringstream in(one);
        std::string x, y, what;
        std::getline(in, x, ',');
        std::getline(in, y, ',');
        std::getline(in, what, ',');
        goods.push_back(sim.things().spawn(what, CellPos{static_cast<int>(30.5f + std::strtof(x.c_str(), nullptr)), static_cast<int>(30.5f + std::strtof(y.c_str(), nullptr)), 0}, 1));
    }
    std::string lay;  // where each of them is, by step
    std::vector<Entity> walls;
    if (!wall.empty()) {
        const size_t comma = wall.find(',');
        const int x = static_cast<int>(30.5f + std::strtof(wall.c_str(), nullptr));
        for (int y = 27; y <= 33; ++y) {
            walls.push_back(sim.things().spawn("Wall", CellPos{x, y, 0}));
            reg.emplace_or_replace<BuiltOf>(walls.back(), BuiltOf{defs->idOf("Things", comma == std::string::npos ? "WoodLog" : wall.substr(comma + 1))});
            const int hp = sim.construction().maxHitPoints(defs->idOf("Things", "Wall"), reg.get<BuiltOf>(walls.back()).stuff);
            reg.emplace_or_replace<HitPoints>(walls.back(), HitPoints{hp, hp});
            sim.submit(SetFactionCommand{walls.back(), 3});
        }
    }
    bool arts = false;
    for (const std::string& w : words(play + " " + foePlay)) {
        arts = arts || martialOf(w) != nullptr;
    }
    if (!crowd.empty() || !wall.empty() || arts) {
        sim.submit(SetFactionCommand{foe.pawn, 3});
        for (const char* art : {"Dash", "HeroicLeap", "Whirlwind", "SteelWindStrike", "Flurry", "Guard"}) {
            AbilityCommand c;
            c.action = AbilityAction::Grant;
            c.pawn = hero.pawn;
            c.key = art;
            sim.submit(c);
            c.pawn = foe.pawn;
            sim.submit(c);
        }
    }
    const auto turn = [&](Entity e, float x) {
        Posture& p = reg.get<Posture>(e);
        p.facingX = x;
        p.facingY = 0.0f;
    };
    turn(hero.pawn, 1.0f);
    turn(foe.pawn, -1.0f);
    sim.step();
    turn(hero.pawn, 1.0f);
    turn(foe.pawn, -1.0f);
    for (size_t i = 2; i < all.size(); ++i) {
        Posture& p = reg.get<Posture>(all[i]);
        const Position& at = reg.get<Position>(all[i]);
        const float dx = 30.5f - at.x;
        const float dy = 30.5f - at.y;
        const float far = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
        p.facingX = dx / far;
        p.facingY = dy / far;
    }
    hero.presses = words(play);
    foe.presses = words(foePlay);
    std::FILE* out = std::fopen(path.c_str(), "w");
    if (out == nullptr) {
        return 1;
    }
    std::fprintf(out, "{\"weapons\":[");
    for (size_t i = 0; i < weapons.size(); ++i) {
        std::fprintf(out, "%s\"%s\"", i > 0 ? "," : "", weapons[i].c_str());
    }
    std::fprintf(out, "],\"shields\":[%d,%d],\"play\":\"%s\",\"foe\":%d,\"steps\":[\n", shield ? 1 : 0,
                 foeShield ? 1 : 0, play.c_str(), noFoe ? 0 : 1);
    int idle = 0;
    std::vector<Position> spots;
    std::string marks;  // what the moves did, by step
    int standing = static_cast<int>(walls.size());
    for (int s = 0; s < (steps > 0 ? steps : 900); ++s) {
        act(sim, hero, noFoe ? kNoEntity : foe.pawn);
        act(sim, foe, hero.pawn);
        std::istringstream volley(shots);
        for (std::string one; std::getline(volley, one, ';');) {
            std::istringstream in(one);
            std::string when, x, y, what;
            std::getline(in, when, ',');
            std::getline(in, x, ',');
            std::getline(in, y, ',');
            std::getline(in, what, ',');
            if (std::atoi(when.c_str()) != s) {
                continue;
            }
            Projectile p;
            p.def = defs->idOf("Projectiles", what);
            p.x = 30.5f + std::strtof(x.c_str(), nullptr);
            p.y = 30.5f + std::strtof(y.c_str(), nullptr);
            const Position& to = reg.get<Position>(hero.pawn);
            p.z = sim.map().heightAt(to.x, to.y) + 1.3f;
            const float dx = to.x - p.x;
            const float dy = to.y - p.y;
            const float far = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
            p.vx = dx / far * 5.0f;
            p.vy = dy / far * 5.0f;
            p.startCell = CellPos{static_cast<int>(p.x), static_cast<int>(p.y), 0};
            p.seed = 5;
            reg.emplace<Projectile>(reg.create(), p);
        }
        if (still) {
            sim.melee().holdAttacks(foe.pawn, 10);  // whoever walks off only walks
        }
        for (size_t i = 2; still && i < all.size(); ++i) {
            // Moved by nothing but what hits them.
            Position& p = reg.get<Position>(all[i]);
            if (reg.any_of<BodyMotion, Thrown, KnockedDown>(all[i]) || spots.size() <= i) {
                spots.resize(std::max(spots.size(), i + 1), p);
                spots[i] = p;
            } else {
                p.x = spots[i].x;
                p.y = spots[i].y;
            }
            sim.melee().holdAttacks(all[i], 10);
        }
        sim.step();
        if (!frail) {
            for (const Entity e : all) {
                reg.replace<Health>(e, Health{});
                sim.health().refresh(e);
            }
        }
        std::fprintf(out, "%s[", s > 0 ? ",\n" : "");
        for (size_t i = 0; i < all.size(); ++i) {
            std::fprintf(out, "%s", i > 0 ? "," : "");
            write(out, sim, all[i]);
        }
        std::fprintf(out, "]");
        lay += s > 0 ? ",\n[" : "[";
        for (size_t i = 0; i < goods.size(); ++i) {
            char text[200];
            const FlungBody* b = reg.valid(goods[i]) ? sim.flung().find(goods[i]) : nullptr;
            const Position* p = reg.valid(goods[i]) ? reg.try_get<Position>(goods[i]) : nullptr;
            if (b != nullptr) {
                std::snprintf(text, sizeof(text), "%s[%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f]", i > 0 ? "," : "", static_cast<double>(b->x), static_cast<double>(b->y),
                              static_cast<double>(b->z - sim.map().heightAt(30.5f, 30.5f, 0)), static_cast<double>(b->qw), static_cast<double>(b->qx), static_cast<double>(b->qy), static_cast<double>(b->qz));
            } else {
                std::snprintf(text, sizeof(text), "%s[%.3f,%.3f,0]", i > 0 ? "," : "", p != nullptr ? static_cast<double>(p->x) : 0.0, p != nullptr ? static_cast<double>(p->y) : 0.0);
            }
            lay += text;
        }
        lay += "]";
        const bool busy = hero.next < hero.presses.size() || foe.next < foe.presses.size() || hero.hold > 0 || foe.hold > 0 || !sim.melee().ready(hero.pawn) ||
                          !sim.melee().ready(foe.pawn) || reg.all_of<BodyMotion>(hero.pawn) || reg.all_of<BodyMotion>(foe.pawn) ||
                          hero.walks || sim.martial().moveOf(hero.pawn) != nullptr;
        for (const Event& e : sim.events()) {
            if (e.type == EventType::Martial) {
                marks += (marks.empty() ? "[" : ",[") + std::to_string(s) + ",\"" + e.message + "\"," + std::to_string(e.x) + "," + std::to_string(e.y) + "," + std::to_string(e.z - sim.map().heightAt(30.5f, 30.5f, 0)) + "]";
            }
        }
        if (!walls.empty() && standing > 0) {
            int left = 0;
            for (const Entity e : walls) {
                left += reg.valid(e) ? 1 : 0;
            }
            if (left < standing) {
                std::string gone;
                for (size_t i = 0; i < walls.size(); ++i) {
                    gone += reg.valid(walls[i]) ? "" : (gone.empty() ? "" : ",") + std::to_string(i);
                }
                marks += (marks.empty() ? "[" : ",[") + std::to_string(s) + ",\"gone\",[" + gone + "],0]";
                standing = left;
            }
        }
        idle = busy ? 0 : idle + 1;
        if (steps == 0 && idle > 20) {
            break;
        }
    }
    std::fprintf(out, "\n],\"goods\":[%s],\"wall\":\"%s\",\"marks\":[%s]}\n", lay.c_str(), wall.c_str(), marks.c_str());
    std::fclose(out);
    return 0;
}
