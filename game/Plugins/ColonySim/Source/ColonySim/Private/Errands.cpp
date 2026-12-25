// Quests that use the world (docs/design/world-quests.md): what fills a job in, its steps, its choices and what they do.
#include "ColonySim/Errands.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int64_t kErrandEvery = 10;           // game seconds between looks at an errand
constexpr const char* kErrandCargoId = "cargo";  // what its cargo is called at the site
constexpr size_t kErrandMostDue = 6;             // jobs waiting to be offered by people who were pleased

float errandRoll(const Def& def, const char* path, Rng& rng, float fallback) {
    if (def.count(path) < 2) {
        return static_cast<float>(def.number(path, static_cast<double>(fallback)));
    }
    const float low = static_cast<float>(def.numberAt(path, 0));
    return low + rng.unit() * (static_cast<float>(def.numberAt(path, 1)) - low);
}

bool errandHas(const Def& def, const char* list, const std::string& value) {
    for (size_t i = 0; i < def.count(list); ++i) {
        if (def.textAt(list, i) == value) {
            return true;
        }
    }
    return false;
}

std::string errandNumber(int n) {
    std::string digits = std::to_string(std::abs(n));
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) {
        digits.insert(static_cast<size_t>(at), ",");
    }
    return (n < 0 ? "-" : "") + digits;
}

std::string errandAt(const std::string& base, size_t i, const char* field = nullptr) {
    return base + "." + std::to_string(i) + (field != nullptr ? std::string(".") + field : std::string());
}

void errandReplace(std::string& text, const std::string& what, const std::string& with) {
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
        text.replace(at, what.size(), with);
    }
}

// Whether text put in at `at` starts a sentence.
bool errandStarts(const std::string& text, size_t at) {
    while (at > 0 && (text[at - 1] == '"' || text[at - 1] == '\'')) {
        --at;
    }
    if (at == 0 || text[at - 1] == '\n') {
        return true;
    }
    return at >= 2 && text[at - 1] == ' ' && (text[at - 2] == '.' || text[at - 2] == '!' || text[at - 2] == '?');
}

}  // namespace

// ---- Looking things up --------------------------------------------------------------------------------------------------

const Def* ErrandSystem::job(const Quest& quest) const {
    return sim_.defs_->find("Quests", quest.kind);
}

const Def* ErrandSystem::rules() const {
    return sim_.defs_->find("Rules", "ErrandRules");
}

const Def* ErrandSystem::texts() const {
    return sim_.defs_->find("QuestTexts", "QuestTexts");
}

int64_t ErrandSystem::now() const {
    return sim_.time_.seconds;
}

std::vector<ErrandSystem::Town> ErrandSystem::townsNear(int most) const {
    // Towns people can walk to, the nearest first.
    std::vector<Town> out;
    const World* world = sim_.world_.get();
    if (world == nullptr) {
        return out;
    }
    std::vector<int> hops(static_cast<size_t>(world->tileCount()), -1);
    std::vector<int> queue{world->startTile()};
    hops[static_cast<size_t>(queue.front())] = 0;
    for (size_t i = 0; i < queue.size(); ++i) {
        const int at = queue[i];
        const int n = hops[static_cast<size_t>(at)];
        const int settlement = world->tile(at).settlement;
        if (n > 0 && settlement != kNoSettlement) {
            const WorldSettlement& s = world->settlements()[static_cast<size_t>(settlement)];
            const Def* faction = sim_.defs_->find("Factions", s.faction);
            if (faction != nullptr && !faction->flag("secret") && !sim_.caravans_->findPath(world->startTile(), at, 0).empty()) {
                out.push_back(Town{at, s.faction, s.name, n});
            }
        }
        for (int d = 0; d < 8 && n < most; ++d) {
            const int next = world->neighbour(at, d);
            if (next >= 0 && hops[static_cast<size_t>(next)] < 0) {
                hops[static_cast<size_t>(next)] = n + 1;
                queue.push_back(next);
            }
        }
    }
    return out;
}

void markChief(entt::registry& reg, Entity pawn, const Def* faction, const std::string& kind) {
    if (faction == nullptr || kind.empty() || !faction->has("chief") || faction->text("chief.kind") != kind) {
        return;
    }
    if (Colonist* who = reg.try_get<Colonist>(pawn)) {
        who->firstName = faction->text("chief.first", who->firstName);
        who->nickName = faction->text("chief.nick", who->nickName);
        who->lastName = faction->text("chief.last", who->lastName);
    }
    reg.emplace_or_replace<StoryChief>(pawn, StoryChief{faction->defName(), false});
}

bool ErrandSystem::findGuest(uint32_t quest, GuestAt& out) const {
    out = GuestAt{};
    const auto look = [&](Sim& map, int tile) {
        const entt::registry& reg = map.things_->registry();
        for (const auto [e, guest, health] : reg.view<const QuestGuest, const Health>().each()) {
            if (guest.quest != quest) {
                continue;
            }
            out.map = &map;
            out.pawn = e;
            out.dead = health.dead;
            out.onMap = map.things_->spawned(e);
            out.tile = out.onMap ? tile : -1;
            for (const Caravan& c : map.caravans_->caravans()) {
                const bool stands = c.state == CaravanState::Waiting || c.state == CaravanState::Resting;
                if (!out.onMap && stands && std::any_of(c.members.begin(), c.members.end(), [&](const CaravanWalker& w) { return w.pawn == e; })) {
                    out.tile = c.tile;
                }
            }
            return true;
        }
        return false;
    };
    if (look(sim_, sim_.world_ != nullptr ? sim_.world_->startTile() : -1)) {
        return true;
    }
    for (OtherMap& m : sim_.otherMaps_) {
        if (look(*m.sim, m.tile)) {
            return true;
        }
    }
    return false;
}

// ---- Offering -----------------------------------------------------------------------------------------------------------

bool ErrandSystem::canOffer(const Def& job) const {
    if (sim_.world_ == nullptr || sim_.settings_.world.visit || rules() == nullptr || texts() == nullptr) {
        return false;
    }
    const std::string town = job.text("town");
    if (town.empty()) {
        return true;
    }
    const std::vector<Town> towns = townsNear(static_cast<int>(tuned("travel.townHops")));
    return std::any_of(towns.begin(), towns.end(), [&](const Town& t) { return sim_.trade_->hostile(t.faction) == (town == "foe"); });
}

void ErrandSystem::word(Quest& quest, const std::string& slot, const std::string& text) const {
    for (auto& [name, value] : quest.errand.words) {
        if (name == slot) {
            value = text;
            return;
        }
    }
    quest.errand.words.emplace_back(slot, text);
}

std::string ErrandSystem::pickLine(const std::string& path, Rng& rng) const {
    const Def* t = texts();
    const size_t n = t != nullptr ? t->count(path.c_str()) : 0;
    return n > 0 ? t->textAt(path.c_str(), rng.below(static_cast<uint32_t>(n))) : t != nullptr ? t->text(path.c_str()) : std::string();
}

