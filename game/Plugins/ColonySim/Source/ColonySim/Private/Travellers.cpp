#include "ColonySim/Travellers.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Letters.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int kTravellerCheckSeconds = 5;

void travellerReplace(std::string& text, const std::string& slot, const std::string& with) {
    for (size_t at = text.find(slot); at != std::string::npos; at = text.find(slot, at + with.size())) {
        text.replace(at, slot.size(), with);
    }
}

bool travellerAlive(const entt::registry& reg, Entity pawn) {
    const Health* h = pawn != kNoEntity && reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return h != nullptr && !h->dead;
}

float travellerDistance(const Position& a, const Position& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

std::string travellerCoat(const Quest& quest) {
    return "coats." + std::to_string(quest.count);
}

}  // namespace

int64_t TravellerSystem::now() const {
    return sim_.time_.seconds;
}

TravellerSystem::Task TravellerSystem::taskOf(const Def& def) {
    const std::string task = def.text("task");
    return task == "Hunt" ? Task::Hunt : task == "Fight" ? Task::Fight : Task::Stay;
}

Entity TravellerSystem::guest(const Quest& quest) const {
    return quest.people.empty() ? kNoEntity : quest.people[0];
}

Entity TravellerSystem::prey(const Quest& quest) const {
    return quest.people.size() < 2 ? kNoEntity : quest.people[1];
}

// ---- Words --------------------------------------------------------------------------------------------------------------

std::string TravellerSystem::words(const Quest& quest, const std::string& path) const {
    const Def* def = sim_.defs_->find("Quests", quest.kind);
    if (def == nullptr) {
        return std::string();
    }
    std::string text = def->text(path.c_str());
    const entt::registry& reg = sim_.things_->registry();
    const Entity who = guest(quest);
    const Colonist* person = who != kNoEntity && reg.valid(who) ? reg.try_get<Colonist>(who) : nullptr;
    travellerReplace(text, "{guest}", person == nullptr ? "The traveller" : !person->nickName.empty() ? person->nickName : person->firstName);
    const Def* side = sim_.defs_->find("Factions", quest.faction);
    travellerReplace(text, "{faction}", side != nullptr ? side->label() : quest.faction);
    const Def* foe = side != nullptr ? sim_.defs_->find("Factions", side->text("rival")) : nullptr;
    travellerReplace(text, "{foe}", foe != nullptr ? foe->label() : "raiders");
    travellerReplace(text, "{coat}", def->text((travellerCoat(quest) + ".name").c_str()));
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z' && path != "label") {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

void TravellerSystem::letter(const Quest& quest, const Def& def, const char* path, bool good) const {
    sim_.quests_->letter(def, words(quest, path), static_cast<int>(good ? LetterKind::PositiveEvent : LetterKind::NeutralEvent), nullptr);
}

std::vector<TravellerSystem::Step> TravellerSystem::steps(const Quest& quest) const {
    std::vector<Step> out;
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
        out.push_back(Step{words(quest, "steps." + std::to_string(i)), quest.stepsDone[i] != 0});
    }
    return out;
}

bool TravellerSystem::place(const Quest& quest, float& x, float& y, std::string& label) const {
    const entt::registry& reg = sim_.things_->registry();
    const bool hunting = quest.state == QuestState::Active && travellerAlive(reg, prey(quest));
    const Entity what = hunting ? prey(quest) : quest.state == QuestState::Offered ? guest(quest) : kNoEntity;
    if (!travellerAlive(reg, what) || !sim_.things_->spawned(what)) {
        return false;
    }
    const Position& at = reg.get<Position>(what);
    x = at.x;
    y = at.y;
    label = words(quest, hunting ? "preyName" : "guestName");
    return true;
}

// ---- Coming and asking --------------------------------------------------------------------------------------------------

bool TravellerSystem::offer(Quest& quest, const Def& def, std::string& error) {
    // The friendly factions (Factions `firstFriend`); without any, those the quest's def names.
    std::vector<std::string> friends;
    const auto consider = [&](const Def& faction) {
        if (faction.flag("canVisit") && sim_.trade_->relation(faction.defName()) != Relation::Hostile) {
            friends.push_back(faction.defName());
        }
    };
    for (const DefId id : sim_.defs_->idsOfKind("Factions")) {
        if (sim_.defs_->get(id).flag("firstFriend")) {
            consider(sim_.defs_->get(id));
        }
    }
    for (size_t i = 0; friends.empty() && i < def.count("friends"); ++i) {
        if (const Def* faction = sim_.defs_->find("Factions", def.textAt("friends", i))) {
            consider(*faction);
        }
    }
    if (friends.empty()) {
        error = "no friendly faction has anybody near";
        return false;
    }
    quest.faction = friends[sim_.rng_.below(static_cast<uint32_t>(friends.size()))];
    if (const size_t coats = def.count("coats"); coats > 0) {
        quest.count = static_cast<int>(sim_.rng_.below(static_cast<uint32_t>(coats)));
    }
    const float hours = static_cast<float>(quest.expiresAt - now()) / static_cast<float>(kSecondsPerHour);
    const Entity who = sim_.trade_->sendTraveller(quest.faction, hours, error);
    if (who == kNoEntity) {
        return false;
    }
    quest.people.assign(1, who);
    quest.stepsDone.assign(def.count("steps"), 0);
    quest.stepsHave.assign(def.count("steps"), 0);
    return true;
}

