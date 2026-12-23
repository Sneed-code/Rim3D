// The arena's bouts (docs/design/arena.md).
#include "ColonySim/Arena.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr size_t kArenaLines = 4;
constexpr int kArenaStepsPerSecond = 30;
constexpr int kArenaReplan = 15;  // steps between two looks at where the other one is

std::string arenaUpper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

}  // namespace

const char* arenaPhaseName(ArenaPhase phase) {
    switch (phase) {
        case ArenaPhase::Rest: return "Rest";
        case ArenaPhase::Walk: return "Walk";
        case ArenaPhase::Round: return "Round";
        case ArenaPhase::Break: return "Break";
        case ArenaPhase::Result: return "Result";
    }
    return "?";
}

ArenaRules ArenaRules::read(const DefDatabase& defs) {
    ArenaRules r;
    const Def* rules = defs.find("Rules", "ArenaRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    const auto whole = [&](const char* key, int& out, int least) { out = std::max(least, static_cast<int>(rules->integer(key, out))); };
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(rules->number(key, out)); };
    whole("rounds", r.rounds, 1);
    whole("roundSteps", r.roundSteps, 30);
    whole("breakSteps", r.breakSteps, 1);
    whole("restSteps", r.restSteps, 1);
    whole("walkSteps", r.walkSteps, 30);
    whole("resultSteps", r.resultSteps, 1);
    whole("hitPoints", r.hitPoints, 0);
    whole("heavyPoints", r.heavyPoints, 0);
    num("heavyDamage", r.heavyDamage);
    num("stopLife", r.stopLife);
    num("stopBlood", r.stopBlood);
    num("houseShare", r.houseShare);
    for (size_t i = 0; i < rules->count("fighters"); ++i) {
        const std::string at = "fighters." + std::to_string(i);
        r.fighters.push_back(Kind{rules->text((at + ".kind").c_str()), rules->text((at + ".from").c_str()), rules->text((at + ".called").c_str())});
    }
    r.present = r.fighters.size() >= 2;
    return r;
}

ArenaSystem::ArenaSystem(Things& things, const Map& map, TradeSystem& trade, FighterSystem& fighters, HealthSystem& health, MeleeSystem& melee,
                         const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), trade_(trade), fighters_(fighters), health_(health), melee_(melee), defs_(defs), time_(time), rules_(ArenaRules::read(defs)) {}

bool ArenaSystem::usable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return pawn != kNoEntity && reg.valid(pawn) && things_.spawned(pawn) && reg.all_of<Fighter, Health, Position, Visitor>(pawn) && !reg.get<Health>(pawn).dead;
}

float ArenaSystem::life(Entity pawn) const {
    if (!usable(pawn)) {
        return 0.0f;
    }
    const Health& h = things_.registry().get<Health>(pawn);
    const std::vector<std::string> names = health_.zoneNames(pawn);
    float worst = 1.0f;
    for (size_t i = 0; i < names.size() && i < h.zones.size(); ++i) {
        if (names[i] == "Head" || names[i] == "Torso") {
            worst = std::min(worst, h.zones[i]);
        }
    }
    return h.downed ? 0.0f : std::clamp(worst, 0.0f, 1.0f);
}

float ArenaSystem::strength(const ArenaFighter& f) const {
    const float record = (static_cast<float>(f.won) + 2.0f) / (static_cast<float>(f.won + f.lost) + 4.0f);
    const float now = life(f.pawn);
    const Colonist* person = usable(f.pawn) ? things_.registry().try_get<Colonist>(f.pawn) : nullptr;
    const SkillRecord* skill = person != nullptr ? person->skill("Melee") : nullptr;
    const float hands = 0.6f + 0.05f * static_cast<float>(skill != nullptr ? skill->level : 5);
    return std::max(0.01f, record * hands * now * std::sqrt(now));
}

bool ArenaSystem::bout(Entity a, Entity b) const {
    if (state_.visit == 0 || state_.phase == ArenaPhase::Rest || state_.stable.size() < 2 || a == b) {
        return false;
    }
    const Entity red = corner(0).pawn;
    const Entity blue = corner(1).pawn;
    return (a == red || a == blue) && (b == red || b == blue);
}

std::string ArenaSystem::shout(const ArenaFighter& f) const {
    const entt::registry& reg = things_.registry();
    const Colonist* person = f.pawn != kNoEntity && reg.valid(f.pawn) ? reg.try_get<Colonist>(f.pawn) : nullptr;
    return person == nullptr ? std::string("NOBODY") : arenaUpper(person->lastName.empty() ? person->firstName : person->lastName);
}