bool ErrandSystem::draw(Quest& quest, const Def& job, const ErrandDue* again, std::string& error) {
    const Def* r = rules();
    const Def* t = texts();
    if (r == nullptr || t == nullptr || !canOffer(job)) {
        error = "nobody within reach has work of that kind";
        return false;
    }
    Errand& e = quest.errand;
    Rng& dice = sim_.rng_;
    e.seed = ((static_cast<uint64_t>(dice.next()) << 32) ^ dice.next()) | 1ULL;
    Rng rng(e.seed);

    // Where: a town, or a place that will be made when the job is taken.
    const std::string town = job.text("town");
    if (!town.empty()) {
        std::vector<Town> towns = townsNear(static_cast<int>(tuned("travel.townHops")));
        std::erase_if(towns, [&](const Town& at) { return sim_.trade_->hostile(at.faction) != (town == "foe"); });
        // Those who asked again want it for their own if they have a town here; else one of the nearest three.
        std::vector<Town> own = towns;
        std::erase_if(own, [&](const Town& at) { return again == nullptr || at.faction != again->giver; });
        const std::vector<Town>& from = town == "friend" && !own.empty() ? own : towns;
        const Town& at = from[rng.below(static_cast<uint32_t>(std::min<size_t>(3, from.size())))];
        e.town = at.tile;
        word(quest, "town", at.name);
        (town == "foe" ? e.foe : e.giver) = at.faction;
    }
    if (job.count("places") > 0) {
        std::vector<std::string> kinds;
        for (size_t i = 0; i < job.count("places"); ++i) {
            kinds.push_back(job.textAt("places", i));
        }
        e.placeKind = pickOften("place.", kinds, rng);
        e.placeKey = "errand." + std::to_string(quest.id);
        std::string name = pickLine("places." + e.placeKind, rng);
        errandReplace(name, "{name}", pickLine("placeNames", rng));
        word(quest, "place", name);
    }
    if (job.count("foes") > 0 && rng.unit() >= static_cast<float>(job.number("nobodyChance", 0.0))) {
        // Whoever is likely in a place of that kind, out of those the job allows.
        const Def* kind = sim_.defs_->find("SiteKinds", e.placeKind);
        std::vector<std::string> can;
        for (size_t i = 0; i < job.count("foes"); ++i) {
            const std::string foe = job.textAt("foes", i);
            if (kind == nullptr || job.flag("anyFoe") || kind->number(("guards." + foe).c_str()) > 0.0) {
                can.push_back(foe);
            }
        }
        e.foe = sim_.raids_->foeNow(can.empty() ? job.textAt("foes", 0) : pickOften("foe.", can, rng));  // not one nobody has met yet
    }

    // Who asks: the town's people, those who were pleased last time, somebody who isn't an enemy, or a stranger.
    if (e.giver.empty() && again != nullptr) {
        e.giver = again->giver;
        e.chain = again->chain;
    } else if (e.giver.empty() && rng.unit() >= tuned("strangers.chance")) {
        std::vector<std::string> givers;
        for (const DefId id : sim_.defs_->idsOfKind("Factions")) {
            const Def& f = sim_.defs_->get(id);
            if (!f.flag("secret") && f.flag("canVisit") && f.defName() != e.foe && !sim_.trade_->hostile(f.defName())) {
                givers.push_back(f.defName());
            }
        }
        if (!givers.empty()) {
            e.giver = givers[rng.below(static_cast<uint32_t>(givers.size()))];
        }
    }
    word(quest, "giver", pickLine("givers." + (e.giver.empty() ? std::string("Stranger") : e.giver), rng));
    word(quest, "foe", pickLine("foes." + (e.foe.empty() ? std::string("None") : e.foe), rng));

    const auto person = [&](uint64_t seed, Colonist& who) {
        std::string ignored;
        return generateColonist(*sim_.defs_, seed, false, who, ignored);
    };
    Colonist who;
    if (person(splitMix64(e.seed ^ 0x67697665ULL), who)) {
        word(quest, "who", who.firstName + " " + who.lastName);
    }
    if (person(splitMix64(e.seed ^ 0x6C656164ULL), who)) {
        word(quest, "leader", who.nickName.empty() ? who.firstName : who.nickName);
    }
    if (const std::string guest = job.text("guest"); !guest.empty()) {
        e.guest.seed = splitMix64(e.seed ^ 0x6775657374ULL);
        e.guest.quest = quest.id;
        if (!person(e.guest.seed, who)) {
            error = "nobody to ask for";
            return false;
        }
        e.guest.first = who.firstName;
        e.guest.nick = who.nickName;
        e.guest.last = who.lastName;
        e.guest.female = who.female;
        word(quest, "guest", who.nickName.empty() ? who.firstName : who.nickName);
        word(quest, "guestFull", who.firstName + " " + who.lastName);
        word(quest, "he", who.female ? "she" : "he");
        word(quest, "him", who.female ? "her" : "him");
        word(quest, "his", who.female ? "her" : "his");
    }
    if (const size_t n = job.count("cargo"); n > 0) {
        const std::string at = errandAt("cargo", rng.below(static_cast<uint32_t>(n)));
        e.cargo = job.text((at + ".thing").c_str());
        e.cargoCount = std::max(1, static_cast<int>(std::lround(errandRoll(job, (at + ".count").c_str(), rng, 1.0f) * tuned("cargo.factor"))));
        word(quest, "cargo", countText(e.cargo, e.cargoCount));
    }

    // How hard, and what for.
    const float chained = 1.0f + static_cast<float>(r->number("chainBonus", 0.15)) * static_cast<float>(std::min(e.chain, 4));
    quest.points = std::min(sim_.quests_->rollPoints(quest.effort) * chained, std::max(35.0f, tuned("enemies.most")));
    quest.faction = e.foe;
    e.goodwill = e.giver.empty() ? 0.0f : std::round(errandRoll(job, "goodwill", rng, 8.0f));
    float value = 0.0f;
    const size_t curve = r->count("rewardCurve");
    for (size_t i = 0; i < curve; ++i) {
        const float px = static_cast<float>(r->numberAt(errandAt("rewardCurve", i).c_str(), 0));
        const float py = static_cast<float>(r->numberAt(errandAt("rewardCurve", i).c_str(), 1));
        if (quest.points <= px || i + 1 == curve) {
            const float ox = i > 0 ? static_cast<float>(r->numberAt(errandAt("rewardCurve", i - 1).c_str(), 0)) : 0.0f;
            const float oy = i > 0 ? static_cast<float>(r->numberAt(errandAt("rewardCurve", i - 1).c_str(), 1)) : 0.0f;
            value = oy + (py - oy) * std::clamp((quest.points - ox) / std::max(1.0f, px - ox), 0.0f, 1.0f);
            break;
        }
    }
    value *= static_cast<float>(job.number("payFactor", 1.0)) * chained;
    if (job.count("prizes") > 0) {
        setPrize(quest, job, value, rng);
    } else {
        setPay(quest, value * tuned("pay.factor"), rng);
    }
    drawTwist(quest, job, rng);
    quest.stepsDone.assign(job.count("steps"), 0);
    quest.stepsHave.assign(job.count("steps"), 0);
    return true;
}

