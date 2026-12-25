// The Party Line's calls, who comes home from them, and their door (docs/design/party-line.md). Numbers and texts are
// data/defs/Rules/PartyLineRules.json.
#include "ColonySim/Caller.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Troops.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int64_t kCallerEvery = 60;  // game seconds

float callerUnit(uint64_t roll) { return static_cast<float>(splitMix64(roll) >> 40) / 16777216.0f; }

void callerReplace(std::string& text, const std::string& slot, const std::string& with) {
    for (size_t at = text.find(slot); at != std::string::npos; at = text.find(slot, at + with.size())) {
        text.replace(at, slot.size(), with);
    }
}

bool callerNight(int hour, int from, int to) { return from > to ? hour >= from || hour < to : hour >= from && hour < to; }

}  // namespace

CallerSystem::CallerSystem(Sim& sim, uint64_t seed) : sim_(sim), seed_(seed) {
    rules_ = sim_.defs_->find("Rules", "PartyLineRules");
    if (rules_ == nullptr) {
        return;
    }
    faction_ = rules_->text("faction");
    hediff_ = sim_.defs_->idOf("Hediffs", rules_->text("hediff"));
    sealed_ = sim_.defs_->idOf("Hediffs", rules_->text("sealedEar"));
    walkOut_ = rules_->text("walkOut");
    for (const bool door : {false, true}) {
        const std::string list = door ? "doorTexts" : "stages";
        for (size_t i = 0; i < rules_->count(list.c_str()); ++i) {
            const std::string at = list + "." + std::to_string(i);
            (door ? doors_ : stages_).push_back(Stage{static_cast<float>(rules_->number((at + ".at").c_str(), 1.0)), rules_->text((at + ".text").c_str())});
        }
    }
    if (!hediff_.valid() || !sealed_.valid() || sim_.defs_->find("Factions", faction_) == nullptr) {
        rules_ = nullptr;
    }
}

uint64_t CallerSystem::roll(Entity pawn, uint64_t salt) const {
    return splitMix64(seed_ ^ (uint64_t{entt::to_integral(pawn)} << 20) ^ splitMix64(static_cast<uint64_t>(sim_.time_.seconds) * 31ULL + salt));
}

std::string CallerSystem::nameOf(Entity pawn) const {
    const Colonist* c = sim_.things_->registry().try_get<Colonist>(pawn);
    return c == nullptr ? std::string() : c->nickName.empty() ? c->firstName : c->nickName;
}

void CallerSystem::letter(const std::string& key, const std::string& text, Entity about, int kind) const {
    const DefId id = sim_.defs_->idOf("Letters", rules_->text(("letters." + key).c_str()));
    if (!id.valid() || text.empty()) {
        return;
    }
    Event e;
    e.type = EventType::Letter;
    e.def = id;
    e.thing = about;
    e.message = text;
    e.count = kind;
    if (const Position* at = about != kNoEntity ? sim_.things_->registry().try_get<Position>(about) : nullptr) {
        e.cell = cellOf(*at);
    }
    sim_.events_.push_back(std::move(e));
}

CallerMark& CallerSystem::mark(Entity pawn) {
    const auto at = std::lower_bound(state_.marks.begin(), state_.marks.end(), pawn, [](const CallerMark& m, Entity e) { return m.pawn < e; });
    if (at != state_.marks.end() && at->pawn == pawn) {
        return *at;
    }
    CallerMark fresh;
    fresh.pawn = pawn;
    fresh.lastCall = -1;
    return *state_.marks.insert(at, fresh);
}

bool CallerSystem::ours(Entity pawn) const {
    const entt::registry& reg = sim_.things_->registry();
    const Health* h = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return h != nullptr && !h->dead && reg.all_of<Colonist, Worker, Position>(pawn) && !reg.all_of<Prisoner>(pawn) &&
           !reg.get<Colonist>(pawn).protagonist && sim_.fighters_->factionOf(pawn) == kPlayerFaction;
}

