// Friendly factions that fight beside the colony (docs/design/allies.md).
#include "ColonySim/Allies.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
bool allyDead(const entt::registry& reg, Entity pawn) {
    const Health* h = reg.try_get<Health>(pawn);
    return h != nullptr && h->dead;
}

std::string allyPeople(int n) { return std::to_string(n) + (n == 1 ? " person" : " people"); }

}  // namespace

const char* allyPhaseName(AllyPhase phase) {
    switch (phase) {
        case AllyPhase::Coming: return "on their way";
        case AllyPhase::Fighting: return "fighting beside you";
        case AllyPhase::Gathering: return "picking up their wounded";
        case AllyPhase::Leaving: return "going home";
        case AllyPhase::Resting: return "coming back for their wounded";
    }
    return "?";
}

AllyRules AllyRules::read(const DefDatabase& defs) {
    AllyRules r;
    const Def* d = defs.find("Rules", "AllyRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out, float low, float high) {
        out = std::clamp(static_cast<float>(d->number(key, out)), low, high);
    };
    const auto whole = [&](const char* key, int& out, int low, int high) {
        out = std::clamp(static_cast<int>(d->integer(key, out)), low, high);
    };
    whole("thinkEverySeconds", r.thinkEverySeconds, 1, 600);
    num("goodwillCost", r.goodwillCost, 0.0f, 200.0f);
    num("askEveryHours", r.askEveryHours, 0.0f, 10000.0f);
    num("hireGoodwill", r.hireGoodwill, -100.0f, 100.0f);
    num("silverPerPoint", r.silverPerPoint, 0.0f, 1000.0f);
    num("silverBestShare", r.silverBestShare, 0.0f, 1.0f);
    for (size_t i = 0; i < 3; ++i) {
        r.sizeFactor[i] = std::clamp(static_cast<float>(d->numberAt("sizeFactor", i, r.sizeFactor[i])), 0.05f, 20.0f);
    }
    num("enemyShare", r.enemyShare, 0.0f, 10.0f);
    num("pointsMin", r.pointsMin, 1.0f, 100000.0f);
    num("pointsMax", r.pointsMax, r.pointsMin, 100000.0f);
    num("pointsPerFighter", r.pointsPerFighter, 1.0f, 10000.0f);
    num("arriveHours", r.arriveHours, 0.0f, 1000.0f);
    num("hoursPerTile", r.hoursPerTile, 0.0f, 100.0f);
    num("arriveHoursMax", r.arriveHoursMax, r.arriveHours, 1000.0f);
    num("volunteerChance", r.volunteerChance, 0.0f, 1.0f);
    num("volunteerMinPoints", r.volunteerMinPoints, 0.0f, 1.0e6f);
    num("volunteerShare", r.volunteerShare, 0.0f, 10.0f);
    num("quietSeconds", r.quietSeconds, 0.0f, 1.0e6f);
    num("gatherSeconds", r.gatherSeconds, 0.0f, 1.0e6f);
    num("liftReach", r.liftReach, 0.5f, 10.0f);
    num("returnHours", r.returnHours, 0.0f, 1000.0f);
    num("lossGoodwill", r.lossGoodwill, 0.0f, 200.0f);
    num("lossGoodwillHired", r.lossGoodwillHired, 0.0f, 200.0f);
    num("helpedGoodwill", r.helpedGoodwill, 0.0f, 200.0f);
    num("mournShare", r.mournShare, 0.0f, 1.0f);
    num("mournDays", r.mournDays, 0.0f, 1000.0f);
    whole("accidentsForgiven", r.accidentsForgiven, 0, 1000);
    whole("accidentGapSteps", r.accidentGapSteps, 0, 100000);
    num("hitGoodwill", r.hitGoodwill, 0.0f, 200.0f);
    num("killGoodwill", r.killGoodwill, 0.0f, 200.0f);
    whole("killsToLeave", r.killsToLeave, 1, 1000);
    whole("killsToTurn", r.killsToTurn, 1, 1000);
    return r;
}

AllySystem::AllySystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, CommanderSystem& commander,
                       TradeSystem& trade, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things), map_(map), health_(health), fighters_(fighters), raids_(raids), commander_(commander), trade_(trade), defs_(defs),
      time_(time), rng_(rng), rules_(AllyRules::read(defs)) {}

int64_t AllySystem::now() const { return time_.seconds; }