// Silver, and often some of it in goods.
void ErrandSystem::setPay(Quest& quest, float value, Rng& rng) const {
    const Def* r = rules();
    quest.rewards.clear();
    float silver = value;
    const size_t n = r->count("goods");
    if (n > 0 && rng.unit() < tuned("pay.goodsChance")) {
        const std::string at = errandAt("goods", rng.below(static_cast<uint32_t>(n)));
        const std::string thing = r->text((at + ".thing").c_str());
        const Def* def = sim_.defs_->find("Things", thing);
        const float each = def != nullptr ? static_cast<float>(def->number("stats.marketValue", 0.0)) : 0.0f;
        const float share = 0.25f + 0.5f * rng.unit();
        const int count = each > 0.0f ? std::min(static_cast<int>(value * share / each), static_cast<int>(r->integer((at + ".most").c_str(), 100))) : 0;
        if (count > 0) {
            quest.rewards.push_back(Quest::Reward{thing, count});
            silver -= static_cast<float>(count) * each;
        }
    }
    const int coins = static_cast<int>(silver / 10.0f) * 10;
    if (coins > 0) {
        quest.rewards.insert(quest.rewards.begin(), Quest::Reward{"Silver", coins});
    }
}

// A trade: one good thing for the goods, with silver on top when they are worth more than it.
void ErrandSystem::setPrize(Quest& quest, const Def& job, float value, Rng& rng) const {
    const Def* cargo = sim_.defs_->find("Things", quest.errand.cargo);
    const float worth = cargo != nullptr ? static_cast<float>(cargo->number("stats.marketValue", 1.0)) * static_cast<float>(quest.errand.cargoCount) : 0.0f;
    const std::string thing = job.text((errandAt("prizes", rng.below(static_cast<uint32_t>(job.count("prizes")))) + ".thing").c_str());
    const Def* prize = sim_.defs_->find("Things", thing);
    const float each = prize != nullptr ? static_cast<float>(prize->number("stats.marketValue", 0.0)) : 0.0f;
    quest.rewards.clear();
    word(quest, "prize", countText(thing, 1));
    const float factor = tuned("pay.factor");
    if (factor > 0.0f) {
        quest.rewards.push_back(Quest::Reward{thing, 1});
    }
    const int coins = static_cast<int>(((worth + 0.5f * value) * factor - each) / 10.0f) * 10;
    if (coins > 0) {
        quest.rewards.insert(quest.rewards.begin(), Quest::Reward{"Silver", coins});
    }
}

float ErrandSystem::tuned(const std::string& key) const {
    return sim_.quests_->tuned(key);
}

// One of these, each as often as the tuning menu says; all alike when it says none of them.
std::string ErrandSystem::pickOften(const std::string& knob, const std::vector<std::string>& from, Rng& rng) const {
    float total = 0.0f;
    for (const std::string& name : from) {
        total += std::max(0.0f, tuned(knob + name));
    }
    if (total <= 0.0f) {
        return from[rng.below(static_cast<uint32_t>(from.size()))];
    }
    float pick = rng.unit() * total;
    std::string last;
    for (const std::string& name : from) {
        const float weight = std::max(0.0f, tuned(knob + name));
        if (weight <= 0.0f) {
            continue;
        }
        last = name;
        if (pick < weight) {
            break;
        }
        pick -= weight;
    }
    return last;
}

// The chance an effect of a choice happens, and how much goodwill it moves, as tuned: the hint and the deed ask the same.
double ErrandSystem::effectChance(const Def& def, const std::string& effect) const {
    const std::string what = def.text((effect + ".do").c_str());
    const double chance = def.number((effect + ".chance").c_str(), 1.0);
    return std::clamp(chance * static_cast<double>(what == "raid" ? tuned("raids.chance") : what == "next" ? tuned("again.chance") : 1.0f), 0.0, 1.0);
}

float ErrandSystem::effectGoodwill(const Quest& quest, const Def& def, const std::string& effect) const {
    const float change = static_cast<float>(def.number((effect + ".amount").c_str(), 0.0)) + (def.flag((effect + ".asked").c_str()) ? quest.errand.goodwill : 0.0f);
    return change * tuned(change > 0.0f ? "goodwill.gain" : "goodwill.loss");
}

int ErrandSystem::effectXp(const Def& def, const std::string& effect) const {
    return static_cast<int>(std::lround(def.number((effect + ".amount").c_str(), 0.0) * static_cast<double>(tuned("xp.factor"))));
}

void ErrandSystem::drawTwist(Quest& quest, const Def& job, Rng& rng) const {
    Errand& e = quest.errand;
    if (rng.unit() >= tuned("twists.chance")) {
        return;
    }
    std::vector<std::string> can;
    for (const DefId id : sim_.defs_->idsOfKind("ErrandTwists")) {
        const Def& twist = sim_.defs_->get(id);
        const bool foeFits = twist.count("foes") == 0 || errandHas(twist, "foes", e.foe);
        if (errandHas(twist, "jobs", job.defName()) && foeFits && tuned("twist." + twist.defName()) > 0.0f && !(twist.flag("needsGiver") && e.giver.empty())) {
            can.push_back(twist.defName());
        }
    }
    if (!can.empty()) {
        e.twist = pickOften("twist.", can, rng);
    }
}

void ErrandSystem::nameplace(const std::string& key, const std::string& name) {
    std::vector<ErrandPlace>& places = sim_.quests_->state().errandPlaces;
    if (std::none_of(places.begin(), places.end(), [&](const ErrandPlace& p) { return p.key == key; })) {
        places.push_back(ErrandPlace{key, name});
    }
}