bool CallerSystem::reachable(Entity pawn) const {
    const entt::registry& reg = sim_.things_->registry();
    return !sim_.health_->incapacitated(pawn) && !jobIsLyingDown(reg.get<Worker>(pawn).job) && !reg.all_of<PlayerControl>(pawn) &&
           !sim_.mentalBreaks_->active(pawn);
}

bool CallerSystem::alone(Entity pawn) const {
    const entt::registry& reg = sim_.things_->registry();
    const Position& at = reg.get<Position>(pawn);
    const float company = static_cast<float>(rules_->number("calls.companyM", 8.0));
    for (const auto [other, person, pos] : reg.view<const Colonist, const Position>().each()) {
        if (other != pawn && pos.level == at.level && std::hypot(pos.x - at.x, pos.y - at.y) < company && !sim_.health_->incapacitated(other)) {
            return false;
        }
    }
    return true;
}

bool CallerSystem::deaf(Entity pawn) const {
    const entt::registry& reg = sim_.things_->registry();
    const Health* h = rules_ != nullptr && reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return h != nullptr && std::any_of(h->added.begin(), h->added.end(), [&](const AddedPart& a) { return a.hediff == sealed_; });
}

bool CallerSystem::holds(Entity pawn) const {
    return std::any_of(state_.taken.begin(), state_.taken.end(), [&](const CallerTaken& t) { return t.pawn == pawn; });
}

bool CallerSystem::coming() const {
    const RaidState& raids = sim_.raids_->state();
    const int64_t soon = sim_.time_.seconds + static_cast<int64_t>(rules_->number("calls.raidDueHours", 8.0) * kSecondsPerHour);
    return std::any_of(raids.pending.begin(), raids.pending.end(), [&](const PendingRaid& p) { return p.faction == faction_ && p.at <= soon; }) ||
           std::any_of(raids.squads.begin(), raids.squads.end(), [&](const Squad& s) { return s.faction == faction_ && !s.members.empty(); });
}

// ---- Each minute -----------------------------------------------------------------------------------

void CallerSystem::step() {
    if (rules_ == nullptr || sim_.time_.seconds % kCallerEvery != 0) {
        return;
    }
    const int64_t now = sim_.time_.seconds;
    operators();
    workDoor(now);
    if (sim_.settings_.world.visit) {
        return;  // the rest is the colony's own trouble
    }
    std::erase_if(state_.marks, [&](const CallerMark& m) { return !holds(m.pawn) && !ours(m.pawn); });
    night(now);
    if (now % kSecondsPerHour == 0) {
        course(now);
        homecoming(now);
    }
    morning(now);
}

std::string CallerSystem::voice(Entity pawn, uint64_t from) const {
    const entt::registry& reg = sim_.things_->registry();
    // Somebody it misses, somebody who was taken, somebody it likes, and otherwise a stranger.
    std::vector<std::pair<const char*, std::string>> known;
    for (const auto [body, record, person] : reg.view<const DeathRecord, const Colonist>().each()) {
        if (std::any_of(record.mourners.begin(), record.mourners.end(), [&](const Mourner& m) { return m.who == pawn; })) {
            known.emplace_back("dead", nameOf(body));
        }
    }
    for (const CallerTaken& t : state_.taken) {
        known.emplace_back("taken", nameOf(t.pawn));
    }
    if (const Social* social = reg.try_get<Social>(pawn)) {
        for (const OpinionMemory& m : social->memories) {
            if (m.offset > 0.0f && m.other != pawn && ours(m.other)) {
                known.emplace_back("friend", nameOf(m.other));
            }
        }
    }
    std::sort(known.begin(), known.end(), [](const auto& a, const auto& b) {
        const std::string ka = a.first, kb = b.first;
        return ka != kb ? ka < kb : a.second < b.second;
    });
    std::string kind = "any";
    std::string who;
    if (!known.empty() && callerUnit(from ^ 0x11ULL) < 0.8f) {
        const auto& pick = known[splitMix64(from ^ 0x22ULL) % known.size()];
        kind = pick.first;
        who = pick.second;
    }
    const std::string list = "voices." + kind;
    const size_t count = rules_->count(list.c_str());
    std::string text = count == 0 ? std::string() : rules_->textAt(list.c_str(), splitMix64(from ^ 0x33ULL) % count);
    callerReplace(text, "{name}", nameOf(pawn));
    callerReplace(text, "{who}", who);
    return text;
}

