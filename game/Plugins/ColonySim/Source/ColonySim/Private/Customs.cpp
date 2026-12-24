// What each faction believes and how it lives (docs/design/customs.md). The texts and numbers are data/defs/Customs.
#include "ColonySim/Customs.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int64_t kCustomsLookAfter = 2 * kSecondsPerHour;   // a guest looks round before saying anything
constexpr int64_t kCustomsQuiet = 15 * kSecondsPerDay;       // the same remark isn't made again before
constexpr int64_t kCustomsDeadWait = 3 * kSecondsPerDay;     // a guest's body can be done right by for this long
constexpr int64_t kCustomsDeadLie = kSecondsPerDay;          // one that should be left lies this long first
constexpr float kCustomsSight = 60.0f;                       // metres
constexpr int kCustomsFilthCells = 25;
constexpr int kCustomsCropCells = 60;

std::vector<std::string> customsTexts(const Def& def, const std::string& path) {
    std::vector<std::string> out;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        out.push_back(def.textAt(path.c_str(), i));
    }
    return out;
}

std::vector<CustomWear> customsWear(const Def& def, const std::string& path) {
    std::vector<CustomWear> out;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        const std::string at = path + "." + std::to_string(i);
        out.push_back(CustomWear{def.text((at + ".thing").c_str()), static_cast<float>(def.number((at + ".chance").c_str(), 1.0)),
                                 def.text((at + ".stuff").c_str())});
    }
    return out;
}

float customsRoll(uint64_t seed) { return static_cast<float>(splitMix64(seed) >> 40) / 16777216.0f; }

bool customsNames(const std::vector<std::string>& list, const std::string& name) {
    return std::find(list.begin(), list.end(), name) != list.end();
}

float customsApart(const Position& a, CellPos b) {
    return std::hypot(a.x - static_cast<float>(b.x) - 0.5f, a.y - static_cast<float>(b.y) - 0.5f);
}

}  // namespace

FactionCustoms readCustoms(const Def& def) {
    FactionCustoms c;
    c.faction = def.defName();
    c.creed = def.text("creed");
    c.habits = customsTexts(def, "habits");
    for (size_t i = 0; i < def.count("tastes"); ++i) {
        const std::string at = "tastes." + std::to_string(i);
        c.tastes.push_back(CustomTaste{customsTexts(def, at + ".what"), static_cast<float>(def.number((at + ".factor").c_str(), 1.0)),
                                       def.text((at + ".say").c_str())});
    }
    for (size_t i = 0; i < def.count("brings"); ++i) {
        const std::string at = "brings." + std::to_string(i);
        c.brings.emplace_back(def.text((at + ".thing").c_str()), std::max(1, static_cast<int>(def.number((at + ".count").c_str(), 1.0))));
    }
    for (size_t i = 0; i < def.count("minds"); ++i) {
        const std::string at = "minds." + std::to_string(i);
        c.minds.push_back(CustomMind{def.text((at + ".see").c_str()), static_cast<float>(def.number((at + ".rep").c_str(), 0.0)),
                                     def.text((at + ".say").c_str()), customsTexts(def, at + ".things"),
                                     std::max(1, static_cast<int>(def.number((at + ".count").c_str(), 1.0)))});
    }
    c.dress = customsWear(def, "dress");
    for (size_t i = 0; i < def.count("holidays"); ++i) {
        const std::string at = "holidays." + std::to_string(i);
        CustomHoliday h;
        h.name = def.text((at + ".name").c_str());
        h.day = static_cast<int>(def.number((at + ".day").c_str(), 0.0));
        h.text = def.text((at + ".text").c_str());
        h.giftFactor = static_cast<float>(def.number((at + ".giftFactor").c_str(), 1.0));
        h.raids = std::max(0.0f, static_cast<float>(def.number((at + ".raids").c_str(), 1.0)));
        h.dress = customsWear(def, at + ".dress");
        c.holidays.push_back(std::move(h));
    }
    const std::string way = def.text("dead.way");
    c.deadWay = way == "Grave" ? DeadWay::Grave : way == "Fire" ? DeadWay::Fire : way == "Leave" ? DeadWay::Leave : DeadWay::None;
    c.deadRep = static_cast<float>(def.number("dead.rep", 0.0));
    c.deadText = def.text("dead.text");
    c.deadAlone = def.flag("dead.alone");
    c.deadThings = customsTexts(def, "dead.things");
    return c;
}