bool ErrandSystem::accept(Quest& quest, std::string& error) {
    const Def* def = job(quest);
    Errand& e = quest.errand;
    if (def == nullptr || sim_.world_ == nullptr) {
        error = "there is no way to do that job here";
        return false;
    }
    Rng rng(splitMix64(e.seed ^ 0x616363657074ULL));
    int tile = e.town;
    if (!e.placeKey.empty()) {
        SiteAsk ask;
        ask.key = e.placeKey;
        ask.kind = e.placeKind;
        ask.minHops = std::max(1, static_cast<int>(std::lround(static_cast<float>(def->numberAt("hops", 0, 1)) * tuned("travel.factor"))));
        ask.maxHops = std::max(ask.minHops, static_cast<int>(std::lround(static_cast<float>(def->numberAt("hops", 1, 4)) * tuned("travel.factor"))));
        ask.points = quest.points;
        ask.guards = def->flag("empty") || e.foe.empty() ? "None" : e.foe;
        if (errandHas(*def, "steps", "Take")) {
            ask.items.push_back(SiteAsk::Item{kErrandCargoId, e.cargo, e.cargoCount});
        }
        if (def->text("guest") == "held") {
            ask.captives.push_back(e.guest);
            ask.captiveSide = e.giver;
        }
        if (def->flag("leader")) {
            for (const auto& [slot, text] : e.words) {
                ask.leader = slot == "leader" ? text : ask.leader;
            }
        }
        // The papers to be read there: one trail of the job's, from the way in to the deepest room.
        const Def* t = texts();
        const std::string trails = "jobs." + quest.kind + ".trails";
        if (const size_t n = t != nullptr ? t->count(trails.c_str()) : 0; n > 0) {
            const std::string trail = errandAt(trails, rng.below(static_cast<uint32_t>(n)));
            for (size_t i = 0; i < t->count(trail.c_str()); ++i) {
                ask.clues.push_back(SiteAsk::Clue{"clue" + std::to_string(i), std::string(), fill(quest, t->textAt(trail.c_str(), i))});
            }
        }
        if (!sim_.askSite(ask, error)) {
            return false;
        }
        const std::optional<SiteStatus> made = sim_.siteByKey(e.placeKey);
        tile = made ? made->tile : -1;
        std::string name;
        for (const auto& [slot, text] : e.words) {
            name = slot == "place" ? text : name;
        }
        nameplace(e.placeKey, name);
    }
    if (def->text("guest") == "arrives") {
        std::vector<CellPos> cells;
        if (!sim_.quests_->edgeCells(2, cells) || sim_.makeQuestGuest(cells.front(), e.guest) == kNoEntity) {
            error = "nobody could reach the colony";
            return false;
        }
        e.guestOut = true;
    }
    if (errandHas(*def, "steps", "CargoTown") && !def->flag("bring")) {
        Quest parcel;
        parcel.rewards.push_back(Quest::Reward{e.cargo, e.cargoCount});
        if (!sim_.quests_->pay(parcel)) {
            error = "there is no room to put the goods down";
            return false;
        }
    }
    // Time to get there and back at a loaded walk, and what the job itself allows.
    const double trip = tile >= 0 ? sim_.caravans_->travelSeconds(sim_.world_->startTile(), tile, 1.0) : 0.0;
    quest.deadline = now() + static_cast<int64_t>(errandRoll(*def, "days", rng, 8.0f) * tuned("time.factor") * static_cast<float>(kSecondsPerDay)) + static_cast<int64_t>(2.0 * std::max(0.0, trip));
    return true;
}

// ---- Steps --------------------------------------------------------------------------------------------------------------

int ErrandSystem::cargoAtHome(const Quest& quest) const {
    return sim_.trade_->colonyHas(quest.errand.cargo);
}

int ErrandSystem::cargoAtTown(const Quest& quest) const {
    const Errand& e = quest.errand;
    const DefId def = sim_.defs_->idOf("Things", e.cargo);
    int n = 0;
    for (const Caravan& c : sim_.caravans_->caravans()) {
        if (c.tile != e.town || (c.state != CaravanState::Waiting && c.state != CaravanState::Resting)) {
            continue;
        }
        const entt::registry& reg = sim_.things_->registry();
        for (const Entity item : c.items) {
            const StackCount* stack = reg.valid(item) ? reg.try_get<StackCount>(item) : nullptr;
            n += stack != nullptr && reg.get<Thing>(item).def == def ? stack->count : 0;
        }
    }
    if (const Sim* there = sim_.otherMap(e.town)) {
        n += there->trade_->colonyHas(e.cargo);
    }
    return n;
}

int ErrandSystem::takeFrom(Sim& map, const std::string& thing, int count, int tile) {
    const DefId def = sim_.defs_->idOf("Things", thing);
    entt::registry& reg = map.things_->registry();
    std::vector<Entity> stacks;
    if (tile < 0) {
        for (const auto [e, t, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
            (void)pos;
            if (t.category == ThingCategory::Item && t.def == def) {
                stacks.push_back(e);
            }
        }
        std::sort(stacks.begin(), stacks.end());
    } else {
        for (const Caravan& c : map.caravans_->caravans()) {
            for (const Entity item : c.items) {
                if (c.tile == tile && reg.valid(item) && reg.all_of<StackCount>(item) && reg.get<Thing>(item).def == def) {
                    stacks.push_back(item);
                }
            }
        }
    }
    int taken = 0;
    for (const Entity item : stacks) {
        if (taken >= count) {
            break;
        }
        StackCount& stack = reg.get<StackCount>(item);
        const int n = std::min(stack.count, count - taken);
        taken += n;
        if (n < stack.count) {
            stack.count -= n;
            continue;
        }
        if (tile >= 0) {
            map.caravans_->forget(item);
        }
        map.things_->destroy(item);
    }
    return taken;
}

int ErrandSystem::takeCargo(const Quest& quest, int count) {
    const Errand& e = quest.errand;
    const Def* def = job(quest);
    if (def == nullptr || !errandHas(*def, "steps", "CargoTown")) {
        return takeFrom(sim_, e.cargo, count, -1);
    }
    int taken = takeFrom(sim_, e.cargo, count, e.town);
    if (Sim* there = taken < count ? sim_.otherMap(e.town) : nullptr) {
        taken += takeFrom(*there, e.cargo, count - taken, -1);
    }
    return taken;
}

int ErrandSystem::stepNeed(const Quest& quest, const std::string& goal) const {
    if (goal == "HaveHome" || goal == "CargoTown") {
        return quest.errand.cargoCount;
    }
    if (goal == "Read") {
        const Def* t = texts();
        const std::string trail = "jobs." + quest.kind + ".trails.0";
        return t != nullptr ? std::max(1, static_cast<int>(t->count(trail.c_str()))) : 1;
    }
    return 1;
}

int ErrandSystem::stepHave(Quest& quest, const std::string& goal, size_t step) {
    const Errand& e = quest.errand;
    const int home = sim_.world_ != nullptr ? sim_.world_->startTile() : -1;
    if (goal == "HaveHome") {
        return cargoAtHome(quest);
    }
    if (goal == "CargoTown") {
        return cargoAtTown(quest);
    }
    if (goal == "BringHome" || goal == "GuestTown") {
        GuestAt at;
        return findGuest(quest.id, at) && !at.dead && at.tile == (goal == "BringHome" ? home : e.town) && (goal == "GuestTown" || at.onMap) ? 1 : 0;
    }
    if (goal == "Break") {
        // The town's people beaten down to a third of what they were, or gone.
        const Sim* there = sim_.otherMap(e.town);
        if (there == nullptr) {
            return 0;
        }
        for (const Visit& v : there->trade_->state().visits) {
            if (v.kind == VisitKind::Settlement && v.range > 0) {  // not its market
                return v.phase == VisitPhase::Defending && static_cast<int>(v.members.size()) * 3 <= v.started ? 1 : 0;
            }
        }
        return 1;
    }
    const std::optional<SiteStatus> site = sim_.siteByKey(e.placeKey);
    if (!site) {
        return 0;
    }
    if (goal == "Free") {
        return site->captivesFreed;
    }
    if (goal == "Take") {
        return std::find(site->itemsTaken.begin(), site->itemsTaken.end(), kErrandCargoId) != site->itemsTaken.end() ? 1 : 0;
    }
    if (goal == "Clear") {
        return site->cleared ? 1 : 0;
    }
    if (goal == "Read") {
        return static_cast<int>(site->cluesRead.size());
    }
    if (goal != "Hold") {
        return 0;
    }
    // Hold it: they come an hour or two after the player's people get there, and it is held if any of them still stand at the end.
    Sim* there = site->tile == home ? &sim_ : sim_.otherMap(site->tile);
    if (there == nullptr || quest.stepsDone[step] != 0) {
        return quest.stepsDone[step];
    }
    if (!quest.launched) {
        if (quest.launchAt == 0 && site->found) {
            Rng rng(splitMix64(e.seed ^ 0x686F6C64ULL));
            quest.launchAt = now() + static_cast<int64_t>((1.0f + rng.unit()) * static_cast<float>(kSecondsPerHour));
        }
        if (quest.launchAt > 0 && now() >= quest.launchAt && !sim_.homeAttacked()) {
            quest.launched = true;
            std::string ignored;
            const size_t before = there->raids_->state().squads.size();
            if (!there->raids_->startRaid(e.foe, quest.points, -1, ignored) || there->raids_->state().squads.size() <= before) {
                return 1;  // nobody could come
            }
            quest.squad = there->raids_->state().squads.back().id;
        }
        return 0;
    }
    const auto& squads = there->raids_->state().squads;
    if (std::any_of(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == quest.squad; })) {
        return 0;
    }
    const entt::registry& reg = there->things_->registry();
    for (const auto [pawn, who, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)who;
        (void)pos;
        if (there->fighters_->factionOf(pawn) == kPlayerFaction && !there->health_->incapacitated(pawn)) {
            return 1;
        }
    }
    return -1;
}