bool CallerSystem::call(Entity pawn, std::string& error) {
    if (rules_ == nullptr || !ours(pawn)) {
        error = "nobody rings for that one";
        return false;
    }
    if (deaf(pawn)) {
        error = "that ear is sealed";
        return false;
    }
    CallerMark& m = mark(pawn);
    m.lastCall = sim_.time_.seconds;
    const float severity = sim_.health_->environmentSeverity(pawn, hediff_) + static_cast<float>(rules_->number("calls.adds", 0.25));
    sim_.health_->setEnvironmentSeverity(pawn, hediff_, std::min(1.0f, severity));
    letter("call", voice(pawn, roll(pawn, 1)), pawn, static_cast<int>(LetterKind::NegativeEvent));
    return true;
}

void CallerSystem::night(int64_t now) {
    const int from = static_cast<int>(rules_->integer("calls.fromHour", 20));
    const int to = static_cast<int>(rules_->integer("calls.toHour", 5));
    const int hour = sim_.time_.hourOfDay();
    if (!callerNight(hour, from, to)) {
        return;
    }
    const int64_t began = sim_.time_.day() - (from > to && hour < to ? 1 : 0);
    if (state_.night != began) {
        state_.night = began;
        state_.calls = 0;
    }
    const entt::registry& reg = sim_.things_->registry();
    std::vector<Entity> people;
    for (const Entity e : reg.view<const Colonist, const Worker, const Position>()) {
        if (ours(e)) {
            people.push_back(e);
        }
    }
    std::sort(people.begin(), people.end());
    const int most = static_cast<int>(rules_->number("calls.nightlyBase", 1.0) +
                                      rules_->number("calls.nightlyPerColonist", 0.17) * static_cast<double>(people.size()));
    if (state_.calls >= most) {
        return;
    }
    const float relayAt = static_cast<float>(rules_->number("calls.relayAt", 0.8));
    const float relayM = static_cast<float>(rules_->number("calls.relayM", 40.0));
    std::vector<Entity> relays;  // our own who ring for it
    for (const Entity e : people) {
        if (sim_.health_->environmentSeverity(e, hediff_) >= relayAt && !sim_.health_->incapacitated(e)) {
            relays.push_back(e);
        }
    }
    const bool near = coming();
    if (!near && relays.empty()) {
        return;
    }
    const float chance = 1.0f / std::max(1.0f, static_cast<float>(rules_->number("calls.meanMinutes", 120.0)));
    const int64_t again = static_cast<int64_t>(rules_->number("calls.againHours", 6.0) * kSecondsPerHour);
    for (const Entity e : people) {
        const Position& at = reg.get<Position>(e);
        const bool rung = near || std::any_of(relays.begin(), relays.end(), [&](Entity r) {
            const Position& rp = reg.get<Position>(r);
            return r != e && rp.level == at.level && std::hypot(rp.x - at.x, rp.y - at.y) <= relayM;
        });
        const auto known = std::find_if(state_.marks.begin(), state_.marks.end(), [&](const CallerMark& m) { return m.pawn == e; });
        if (!rung || (known != state_.marks.end() && known->lastCall >= 0 && now - known->lastCall < again) ||
            callerUnit(roll(e, 2)) >= chance || !reachable(e) || !alone(e) || deaf(e)) {
            continue;
        }
        std::string ignored;
        if (call(e, ignored) && ++state_.calls >= most) {
            return;
        }
    }
}