void ArenaSystem::say(std::string line) {
    state_.lines.push_back(std::move(line));
    if (state_.lines.size() > kArenaLines) {
        state_.lines.erase(state_.lines.begin());
    }
}

void ArenaSystem::send(Entity pawn, CellPos goal) {
    if (!usable(pawn) || health_.incapacitated(pawn)) {
        return;
    }
    Fighter& f = things_.registry().get<Fighter>(pawn);
    if (f.hasGoal && f.goal.x == goal.x && f.goal.y == goal.y && f.goal.level == goal.level) {
        return;
    }
    f.mode = FightMode::Flee;  // it never looks for enemies of its own: the bout says whom it hits
    f.hasGoal = true;
    f.goal = goal;
    fighters_.replan(pawn);
}

void ArenaSystem::enter(ArenaPhase phase) {
    state_.phase = phase;
    state_.phaseAt = time_.steps;
}

// Everyone meets everyone in turn: bout n is the n-th pair of a round robin.
void ArenaSystem::pairUp() {
    const int n = static_cast<int>(state_.stable.size());
    int left = state_.bout % (n * (n - 1) / 2);
    for (int gap = 1; gap < n; ++gap) {
        for (int i = 0; i + gap < n; ++i) {
            if (left-- == 0) {
                const bool swap = state_.bout / n % 2 == 1;
                state_.red = swap ? i + gap : i;
                state_.blue = swap ? i : i + gap;
                return;
            }
        }
    }
}

bool ArenaSystem::open() {
    if (!rules_.present || !spots_.present() || !error_.empty()) {
        return false;
    }
    std::vector<std::string> kinds;
    std::vector<CellPos> cells;
    for (size_t i = 0; i < rules_.fighters.size() && i < spots_.waiting.size(); ++i) {
        kinds.push_back(rules_.fighters[i].kind);
        cells.push_back(spots_.waiting[i]);
    }
    std::vector<Entity> made;
    if (!trade_.startArena(spots_.centre, kinds, cells, state_.visit, made, error_)) {
        error_ = error_.empty() ? "shut" : error_;
        return false;
    }
    for (size_t i = 0; i < made.size(); ++i) {
        ArenaFighter f;
        f.pawn = made[i];
        f.kind = static_cast<int>(i);
        state_.stable.push_back(f);
    }
    pairUp();
    enter(ArenaPhase::Rest);
    say("BETS OPEN ON " + shout(corner(0)) + " / " + shout(corner(1)));
    return true;
}

void ArenaSystem::finish(int winner, const char* how) {
    state_.winner = winner;
    state_.how = how;
    if (winner == 0 || winner == 1) {
        ArenaFighter& up = state_.stable[static_cast<size_t>(winner == 0 ? state_.red : state_.blue)];
        ArenaFighter& down = state_.stable[static_cast<size_t>(winner == 0 ? state_.blue : state_.red)];
        ++up.won;
        ++down.lost;
        say(shout(up) + " WINS, " + how);
    } else {
        say(std::string("NO WINNER, ") + how);
    }
    enter(ArenaPhase::Result);
}