void ErrandSystem::step(Quest& quest) {
    if (now() % kErrandEvery != 0) {
        return;
    }
    const Def* def = job(quest);
    Errand& e = quest.errand;
    if (def == nullptr || e.seed == 0 || quest.stepsDone.size() != def->count("steps")) {
        sim_.quests_->finish(quest, QuestState::Expired, "the job is gone");  // the data changed under it
        return;
    }
    const std::optional<SiteStatus> site = e.placeKey.empty() ? std::nullopt : sim_.siteByKey(e.placeKey);
    if (!e.placeKey.empty() && (!site || (!site->mapExists && sim_.otherMap(site->tile) != nullptr))) {
        failed(quest, "gone");  // nothing fits on that tile's map after all: nobody's fault
        return;
    }
    if (site && site->captivesFreed > 0 && !e.guestOut) {
        e.guestOut = true;
        letter(quest, line(quest, "jobs." + quest.kind + ".freed"), true);
    }
    if (e.guest.seed != 0) {
        GuestAt at;
        if ((site && site->captivesDead > 0) || (e.guestOut && (!findGuest(quest.id, at) || at.dead))) {
            failed(quest, "lost");
            return;
        }
    }
    // An answer that never comes is the first one that can be given.
    if (!e.decision.empty() && now() >= e.decideBy) {
        std::string error;
        for (const ErrandOption& option : options(quest)) {
            if (option.whyNot.empty() && choose(quest, option.id, error)) {
                return;
            }
        }
        failed(quest, "late");
        return;
    }
    if (e.decision == "ending") {
        return;  // the work is done: no clock on it but the answer's
    }
    if (now() >= quest.deadline) {
        failed(quest, "late");
        return;
    }
    bool all = true;
    for (size_t i = 0; i < quest.stepsDone.size() && all; ++i) {
        const std::string goal = def->textAt("steps", i);
        if (quest.stepsDone[i] == 0) {
            const int have = stepHave(quest, goal, i);
            if (have < 0) {
                failed(quest, "lost");
                return;
            }
            const int need = stepNeed(quest, goal);
            quest.stepsHave[i] = std::min(have, need);
            quest.stepsDone[i] = have >= need ? 1 : 0;
        }
        all = quest.stepsDone[i] != 0;
    }
    if (!e.decision.empty()) {
        return;
    }
    if (all) {
        e.twist.clear();
        open(quest, "ending");
        return;
    }
    const Def* twist = e.twist.empty() ? nullptr : sim_.defs_->find("ErrandTwists", e.twist);
    if (twist == nullptr) {
        return;
    }
    if (e.twistAt == 0) {
        const std::string when = twist->text("when", "accepted");
        const bool go = when == "accepted" || (when == "entered" && site && site->entered) || (when == "guest" && e.guestOut) ||
                        (when == "taken" && site && !site->itemsTaken.empty());
        if (go) {
            Rng rng(splitMix64(e.seed ^ 0x7477697374ULL));
            e.twistAt = now() + 1 + static_cast<int64_t>(errandRoll(*twist, "hours", rng, 0.0f) * static_cast<float>(kSecondsPerHour));
        }
    } else if (now() >= e.twistAt) {
        const std::vector<ErrandOption> can = [&] { e.decision = "twist"; return options(quest); }();
        e.decision.clear();
        // Told only while it still means something: there must be more to choose than letting it be.
        if (std::count_if(can.begin(), can.end(), [](const ErrandOption& o) { return o.whyNot.empty(); }) >= 2) {
            open(quest, "twist");
        } else {
            e.twist.clear();
        }
    }
}

void ErrandSystem::stepAll() {
    if (now() % kErrandEvery != 0) {
        return;
    }
    QuestSystemState& state = sim_.quests_->state();
    for (size_t i = 0; i < state.errandRaids.size();) {
        if (now() < state.errandRaids[i].at || sim_.homeBusy()) {
            ++i;
            continue;
        }
        const ErrandRaid raid = state.errandRaids[i];
        state.errandRaids.erase(state.errandRaids.begin() + static_cast<std::ptrdiff_t>(i));
        std::string ignored;
        sim_.raids_->startRaid(raid.faction, std::max(35.0f, sim_.raids_->threatPoints() * raid.share * tuned("raids.strength")), -1, ignored);
    }
    for (size_t i = 0; i < state.errandsDue.size();) {
        if (now() < state.errandsDue[i].at) {
            ++i;
            continue;
        }
        const ErrandDue due = state.errandsDue[i];
        state.errandsDue.erase(state.errandsDue.begin() + static_cast<std::ptrdiff_t>(i));
        std::vector<std::string> kinds;
        for (const std::string& kind : sim_.quests_->available()) {
            const Def* def = sim_.defs_->find("Quests", kind);
            if (def->text("questType") == "Errand" && (due.job.empty() || kind == due.job)) {
                kinds.push_back(kind);
            }
        }
        uint32_t id = 0;
        std::string ignored;
        if (!kinds.empty() && !(!due.giver.empty() && sim_.trade_->hostile(due.giver)) &&
            sim_.quests_->offerKind(kinds[sim_.rng_.below(static_cast<uint32_t>(kinds.size()))], &due, id, ignored)) {
            if (const Quest* made = sim_.quests_->find(id)) {
                letter(*made, line(*made, "again") + " " + offerText(*made), true);
            }
        }
    }
    if (now() % kSecondsPerHour != 0) {
        return;
    }
    // Guests on their way off for good: helped along when they got up again, and gone after a few days whatever happens.
    const auto walkOff = [&](Sim& map) {
        std::vector<Entity> leaving;
        for (const auto [e, guest] : map.things_->registry().view<const QuestGuest>().each()) {
            if (guest.leaving) {
                leaving.push_back(e);
            }
        }
        std::sort(leaving.begin(), leaving.end());
        for (const Entity e : leaving) {
            if (now() - map.things_->registry().get<QuestGuest>(e).since > 3 * kSecondsPerDay) {
                removePawn(map, e);
            } else {
                map.prisoners_->letGo(e);
            }
        }
    };
    walkOff(sim_);
    for (OtherMap& m : sim_.otherMaps_) {
        walkOff(*m.sim);
    }
}