// The hours after a call: a faint one fades, a strong one feeds itself.
void CallerSystem::course(int64_t now) {
    const float turns = static_cast<float>(rules_->number("course.turnsAt", 0.3));
    const float rise = static_cast<float>(rules_->number("course.risePerDay", 0.06)) / 24.0f;
    const float fade = static_cast<float>(rules_->number("course.fadePerDay", 0.1)) / 24.0f;
    std::vector<Entity> people;
    for (const CallerMark& m : state_.marks) {
        if (!holds(m.pawn)) {
            people.push_back(m.pawn);
        }
    }
    std::vector<Entity> free;
    for (const Entity e : people) {
        float severity = sim_.health_->environmentSeverity(e, hediff_);
        if (deaf(e)) {
            sim_.health_->setEnvironmentSeverity(e, hediff_, 0.0f);
            free.push_back(e);
            continue;
        }
        if (severity <= 0.0f) {
            if (now - mark(e).lastCall > kSecondsPerDay) {
                free.push_back(e);
            }
            continue;
        }
        severity = severity >= turns ? std::min(1.0f, severity + rise) : std::max(0.0f, severity - fade);
        sim_.health_->setEnvironmentSeverity(e, hediff_, severity);
        CallerMark& m = mark(e);
        while (m.told < static_cast<int>(stages_.size()) && severity >= stages_[static_cast<size_t>(m.told)].at) {
            ++m.told;
            const bool last = m.told == static_cast<int>(stages_.size()) || severity < stages_[static_cast<size_t>(m.told)].at;
            if (!last) {
                continue;  // two at once: only the worse one is told
            }
            // The name it has lost: a colleague's.
            std::vector<Entity> others;
            for (const Entity other : sim_.things_->registry().view<const Colonist, const Worker, const Position>()) {
                if (other != e && ours(other)) {
                    others.push_back(other);
                }
            }
            std::sort(others.begin(), others.end());
            std::string text = stages_[static_cast<size_t>(m.told - 1)].text;
            callerReplace(text, "{name}", nameOf(e));
            callerReplace(text, "{who}", others.empty() ? rules_->text("strangerName") : nameOf(others[roll(e, 3) % others.size()]));
            letter("stage", text, e, static_cast<int>(LetterKind::NegativeEvent));
        }
        const int hour = sim_.time_.hourOfDay();
        if (severity >= 1.0f && reachable(e) &&
            callerNight(hour, static_cast<int>(rules_->integer("calls.fromHour", 20)), static_cast<int>(rules_->integer("calls.toHour", 5)))) {
            std::string ignored;
            Rng own(roll(e, 4));
            // Its letter is data/defs/Letters Break_TakeTheCall. One more pair of hands for the door.
            if (sim_.mentalBreaks_->start(e, walkOut_, own, ignored) && state_.door >= 0.0f) {
                state_.door = std::min(1.0f, state_.door + static_cast<float>(rules_->number("door.perWalkedOut", 0.05)));
            }
        }
    }
    std::erase_if(state_.marks, [&](const CallerMark& m) { return std::find(free.begin(), free.end(), m.pawn) != free.end(); });
}