const CustomTaste* customTaste(const FactionCustoms& customs, const std::string& thing, const std::vector<std::string>& words) {
    for (const CustomTaste& t : customs.tastes) {
        if (customsNames(t.what, thing) || std::any_of(words.begin(), words.end(), [&](const std::string& w) { return customsNames(t.what, w); })) {
            return &t;
        }
    }
    return nullptr;
}

const CustomHoliday* customHoliday(const FactionCustoms& customs, int dayOfYear) {
    for (const CustomHoliday& h : customs.holidays) {
        if (h.day == dayOfYear) {
            return &h;
        }
    }
    return nullptr;
}

CustomsSystem::CustomsSystem(Sim& sim) : sim_(sim) {
    for (const DefId id : sim_.defs_->idsOfKind("Customs")) {
        all_.push_back(readCustoms(sim_.defs_->get(id)));
    }
}

const FactionCustoms* CustomsSystem::of(const std::string& faction) const {
    for (const FactionCustoms& c : all_) {
        if (c.faction == faction) {
            return &c;
        }
    }
    return nullptr;
}

std::string CustomsSystem::labelOf(const std::string& faction) const {
    const Def* def = sim_.defs_->find("Factions", faction);
    return def != nullptr ? def->label() : faction;
}

void CustomsSystem::letter(const char* def, const std::string& text, CellPos cell) const {
    const DefId id = sim_.defs_->idOf("Letters", def);
    if (!id.valid() || text.empty()) {
        return;
    }
    Event e;
    e.type = EventType::Letter;
    e.def = id;
    e.message = text;
    e.count = static_cast<int>(LetterKind::NeutralEvent);
    e.cell = cell;
    sim_.events_.push_back(std::move(e));
}

// ---- Gifts, goods and clothes ----------------------------------------------------------------------

double CustomsSystem::giftWorth(const std::string& faction, const Def& thing, const std::vector<std::string>& words, double value,
                                std::string* say) const {
    const FactionCustoms* c = of(faction);
    if (c == nullptr) {
        return value;
    }
    const CustomTaste* taste = customTaste(*c, thing.defName(), words);
    double worth = value * (taste != nullptr ? static_cast<double>(taste->factor) : 1.0);
    if (taste != nullptr && say != nullptr && !taste->say.empty() && say->find(taste->say) == std::string::npos) {
        *say += (say->empty() ? "" : " ") + taste->say;
    }
    const CustomHoliday* day = customHoliday(*c, static_cast<int>(sim_.time_.dayOfYear()));
    if (day != nullptr && worth > 0.0) {
        worth *= static_cast<double>(day->giftFactor);
    }
    return worth;
}

void CustomsSystem::given(const std::string& faction, const std::string& say) const {
    if (!say.empty()) {
        letter("CustomsGift", labelOf(faction) + ": " + say, CellPos{});
    }
}

const std::vector<std::pair<std::string, int>>* CustomsSystem::brings(const std::string& faction) const {
    const FactionCustoms* c = of(faction);
    return c != nullptr && !c->brings.empty() ? &c->brings : nullptr;
}

void CustomsSystem::dress(Entity pawn, const std::string& faction, uint64_t seed) const {
    const FactionCustoms* c = of(faction);
    if (c == nullptr) {
        return;
    }
    const CustomHoliday* day = customHoliday(*c, static_cast<int>(sim_.time_.dayOfYear()));
    put(pawn, c->dress, seed ^ 0x6472657373ULL);
    if (day != nullptr) {
        put(pawn, day->dress, seed ^ 0x686F6C69ULL);
    }
}