// ---- Choices ------------------------------------------------------------------------------------------------------------

void ErrandSystem::open(Quest& quest, const char* which) {
    Errand& e = quest.errand;
    e.decision = which;
    e.decideBy = now() + static_cast<int64_t>(rules()->number(e.decision == "twist" ? "twistHours" : "endingHours", 24.0) * static_cast<double>(kSecondsPerHour));
    letter(quest, nowText(quest), false);
    sim_.quests_->emit(EventType::QuestChoice, quest, title(quest).c_str());
}

const Def* ErrandSystem::optionList(const Quest& quest, std::string& path) const {
    path = quest.errand.decision == "twist" ? "options" : "endings";
    return quest.errand.decision == "twist" ? sim_.defs_->find("ErrandTwists", quest.errand.twist) : quest.errand.decision == "ending" ? job(quest) : nullptr;
}

std::vector<ErrandOption> ErrandSystem::options(const Quest& quest) const {
    std::vector<ErrandOption> out;
    std::vector<bool> off;
    std::string path;
    const Def* def = optionList(quest, path);
    if (def == nullptr) {
        return out;
    }
    const std::string words = quest.errand.decision == "twist" ? "twists." + quest.errand.twist + ".options." : "jobs." + quest.kind + ".endings.";
    for (size_t i = 0; i < def->count(path.c_str()); ++i) {
        ErrandOption option;
        option.id = def->text(errandAt(path, i, "id").c_str());
        option.label = line(quest, words + option.id + ".label");
        const std::string effects = errandAt(path, i, "effects");
        option.does = tell(quest, *def, effects);
        option.whyNot = whyNot(quest, *def, effects);
        off.push_back(quest.errand.decision == "ending" && tuned("ending." + quest.kind + "." + option.id) <= 0.0f);
        out.push_back(std::move(option));
    }
    // Endings switched off in the tuning menu are left out, unless nothing that can be done would be left.
    size_t open = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        open += !off[i] && out[i].whyNot.empty() ? 1 : 0;
    }
    for (size_t i = out.size(); open > 0 && i-- > 0;) {
        if (off[i]) {
            out.erase(out.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    return out;
}

float ErrandSystem::payValue(const Quest& quest) const {
    float value = 0.0f;
    for (const Quest::Reward& reward : quest.rewards) {
        const Def* def = sim_.defs_->find("Things", reward.thing);
        value += static_cast<float>(reward.count) * (def != nullptr ? static_cast<float>(def->number("stats.marketValue", 1.0)) : 0.0f);
    }
    return value;
}

int ErrandSystem::silverWorth(const Quest& quest, double share) const {
    return std::max(10, static_cast<int>(std::lround(static_cast<double>(payValue(quest)) * share / 10.0)) * 10);
}

std::string ErrandSystem::countText(const std::string& thing, int count) const {
    const Def* def = sim_.defs_->find("Things", thing);
    const std::string label = def != nullptr ? def->label() : thing;
    return thing == "Silver" || thing == "Gold" || thing == "Jade" ? errandNumber(count) + " " + label : count == 1 ? "one " + label : label + " x" + errandNumber(count);
}

std::string ErrandSystem::payText(const Quest& quest, float factor) const {
    std::string out;
    for (const Quest::Reward& reward : quest.rewards) {
        const int n = static_cast<int>(std::lround(static_cast<float>(reward.count) * factor));
        if (n > 0) {
            out += (out.empty() ? "" : " and ") + countText(reward.thing, n);
        }
    }
    return out;
}

std::string ErrandSystem::whyNot(const Quest& quest, const Def& def, const std::string& effects) const {
    const Errand& e = quest.errand;
    const auto say = [&](const char* what) { return line(quest, std::string("cannot.") + what); };
    for (size_t i = 0; i < def.count(effects.c_str()); ++i) {
        const std::string what = def.text(errandAt(effects, i, "do").c_str());
        if (what == "cost" && sim_.trade_->silverOnMap() < silverWorth(quest, def.number(errandAt(effects, i, "share").c_str(), 0.2))) {
            return say("cost");
        }
        if (what == "guards") {
            const std::optional<SiteStatus> site = sim_.siteByKey(e.placeKey);
            if ((site && !errandHas(*job(quest), "steps", "Hold") && site->manned) || quest.launched) {
                return say("guards");
            }
        }
        if (what == "cargo") {
            const int need = static_cast<int>(std::ceil(static_cast<double>(e.cargoCount) * def.number(errandAt(effects, i, "share").c_str(), 1.0)));
            const bool town = errandHas(*job(quest), "steps", "CargoTown");
            if ((town ? std::max(cargoAtTown(quest), cargoAtHome(quest)) : cargoAtHome(quest)) < need) {
                return say("cargo");
            }
        }
        if (what == "claim") {
            const std::optional<SiteStatus> site = sim_.siteByKey(e.placeKey);
            if (!site || !site->cleared || site->claimed) {
                return say("claim");
            }
        }
    }
    return std::string();
}

std::string ErrandSystem::tell(const Quest& quest, const Def& def, const std::string& effects) const {
    const Errand& e = quest.errand;
    const Def* side = sim_.defs_->find("Factions", e.giver);
    std::string out;
    for (size_t i = 0; i < def.count(effects.c_str()); ++i) {
        const std::string what = def.text(errandAt(effects, i, "do").c_str());
        const auto number = [&](const char* field, double fallback) { return def.number(errandAt(effects, i, field).c_str(), fallback); };
        std::string key = what;
        std::string n;
        if (what == "pay") {
            const float factor = e.payFactor * static_cast<float>(number("factor", 1.0));
            n = payText(quest, factor);
            key = n.empty() ? "payNone" : e.decision == "ending" ? "payNow" : "payLater";
        } else if (what == "goodwill") {
            const int change = static_cast<int>(std::lround(effectGoodwill(quest, def, effects + "." + std::to_string(i))));
            if (e.giver.empty() || change == 0) {
                continue;
            }
            n = std::string(change > 0 ? "+" : "") + std::to_string(change);
        } else if (what == "cost" || what == "silver") {
            n = errandNumber(silverWorth(quest, number("share", 0.2)));
        } else if (what == "guards") {
            const double factor = number("factor", 1.0);
            key = factor <= 0.0 ? "guardsNone" : factor < 1.0 ? "guardsFewer" : "guardsMore";
        } else if (what == "cargo") {
            n = countText(e.cargo, static_cast<int>(std::ceil(static_cast<double>(e.cargoCount) * number("share", 1.0))));
        } else if (what == "days") {
            const double days = number("amount", 0.0);
            key = days < 0.0 ? "daysFewer" : "daysMore";
            n = std::to_string(static_cast<int>(std::lround(std::abs(days))));
        } else if (what == "xp") {
            const int gained = effectXp(def, effects + "." + std::to_string(i));
            if (gained <= 0) {
                continue;
            }
            n = std::to_string(gained);
        }
        std::string told = line(quest, "tells." + key);
        errandReplace(told, "{n}", n);
        errandReplace(told, "{side}", side != nullptr ? side->label() : std::string());
        if (told.empty()) {
            continue;
        }
        const double chance = effectChance(def, effects + "." + std::to_string(i));
        if (chance <= 0.0) {
            continue;
        }
        if (chance < 1.0) {
            std::string maybe = line(quest, "tells.chance");
            errandReplace(maybe, "{n}", std::to_string(std::clamp(static_cast<int>(std::lround(chance * 10.0)), 1, 9)));
            errandReplace(maybe, "{what}", told);
            told = maybe;
        }
        out += (out.empty() ? "" : " ") + told;
    }
    return out;
}

bool ErrandSystem::choose(Quest& quest, const std::string& option, std::string& error) {
    std::string path;
    const Def* def = optionList(quest, path);
    Errand& e = quest.errand;
    for (size_t i = 0; def != nullptr && i < def->count(path.c_str()); ++i) {
        if (def->text(errandAt(path, i, "id").c_str()) != option) {
            continue;
        }
        const std::string effects = errandAt(path, i, "effects");
        error = whyNot(quest, *def, effects);
        if (!error.empty()) {
            return false;
        }
        const bool ending = e.decision == "ending";
        const std::string words = ending ? "jobs." + quest.kind + ".endings." + option : "twists." + e.twist + ".options." + option;
        bool over = ending;
        bool well = ending;
        for (size_t k = 0; k < def->count(effects.c_str()); ++k) {
            const std::string what = def->text(errandAt(effects, k, "do").c_str());
            over = over || what == "end" || what == "lose";
            well = (well || what == "end") && what != "lose";
        }
        apply(quest, *def, effects);
        e.decision.clear();
        e.decideBy = 0;
        e.twist.clear();
        if (over) {
            end(quest, well, words);
        } else {
            letter(quest, line(quest, words + ".told"), false);
        }
        return true;
    }
    error = "there is no such choice";
    return false;
}

void ErrandSystem::apply(Quest& quest, const Def& def, const std::string& effects) {
    Errand& e = quest.errand;
    Rng rng(splitMix64(e.seed ^ static_cast<uint64_t>(now()) ^ (static_cast<uint64_t>(quest.id) << 40)));
    QuestSystemState& state = sim_.quests_->state();
    std::string ignored;
    for (size_t i = 0; i < def.count(effects.c_str()); ++i) {
        const std::string what = def.text(errandAt(effects, i, "do").c_str());
        const auto number = [&](const char* field, double fallback) { return def.number(errandAt(effects, i, field).c_str(), fallback); };
        if (static_cast<double>(rng.unit()) >= effectChance(def, effects + "." + std::to_string(i))) {
            continue;
        }
        if (what == "pay") {
            e.payFactor *= static_cast<float>(number("factor", 1.0));
        } else if (what == "goodwill") {
            const float change = effectGoodwill(quest, def, effects + "." + std::to_string(i));
            if (!e.giver.empty() && change != 0.0f) {
                sim_.trade_->adjustGoodwill(e.giver, change, ignored, title(quest));
            }
        } else if (what == "raid") {
            // Machines and insects hold no grudge: then it is somebody who heard of it.
            const Def* foe = sim_.defs_->find("Factions", def.flag(errandAt(effects, i, "giver").c_str()) ? e.giver : e.foe);
            const float hours = 6.0f + rng.unit() * static_cast<float>(number("hours", 30.0));
            state.errandRaids.push_back(ErrandRaid{foe != nullptr && foe->count("pawnKinds") > 0 ? foe->defName() : sim_.raids_->foeNow("Pirate"), static_cast<float>(number("share", 0.7)),
                                                   now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour))});
        } else if (what == "guards") {
            const float factor = static_cast<float>(number("factor", 1.0));
            quest.points = std::max(35.0f, quest.points * factor);
            if (const Def* own = job(quest); !e.placeKey.empty() && own != nullptr && !own->flag("empty")) {
                sim_.changeSiteGuards(e.placeKey, factor);
            }
        } else if (what == "xp") {
            if (sim_.quests_->xpGiver_) {
                sim_.quests_->xpGiver_(effectXp(def, effects + "." + std::to_string(i)));
            }
        } else if (what == "cost") {
            takeFrom(sim_, "Silver", silverWorth(quest, number("share", 0.2)), -1);
        } else if (what == "silver") {
            Quest extra;
            extra.rewards.push_back(Quest::Reward{"Silver", silverWorth(quest, number("share", 0.2))});
            sim_.quests_->pay(extra);
        } else if (what == "cargo") {
            takeCargo(quest, static_cast<int>(std::ceil(static_cast<double>(e.cargoCount) * number("share", 1.0))));
        } else if (what == "guestLeaves") {
            guestLeaves(quest);
        } else if (what == "guestStays") {
            GuestAt at;
            if (findGuest(quest.id, at)) {
                at.map->things_->registry().remove<QuestGuest>(at.pawn);
            }
        } else if (what == "newcomer") {
            std::vector<CellPos> cells;
            if (sim_.quests_->edgeCells(1, cells)) {
                sim_.makeJoiner(cells.front(), splitMix64(e.seed ^ 0x6E6577ULL));
            }
        } else if (what == "sicken") {
            const DefId disease = sim_.health_->diseaseId(def.text(errandAt(effects, i, "disease").c_str(), "Flu"));
            std::vector<Entity> people;
            for (const auto [pawn, who, pos] : sim_.things_->registry().view<const Colonist, const Position>().each()) {
                (void)who;
                (void)pos;
                if (sim_.fighters_->factionOf(pawn) == kPlayerFaction) {
                    people.push_back(pawn);
                }
            }
            if (disease.valid()) {
                sim_.health_->outbreak(disease, people, static_cast<int>(number("count", 2.0)), rng);
            }
        } else if (what == "mark") {
            markPlace(quest, "errand." + std::to_string(quest.id) + ".marked", rng);
        } else if (what == "next") {
            if (state.errandsDue.size() < kErrandMostDue) {
                const float days = 1.0f + rng.unit() * static_cast<float>(number("days", 4.0));
                state.errandsDue.push_back(ErrandDue{def.text(errandAt(effects, i, "job").c_str()), e.giver, -1, e.chain + 1,
                                                     now() + static_cast<int64_t>(days * static_cast<float>(kSecondsPerDay))});
            }
        } else if (what == "days") {
            const int64_t change = static_cast<int64_t>(number("amount", 0.0) * static_cast<double>(kSecondsPerDay));
            quest.deadline = std::max(std::min(quest.deadline, now() + kSecondsPerDay), quest.deadline + change);
        } else if (what == "claim") {
            const std::optional<SiteStatus> site = sim_.siteByKey(e.placeKey);
            Sim* map = !site ? nullptr : site->tile == sim_.world_->startTile() ? &sim_ : sim_.otherMap(site->tile);
            if (map != nullptr) {
                map->sites_->claim(CellPos{static_cast<int>(site->x), static_cast<int>(site->y), 0}, ignored);
            }
        }
    }
}