// What a night on the line costs: sleep, and somebody's name.
void CallerSystem::morning(int64_t now) {
    const int64_t day = now / kSecondsPerDay;
    if (state_.restDay == day || sim_.time_.hourOfDay() != static_cast<int>(rules_->integer("calls.toHour", 5))) {
        return;
    }
    state_.restDay = day;
    const float turns = static_cast<float>(rules_->number("course.turnsAt", 0.3));
    const float forgets = static_cast<float>(rules_->number("course.forgetsAt", 0.55));
    entt::registry& reg = sim_.things_->registry();
    for (const CallerMark& m : state_.marks) {
        if (holds(m.pawn) || !reg.valid(m.pawn)) {
            continue;
        }
        const float severity = sim_.health_->environmentSeverity(m.pawn, hediff_);
        if (Needs* needs = reg.try_get<Needs>(m.pawn); needs != nullptr && severity >= turns) {
            needs->rest = std::max(0.0f, needs->rest - static_cast<float>(rules_->number("course.restPerNight", 0.15)));
        }
        if (Social* social = reg.try_get<Social>(m.pawn); social != nullptr && severity >= forgets && !social->memories.empty()) {
            const Entity lost = social->memories[roll(m.pawn, 5) % social->memories.size()].other;
            std::erase_if(social->memories, [&](const OpinionMemory& o) { return o.other == lost; });
        }
    }
}

// ---- Carried off and home again ----------------------------------------------------------------------