// "the gentle clan", "the Concord" (whose label has its "the" already).
std::string AllySystem::nameOf(const std::string& faction, bool capital) const {
    const Def* def = defs_.find("Factions", faction);
    std::string name = def != nullptr ? def->label() : faction;
    if (name.rfind("the ", 0) != 0) {
        name = "the " + name;
    }
    if (capital) {
        name[0] = 'T';
    }
    return name;
}

void AllySystem::say(const Contingent* c, const std::string& faction, std::string message) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::AllyNews;
    if (c != nullptr) {
        e.count = c->started;
        e.squad = c->squads.empty() ? 0 : c->squads.front();
        for (const Squad& s : raids_.state().squads) {
            if (std::binary_search(c->squads.begin(), c->squads.end(), s.id)) {
                e.cell = s.entry;
            }
        }
    }
    e.amount = trade_.hostile(faction) ? -1.0f : 0.0f;
    e.message = nameOf(faction, true) + " " + std::move(message);
    events_->push_back(std::move(e));
}

Contingent* AllySystem::bySquad(uint32_t squad) {
    for (Contingent& c : state_.contingents) {
        if (std::binary_search(c.squads.begin(), c.squads.end(), squad)) {
            return &c;
        }
    }
    return nullptr;
}

const AllyMemory* AllySystem::remembered(const std::string& faction) const {
    const std::vector<AllyMemory>& all = owner_ != nullptr ? owner_->state_.memory : state_.memory;
    const auto at = std::lower_bound(all.begin(), all.end(), faction, [](const AllyMemory& m, const std::string& f) { return m.faction < f; });
    return at != all.end() && at->faction == faction ? &*at : nullptr;
}

AllyMemory& AllySystem::memory(const std::string& faction) {
    std::vector<AllyMemory>& all = owner_ != nullptr ? owner_->state_.memory : state_.memory;
    auto at = std::lower_bound(all.begin(), all.end(), faction, [](const AllyMemory& m, const std::string& f) { return m.faction < f; });
    if (at == all.end() || at->faction != faction) {
        AllyMemory fresh;
        fresh.faction = faction;
        at = all.insert(at, std::move(fresh));
    }
    return *at;
}

void AllySystem::change(const std::string& faction, float goodwill, const char* why) {
    std::string error;
    trade_.adjustGoodwill(faction, goodwill, error, why);
}

bool AllySystem::fighting(const std::string& faction) const {
    return std::any_of(state_.contingents.begin(), state_.contingents.end(),
                       [&](const Contingent& c) { return c.faction == faction && c.phase != AllyPhase::Coming; });
}

bool AllySystem::colonysOwn(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return false;
    }
    const Thing* thing = reg.try_get<Thing>(pawn);
    return thing != nullptr && thing->category == ThingCategory::Pawn && fighters_.factionOf(pawn) == kPlayerFaction && !reg.all_of<Animal>(pawn) &&
           !isBerserk(reg.try_get<MentalBreaker>(pawn));
}

int AllySystem::enemies(float* points) const {
    if (points != nullptr) {
        *points = 0.0f;
    }
    if (peace_) {
        return 0;
    }
    const entt::registry& reg = things_.registry();
    int n = 0;
    for (const auto [pawn, side, pos, f] : reg.view<const Faction, const Position, const Fighter>().each()) {
        (void)pos;
        if (side.id == kWildFaction || fighters_.alliedWithPlayer(side.id) || f.mode == FightMode::Flee || reg.any_of<Animal, Visitor, Prisoner>(pawn) ||
            !things_.spawned(pawn) || health_.incapacitated(pawn)) {
            continue;
        }
        ++n;
        if (points != nullptr) {
            const Raider* raider = reg.try_get<Raider>(pawn);
            const Def* kind = raider != nullptr ? defs_.find("PawnKinds", raider->kind) : nullptr;
            *points += kind != nullptr ? static_cast<float>(kind->number("combatPower", rules_.pointsPerFighter)) : rules_.pointsPerFighter;
        }
    }
    return n;
}

void AllySystem::people(const Contingent& c, std::vector<Entity>& able, std::vector<Entity>& downed) const {
    const entt::registry& reg = things_.registry();
    able.clear();
    downed.clear();
    for (const auto [pawn, raider] : reg.view<const Raider>().each()) {
        if (!std::binary_search(c.squads.begin(), c.squads.end(), raider.squad) || !things_.spawned(pawn) || allyDead(reg, pawn) ||
            reg.all_of<Prisoner>(pawn)) {
            continue;
        }
        (health_.incapacitated(pawn) ? downed : able).push_back(pawn);
    }
    std::sort(able.begin(), able.end());
    std::sort(downed.begin(), downed.end());
}