bool ErrandSystem::markPlace(const Quest& quest, const std::string& key, Rng& rng) {
    const std::vector<DefId> kinds = sim_.defs_->idsOfKind("SiteKinds");
    if (kinds.empty()) {
        return false;
    }
    SiteAsk ask;
    ask.key = key;
    ask.kind = sim_.defs_->get(kinds[rng.below(static_cast<uint32_t>(kinds.size()))]).defName();
    ask.minHops = 1;
    ask.maxHops = 4;
    ask.points = quest.points;
    std::string error;
    if (!sim_.askSite(ask, error)) {
        return false;
    }
    std::string name = pickLine("places." + ask.kind, rng);
    errandReplace(name, "{name}", pickLine("placeNames", rng));
    nameplace(key, name);
    return true;
}

void ErrandSystem::removePawn(Sim& map, Entity pawn) {
    map.caravans_->forget(pawn);
    map.sites_->putAway(pawn);
}

void ErrandSystem::guestLeaves(const Quest& quest) {
    GuestAt at;
    if (!findGuest(quest.id, at) || at.dead) {
        return;
    }
    if (!at.onMap) {
        removePawn(*at.map, at.pawn);
        return;
    }
    entt::registry& reg = at.map->things_->registry();
    std::string ignored;
    const uint32_t side = quest.errand.giver.empty() ? 0 : at.map->raids_->factionId(quest.errand.giver);
    at.map->jobs_->interrupt(at.pawn, "leaving");
    reg.remove<WorkSettings>(at.pawn);
    at.map->fighters_->setFaction(at.pawn, side == 0 ? kWildFaction : side, ignored);
    QuestGuest& mark = reg.get<QuestGuest>(at.pawn);
    mark.leaving = true;
    mark.since = now();
    mark.quest = 0;
    at.map->prisoners_->letGo(at.pawn);
}