bool CallerSystem::take(const std::string& faction, Entity captive) {
    entt::registry& reg = sim_.things_->registry();
    if (rules_ == nullptr || faction != faction_ || sim_.settings_.world.visit || !reg.valid(captive)) {
        return false;
    }
    if (state_.door >= 0.0f) {
        state_.door = std::min(1.0f, state_.door + static_cast<float>(rules_->number("door.perTaken", 0.04)));
    }
    const Health* health = reg.try_get<Health>(captive);
    if (!reg.all_of<Colonist, Worker, Position>(captive) || health == nullptr || health->dead || reg.all_of<Prisoner>(captive) ||
        reg.get<Colonist>(captive).protagonist || sim_.fighters_->factionOf(captive) != kPlayerFaction ||
        callerUnit(roll(captive, 6)) >= static_cast<float>(rules_->number("taken.comesBack", 0.65))) {
        return false;
    }
    std::vector<Entity> belongings;
    if (const Carrying* carrying = reg.try_get<Carrying>(captive)) {
        belongings.push_back(carrying->thing);
        reg.remove<Carrying>(captive);
    }
    if (Gear* gear = reg.try_get<Gear>(captive)) {
        belongings.insert(belongings.end(), gear->apparel.begin(), gear->apparel.end());
        belongings.insert(belongings.end(), gear->stowed.begin(), gear->stowed.end());
        belongings.insert(belongings.end(), gear->inventory.begin(), gear->inventory.end());
        if (gear->weapon != kNoEntity) {
            belongings.push_back(gear->weapon);
        }
        reg.remove<Gear>(captive);
    }
    for (const Entity item : belongings) {
        if (reg.valid(item)) {
            reg.remove<EquippedBy>(item);
            sim_.things_->destroy(item);
        }
    }
    for (const auto [bed, owners] : reg.view<Bed>().each()) {
        owners.owners.erase(std::remove(owners.owners.begin(), owners.owners.end(), captive), owners.owners.end());
    }
    reg.remove<Kidnapped>(captive);
    sim_.jobs_->interrupt(captive, "carried off");
    sim_.fighters_->forget(captive);
    if (Mover* mover = reg.try_get<Mover>(captive)) {
        mover->path.clear();
        mover->next = 0;
        mover->gaveUp = false;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    std::string ignored;
    sim_.fighters_->setFaction(captive, sim_.raids_->factionId(faction_), ignored);
    sim_.things_->despawn(captive);
    const double least = rules_->number("taken.days.0", 7.0);
    const double most = std::max(least, rules_->number("taken.days.1", 14.0));
    const double days = least + (most - least) * static_cast<double>(callerUnit(roll(captive, 7)));
    state_.taken.push_back(CallerTaken{captive, sim_.time_.seconds, sim_.time_.seconds + static_cast<int64_t>(days * static_cast<double>(kSecondsPerDay))});
    mark(captive).told = static_cast<int>(stages_.size());
    return true;
}

void CallerSystem::homecoming(int64_t now) {
    const int hour = sim_.time_.hourOfDay();
    if (hour < 5 || hour > 9 || sim_.homeBusy()) {
        return;
    }
    const auto due = std::find_if(state_.taken.begin(), state_.taken.end(), [&](const CallerTaken& t) { return now >= t.backAt; });
    if (due == state_.taken.end()) {
        return;
    }
    entt::registry& reg = sim_.things_->registry();
    const CallerTaken back = *due;
    if (!reg.valid(back.pawn)) {
        state_.taken.erase(due);
        return;
    }
    float x = static_cast<float>(sim_.map_.width()) * 0.5f;
    float y = static_cast<float>(sim_.map_.height()) * 0.5f;
    sim_.raids_->colonyMiddle(x, y);
    const CellPos middle{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    Regions& regions = sim_.map_.regions();
    CellPos cell{-1, -1, 0};
    Rng own(roll(back.pawn, 8));
    for (int tries = 0; tries < 400 && cell.x < 0; ++tries) {
        const bool across = own.below(2) == 0;
        const bool far = own.below(2) == 0;
        const int along = static_cast<int>(own.below(static_cast<uint32_t>(across ? sim_.map_.width() : sim_.map_.height())));
        const int depth = 2 + static_cast<int>(own.below(4));
        const CellPos c = across ? CellPos{along, far ? sim_.map_.height() - 1 - depth : depth, 0} : CellPos{far ? sim_.map_.width() - 1 - depth : depth, along, 0};
        // From anywhere on the ground the colony stands on, in case its own middle is a wall.
        for (int r = 0; r < 6 && cell.x < 0; ++r) {
            const CellPos to{middle.x + r, middle.y, 0};
            if (sim_.map_.inBounds(c) && sim_.map_.walkable(c) && sim_.map_.inBounds(to) && sim_.map_.walkable(to) && regions.canReach(c, to)) {
                cell = c;
            }
        }
    }
    if (cell.x < 0) {
        return;  // no way in this hour
    }
    // Clean, fed and mended, and nobody's friend.
    if (Health* h = reg.try_get<Health>(back.pawn)) {
        h->injuries.clear();
        h->bloodLoss = 0.0f;
        h->dirty = true;
    }
    if (Needs* needs = reg.try_get<Needs>(back.pawn)) {
        needs->food = 0.95f;
        needs->rest = 0.95f;
        needs->malnutrition = 0.0f;
    }
    if (Social* social = reg.try_get<Social>(back.pawn)) {
        social->memories.clear();
    }
    state_.taken.erase(due);
    std::string ignored;
    sim_.fighters_->setFaction(back.pawn, kPlayerFaction, ignored);
    if (!sim_.things_->spawnAt(back.pawn, cell)) {
        return;
    }
    sim_.combat_->setStance(back.pawn, Stance::Standing);
    for (size_t i = 0; i < rules_->count("taken.wears"); ++i) {
        const Entity item = sim_.things_->spawn(rules_->textAt("taken.wears", i), cell);
        if (item != kNoEntity) {
            if (const DefId cloth = sim_.defs_->idOf("Things", "Cloth"); cloth.valid()) {
                reg.emplace_or_replace<MadeOf>(item, MadeOf{cloth});
            }
            if (!sim_.combat_->equip(back.pawn, item)) {
                sim_.things_->destroy(item);
            }
        }
    }
    sim_.health_->setEnvironmentSeverity(back.pawn, hediff_, static_cast<float>(rules_->number("taken.severity", 0.85)));
    mark(back.pawn).lastCall = now;
    mark(back.pawn).told = static_cast<int>(stages_.size());
    std::string text = rules_->text("backText");
    callerReplace(text, "{name}", nameOf(back.pawn));
    callerReplace(text, "{days}", std::to_string(std::max<int64_t>(1, (now - back.goneAt) / kSecondsPerDay)));
    letter("back", text, back.pawn, static_cast<int>(LetterKind::NeutralEvent));
}

// ---- The door ------------------------------------------------------------------------------------------

float CallerSystem::door() const { return owner_ != nullptr ? owner_->door() : std::max(0.0f, state_.door); }

int CallerSystem::doorPower() const {
    if (owner_ != nullptr) {
        return owner_->doorPower();
    }
    int level = 0;
    for (size_t i = 0; rules_ != nullptr && i < rules_->count("door.powerAt"); ++i) {
        level += door() >= static_cast<float>(rules_->numberAt("door.powerAt", i, 2.0)) ? 1 : 0;
    }
    return std::max(1, level);
}

void CallerSystem::workDoor(int64_t now) {
    // On the map where it stands: once seen, it must be there. The colony hears when it is not.
    const DefId thing = sim_.defs_->idOf("Things", rules_->text("door.thing"));
    if (thing.valid()) {
        bool here = false;
        for (const auto [e, t, pos] : sim_.things_->registry().view<const Thing, const Position>().each()) {
            here = here || t.def == thing;
        }
        if (doorSeen_ && !here) {
            wreckDoor();
        }
        doorSeen_ = here;
    }
    if (owner_ != nullptr || sim_.settings_.world.visit) {
        return;
    }
    if (state_.door < 0.0f) {
        state_.door = static_cast<float>(rules_->number("door.start", 0.12));
    }
    state_.door = std::min(1.0f, state_.door + static_cast<float>(rules_->number("door.perDay", 0.004)) *
                                                    static_cast<float>(kCallerEvery) / static_cast<float>(kSecondsPerDay));
    if (now % kSecondsPerHour != 0 || state_.doorTold >= static_cast<int>(doors_.size()) ||
        state_.door < doors_[static_cast<size_t>(state_.doorTold)].at) {
        return;
    }
    const Def* def = sim_.defs_->find("Factions", faction_);
    if (def != nullptr && factionEmerged(*def, static_cast<double>(now) / static_cast<double>(kSecondsPerDay), sim_.raids_->threatPoints())) {
        letter("door", doors_[static_cast<size_t>(state_.doorTold)].text, kNoEntity, static_cast<int>(LetterKind::NegativeEvent));
        ++state_.doorTold;
    }
}

void CallerSystem::wreckDoor() {
    if (owner_ != nullptr) {
        owner_->wreckDoor();
        return;
    }
    if (rules_ == nullptr) {
        return;
    }
    state_.door = static_cast<float>(rules_->number("door.afterWrecked", 0.02));
    state_.doorTold = 0;
    letter("door", rules_->text("doorWrecked"), kNoEntity, static_cast<int>(LetterKind::PositiveEvent));
}

// What the Caller hands its operators depends on the door.
void CallerSystem::operators() {
    entt::registry& reg = sim_.things_->registry();
    const int level = doorPower();
    for (const auto [e, attuned] : reg.view<Attunement>().each()) {
        const bool granted = !attuned.powers.empty() && std::all_of(attuned.powers.begin(), attuned.powers.end(), [&](DefId p) {
            return sim_.defs_->get(p).flag("granted");
        });
        if (granted) {
            attuned.level = level;
        }
    }
}

void CallerSystem::forget(Entity thing) {
    std::erase_if(state_.marks, [&](const CallerMark& m) { return m.pawn == thing; });
    std::erase_if(state_.taken, [&](const CallerTaken& t) { return t.pawn == thing; });
}

void CallerSystem::hashState(StateHasher& h) const {
    for (const CallerMark& m : state_.marks) {
        h.add(static_cast<uint64_t>(entt::to_integral(m.pawn)));
        h.add(m.lastCall);
        h.add(m.told);
    }
    for (const CallerTaken& t : state_.taken) {
        h.add(static_cast<uint64_t>(entt::to_integral(t.pawn)));
        h.add(t.backAt);
    }
    h.add(state_.door);
    h.add(state_.doorTold);
    h.add(state_.night);
    h.add(state_.calls);
    h.add(state_.restDay);
}

}  // namespace colony