void AllySystem::count(const Contingent& c, int& able, int& downed) const {
    std::vector<Entity> up;
    std::vector<Entity> down;
    people(c, up, down);
    able = static_cast<int>(up.size());
    downed = static_cast<int>(down.size());
}

// ---- Asking ---------------------------------------------------------------------------------------------------------

AllyTerms AllySystem::terms(const std::string& faction, AllyPay pay, int size, bool assault) const {
    AllyTerms t;
    const Def* def = defs_.find("Factions", faction);
    if (def == nullptr) {
        t.why = "no Factions def '" + faction + "'";
        return t;
    }
    size = std::clamp(size, 0, 2);
    const std::string who = nameOf(faction, false);
    float enemyPoints = 0.0f;
    const int foes = enemies(&enemyPoints);
    t.points = std::clamp(enemyPoints * rules_.enemyShare, rules_.pointsMin, rules_.pointsMax) * rules_.sizeFactor[size];
    float power = 0.0f;
    float weight = 0.0f;
    for (size_t i = 0; i < def->count("pawnKinds"); ++i) {
        const std::string base = "pawnKinds." + std::to_string(i);
        const Def* kind = defs_.find("PawnKinds", def->text((base + ".kind").c_str()));
        const float w = static_cast<float>(def->number((base + ".weight").c_str(), 1.0));
        if (kind != nullptr && w > 0.0f) {
            power += w * static_cast<float>(kind->number("combatPower", 0.0));
            weight += w;
        }
    }
    t.people = power > 0.0f ? std::max(1, static_cast<int>(t.points * weight / power)) : 0;
    const float goodwill = trade_.goodwill(faction);
    if (pay == AllyPay::Goodwill) {
        t.goodwill = rules_.goodwillCost * rules_.sizeFactor[size];
    } else if (pay == AllyPay::Silver) {
        const float share = 1.0f + (rules_.silverBestShare - 1.0f) * std::clamp(goodwill / 100.0f, 0.0f, 1.0f);
        t.silver = static_cast<int>(std::ceil(t.points * rules_.silverPerPoint * share / 10.0f)) * 10;
    }
    int tiles = 0;
    int edge = -1;
    const bool settled = !home_ || home_(faction, tiles, edge);
    t.hours = std::min(rules_.arriveHoursMax, rules_.arriveHours + static_cast<float>(tiles) * rules_.hoursPerTile);

    if (peace_) {
        t.why = "nobody turns hostile (Developer options), so there is nobody to fight";
        return t;
    }
    if (def->count("pawnKinds") == 0 || def->flag("permanentEnemy")) {
        t.why = who + " never fight for anyone";
        return t;
    }
    if (trade_.hostile(faction)) {
        t.why = who + " are at war with the colony";
        return t;
    }
    if (!settled) {
        t.why = who + " have no settlement left to send anyone from";
        return t;
    }
    if (pay == AllyPay::Goodwill && trade_.relation(faction) != Relation::Ally) {
        t.why = who + " are not the colony's allies";
        return t;
    }
    if (pay == AllyPay::Silver && goodwill < rules_.hireGoodwill) {
        t.why = who + " don't like the colony enough to fight for its silver";
        return t;
    }
    if (std::any_of(state_.contingents.begin(), state_.contingents.end(), [&](const Contingent& c) { return c.faction == faction && !(c.phase == AllyPhase::Resting && c.fetched); })) {
        t.why = who + " have already sent people";
        return t;
    }
    if (const AllyMemory* m = remembered(faction); m != nullptr && pay != AllyPay::Volunteer && now() < m->askAgainAt) {
        t.why = who + " won't send more people yet; ask again in " + std::to_string((m->askAgainAt - now() + kSecondsPerHour - 1) / kSecondsPerHour) + " hours";
        return t;
    }
    if (foes == 0) {
        t.why = "there is nobody to fight";
        return t;
    }
    if (!assault && pay != AllyPay::Volunteer && trade_.commsConsole() == kNoEntity) {
        t.why = "the colony needs a powered comms console to call them";
        return t;
    }
    if (pay == AllyPay::Silver && bank().silverOnMap() < t.silver) {
        t.why = "the colony doesn't have " + std::to_string(t.silver) + " silver";
        return t;
    }
    t.can = true;
    return t;
}