void CustomsSystem::put(Entity pawn, const std::vector<CustomWear>& wear, uint64_t seed) const {
    entt::registry& reg = sim_.things_->registry();
    for (size_t i = 0; i < wear.size(); ++i) {
        const Def* def = sim_.defs_->find("Things", wear[i].thing);
        if (def == nullptr || customsRoll(seed + i * 7919ULL) >= wear[i].chance || !sim_.things_->spawned(pawn)) {
            continue;
        }
        const Entity item = sim_.things_->spawn(wear[i].thing, cellOf(reg.get<Position>(pawn)));
        if (item == kNoEntity) {
            continue;
        }
        const DefId stuff = def->flag("stuffRequired") ? sim_.defs_->idOf("Things", wear[i].stuff.empty() ? "Cloth" : wear[i].stuff) : DefId{};
        if (stuff.valid()) {
            reg.emplace_or_replace<MadeOf>(item, MadeOf{stuff});
            const int hp = sim_.combat_->apparelStats().maxHitPoints(reg.get<Thing>(item).def, stuff);
            reg.emplace_or_replace<HitPoints>(item, HitPoints{hp, hp});
        }
        // What it takes the place of is gone, not dropped at their feet.
        const Gear* gear = reg.try_get<Gear>(pawn);
        const std::vector<Entity> before = gear != nullptr ? gear->apparel : std::vector<Entity>();
        if (!sim_.combat_->equip(pawn, item)) {
            sim_.things_->destroy(item);
            continue;
        }
        const std::vector<Entity> after = reg.get<Gear>(pawn).apparel;
        for (const Entity old : before) {
            if (std::find(after.begin(), after.end(), old) == after.end() && reg.valid(old)) {
                sim_.things_->destroy(old);
            }
        }
    }
}

float CustomsSystem::raidsToday(const std::string& faction) const {
    const FactionCustoms* c = of(faction);
    const CustomHoliday* day = c != nullptr ? customHoliday(*c, static_cast<int>(sim_.time_.dayOfYear())) : nullptr;
    return day != nullptr ? day->raids : 1.0f;
}

// ---- Each step -------------------------------------------------------------------------------------

void CustomsSystem::step() {
    if (sim_.time_.seconds % 60 != 0 || all_.empty()) {
        return;
    }
    const int64_t now = sim_.time_.seconds;
    std::erase_if(state_.said, [&](const CustomRemark& r) { return now - r.at > kCustomsQuiet; });
    lookRound();
    deadLeft();
    holidays();
}

bool CustomsSystem::sees(const CustomMind& mind, CellPos from) const {
    const entt::registry& reg = sim_.things_->registry();
    int seen = 0;
    const auto near = [&](const Position& p) { return p.level == from.level && customsApart(p, from) <= kCustomsSight; };
    if (mind.see == "Slaves") {
        for (const auto [e, slave, pos] : reg.view<const Slave, const Position>().each()) {
            seen += near(pos) ? 1 : 0;
        }
    } else if (mind.see == "Prisoners") {
        for (const auto [e, held, pos] : reg.view<const Prisoner, const Position>().each()) {
            seen += near(pos) ? 1 : 0;
        }
    } else if (mind.see == "Machines") {
        for (const auto [e, mech, pos] : reg.view<const ColonyMech, const Position>().each()) {
            seen += near(pos) ? 1 : 0;
        }
    } else if (mind.see == "Bodies") {
        for (const auto [e, lying, person, pos] : reg.view<const LyingDead, const Colonist, const Position>().each()) {
            seen += near(pos) && sim_.time_.seconds - lying.since > 6 * kSecondsPerHour ? 1 : 0;
        }
    } else if (mind.see == "Filth") {
        for (const auto& [index, piles] : sim_.filth_->all()) {
            const int w = sim_.map_.width();
            const float dx = static_cast<float>(index % w - from.x);
            const float dy = static_cast<float>((index / w) % sim_.map_.height() - from.y);
            seen += !piles.empty() && std::hypot(dx, dy) <= kCustomsSight ? 1 : 0;
        }
        return seen >= std::max(mind.count, kCustomsFilthCells);
    } else if (mind.see == "Crops") {
        for (const GrowingZone& zone : sim_.farming_->zones()) {
            seen += static_cast<int>(zone.cells.size());
        }
        return seen >= std::max(mind.count, kCustomsCropCells);
    } else if (mind.see == "Things") {
        std::vector<DefId> wanted;
        for (const std::string& name : mind.things) {
            if (const DefId id = sim_.defs_->idOf("Things", name); id.valid()) {
                wanted.push_back(id);
            }
        }
        for (const auto [e, thing, pos] : reg.view<const Thing, const Position>(entt::exclude<Faction>).each()) {
            seen += thing.category == ThingCategory::Building && std::find(wanted.begin(), wanted.end(), thing.def) != wanted.end() && near(pos) ? 1 : 0;
        }
    }
    return seen >= mind.count;
}