void ErrandSystem::end(Quest& quest, bool well, const std::string& ending) {
    Errand& e = quest.errand;
    e.ending = ending;
    e.decision.clear();
    if (well && e.payFactor > 0.0f) {
        Quest due;
        for (const Quest::Reward& reward : quest.rewards) {
            const int n = static_cast<int>(std::lround(static_cast<float>(reward.count) * e.payFactor));
            if (n > 0) {
                due.rewards.push_back(Quest::Reward{reward.thing, n});
            }
        }
        sim_.quests_->pay(due);
    }
    // Whoever it was about and wasn't told to stay goes their own way.
    guestLeaves(quest);
    if (const std::optional<SiteStatus> site = sim_.siteByKey(e.placeKey); site && e.guest.seed != 0) {
        if (Sim* map = site->tile == sim_.world_->startTile() ? &sim_ : sim_.otherMap(site->tile)) {
            map->sites_->dropCaptives(e.placeKey);
        }
        for (SitePromise& p : sim_.sites_->stateForAsks().asked) {
            if (p.ask.key == e.placeKey && !p.built) {
                p.ask.captives.clear();
            }
        }
    }
    const std::string told = nowText(quest);
    letter(quest, told, well);
    sim_.quests_->finish(quest, well ? QuestState::Completed : QuestState::Failed, title(quest).c_str());
}

void ErrandSystem::failed(Quest& quest, const std::string& how) {
    if (how == "gone") {
        end(quest, false, "failed.gone");
        quest.state = QuestState::Expired;  // no mark against anybody
        return;
    }
    if (const Def* def = job(quest)) {
        apply(quest, *def, "failEffects");
    }
    const std::string own = "jobs." + quest.kind + ".failed." + how;
    const Def* t = texts();
    end(quest, false, t != nullptr && t->has(own.c_str()) ? own : "failed." + how);
}

bool ErrandSystem::abandon(Quest& quest, std::string& error) {
    (void)error;
    failed(quest, "dropped");
    return true;
}

// ---- Words --------------------------------------------------------------------------------------------------------------

std::string ErrandSystem::fill(const Quest& quest, std::string text) const {
    for (const auto& [slot, value] : quest.errand.words) {
        const std::string what = "{" + slot + "}";
        for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + value.size())) {
            const bool starts = errandStarts(text, at);
            text.replace(at, what.size(), value);
            if (starts && !value.empty() && value[0] >= 'a' && value[0] <= 'z') {
                text[at] = static_cast<char>(value[0] - 'a' + 'A');
            }
        }
    }
    return text;
}

std::string ErrandSystem::line(const Quest& quest, const std::string& path) const {
    uint64_t salt = quest.errand.seed;
    for (const char c : path) {
        salt = splitMix64(salt ^ static_cast<uint64_t>(static_cast<unsigned char>(c)));
    }
    Rng rng(salt);
    return fill(quest, pickLine(path, rng));
}

std::string ErrandSystem::title(const Quest& quest) const {
    std::string text = line(quest, "jobs." + quest.kind + ".title");
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

std::string ErrandSystem::offerText(const Quest& quest) const {
    return line(quest, "jobs." + quest.kind + ".offer");
}

std::string ErrandSystem::giverName(const Quest& quest) const {
    const Def* side = sim_.defs_->find("Factions", quest.errand.giver);
    return side != nullptr ? side->label() : line(quest, "strangerName");
}

std::string ErrandSystem::nowText(const Quest& quest) const {
    const Errand& e = quest.errand;
    if (!e.ending.empty()) {
        const Def* t = texts();
        return line(quest, t != nullptr && t->has((e.ending + ".told").c_str()) ? e.ending + ".told" : e.ending);
    }
    return e.decision == "twist" ? line(quest, "twists." + e.twist + ".ask") : e.decision == "ending" ? line(quest, "jobs." + quest.kind + ".ask") : std::string();
}

std::string ErrandSystem::stepLabel(const Quest& quest, size_t step) const {
    const Def* def = job(quest);
    return def != nullptr ? line(quest, "steps." + def->textAt("steps", step)) : std::string();
}

std::string ErrandSystem::placeName(const std::string& key) const {
    for (const ErrandPlace& p : sim_.quests_->state().errandPlaces) {
        if (p.key == key) {
            return p.name;
        }
    }
    return std::string();
}

void ErrandSystem::letter(const Quest& quest, const std::string& text, bool good) const {
    if (const Def* def = job(quest); def != nullptr && !text.empty()) {
        sim_.quests_->letter(*def, title(quest) + ". " + text, static_cast<int>(good ? LetterKind::PositiveEvent : LetterKind::NeutralEvent), nullptr);
    }
}

}  // namespace colony