uint32_t AllySystem::ask(const std::string& faction, AllyPay pay, int size, bool assault, int edge, float hours, std::string& error) {
    const AllyTerms t = terms(faction, pay, size, assault);
    if (!t.can) {
        error = t.why;
        return 0;
    }
    if (pay == AllyPay::Silver && !bank().paySilver(t.silver, error)) {
        return 0;
    }
    int tiles = 0;
    int side = -1;
    if (!assault && home_) {
        home_(faction, tiles, side);
        edge = side;
    }
    Contingent c;
    c.id = state_.nextId++;
    c.faction = faction;
    c.pay = pay;
    c.points = t.points;
    c.edge = edge;
    c.assault = assault;
    c.at = now() + static_cast<int64_t>((assault ? hours : t.hours) * static_cast<float>(kSecondsPerHour));
    state_.contingents.push_back(c);
    if (pay != AllyPay::Volunteer) {
        memory(faction).askAgainAt = now() + static_cast<int64_t>(rules_.askEveryHours * static_cast<float>(kSecondsPerHour));
    }
    if (pay == AllyPay::Goodwill) {
        change(faction, -t.goodwill, "asked for military aid");
    }
    say(nullptr, faction, pay == AllyPay::Volunteer ? "saw the raid and are sending help." : "are sending about " + allyPeople(t.people) + ".");
    return c.id;
}

bool AllySystem::sendHome(const std::string& faction, std::string& error) {
    for (size_t i = 0; i < state_.contingents.size(); ++i) {
        Contingent& c = state_.contingents[i];
        if (c.faction != faction) {
            continue;
        }
        if (c.phase == AllyPhase::Coming) {
            say(nullptr, faction, "turned round and went home.");
            state_.contingents.erase(state_.contingents.begin() + static_cast<std::ptrdiff_t>(i));
        } else if (c.phase == AllyPhase::Fighting) {
            goHome(c, "were sent home.");
        } else {
            continue;  // already going
        }
        return true;
    }
    error = nameOf(faction, false) + " have nobody here to send home";
    return false;
}