void ArenaSystem::step(const std::vector<Event>& events, size_t firstEvent) {
    if (state_.visit == 0) {
        if (!open()) {
            return;
        }
    }
    const Visit* visit = trade_.find(state_.visit);
    if (visit == nullptr || visit->phase != VisitPhase::Staying) {
        return;  // the city is at war with the colony, or they are all gone: the pit stays empty
    }
    const int64_t now = time_.steps;
    const int64_t in = now - state_.phaseAt;
    const Entity pawns[2] = {corner(0).pawn, corner(1).pawn};
    entt::registry& reg = things_.registry();

    if (state_.phase == ArenaPhase::Rest) {
        if (in == 0 || in % 60 == 0) {
            for (size_t i = 0; i < state_.stable.size(); ++i) {
                send(state_.stable[i].pawn, spots_.waiting[i % spots_.waiting.size()]);
            }
        }
        if (in < rules_.restSteps) {
            return;
        }
        for (ArenaFighter& f : state_.stable) {  // the ring doctor's work is done; whoever died has a stand-in from the same crew
            if (usable(f.pawn)) {
                health_.patchUp(f.pawn);
                continue;
            }
            std::string why;
            const Entity next = trade_.arenaStandIn(state_.visit, rules_.fighters[static_cast<size_t>(f.kind)].kind, spots_.waiting[static_cast<size_t>(f.kind) % spots_.waiting.size()], why);
            if (next == kNoEntity) {
                enter(ArenaPhase::Rest);
                return;
            }
            f = ArenaFighter{next, f.kind, 0, 0};
        }
        state_.points[0] = state_.points[1] = 0;
        state_.winner = -1;
        state_.how.clear();
        state_.round = 0;
        state_.lines.clear();
        say(shout(corner(0)) + " AND " + shout(corner(1)) + " WALK OUT");
        enter(ArenaPhase::Walk);
        return;
    }

    if (state_.phase == ArenaPhase::Result) {
        if (in < rules_.resultSteps) {
            return;
        }
        ++state_.bout;
        pairUp();
        enter(ArenaPhase::Rest);
        say("BETS OPEN ON " + shout(corner(0)) + " / " + shout(corner(1)));
        return;
    }

    // From the walk on both must still be there and on their feet.
    for (int k = 0; k < 2; ++k) {
        if (!usable(pawns[k]) || health_.incapacitated(pawns[k])) {
            finish(usable(pawns[1 - k]) && !health_.incapacitated(pawns[1 - k]) ? 1 - k : 2, "KNOCKDOWN");
            return;
        }
    }
    const Position& a = reg.get<Position>(pawns[0]);
    const Position& b = reg.get<Position>(pawns[1]);
    const CellPos marks[2] = {CellPos{spots_.centre.x - 1, spots_.centre.y, spots_.centre.level}, CellPos{spots_.centre.x + 1, spots_.centre.y, spots_.centre.level}};

    if (state_.phase == ArenaPhase::Walk || state_.phase == ArenaPhase::Break) {
        send(pawns[0], marks[0]);
        send(pawns[1], marks[1]);
        const auto there = [&](const Position& p, CellPos c) { return std::hypot(p.x - static_cast<float>(c.x) - 0.5f, p.y - static_cast<float>(c.y) - 0.5f) < 1.2f; };
        const bool ready = there(a, marks[0]) && there(b, marks[1]);
        if ((state_.phase == ArenaPhase::Break && in >= rules_.breakSteps) || (state_.phase == ArenaPhase::Walk && (ready || in >= rules_.walkSteps))) {
            ++state_.round;
            say("ROUND " + std::to_string(state_.round));
            enter(ArenaPhase::Round);
        }
        return;
    }

    // ---- A round: points for this step's blows, then each goes for the other ------------------------------------------------
    for (size_t i = firstEvent; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.type != EventType::MeleeHit) {
            continue;
        }
        for (int k = 0; k < 2; ++k) {
            if (e.thing != pawns[k] || e.target != pawns[1 - k]) {
                continue;
            }
            const std::string who = shout(corner(k));
            const std::string whom = shout(corner(1 - k));
            if (e.message == "hit") {
                const bool heavy = e.amount >= rules_.heavyDamage;
                state_.points[k] += heavy ? rules_.heavyPoints : rules_.hitPoints;
                if (heavy) {
                    say(who + " HURTS " + whom);
                } else if (state_.lines.empty() || state_.lines.back() != who + " LANDS ONE") {
                    say(who + " LANDS ONE");
                }
            } else if (e.message == "blocked" && (state_.lines.empty() || state_.lines.back() != whom + " HOLDS THE GUARD")) {
                say(whom + " HOLDS THE GUARD");
            }
        }
    }
    for (int k = 0; k < 2; ++k) {
        if (life(pawns[k]) <= rules_.stopLife || reg.get<Health>(pawns[k]).bloodLoss >= rules_.stopBlood) {
            finish(1 - k, "STOPPED");
            return;
        }
    }
    if (in >= rules_.roundSteps) {
        if (state_.round >= rules_.rounds) {
            finish(state_.points[0] == state_.points[1] ? 2 : state_.points[0] > state_.points[1] ? 0 : 1, "ON POINTS");
        } else {
            say("END OF ROUND " + std::to_string(state_.round));
            enter(ArenaPhase::Break);
        }
        return;
    }
    for (int k = 0; k < 2; ++k) {
        if (melee_.inReach(pawns[k], pawns[1 - k])) {
            if (Mover* mover = reg.try_get<Mover>(pawns[k])) {
                mover->path.clear();
                mover->next = 0;
            }
            // Nobody swings like a clock: the breath between two blows follows the step, the bout and who it is.
            const uint64_t roll = splitMix64((static_cast<uint64_t>(now / 12) << 8) ^ (static_cast<uint64_t>(state_.bout) << 40) ^ static_cast<uint64_t>(k));
            if (melee_.ready(pawns[k]) && roll % 5 < 2) {
                melee_.attack(pawns[k], pawns[1 - k], false);
            }
        } else if (in % kArenaReplan == 0) {
            send(pawns[k], cellOf(k == 0 ? b : a));
        }
    }
}