// Guests who have been here two hours say what they think of the place: one good thing and one bad at most.
void CustomsSystem::lookRound() {
    const int64_t now = sim_.time_.seconds;
    const std::vector<Visit>& visits = sim_.trade_->state().visits;
    std::erase_if(state_.looked, [&](uint32_t id) { return std::none_of(visits.begin(), visits.end(), [&](const Visit& v) { return v.id == id; }); });
    if (sim_.settings_.world.visit) {
        return;  // here the colony is the guest
    }
    struct Said {
        std::string faction;
        float rep;
        std::string text;
        CellPos spot;
    };
    std::vector<Said> out;
    for (const Visit& v : visits) {
        const bool guests = v.kind == VisitKind::Visitors || v.kind == VisitKind::Caravan;
        if (!guests || v.phase != VisitPhase::Staying || v.members.empty() || now - v.arrivedAt < kCustomsLookAfter ||
            std::find(state_.looked.begin(), state_.looked.end(), v.id) != state_.looked.end()) {
            continue;
        }
        state_.looked.push_back(v.id);
        const FactionCustoms* c = of(v.faction);
        if (c == nullptr) {
            continue;
        }
        Said say{v.faction, 0.0f, std::string(), v.spot};
        bool good = false;
        bool bad = false;
        for (size_t i = 0; i < c->minds.size(); ++i) {
            const CustomMind& mind = c->minds[i];
            bool& done = mind.rep >= 0.0f ? good : bad;
            const bool lately = std::any_of(state_.said.begin(), state_.said.end(), [&](const CustomRemark& r) {
                return r.faction == v.faction && r.mind == static_cast<int>(i);
            });
            if (done || lately || !sees(mind, v.spot)) {
                continue;
            }
            done = true;
            say.rep += mind.rep;
            say.text += (say.text.empty() ? "" : "\n\n") + mind.say;
            state_.said.push_back(CustomRemark{v.faction, static_cast<int>(i), now});
        }
        if (!say.text.empty()) {
            out.push_back(std::move(say));
        }
    }
    for (const Said& s : out) {
        std::string ignored;
        if (s.rep != 0.0f) {
            sim_.trade_->adjustGoodwill(s.faction, s.rep, ignored, "what the guests saw");
        }
        letter("CustomsRemark", "Somebody from " + labelOf(s.faction) + " has had a look round.\n\n" + s.text, s.spot);
    }
}

void CustomsSystem::guestDied(Entity pawn, const std::string& faction) {
    const FactionCustoms* c = of(faction);
    const entt::registry& reg = sim_.things_->registry();
    if (c == nullptr || c->deadWay == DeadWay::None || c->deadRep <= 0.0f || !reg.valid(pawn) || sim_.settings_.world.visit ||
        std::any_of(state_.dead.begin(), state_.dead.end(), [&](const CustomDead& d) { return d.body == pawn; })) {
        return;
    }
    const Colonist* person = reg.try_get<Colonist>(pawn);
    const std::string name = person == nullptr ? "their guest" : person->nickName.empty() ? person->firstName : person->nickName;
    state_.dead.push_back(CustomDead{pawn, faction, name, sim_.time_.seconds});
    const Position* at = reg.try_get<Position>(pawn);
    const char* how = c->deadWay == DeadWay::Grave ? "Bury " : c->deadWay == DeadWay::Fire ? "Burn " : "Leave ";
    letter("CustomsDead",
           name + " of " + labelOf(faction) + " died as our guest. " + c->deadText + "\n\n" + how + name +
               (c->deadWay == DeadWay::Leave ? " lying for a day (choose Leave on the body)" : " within three days") + " and they will think better of us.",
           at != nullptr ? cellOf(*at) : CellPos{});
}