void TravellerSystem::turnedAway(const Quest& quest) {
    sim_.trade_->sendHome(guest(quest));
}

bool TravellerSystem::sendPrey(Quest& quest, const Def& def, std::string& error) {
    CellPos entry;
    const int hours = static_cast<int>(def.number("days", 2.0) * 24.0) + 24;  // it is still about when the caravan comes
    const std::vector<Entity> placed = sim_.animals_->arrive(def.text("prey", "Raptor"), 1, hours, entry);
    if (placed.empty()) {
        error = "there is no sign of the animal";
        return false;
    }
    const std::string coat = travellerCoat(quest) + ".tint";
    sim_.things_->registry().emplace_or_replace<QuestPrey>(
        placed.front(), QuestPrey{quest.id, static_cast<float>(def.numberAt(coat.c_str(), 0, 1.0)), static_cast<float>(def.numberAt(coat.c_str(), 1, 1.0)),
                                  static_cast<float>(def.numberAt(coat.c_str(), 2, 1.0))});
    quest.people.push_back(placed.front());
    return true;
}

bool TravellerSystem::accept(Quest& quest, const Def& def, std::string& error) {
    entt::registry& reg = sim_.things_->registry();
    const Entity who = guest(quest);
    if (!travellerAlive(reg, who) || !sim_.things_->spawned(who)) {
        error = "the traveller is gone";
        return false;
    }
    const Task task = taskOf(def);
    if (task == Task::Hunt && !sendPrey(quest, def, error)) {
        return false;
    }
    // One of the household, but not one of the player's: they work, eat and fight as everybody does, and take no orders.
    sim_.trade_->takeOut(who);
    sim_.fighters_->setFaction(who, kPlayerFaction, error);
    if (!reg.all_of<Worker>(who)) {
        const Colonist* person = reg.try_get<Colonist>(who);
        sim_.jobs_->addWorker(who, person != nullptr ? person->disabledWorkTags : std::vector<std::string>{});
    }
    reg.emplace_or_replace<HouseGuest>(who, HouseGuest{quest.id});
    const auto after = [&](const char* key, double usual, double unit) {
        const double from = def.numberAt(key, 0, usual);
        const double to = std::max(from, def.numberAt(key, 1, usual));
        return now() + static_cast<int64_t>((from + (to - from) * static_cast<double>(sim_.rng_.unit())) * unit);
    };
    quest.deadline = now() + static_cast<int64_t>(def.number("days", 2.0) * static_cast<double>(kSecondsPerDay));
    if (task == Task::Fight) {
        quest.launchAt = after("foesInHours", 1.5, static_cast<double>(kSecondsPerHour));
    }
    letter(quest, def, "accepted", true);
    return true;
}

// ---- While they stay ----------------------------------------------------------------------------------------------------

// The guest goes for `target`, or back to an ordinary day when there is none.
void TravellerSystem::help(Entity guest, Entity target) {
    entt::registry& reg = sim_.things_->registry();
    std::string ignored;
    const Fighter* f = reg.try_get<Fighter>(guest);
    const bool drafted = f != nullptr && f->drafted;
    if (target == kNoEntity) {
        if (drafted) {
            sim_.fighters_->draft(guest, false, ignored);
        }
        return;
    }
    if (sim_.health_->incapacitated(guest) || (!drafted && !sim_.fighters_->draft(guest, true, ignored))) {
        return;
    }
    f = reg.try_get<Fighter>(guest);
    if (f != nullptr && f->forcedTarget != target) {
        sim_.fighters_->orderAttack(guest, target, ignored);
    }
}

Entity TravellerSystem::nearestRaider(const Quest& quest, Entity from) const {
    const entt::registry& reg = sim_.things_->registry();
    const Position& at = reg.get<Position>(from);
    Entity best = kNoEntity;
    float bestD = 0.0f;
    for (const Squad& squad : sim_.raids_->state().squads) {
        if (squad.id != quest.squad) {
            continue;
        }
        for (const Entity m : squad.members) {
            if (!travellerAlive(reg, m) || !sim_.things_->spawned(m) || sim_.health_->incapacitated(m)) {
                continue;
            }
            const float d = travellerDistance(at, reg.get<Position>(m));
            if (best == kNoEntity || d < bestD) {
                best = m;
                bestD = d;
            }
        }
    }
    return best;
}

