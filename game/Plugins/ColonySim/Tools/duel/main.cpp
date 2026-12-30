// Plays melee moves through the real sim and writes, step by step, where both bodies are and which clip each one plays
// (docs/design/melee-film.md). tools/melee/film.py draws it the way the game does, tools/melee/review.py measures it.
//
//   duel --weapon Melee_Gladius --gap 1.6 --play "L L L wait30 H" --out light.json
//
// Presses: L light, H heavy, T thrust, RL running light, RH running heavy, J jump, JH jump heavy, B block (held 20
// steps), rollF rollB rollL rollR, P parry (Pn: once the other one's blow is n steps from landing), walkF walkB (20 steps), waitN. Each is sent as soon as the last blow has landed (the
// way a player chains), waitN counts steps with nothing pressed first. --foe-play the same for the other one.
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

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
};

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
    std::fprintf(out, "[%.4f,%.4f,%.4f,%.4f,\"%s\",%.4f,%.4f,%d,%d,%d,%d,%d,%d,%d,%d]", static_cast<double>(at.x), static_cast<double>(at.y),
                 static_cast<double>(way.facingX), static_cast<double>(way.facingY), clip != nullptr ? clip->name.c_str() : (bm != nullptr ? "push" : ""),
                 bm != nullptr ? static_cast<double>(bm->time) : 0.0, bm != nullptr ? static_cast<double>(bm->rate) : 0.0,
                 bm != nullptr && bm->upper ? 1 : 0, bm != nullptr && bm->freeFeet ? 1 : 0, m != nullptr ? static_cast<int>(m->phase) : 0,
                 m != nullptr ? static_cast<int>(m->kind) : 255, reg.all_of<Blocking>(pawn) ? 1 : 0, sim.melee().parryView(pawn).in, sim.melee().parryView(pawn).since, sim.melee().parryView(pawn).part ? 1 : 0);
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
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--shield") {
            shield = true;
        } else if (a == "--foe-shield") {
            foeShield = true;
        } else if (a == "--no-foe") {
            noFoe = true;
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
    hero.presses = words(play);
    foe.presses = words(foePlay);
    std::FILE* out = std::fopen(path.c_str(), "w");
    if (out == nullptr) {
        return 1;
    }
    std::fprintf(out, "{\"weapons\":[\"%s\",\"%s\"],\"shields\":[%d,%d],\"play\":\"%s\",\"foe\":%d,\"steps\":[\n", weapon.c_str(), foeWeapon.c_str(), shield ? 1 : 0,
                 foeShield ? 1 : 0, play.c_str(), noFoe ? 0 : 1);
    int idle = 0;
    for (int s = 0; s < (steps > 0 ? steps : 900); ++s) {
        act(sim, hero, noFoe ? kNoEntity : foe.pawn);
        act(sim, foe, hero.pawn);
        sim.step();
        if (!frail) {
            for (const Entity e : {hero.pawn, foe.pawn}) {
                reg.replace<Health>(e, Health{});
                sim.health().refresh(e);
            }
        }
        std::fprintf(out, "%s[", s > 0 ? ",\n" : "");
        write(out, sim, hero.pawn);
        std::fprintf(out, ",");
        write(out, sim, foe.pawn);
        std::fprintf(out, "]");
        const bool busy = hero.next < hero.presses.size() || foe.next < foe.presses.size() || hero.hold > 0 || foe.hold > 0 || !sim.melee().ready(hero.pawn) ||
                          !sim.melee().ready(foe.pawn) || reg.all_of<BodyMotion>(hero.pawn) || reg.all_of<BodyMotion>(foe.pawn);
        idle = busy ? 0 : idle + 1;
        if (steps == 0 && idle > 20) {
            break;
        }
    }
    std::fprintf(out, "\n]}\n");
    std::fclose(out);
    return 0;
}