void CustomsSystem::buried(Entity building, Entity body) {
    const auto it = std::find_if(state_.dead.begin(), state_.dead.end(), [&](const CustomDead& d) { return d.body == body; });
    if (it == state_.dead.end()) {
        return;
    }
    const CustomDead dead = *it;
    state_.dead.erase(it);
    const FactionCustoms* c = of(dead.faction);
    if (c == nullptr) {
        return;
    }
    const entt::registry& reg = sim_.things_->registry();
    const bool pyre = sim_.burials_->isPyre(building);
    const bool alone = sim_.burials_->capacity(building) == 1;
    const Thing* place = reg.try_get<Thing>(building);
    const bool right = c->deadThings.empty() || (place != nullptr && customsNames(c->deadThings, sim_.defs_->get(place->def).defName()));
    const bool good = c->deadWay == DeadWay::Fire ? pyre : c->deadWay == DeadWay::Grave && !pyre && (alone || !c->deadAlone) && right;
    if (good) {
        std::string ignored;
        sim_.trade_->adjustGoodwill(dead.faction, c->deadRep, ignored, "how we treated their dead");
        letter("CustomsDead", "Word has reached " + labelOf(dead.faction) + " of what we did for " + dead.name + ". They had expected less.", CellPos{});
    } else {
        letter("CustomsDead", "Word has reached " + labelOf(dead.faction) + " of what we did with " + dead.name + ". It is not how they do it. " + c->deadText,
               CellPos{});
    }
}

// A guest who should lie in the open, and has.
void CustomsSystem::deadLeft() {
    const int64_t now = sim_.time_.seconds;
    const entt::registry& reg = sim_.things_->registry();
    std::vector<CustomDead> pleased;
    std::erase_if(state_.dead, [&](const CustomDead& d) {
        const FactionCustoms* c = of(d.faction);
        if (!reg.valid(d.body) || c == nullptr || now - d.at > kCustomsDeadWait) {
            return true;
        }
        const BodyMark* mark = reg.try_get<BodyMark>(d.body);
        if (c->deadWay == DeadWay::Leave && mark != nullptr && mark->order == BodyOrder::Leave && reg.all_of<Position>(d.body) &&
            now - d.at >= kCustomsDeadLie) {
            pleased.push_back(d);
            return true;
        }
        return false;
    });
    for (const CustomDead& d : pleased) {
        std::string ignored;
        sim_.trade_->adjustGoodwill(d.faction, of(d.faction)->deadRep, ignored, "how we treated their dead");
        letter("CustomsDead", "Word has reached " + labelOf(d.faction) + " of what we did for " + d.name + ". They had expected less.", CellPos{});
    }
}

// On the morning of a day somebody we are on speaking terms with keeps.
void CustomsSystem::holidays() {
    const int64_t day = sim_.time_.day();
    if (state_.day < 0) {
        state_.day = day;  // nobody knows anybody on the first day
    }
    if (day == state_.day || sim_.time_.hourOfDay() < 7) {
        return;
    }
    state_.day = day;
    if (sim_.settings_.world.visit) {
        return;
    }
    for (const FactionCustoms& c : all_) {
        const CustomHoliday* h = customHoliday(c, static_cast<int>(sim_.time_.dayOfYear()));
        const Def* faction = sim_.defs_->find("Factions", c.faction);
        if (h == nullptr || faction == nullptr || faction->flag("permanentEnemy") || faction->flag("secret") || faction->flag("noReputation") ||
            sim_.trade_->hostile(c.faction)) {
            continue;
        }
        letter("CustomsHoliday", "It is " + h->name + " for " + faction->label() + ". " + h->text +
                                     (h->giftFactor > 1.0f ? "\n\nA gift today is worth more to them than on any other day." : ""), CellPos{});
    }
}

void CustomsSystem::forget(Entity thing) {
    std::erase_if(state_.dead, [&](const CustomDead& d) { return d.body == thing; });
}

void CustomsSystem::hashState(StateHasher& h) const {
    for (const CustomRemark& r : state_.said) {
        h.add(r.faction.c_str(), r.faction.size());
        h.add(r.mind);
        h.add(r.at);
    }
    for (const CustomDead& d : state_.dead) {
        h.add(static_cast<uint64_t>(entt::to_integral(d.body)));
        h.add(d.at);
    }
    for (const uint32_t v : state_.looked) {
        h.add(static_cast<uint64_t>(v));
    }
    h.add(state_.day);
}

}  // namespace colony