void TravellerSystem::step(Quest& quest, const Def& def) {
    if (now() % kTravellerCheckSeconds != 0 || quest.stepsDone.empty()) {
        return;
    }
    entt::registry& reg = sim_.things_->registry();
    const Entity who = guest(quest);
    if (!travellerAlive(reg, who)) {
        std::string ignored;
        sim_.trade_->adjustGoodwill(quest.faction, static_cast<float>(def.number("goodwillLost", 0.0)), ignored, "a guest of yours died");
        letter(quest, def, "died", false);
        sim_.quests_->finish(quest, QuestState::Failed, "the traveller died");
        return;
    }
    const float reach = static_cast<float>(def.number("helpWithin", 60.0));
    const auto caravanIn = [&](const char* key) {
        quest.deadline = std::min(quest.deadline, now() + static_cast<int64_t>(def.number(key, 1.0) * static_cast<double>(kSecondsPerDay)));
    };
    switch (taskOf(def)) {
        case Task::Stay: break;
        case Task::Hunt: {
            if (quest.stepsDone[0] != 0) {
                break;
            }
            const Entity beast = prey(quest);
            if (!travellerAlive(reg, beast)) {
                quest.stepsDone[0] = 1;
                help(who, kNoEntity);
                caravanIn("afterDays");
                letter(quest, def, "taskDone", true);
                break;
            }
            // They go after it with whoever hunts it: once it is marked for the hunt, bleeding, or somebody of the colony who is
            // under arms is close to it.
            const Health& hurt = reg.get<Health>(beast);
            const AnimalCare* care = sim_.husbandry_->care(beast);
            const Position& at = reg.get<Position>(beast);
            bool hunted = !hurt.injuries.empty() || (care != nullptr && care->markHunt);
            for (const auto [pawn, person, fighter, pos] : reg.view<const Colonist, const Fighter, const Position>().each()) {
                hunted = hunted || (pawn != who && fighter.drafted && sim_.fighters_->factionOf(pawn) == kPlayerFaction && travellerDistance(pos, at) < reach);
            }
            help(who, hunted ? beast : kNoEntity);
            break;
        }
        case Task::Fight: {
            if (quest.stepsDone[0] != 0) {
                break;
            }
            if (!quest.launched) {
                if (now() < quest.launchAt || sim_.quests_->holdLaunch(quest)) {
                    break;
                }
                const Def* side = sim_.defs_->find("Factions", quest.faction);
                std::string foe = side != nullptr ? side->text("rival") : std::string();
                if (sim_.defs_->find("Factions", foe) == nullptr) {
                    foe = def.text("foe", "Drifters");
                }
                std::string error;
                quest.launched = true;
                if (sim_.raids_->startParty(foe, static_cast<int>(def.integer("foes", 2)), error)) {
                    quest.squad = sim_.raids_->state().squads.back().id;
                    letter(quest, def, "foesCome", false);
                }
                break;
            }
            const auto& squads = sim_.raids_->state().squads;
            if (std::none_of(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == quest.squad; })) {
                quest.stepsDone[0] = 1;
                help(who, kNoEntity);
                caravanIn("afterDays");
                letter(quest, def, "taskDone", true);
                break;
            }
            Entity foe = nearestRaider(quest, who);
            if (foe != kNoEntity && travellerDistance(reg.get<Position>(who), reg.get<Position>(foe)) > reach) {
                foe = kNoEntity;  // still far off: let them come
            }
            help(who, foe);
            break;
        }
    }
    if (now() >= quest.deadline) {
        pickUp(quest, def);
    }
}

// Their people pass by: a caravan that trades with the colony and takes the traveller along when it goes.
void TravellerSystem::pickUp(Quest& quest, const Def& def) {
    entt::registry& reg = sim_.things_->registry();
    const Entity who = guest(quest);
    const bool well = taskOf(def) == Task::Stay || quest.stepsDone[0] != 0;
    std::string error;
    help(who, kNoEntity);
    sim_.jobs_->interrupt(who, "leaving");
    reg.remove<WorkSettings, HouseGuest>(who);
    uint32_t visit = 0;
    const bool came = sim_.trade_->startVisit(quest.faction, VisitKind::Caravan, std::string(), -1, visit, error);
    if (!came || !sim_.trade_->joinVisit(visit, who)) {
        // Nobody could come: they set off by themselves.
        sim_.trade_->hostAlone(quest.faction, who, 0.0f);
    }
    if (well) {
        sim_.trade_->adjustGoodwill(quest.faction, static_cast<float>(def.number("goodwill", 2.0)), error, "you took in a traveller");
        std::fill(quest.stepsDone.begin(), quest.stepsDone.end(), static_cast<uint8_t>(1));
    }
    letter(quest, def, well ? (came ? "caravan" : "alone") : "late", well);
    sim_.quests_->finish(quest, well ? QuestState::Completed : QuestState::Failed, well ? "their people came" : "it was left undone");
}

}  // namespace colony
