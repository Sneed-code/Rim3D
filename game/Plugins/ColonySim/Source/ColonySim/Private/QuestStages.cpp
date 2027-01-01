// What a quest does to you on the spot (docs/design/story.md): the attack a step with the goal Fight sends, and the checkpoints that
// are kept just before something that can't be taken back (docs/design/saves.md "Checkpoints").
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace colony {

namespace {

constexpr int64_t kStageNoRoomSeconds = 600;                   // no room for what should come: after this long it stays away
constexpr int64_t kStageStraySeconds = 2 * kSecondsPerHour;    // after this long those who got lost on the way no longer count
constexpr float kStageStrayM = 40.0f;
constexpr int kStageEvery = 10;                                // sim steps between looks at who stands before what
constexpr float kStageNearM = 12.0f;                           // a checkpoint is kept this near to the thing it is about,
constexpr float kStageAgainM = 25.0f;                          // and again only after somebody was this far from it
constexpr int64_t kStageDueSteps = 60 * 30;                    // one that had to wait for a fight to end lapses after this long
constexpr int kStageDanger = 2;                                // from this step of effort on a quest's place is worth one

}  // namespace

// The map the step's place is on, while the main character is on it. Null otherwise.
Sim* Sim::questMap(const Quest& quest, const Def& def, const std::string& path, Site** site) {
    (void)quest;
    const std::string key = def.text((path + "site").c_str());
    const std::optional<SiteStatus> status = siteByKey(key);
    if (!status || !status->mapExists) {
        return nullptr;
    }
    Sim* const map = world_ == nullptr || status->tile == world_->startTile() ? this : otherMap(status->tile);
    for (Site& s : map != nullptr ? map->sites_->sitesForQuests() : sites_->sitesForQuests()) {
        if (s.key == key && site != nullptr) {
            *site = &s;
        }
    }
    return map;
}

// `fight` of a step: `rift` (a Rifts def), `side` (whose they are), `holes`, `nearM` [least, most] from the main character, and
// `share` of the raid points of the quest's effort, `least` out of every hole. True once the ground is open.
bool Sim::sendFight(const Quest& quest, const Def& def, const std::string& path) {
    const std::string at = path + "fight.";
    const Traveller hero = findTraveller();
    Sim* const map = questMap(quest, def, path, nullptr);
    if (map == nullptr || hero.from != map || hero.pawn == kNoEntity) {
        return false;  // it waits for her
    }
    const std::string rift = def.text((at + "rift").c_str());
    const RiftSpec* spec = map->rifts_->spec(rift);
    const int holes = std::max(1, static_cast<int>(def.integer((at + "holes").c_str(), 1)));
    const CellPos here = cellOf(map->things_->registry().get<Position>(hero.pawn));
    const float most = static_cast<float>(def.numberAt((at + "nearM").c_str(), 1, 10.0));
    RiftSystem::Wish wish;
    const float whole = quests_->questPointsFor(quest.effort) * static_cast<float>(def.number((at + "share").c_str(), 1.0));
    wish.points = std::max(whole / static_cast<float>(holes), static_cast<float>(def.number((at + "least").c_str(), 0.0)));
    const FactionId side = map->raids_->factionId(def.text((at + "side").c_str()));
    int opened = 0;
    for (int i = 0; i < holes && spec != nullptr; ++i) {
        const uint64_t pick = splitMix64(settings_.seed ^ (static_cast<uint64_t>(quest.id) << 32) ^ static_cast<uint64_t>(i + 1));
        CellPos where;
        for (const float least : {static_cast<float>(def.numberAt((at + "nearM").c_str(), 0, 4.0)), spec->hole + 1.0f}) {
            std::string why;
            if (map->rifts_->place(here, spec->hole, least, most, pick, where)) {
                opened += map->rifts_->open(rift, static_cast<float>(where.x) + 0.5f, static_cast<float>(where.y) + 0.5f, where.level, kNoEntity, side, wish, why) != 0 ? 1 : 0;
                break;
            }
        }
    }
    return opened > 0 || time_.seconds - quest.stepAt > kStageNoRoomSeconds;
}

bool Sim::fightOver(const Quest& quest, const Def& def, const std::string& path) {
    Sim* const map = questMap(quest, def, path, nullptr);
    if (map == nullptr) {
        return true;
    }
    const std::string at = path + "fight.";
    const std::string rift = def.text((at + "rift").c_str());
    const auto& open = map->rifts_->all();
    if (std::any_of(open.begin(), open.end(), [&](const Rift& r) { return r.def == rift && r.shutAt < 0; })) {
        return false;
    }
    const FactionId side = map->raids_->factionId(def.text((at + "side").c_str()));
    const entt::registry& reg = map->things_->registry();
    std::vector<Position> ours;
    for (const auto [pawn, who, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)who;
        if (map->fighters_->factionOf(pawn) == kPlayerFaction) {
            ours.push_back(pos);
        }
    }
    const bool late = time_.seconds - quest.stepAt > kStageStraySeconds;
    for (const auto [e, thing, health, pos] : reg.view<const Thing, const Health, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || health.dead || map->fighters_->factionOf(e) != side || map->health_->incapacitated(e)) {
            continue;
        }
        const bool near = std::any_of(ours.begin(), ours.end(), [&, px = pos.x, py = pos.y](const Position& p) { return std::hypot(p.x - px, p.y - py) < kStageStrayM; });
        if (!late || near) {
            return false;
        }
    }
    return true;
}