void AllySystem::callOff() {
    for (size_t i = 0; i < state_.contingents.size();) {
        if (state_.contingents[i].assault && state_.contingents[i].phase == AllyPhase::Coming) {
            say(nullptr, state_.contingents[i].faction, "heard the fight is over and turned round.");
            state_.contingents.erase(state_.contingents.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

// ---- Coming ---------------------------------------------------------------------------------------------------------

void AllySystem::arrived(uint32_t contingent, uint32_t squad) {
    const auto at = std::find_if(state_.contingents.begin(), state_.contingents.end(), [&](const Contingent& c) { return c.id == contingent; });
    if (at == state_.contingents.end()) {
        return;
    }
    const Squad* found = nullptr;
    for (const Squad& s : raids_.state().squads) {
        found = s.id == squad ? &s : found;
    }
    if (found == nullptr) {
        say(nullptr, at->faction, "found no way in and turned back.");
        state_.contingents.erase(at);
        return;
    }
    at->phase = AllyPhase::Fighting;
    at->squads = {squad};
    at->started = found->started;
    at->quietSince = now();
    ++memory(at->faction).helped;
    say(&*at, at->faction, "are here: " + allyPeople(at->started) + " to fight beside you.");
}

void AllySystem::walkIn(Contingent& c) {
    // On the colony's side before they stand here, or they would come for the colony (Sim::refreshAllies keeps it so).
    std::vector<FactionId> sides = fighters_.allies();
    sides.push_back(raids_.factionId(c.faction));
    fighters_.setAllies(std::move(sides));
    std::string error;
    const uint32_t before = raids_.state().nextSquad;
    if (!raids_.startRaid(c.faction, c.points, c.edge, error) && c.edge != -1) {
        raids_.startRaid(c.faction, c.points, -1, error);
    }
    const uint32_t id = c.id;
    arrived(id, raids_.state().nextSquad != before ? before : 0);
}

// Raids since the last look: a hostile one may bring an ally's volunteers; a friendly one nobody asked for (the narrator's or
// a dev command's raid by an ally) is a contingent too, so it goes home like the rest.
void AllySystem::volunteers() {
    const uint32_t from = state_.seenSquad;
    state_.seenSquad = raids_.state().nextSquad;
    std::vector<uint32_t> friendly;
    float hostile = 0.0f;
    for (const Squad& s : raids_.state().squads) {
        if (s.id < from || bySquad(s.id) != nullptr || (s.members.empty() && s.aboard == 0)) {
            continue;
        }
        if (fighters_.alliedWithPlayer(s.side)) {
            friendly.push_back(s.id);
        } else {
            hostile = std::max(hostile, s.points);
        }
    }
    for (const uint32_t squad : friendly) {
        for (const Squad& s : raids_.state().squads) {
            if (s.id == squad) {
                Contingent c;
                c.id = state_.nextId++;
                c.faction = s.faction;
                c.pay = AllyPay::Volunteer;
                c.points = s.points;
                state_.contingents.push_back(c);
                arrived(c.id, squad);
                break;
            }
        }
    }
    if (owner_ != nullptr || hostile < rules_.volunteerMinPoints || rules_.volunteerChance <= 0.0f) {
        return;  // on another map only those asked come
    }
    for (const DefId id : defs_.idsOfKind("Factions")) {
        const std::string faction = defs_.get(id).defName();
        if (trade_.relation(faction) != Relation::Ally) {
            continue;
        }
        const AllyMemory* m = remembered(faction);
        if ((m != nullptr && m->lost > 0 && now() < m->askAgainAt) || rng_.unit() >= rules_.volunteerChance) {
            continue;  // still counting its dead, or busy
        }
        std::string error;
        if (const uint32_t c = ask(faction, AllyPay::Volunteer, 1, false, -1, 0.0f, error); c != 0) {
            state_.contingents.back().points = std::clamp(hostile * rules_.volunteerShare, rules_.pointsMin * 0.5f, rules_.pointsMax);
        }
    }
}

// ---- Here -----------------------------------------------------------------------------------------------------------

void AllySystem::step() {
    if (state_.seenSquad != raids_.state().nextSquad) {
        volunteers();
    }
    if (state_.contingents.empty()) {
        return;
    }
    for (size_t i = 0; i < state_.contingents.size(); ++i) {
        const Contingent& c = state_.contingents[i];
        if (c.phase == AllyPhase::Coming && !c.assault && now() >= c.at) {
            const size_t had = state_.contingents.size();
            walkIn(state_.contingents[i]);
            state_.seenSquad = raids_.state().nextSquad;
            if (state_.contingents.size() < had) {
                --i;  // no way in: it is gone
            }
        }
    }
    for (Contingent& c : state_.contingents) {
        if (c.phase == AllyPhase::Gathering) {
            lift(c);
        }
    }
    if (now() < state_.nextThink) {
        return;
    }
    state_.nextThink = now() + rules_.thinkEverySeconds;
    for (Contingent& c : state_.contingents) {
        if (c.phase != AllyPhase::Coming) {
            think(c);
        }
    }
    // Those with nobody left here are done.
    for (size_t i = 0; i < state_.contingents.size();) {
        const Contingent& c = state_.contingents[i];
        int able = 0;
        int downed = 0;
        if (c.phase != AllyPhase::Coming) {
            count(c, able, downed);
        }
        const bool landing = std::any_of(raids_.state().squads.begin(), raids_.state().squads.end(), [&](const Squad& s) {
            return s.aboard > 0 && std::binary_search(c.squads.begin(), c.squads.end(), s.id);
        });
        if (c.phase == AllyPhase::Coming || landing || able + downed > 0) {
            ++i;
            continue;
        }
        const Contingent done = c;
        state_.contingents.erase(state_.contingents.begin() + static_cast<std::ptrdiff_t>(i));
        finish(done);
    }
}

void AllySystem::think(Contingent& c) {
    const int foes = enemies();
    if (foes > 0) {
        c.quietSince = now();
    }
    const bool quiet = foes == 0 && (peace_ || static_cast<float>(now() - c.quietSince) >= rules_.quietSeconds);
    bool standing = false;  // a raid squad of theirs still has somebody up
    bool running = false;
    for (const Squad& s : raids_.state().squads) {
        if (std::binary_search(c.squads.begin(), c.squads.end(), s.id)) {
            if (s.aboard > 0) {
                c.quietSince = now();  // they are still coming down
                return;
            }
            standing = true;
            running = running || (s.state == SquadState::Rout && !s.gaveUp);
        }
    }
    switch (c.phase) {
        case AllyPhase::Coming: break;
        case AllyPhase::Fighting: {
            const entt::registry& reg = things_.registry();
            std::vector<Entity> able;
            std::vector<Entity> downed;
            people(c, able, downed);
            c.fought = c.fought || std::any_of(able.begin(), able.end(), [&](Entity e) {
                           const Fighter* f = reg.try_get<Fighter>(e);
                           return f != nullptr && !f->known.empty();
                       });
            if (running || !standing) {
                c.broke = true;
                c.phase = standing ? AllyPhase::Leaving : AllyPhase::Resting;
                c.at = now() + static_cast<int64_t>(rules_.returnHours * static_cast<float>(kSecondsPerHour));
                if (standing) {
                    say(&c, c.faction, "lost too many and are pulling out.");
                } else if (!downed.empty()) {
                    say(&c, c.faction, "have nobody left standing here.");
                }
            } else if (quiet) {
                goHome(c, downed.empty() ? "are done here and going home." : "are done here. They pick up their wounded and go home.");
            }
            break;
        }
        case AllyPhase::Gathering:
            if (foes > 0 && !c.fetched) {
                // The enemy is back before they left: they fight on.
                c.phase = AllyPhase::Fighting;
                for (const uint32_t s : c.squads) {
                    raids_.standDown(s, false);
                }
                break;
            }
            gather(c);
            break;
        case AllyPhase::Leaving:
            if (!standing) {
                c.phase = AllyPhase::Resting;
                c.at = std::max(c.at, now());
            }
            break;
        case AllyPhase::Resting: {
            std::vector<Entity> able;
            std::vector<Entity> downed;
            people(c, able, downed);
            if (!able.empty()) {  // back on their feet with nobody to follow: they go home by themselves
                const uint32_t squad = raids_.homeSquad(c.faction, able);
                c.squads.insert(std::upper_bound(c.squads.begin(), c.squads.end(), squad), squad);
                c.phase = AllyPhase::Leaving;
                break;
            }
            if (downed.empty() || foes > 0 || now() < c.at || c.fetched) {
                break;
            }
            // Somebody comes back for those left lying here, once.
            c.fetched = true;
            std::string error;
            const uint32_t before = raids_.state().nextSquad;
            const float each = c.points / static_cast<float>(std::max(1, c.started));  // a pair of hands for each
            if (!peace_ && raids_.startRaid(c.faction, each * static_cast<float>(downed.size()), c.edge, error) &&
                raids_.state().nextSquad != before) {
                c.squads.push_back(before);  // the highest id so far
                state_.seenSquad = raids_.state().nextSquad;
                c.started += raids_.state().squads.back().started;
                raids_.standDown(before, true);
                c.phase = AllyPhase::Gathering;
                c.quietSince = now();
                c.at = now() + static_cast<int64_t>(rules_.gatherSeconds);
                say(&c, c.faction, "came back for their wounded.");
                gather(c);
            }
            break;
        }
    }
}

void AllySystem::goHome(Contingent& c, const char* why) {
    say(&c, c.faction, why);
    c.phase = AllyPhase::Gathering;
    c.at = now() + static_cast<int64_t>(rules_.gatherSeconds);
    for (const uint32_t s : c.squads) {
        commander_.releaseRaid(s);
        raids_.standDown(s, true);
    }
    gather(c);
}

// Each of the wounded gets the nearest free pair of hands. Once nobody waits to be lifted, everyone leaves.
void AllySystem::gather(Contingent& c) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> able;
    std::vector<Entity> downed;
    people(c, able, downed);
    downed.erase(std::remove_if(downed.begin(), downed.end(), [&](Entity e) { return reg.any_of<Kidnapped, HandCarried>(e); }), downed.end());
    std::vector<Entity> hands;
    for (const Entity e : able) {
        Raider& r = reg.get<Raider>(e);
        if (r.loot != kNoEntity || r.cornered || !reg.all_of<Fighter>(e)) {
            continue;
        }
        const auto sought = std::find(downed.begin(), downed.end(), r.goalThing);
        if (r.goalThing != kNoEntity && sought != downed.end()) {
            downed.erase(sought);  // on its way already
        } else {
            r.goalThing = kNoEntity;
            hands.push_back(e);
        }
    }
    bool waiting = std::any_of(able.begin(), able.end(), [&](Entity e) { return reg.get<Raider>(e).goalThing != kNoEntity; });
    for (const Entity d : downed) {
        const Position& at = reg.get<Position>(d);
        size_t best = hands.size();
        float bestD = 0.0f;
        for (size_t i = 0; i < hands.size(); ++i) {
            const Position& p = reg.get<Position>(hands[i]);
            const float dist = (p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y);
            if ((best == hands.size() || dist < bestD) && map_.regions().canReach(cellOf(p), cellOf(at))) {
                best = i;
                bestD = dist;
            }
        }
        if (best == hands.size()) {
            continue;  // out of reach, or no hands free: somebody comes back for it
        }
        const Entity by = hands[best];
        hands.erase(hands.begin() + static_cast<std::ptrdiff_t>(best));
        reg.get<Raider>(by).goalThing = d;
        Fighter& f = reg.get<Fighter>(by);
        f.mode = FightMode::Seize;
        f.advances = false;
        f.retreat = false;
        f.hasGoal = true;
        f.goal = cellOf(at);
        fighters_.replan(by);
        waiting = true;
    }
    if (waiting && now() < c.at) {
        return;
    }
    c.phase = AllyPhase::Leaving;
    c.at = now() + static_cast<int64_t>(rules_.returnHours * static_cast<float>(kSecondsPerHour));
    for (const uint32_t s : c.squads) {
        raids_.standDown(s, false);
        raids_.withdraw(s);
    }
}

void AllySystem::lift(Contingent& c) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> able;
    std::vector<Entity> downed;
    people(c, able, downed);
    for (const Entity e : able) {
        const Raider& r = reg.get<Raider>(e);
        const Entity d = r.goalThing;
        if (d == kNoEntity || r.loot != kNoEntity) {
            continue;
        }
        if (!std::binary_search(downed.begin(), downed.end(), d) || reg.any_of<Kidnapped, HandCarried>(d)) {
            reg.get<Raider>(e).goalThing = kNoEntity;  // up again, dead, or in somebody's arms
            continue;
        }
        const Position& p = reg.get<Position>(e);
        const Position& at = reg.get<Position>(d);
        const float dx = p.x - at.x;
        const float dy = p.y - at.y;
        if (p.level == at.level && dx * dx + dy * dy <= rules_.liftReach * rules_.liftReach) {
            raids_.carryOff(e, d);
        }
    }
}

// Everyone who can be is home: what the faction makes of it.
void AllySystem::finish(const Contingent& c) {
    const int home = std::max(0, c.started - c.lost);
    if (c.fought && !c.broke && c.pay != AllyPay::Silver && home > 0 && c.lostToYou == 0) {
        change(c.faction, rules_.helpedGoodwill, "fought side by side");
    }
    if (c.started > 0 && static_cast<float>(c.lost) >= rules_.mournShare * static_cast<float>(c.started) && c.lost > 0) {
        AllyMemory& m = memory(c.faction);
        m.askAgainAt = std::max(m.askAgainAt, now() + static_cast<int64_t>(rules_.mournDays * static_cast<float>(kSecondsPerDay)));
    }
    say(&c, c.faction, c.lost == 0 ? "went home, all " + std::to_string(c.started) + " of them."
                                   : "went home: " + std::to_string(home) + " of " + std::to_string(c.started) + ", " + std::to_string(c.lost) + " dead.");
}

// ---- How they were treated --------------------------------------------------------------------------------------------

void AllySystem::hurt(Entity victim, Entity attacker) {
    if (state_.contingents.empty()) {
        return;
    }
    const entt::registry& reg = things_.registry();
    if (reg.valid(victim) && reg.valid(attacker) && reg.all_of<Raider>(victim) && !allyDead(reg, victim) &&
        colonysOwn(attacker)) {
        hits_.emplace_back(victim, attacker);
    }
}

void AllySystem::settle(const std::vector<Event>& events) {
    if (state_.contingents.empty()) {
        hits_.clear();
        return;
    }
    const entt::registry& reg = things_.registry();
    std::vector<std::string> turned;
    const auto hits = std::move(hits_);
    hits_.clear();
    for (const auto& [victim, attacker] : hits) {
        const Raider* r = reg.valid(victim) ? reg.try_get<Raider>(victim) : nullptr;
        Contingent* c = r != nullptr ? bySquad(r->squad) : nullptr;
        if (c == nullptr) {
            continue;
        }
        // An attack order on one of them is no accident.
        const Fighter* f = reg.valid(attacker) ? reg.try_get<Fighter>(attacker) : nullptr;
        const bool meant = f != nullptr && f->forcedTarget == victim;
        if (c->accidents > 0 && time_.steps - c->lastHit < rules_.accidentGapSteps) {
            continue;
        }
        c->lastHit = time_.steps;
        ++c->accidents;
        if (!meant && c->accidents <= rules_.accidentsForgiven) {
            if (c->accidents == rules_.accidentsForgiven) {
                say(c, c->faction, "want you to watch where you shoot.");
            }
            continue;
        }
        change(c->faction, meant ? -2.0f * rules_.hitGoodwill : -rules_.hitGoodwill, meant ? "you attacked their people" : "you shot their people");
    }
    // A copy of who died: goodwill changes add events to the same list.
    std::vector<std::pair<Entity, Entity>> died;
    for (const Event& e : events) {
        if (e.type == EventType::PawnDied) {
            died.emplace_back(e.thing, e.target);
        }
    }
    for (const auto& [pawn, killer] : died) {
        const Raider* r = reg.valid(pawn) ? reg.try_get<Raider>(pawn) : nullptr;
        Contingent* c = r != nullptr ? bySquad(r->squad) : nullptr;
        if (c == nullptr) {
            continue;
        }
        AllyMemory& m = memory(c->faction);
        ++c->lost;
        ++m.lost;
        if (!colonysOwn(killer)) {
            const float all = c->pay == AllyPay::Silver ? rules_.lossGoodwillHired : rules_.lossGoodwill;
            change(c->faction, -all / static_cast<float>(std::max(1, c->started)), "one of theirs died beside you");
            continue;
        }
        ++c->lostToYou;
        ++m.lostToYou;
        change(c->faction, -rules_.killGoodwill, "you killed one of theirs");
        if (c->lostToYou >= rules_.killsToTurn) {
            turned.push_back(c->faction);
        } else if (c->lostToYou >= rules_.killsToLeave && c->phase == AllyPhase::Fighting) {
            goHome(*c, "won't be shot by the people they came to help. They are going home.");
        } else {
            say(c, c->faction, "saw your people kill one of theirs.");
        }
    }
    // Goodwill that fell to war, here or anywhere else, turns them too.
    for (const Contingent& c : state_.contingents) {
        if (trade_.hostile(c.faction)) {
            turned.push_back(c.faction);
        }
    }
    std::sort(turned.begin(), turned.end());
    turned.erase(std::unique(turned.begin(), turned.end()), turned.end());
    for (const std::string& faction : turned) {
        turn(faction);
    }
}

// They are the colony's enemies from now on: their squads fight on as raids.
void AllySystem::turn(const std::string& faction) {
    bool here = false;
    for (size_t i = 0; i < state_.contingents.size();) {
        Contingent& c = state_.contingents[i];
        if (c.faction != faction) {
            ++i;
            continue;
        }
        here = here || c.phase == AllyPhase::Fighting || c.phase == AllyPhase::Gathering;
        if (c.phase == AllyPhase::Gathering) {
            std::vector<Entity> able;
            std::vector<Entity> downed;
            people(c, able, downed);
            for (const Entity e : able) {
                Raider& r = things_.registry().get<Raider>(e);
                Fighter* f = things_.registry().try_get<Fighter>(e);
                r.goalThing = kNoEntity;
                if (f != nullptr && f->mode == FightMode::Seize) {
                    f->mode = FightMode::Fight;
                    fighters_.replan(e);
                }
            }
        }
        for (const uint32_t s : c.squads) {
            commander_.releaseRaid(s);
            raids_.standDown(s, false);
        }
        state_.contingents.erase(state_.contingents.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (!trade_.hostile(faction)) {
        change(faction, std::min(0.0f, trade_.rules().hostileAtOrBelow - trade_.goodwill(faction)), "you killed too many of theirs");
        if (!trade_.hostile(faction)) {
            trade_.provoke(faction);  // it can't be an enemy, but these people strike back
        }
    }
    say(nullptr, faction, here ? "turned on you." : "are at war with you now.");
}

// ---- Saving ---------------------------------------------------------------------------------------------------------

bool AllySystem::restore(AllyState state, std::string& error) {
    for (const Contingent& c : state.contingents) {
        if (defs_.find("Factions", c.faction) == nullptr || c.phase > AllyPhase::Resting || c.pay > AllyPay::Volunteer ||
            !std::is_sorted(c.squads.begin(), c.squads.end())) {
            error = "the save has helpers of a faction that isn't there";
            return false;
        }
    }
    state_ = std::move(state);
    for (const Contingent& c : state_.contingents) {
        for (const uint32_t s : c.squads) {
            raids_.standDown(s, c.phase == AllyPhase::Gathering);  // not saved with the raids
        }
    }
    return true;
}

void AllySystem::hashState(StateHasher& h) const {
    for (const Contingent& c : state_.contingents) {
        h.add(c.id);
        h.add(c.faction.data(), c.faction.size());
        h.add(static_cast<uint64_t>(c.pay));
        h.add(static_cast<uint64_t>(c.phase));
        h.add(c.points);
        h.add(c.at);
        h.add(c.lost);
        h.add(c.lostToYou);
        h.add(c.accidents);
        h.add(c.quietSince);
        for (const uint32_t s : c.squads) {
            h.add(s);
        }
    }
    for (const AllyMemory& m : state_.memory) {
        h.add(m.faction.data(), m.faction.size());
        h.add(m.askAgainAt);
        h.add(m.lost);
        h.add(m.lostToYou);
    }
}

}  // namespace colony