void ArenaSystem::view(ArenaView& out) const {
    out = ArenaView{};
    const Visit* visit = state_.visit != 0 ? trade_.find(state_.visit) : nullptr;
    if (visit == nullptr || visit->phase != VisitPhase::Staying || state_.stable.size() < 2) {
        return;
    }
    out.open = true;
    out.x = static_cast<float>(spots_.centre.x) + 0.5f;
    out.y = static_cast<float>(spots_.centre.y) + 0.5f;
    out.phase = static_cast<uint8_t>(state_.phase);
    out.bout = state_.bout + 1;
    out.round = state_.round;
    out.rounds = rules_.rounds;
    out.winner = state_.winner;
    out.how = state_.how;
    out.lines = state_.lines;
    const int lasts[] = {rules_.restSteps, rules_.walkSteps, rules_.roundSteps, rules_.breakSteps, rules_.resultSteps};
    const int64_t left = lasts[static_cast<size_t>(state_.phase)] - (time_.steps - state_.phaseAt);
    out.secondsLeft = static_cast<int>(std::max<int64_t>(0, (left + kArenaStepsPerSecond - 1) / kArenaStepsPerSecond));
    const float s[2] = {strength(corner(0)), strength(corner(1))};
    const entt::registry& reg = things_.registry();
    for (int k = 0; k < 2; ++k) {
        const ArenaFighter& f = corner(k);
        const ArenaRules::Kind& kind = rules_.fighters[static_cast<size_t>(f.kind)];
        ArenaFighterView& v = out.fighters[k];
        v.pawn = f.pawn;
        if (const Colonist* person = reg.valid(f.pawn) ? reg.try_get<Colonist>(f.pawn) : nullptr) {
            v.name = arenaUpper(person->firstName + (person->lastName.empty() ? "" : " " + person->lastName));
        }
        v.called = kind.called;
        v.from = kind.from;
        const Def* from = defs_.find("Factions", kind.from);
        v.fromLabel = arenaUpper(from != nullptr ? from->label() : kind.from);
        v.won = f.won;
        v.lost = f.lost;
        v.points = state_.points[k];
        v.life = life(f.pawn);
        v.blood = usable(f.pawn) ? reg.get<Health>(f.pawn).bloodLoss : 1.0f;
        v.odds = std::clamp((1.0f - rules_.houseShare) * (s[0] + s[1]) / s[k], 1.01f, 50.0f);
    }
    ArenaState after = state_;
    ++after.bout;
    const int n = static_cast<int>(state_.stable.size());
    int skip = after.bout % (n * (n - 1) / 2);
    for (int gap = 1; gap < n && skip >= 0; ++gap) {
        for (int i = 0; i + gap < n && skip >= 0; ++i) {
            if (skip-- == 0) {
                out.next = shout(state_.stable[static_cast<size_t>(i)]) + " / " + shout(state_.stable[static_cast<size_t>(i + gap)]);
            }
        }
    }
}

bool ArenaSystem::restore(ArenaState state, std::string& error) {
    const int n = static_cast<int>(state.stable.size());
    const bool good = state.visit == 0 || (n >= 2 && state.red >= 0 && state.red < n && state.blue >= 0 && state.blue < n && state.red != state.blue && state.bout >= 0 &&
                                           std::all_of(state.stable.begin(), state.stable.end(), [&](const ArenaFighter& f) {
                                               return f.kind >= 0 && f.kind < static_cast<int>(rules_.fighters.size());
                                           }));
    if (!good) {
        error = "the save has an arena bout that doesn't fit the data files";
        return false;
    }
    state_ = std::move(state);
    return true;
}

void ArenaSystem::hashState(StateHasher& h) const {
    if (state_.visit == 0) {
        return;  // a map without an arena hashes as before
    }
    h.add(state_.visit);
    h.add(state_.bout);
    h.add(state_.red);
    h.add(state_.blue);
    h.add(static_cast<int>(state_.phase));
    h.add(state_.phaseAt);
    h.add(state_.round);
    h.add(state_.points[0]);
    h.add(state_.points[1]);
    h.add(state_.winner);
    for (const ArenaFighter& f : state_.stable) {
        h.add(entt::to_integral(f.pawn));
        h.add(f.won);
        h.add(f.lost);
    }
}

}  // namespace colony