// ---- Checkpoints ------------------------------------------------------------------------------------------------------------

// Somebody is the first to get to a quest's place: a checkpoint, unless it asks for little or says itself where its checkpoint is.
void Sim::arriveAt(const Quest& quest) {
    if (!saveKeeper_ || quest.effort < kStageDanger) {
        return;
    }
    const Def* def = defs_->find("Quests", quest.kind);
    for (size_t i = 0; def != nullptr && i < def->count("steps"); ++i) {
        if (def->flag(("steps." + std::to_string(i) + ".checkpoint").c_str())) {
            return;
        }
    }
    StorySiteState site;
    std::string name;
    if (!quests_->storySite(quest, site, name) && quest.errand.seed != 0) {
        name = quest.errand.placeKey.empty() ? placeName(quest.errand.town) : errands_->placeName(quest.errand.placeKey);
    }
    savePointsDue_.push_back(SavePoint{"before " + (name.empty() ? std::string("you got there") : name), quest.id, -1, time_.steps});
}

void Sim::watchSavePoints() {
    if (!saveKeeper_ || settings_.world.visit || time_.steps % kStageEvery != 0) {
        return;
    }
    const Traveller hero = findTraveller();
    for (const Quest& quest : quests_->state().quests) {
        std::string text;
        const int step = quests_->checkpointStep(quest, text);
        if (step < 0) {
            continue;
        }
        const std::pair<uint32_t, int> key{quest.id, step};
        const auto kept = std::find(savePointsKept_.begin(), savePointsKept_.end(), key);
        const Def& def = *defs_->find("Quests", quest.kind);
        const std::string path = "steps." + std::to_string(step) + ".";
        float away = 0.0f;  // what isn't done by a hand: at once
        if (def.text((path + "goal").c_str()) == "Use") {
            away = 1.0e9f;
            Site* site = nullptr;
            const Sim* map = questMap(quest, def, path, &site);
            if (map != nullptr && site != nullptr && hero.from == map && hero.pawn != kNoEntity) {
                const Position& at = map->things_->registry().get<Position>(hero.pawn);
                const std::string use = def.text((path + "use").c_str());
                for (const SiteUse& u : site->uses) {
                    if (u.id == use) {
                        away = std::hypot(at.x - static_cast<float>(u.cell.x), at.y - static_cast<float>(u.cell.y));
                    }
                }
            }
        }
        if (away <= kStageNearM && kept == savePointsKept_.end()) {
            savePointsKept_.push_back(key);
            if (savePointsSeen_) {  // (a game just loaded stands there already: that is the one it was loaded from)
                savePointsDue_.push_back(SavePoint{std::move(text), quest.id, step, time_.steps});
            }
        } else if (away > kStageAgainM && kept != savePointsKept_.end()) {
            savePointsKept_.erase(kept);
        }
    }
    savePointsSeen_ = true;
}

// Between two steps, before this one's commands are carried out.
void Sim::keepSavePoint() {
    if (!saveKeeper_ || settings_.world.visit || things_->stopped()) {
        return;
    }
    for (const auto& [id, command] : pending_) {
        (void)id;
        const QuestCommand* asked = std::get_if<QuestCommand>(&command);
        if (asked == nullptr || asked->action != "accept") {
            continue;
        }
        for (const Quest& quest : quests_->state().quests) {
            if (quest.id == asked->quest && quest.state == QuestState::Offered && (quest.points > 0.0f || quest.effort >= kStageDanger)) {
                savePointsDue_.push_back(SavePoint{"before you said yes to \"" + quests_->titleOf(quest) + "\"", quest.id, -1, time_.steps});
            }
        }
    }
    if (savePointsDue_.empty()) {
        return;
    }
    const Traveller hero = findTraveller();
    if (hero.pawn == kNoEntity || hero.from->health_->incapacitated(hero.pawn)) {
        savePointsDue_.clear();  // nobody wants to come back to this
        return;
    }
    std::erase_if(savePointsDue_, [&](const SavePoint& p) {
        if (time_.steps - p.at > kStageDueSteps) {
            return true;
        }
        const auto& quests = quests_->state().quests;
        const auto quest = std::find_if(quests.begin(), quests.end(), [&](const Quest& q) { return q.id == p.quest; });
        std::string ignored;
        return quest == quests.end() || (p.step >= 0 && quests_->checkpointStep(*quest, ignored) != p.step);  // too late: it is done
    });
    if (savePointsDue_.empty() || !travellerFight(hero).empty()) {
        return;
    }
    const std::string text = savePointsDue_.back().text;
    savePointsDue_.clear();
    // What was asked for in this very step isn't in it: loaded, the question is open again.
    auto asked = std::move(pending_);
    pending_.clear();
    saveKeeper_(*this, text);
    pending_ = std::move(asked);
}

}  // namespace colony
