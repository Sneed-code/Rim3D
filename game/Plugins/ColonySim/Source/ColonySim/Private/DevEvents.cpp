// The developer menu that makes any event happen and clears it away again (DevEvents.h, docs/design/dev-events.md).
#include "ColonySim/DevEvents.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/NatureEvents.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kDevBroodReach = 15.0f;  // insects and mounds this close to an event's mound came out of it

template <typename T>
bool devHas(const std::vector<T>& list, const T& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

template <typename T>
void devAdd(std::vector<T>& list, const T& value) {
    if (!devHas(list, value)) {
        list.push_back(value);
    }
}

// "incident:RaidEnemy" for the kind "incident:": what follows it, or empty.
std::string devNameOf(const std::string& key, const char* kind) {
    const std::string start(kind);
    return key.rfind(start, 0) == 0 ? key.substr(start.size()) : std::string();
}

const char* devGroupOf(IncidentCategory category) {
    switch (category) {
        case IncidentCategory::ThreatBig: return "Attacks and big dangers";
        case IncidentCategory::ThreatSmall: return "Small dangers";
        case IncidentCategory::Monster: return "Monsters";
        case IncidentCategory::Disease: return "Sickness";
        case IncidentCategory::FactionArrival:
        case IncidentCategory::OrbitalVisitor: return "Traders and visitors";
        case IncidentCategory::Misc: break;
    }
    return "Weather, luck and mishaps";
}

const char* devWayLabel(const std::string& way) {
    static const std::pair<const char*, const char*> kNames[] = {
        {"Assault", "Straight attack on foot"},     {"Sappers", "Dig through the walls"},   {"DropPods", "Drop pods"},
        {"Thieves", "Thieves"},                     {"Kidnappers", "Kidnappers"},           {"Siege", "Siege camp with mortars"},
        {"Saboteurs", "Saboteurs: one target, then gone"}, {"Abductors", "Abductors, unseen"}, {"Frenzy", "A frenzied pack"},
        {"Landers", "Landing craft"},               {"OnFoot", "On foot"},                  {"Shuttle", "Shuttle"},
        {"Sky", "Falling out of the sky"},     {"SmallStorm", "Small and weak"},      {"GreatStorm", "Great and terrible"},
        {"SmallEruption", "Small"},           {"GreatEruption", "Great: bombs and a volcanic winter"},
    };
    for (const auto& [name, label] : kNames) {
        if (way == name) {
            return label;
        }
    }
    return nullptr;
}

std::vector<std::pair<Entity, uint32_t>> devTagged(const entt::registry& reg, uint32_t event) {
    std::vector<std::pair<Entity, uint32_t>> out;
    for (const auto [e, spawned] : reg.view<const DevSpawned>().each()) {
        if (event == 0 || spawned.event == event) {
            out.emplace_back(e, spawned.event);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Everything that can be put on a map by an event: things, and shells in the air.
std::vector<uint32_t> devEverything(const entt::registry& reg) {
    std::vector<uint32_t> out;
    for (const Entity e : reg.view<const Thing>()) {
        out.push_back(entt::to_integral(e));
    }
    for (const Entity e : reg.view<const ArtilleryShell>()) {
        out.push_back(entt::to_integral(e));
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

// ---- The list ----------------------------------------------------------------------------------

std::vector<DevEventInfo> Sim::devEventList() const {
    std::vector<DevEventInfo> out;
    if (defs_ == nullptr || narrator_ == nullptr) {
        return out;
    }
    // Under the headings in this order, each in the order of the data.
    for (const IncidentCategory category : {IncidentCategory::ThreatBig, IncidentCategory::Monster, IncidentCategory::ThreatSmall, IncidentCategory::FactionArrival,
                                            IncidentCategory::OrbitalVisitor, IncidentCategory::Misc, IncidentCategory::Disease}) {
        for (const DefId id : defs_->idsOfKind("Incidents")) {
            const Def& def = defs_->get(id);
            if (def.text("category", "Misc") != incidentCategoryName(category)) {
                continue;
            }
            DevEventInfo info;
            info.key = "incident:" + def.defName();
            info.label = def.label();
            info.group = devGroupOf(category);
            info.points = narrator_->usualPoints(def.defName());
            info.threat = category == IncidentCategory::ThreatBig || category == IncidentCategory::ThreatSmall || category == IncidentCategory::Monster;
            info.edge = def.flag("choose.edge");
            info.spot = def.flag("choose.spot");
            if (!narrator_->hasWorker(def.defName())) {
                info.why = "it is planned, but nothing in the game makes it happen yet";
            }
            const std::string sender = def.text("choose.faction");
            const bool raid = sender == "canRaid";
            const std::string trader = def.text("trader");
            const char* purpose = raid ? "raid" : trader.empty() ? "visit" : "trade";
            bool craft = false;
            for (const DefId f : sender.empty() ? std::vector<DefId>{} : defs_->idsOfKind("Factions")) {
                const Def& faction = defs_->get(f);
                if (!faction.flag(sender.c_str()) || (raid && faction.count("pawnKinds") == 0)) {
                    continue;
                }
                DevEventFaction choice;
                choice.faction = faction.defName();
                choice.label = faction.label();
                choice.hostile = trade_->hostile(faction.defName());
                choice.landers = landing_ != nullptr && landing_->available() &&
                                 (landing_->factionCraft(faction.defName(), purpose) != nullptr || !raid);  // visitors can hire the ordinary one
                double weights = 0.0;
                double power = 0.0;
                for (size_t i = 0; i < faction.count("pawnKinds"); ++i) {
                    const std::string at = "pawnKinds." + std::to_string(i);
                    const Def* kind = defs_->find("PawnKinds", faction.text((at + ".kind").c_str()));
                    const double weight = faction.number((at + ".weight").c_str(), 1.0);
                    if (kind != nullptr && weight > 0.0) {
                        weights += weight;
                        power += weight * kind->number("combatPower", 0.0) * faction.number("troops.cost", 1.0);
                    }
                }
                choice.power = weights > 0.0 ? static_cast<float>(power / weights) : 0.0f;
                craft = craft || choice.landers;
                info.factions.push_back(std::move(choice));
            }
            for (size_t i = 0; i < def.count("choose.way"); ++i) {
                const std::string way = def.textAt("choose.way", i);
                if (const char* label = devWayLabel(way); label != nullptr && (craft || (way != "Landers" && way != "Shuttle"))) {
                    info.ways.emplace_back(way, label);
                }
            }
            out.push_back(std::move(info));
        }
    }
    for (const bool story : {false, true}) {
        for (const DefId id : defs_->idsOfKind("Quests")) {
            const Def& def = defs_->get(id);
            if (def.flag("story") != story || (story && def.text("questType") != "Story")) {
                continue;
            }
            DevEventInfo info;
            info.key = (story ? "story:" : "quest:") + def.defName();
            info.label = def.label();
            info.group = story ? "Main story chapters" : "Side quests";
            info.note = def.text("text");
            info.canStart = !story;
            const std::vector<Quest>& quests = quests_->state().quests;
            if (story && std::any_of(quests.begin(), quests.end(), [&](const Quest& q) { return q.kind == def.defName(); })) {
                info.why = "this chapter has begun already";
            }
            out.push_back(std::move(info));
        }
    }
    for (const GatherKind& kind : gatherings_->kinds()) {
        DevEventInfo info;
        info.key = "gathering:" + kind.defName;
        info.label = kind.label;
        info.group = "Feasts and holidays";
        info.note = kind.about;
        out.push_back(std::move(info));
    }
    if (trade_->economy() != nullptr && convoys_->rules().present) {
        DevEventInfo info;
        info.key = "road:goods";
        info.label = "goods wagons";
        info.group = "Traders and visitors";
        info.note = "What one town sends another comes through here now, with its people. Trade with them, guard them or rob them.";
        out.push_back(std::move(info));
    }
    if (trade_->economy() != nullptr && traffic_->rules().present) {
        DevEventInfo info;
        info.key = "road:people";
        info.label = "people on the road";
        info.group = "Traders and visitors";
        info.note = "Somebody whose way goes over this map comes along the road now, in their car or on horseback.";
        out.push_back(std::move(info));
    }
    const Def* bosses = defs_->find("Rules", "BossRules");
    for (size_t i = 0; bosses != nullptr && i < bosses->count("bosses"); ++i) {
        const std::string name = bosses->text(("bosses." + std::to_string(i) + ".boss").c_str());
        const Def* machine = defs_->find("Things", name);
        if (machine == nullptr) {
            continue;
        }
        DevEventInfo info;
        info.key = "boss:" + name;
        info.label = machine->label() + " and its escort";
        info.group = "Remnant commanders";
        info.threat = true;
        info.spot = true;
        out.push_back(std::move(info));
    }
    addDevFights(out);
    return out;
}

// ---- Making one happen -------------------------------------------------------------------------

bool Sim::makeDevEvent(const DevEventCommand& command, std::string& label, std::string& error) {
    if (const std::string incident = devNameOf(command.key, "incident:"); !incident.empty()) {
        const Def* def = defs_->find("Incidents", incident);
        label = def != nullptr ? def->label() : incident;
        return narrator_->fire(incident, command.points, error);
    }
    if (const std::string boss = devNameOf(command.key, "boss:"); !boss.empty()) {
        const Def* def = defs_->find("Things", boss);
        label = def != nullptr ? def->label() : boss;
        if (dev_.peace) {
            error = "nobody turns hostile (Developer options), so no " + label;
            return false;
        }
        return clusters_->callBoss(boss, false, error);
    }
    if (command.key == kDevFightSides) {
        label = "two sides that fight each other";
        return makeDevSides(command, error);
    }
    if (command.key == kDevFightTargets) {
        label = "still targets";
        return makeDevTargets(command, error);
    }
    if (command.key == "road:goods") {
        label = "goods wagons";
        error = "nobody has goods on the road just now";
        std::vector<uint32_t> loads;
        for (const EconomyFreight& f : trade_->economy() != nullptr ? trade_->economy()->state().freight : std::vector<EconomyFreight>()) {
            if (!f.train && f.id != 0 && f.held < 0) {
                loads.push_back(f.id);
            }
        }
        for (const bool anywhere : {false, true}) {  // one that passes near here, else any
            for (size_t i = 0; i < loads.size() && i < (anywhere ? size_t{12} : loads.size()); ++i) {
                if (convoys_->bring(loads[i], error, anywhere)) {
                    return true;
                }
            }
        }
        return false;
    }
    if (command.key == "road:people") {
        label = "people on the road";
        return traffic_->bring(0, error);
    }
    if (const std::string gathering = devNameOf(command.key, "gathering:"); !gathering.empty()) {
        const Def* def = defs_->find("Gatherings", gathering);
        label = def != nullptr ? def->label() : gathering;
        return gatherings_->now(gathering, error);
    }
    if (const std::string chapter = devNameOf(command.key, "story:"); !chapter.empty()) {
        const Def* def = defs_->find("Quests", chapter);
        label = def != nullptr ? def->label() : chapter;
        return quests_->beginStory(chapter, error);
    }
    if (const std::string kind = devNameOf(command.key, "quest:"); !kind.empty()) {
        const Def* def = defs_->find("Quests", kind);
        label = def != nullptr ? def->label() : kind;
        uint32_t id = 0;
        if (!quests_->offerNow(kind, id, error)) {
            return false;
        }
        if (command.start && !quests_->startNow(id, error)) {
            quests_->dropQuest(id);
            return false;
        }
        return true;
    }
    error = "there is no event '" + command.key + "'";
    return false;
}

bool Sim::fireDevEvent(const DevEventCommand& command, std::string& error) {
    if (command.wish.edge < -1 || command.wish.edge > 3) {
        error = "the edge must be -1 (any) or 0 to 3";
        return false;
    }
    if (!(command.points >= 0.0f) || command.points > 1e6f) {
        error = "the size must be 0 (from the colony) or more";
        return false;
    }
    SpawnWish wish = command.wish;
    wish.cell.level = 0;
    if (wish.hasCell && !map_.inBounds(wish.cell)) {
        error = "that place is off the map";
        return false;
    }
    entt::registry& reg = things_->registry();
    const std::vector<uint32_t> before = devEverything(reg);
    const uint32_t squad = raids_->state().nextSquad;
    const uint32_t visit = trade_->state().nextVisit;
    const uint32_t quest = quests_->state().next;
    const uint32_t fall = clusters_->state().nextId;
    const size_t blight = disasters_->blighted().size();
    std::vector<int> disastersBefore;
    for (const DisasterCondition& c : disasters_->active()) {
        disastersBefore.push_back(static_cast<int>(c.kind));
    }
    std::vector<std::string> weatherBefore;
    for (const NatureCondition& c : nature_->active()) {
        weatherBefore.push_back(c.incident);
    }
    std::vector<uint32_t> madBefore;
    for (const auto [e, animal] : reg.view<const Animal>().each()) {
        if (animal.temper == AnimalTemper::Manhunter) {
            madBefore.push_back(entt::to_integral(e));
        }
    }
    std::sort(madBefore.begin(), madBefore.end());

    DevEventRecord record;
    record.key = command.key;
    // What a disease or a bloom changes in what was here before.
    const Def* incident = defs_->find("Incidents", devNameOf(command.key, "incident:"));
    const DefId disease = incident != nullptr ? health_->diseaseId(incident->text("hediff")) : DefId{};
    std::vector<uint32_t> illBefore;
    if (disease.valid()) {
        record.disease = incident->text("hediff");
        for (const Entity e : reg.view<const Health>()) {
            if (health_->diseaseSeverity(e, disease) > 0.0f) {
                illBefore.push_back(entt::to_integral(e));
            }
        }
        std::sort(illBefore.begin(), illBefore.end());
    }
    const DefId plant = incident != nullptr ? defs_->idOf("Things", incident->text("plant")) : DefId{};
    const auto growing = [&] {
        std::vector<int> cells;
        for (int i = 0; plant.valid() && i < map_.width() * map_.height(); ++i) {
            const CellPos c{i % map_.width(), i / map_.width(), 0};
            if (plants_->has(c) && plants_->defAt(c) == plant) {
                cells.push_back(i);
            }
        }
        return cells;
    };
    const std::vector<int> plantsBefore = growing();

    raids_->setWish(&wish);
    animals_->setWish(&wish);
    const bool happened = makeDevEvent(command, record.label, error);
    raids_->setWish(nullptr);
    animals_->setWish(nullptr);
    if (!happened) {
        if (error.empty()) {
            error = "it could not happen here";
        }
        return false;
    }

    record.id = devEvents_.next++;
    record.at = time_.seconds;
    std::vector<Entity> made;
    for (const uint32_t raw : devEverything(reg)) {
        if (!std::binary_search(before.begin(), before.end(), raw)) {
            made.push_back(static_cast<Entity>(raw));
        }
    }
    for (const Entity e : made) {
        reg.emplace_or_replace<DevSpawned>(e, DevSpawned{record.id});
    }
    for (const Squad& s : raids_->state().squads) {
        if (s.id >= squad) {
            record.squads.push_back(s.id);
        }
    }
    for (const Visit& v : trade_->state().visits) {
        if (v.id >= visit) {
            record.visits.push_back(v.id);
        }
    }
    if (devNameOf(command.key, "story:").empty()) {  // a chapter that has begun stays begun
        for (const Quest& q : quests_->state().quests) {
            if (q.id >= quest) {
                record.quests.push_back(q.id);
            }
        }
    }
    for (const MechCluster& c : clusters_->clusters()) {
        if (c.id >= fall) {
            record.clusters.push_back(c.id);
        }
    }
    for (const SkyFall& f : clusters_->falls()) {
        if (f.id >= fall && f.cluster == 0) {
            record.falls.push_back(f.id);
        }
    }
    for (const DisasterCondition& c : disasters_->active()) {
        if (!devHas(disastersBefore, static_cast<int>(c.kind))) {
            record.disasters.push_back(static_cast<int>(c.kind));
        }
    }
    for (const NatureCondition& c : nature_->active()) {
        if (!devHas(weatherBefore, c.incident)) {
            record.weather.push_back(c.incident);
        }
    }
    for (size_t i = blight; i < disasters_->blighted().size(); ++i) {
        record.blighted.push_back(disasters_->blighted()[i].cell);
    }
    for (const auto [e, animal] : reg.view<const Animal>().each()) {
        if (animal.temper == AnimalTemper::Manhunter && !reg.all_of<DevSpawned>(e) &&
            !std::binary_search(madBefore.begin(), madBefore.end(), entt::to_integral(e))) {
            record.mad.push_back(e);
        }
    }
    std::sort(record.mad.begin(), record.mad.end());
    if (disease.valid()) {
        for (const Entity e : reg.view<const Health>()) {
            if (health_->diseaseSeverity(e, disease) > 0.0f && !std::binary_search(illBefore.begin(), illBefore.end(), entt::to_integral(e))) {
                record.ill.push_back(e);
            }
        }
        std::sort(record.ill.begin(), record.ill.end());
    }
    if (plant.valid()) {
        record.plant = incident->text("plant");
        for (const int i : growing()) {
            if (!std::binary_search(plantsBefore.begin(), plantsBefore.end(), i)) {
                record.plants.push_back(CellPos{i % map_.width(), i / map_.width(), 0});
            }
        }
    }
    if (devEvents_.records.size() >= DevEventState::kKept) {
        devEvents_.records.erase(devEvents_.records.begin());
    }
    devEvents_.records.push_back(std::move(record));
    followDevEvents();
    return true;
}

// ---- Keeping track of them ---------------------------------------------------------------------

void Sim::tagDevSpawned(Entity thing, uint32_t event) {
    entt::registry& reg = things_->registry();
    if (!reg.valid(thing) || reg.all_of<DevSpawned>(thing)) {
        return;
    }
    reg.emplace<DevSpawned>(thing, DevSpawned{event});
    // What it came with. (What it picks up later is not the event's.)
    if (const Gear* gear = reg.try_get<Gear>(thing)) {
        std::vector<Entity> items = gear->apparel;
        items.insert(items.end(), gear->stowed.begin(), gear->stowed.end());
        items.insert(items.end(), gear->inventory.begin(), gear->inventory.end());
        items.push_back(gear->weapon);
        for (const Entity item : items) {
            if (reg.valid(item)) {
                reg.emplace_or_replace<DevSpawned>(item, DevSpawned{event});
            }
        }
    }
    if (const Rider* rider = reg.try_get<Rider>(thing); rider != nullptr && reg.valid(rider->mount)) {
        reg.emplace_or_replace<DevSpawned>(rider->mount, DevSpawned{event});
    }
}

void Sim::devFallLanded(uint32_t fall, Entity made) {
    for (const DevEventRecord& r : devEvents_.records) {
        if (devHas(r.falls, fall)) {
            tagDevSpawned(made, r.id);
        }
    }
}

// Who came later than the event itself: out of landers, out of the sky, on the heels of a quest, out of a mound.
void Sim::followDevEvents() {
    if (devEvents_.records.empty()) {
        return;
    }
    entt::registry& reg = things_->registry();
    std::vector<std::pair<Entity, uint32_t>> found;
    for (DevEventRecord& r : devEvents_.records) {
        for (const uint32_t id : r.quests) {
            if (const Quest* quest = quests_->find(id)) {
                if (quest->squad != 0) {
                    devAdd(r.squads, quest->squad);
                }
                for (const Entity person : quest->people) {
                    found.emplace_back(person, r.id);
                }
            }
        }
        for (const Squad& squad : raids_->state().squads) {
            if (devHas(r.squads, squad.id)) {
                for (const SiegeBuild& build : squad.siege.builds) {
                    found.emplace_back(build.built, r.id);
                }
            }
        }
        for (const auto [e, raider] : reg.view<const Raider>().each()) {
            if (devHas(r.squads, raider.squad)) {
                found.emplace_back(e, r.id);
            }
        }
        for (const auto [e, visitor] : reg.view<const Visitor>().each()) {
            if (devHas(r.visits, visitor.visit)) {
                found.emplace_back(e, r.id);
            }
        }
        for (const auto [e, part] : reg.view<const ClusterPart>().each()) {
            if (devHas(r.clusters, part.cluster)) {
                found.emplace_back(e, r.id);
            }
        }
    }
    std::vector<std::pair<Position, uint32_t>> mounds;
    for (const auto [e, spawned, thing, pos] : reg.view<const DevSpawned, const Thing, const Position>().each()) {
        if (monsters_->isHive(thing.def)) {
            mounds.emplace_back(pos, spawned.event);
        }
    }
    if (!mounds.empty()) {
        for (const auto [e, thing, pos] : reg.view<const Thing, const Position>(entt::exclude<DevSpawned>).each()) {
            if (!monsters_->isHive(thing.def) && !monsters_->isInsect(thing.def)) {
                continue;
            }
            uint32_t event = 0;
            float nearest = kDevBroodReach;
            for (const auto& [at, id] : mounds) {
                const float d = std::hypot(at.x - pos.x, at.y - pos.y);
                if (d < nearest || (d == nearest && id < event)) {
                    nearest = d;
                    event = id;
                }
            }
            if (event != 0) {
                found.emplace_back(e, event);
            }
        }
    }
    std::sort(found.begin(), found.end());
    for (const auto& [e, event] : found) {
        tagDevSpawned(e, event);
    }
    // What is over is no longer listed.
    std::erase_if(devEvents_.records, [&](const DevEventRecord& r) { return devEventLeft(r).empty(); });
    for (const auto& [e, event] : devTagged(reg, 0)) {
        if (std::none_of(devEvents_.records.begin(), devEvents_.records.end(), [id = event](const DevEventRecord& r) { return r.id == id; })) {
            reg.remove<DevSpawned>(e);
        }
    }
    markDevPeople();
}

// An item the colony has put away, wears or carries is the colony's by now.
bool Sim::devTaken(Entity thing) const {
    const entt::registry& reg = things_->registry();
    if (!things_->spawned(thing)) {
        return true;
    }
    const Thing* kind = reg.try_get<Thing>(thing);
    return kind != nullptr && kind->category == ThingCategory::Item && jobs_->inStorage(cellOf(reg.get<Position>(thing)));
}

std::string Sim::devEventLeft(const DevEventRecord& record) const {
    const entt::registry& reg = things_->registry();
    int people = 0;
    int animals = 0;
    int things = 0;
    int shells = 0;
    int bodies = 0;
    for (const auto& [e, event] : devTagged(reg, record.id)) {
        (void)event;
        if (reg.all_of<ArtilleryShell>(e)) {
            ++shells;
            continue;
        }
        if (devTaken(e)) {
            continue;
        }
        const Health* health = reg.try_get<Health>(e);
        if (health != nullptr && health->dead) {
            ++bodies;
        } else if (reg.all_of<Colonist>(e)) {
            ++people;
        } else if (reg.any_of<Animal, Mover>(e)) {
            ++animals;
        } else {
            ++things;
        }
    }
    int falling = 0;
    for (const SkyFall& f : clusters_->falls()) {
        falling += devHas(record.falls, f.id) || (f.cluster != 0 && devHas(record.clusters, f.cluster)) ? 1 : 0;
    }
    int landing = 0;
    for (const Shuttle& s : landing_->shuttles()) {
        landing += devHas(record.squads, s.squad) || devHas(record.visits, s.visit) || devHas(record.quests, s.quest) ? 1 : 0;
    }
    std::vector<std::string> parts;
    const auto count = [&parts](int n, const char* one, const char* many) {
        if (n > 0) {
            parts.push_back(std::to_string(n) + " " + (n == 1 ? one : many));
        }
    };
    count(people, "person", "people");
    count(animals, "creature or machine", "creatures and machines");
    count(bodies, "body", "bodies");
    count(things, "thing", "things");
    count(shells, "missile in the air", "missiles in the air");
    count(falling, "falling from the sky", "falling from the sky");
    count(landing, "shuttle", "shuttles");
    const bool orbit = std::any_of(trade_->state().visits.begin(), trade_->state().visits.end(),
                                   [&](const Visit& v) { return v.kind == VisitKind::Orbital && devHas(record.visits, v.id); });
    if (orbit) {
        parts.push_back("a trade ship in orbit");
    }
    for (const Quest& q : quests_->state().quests) {
        if (devHas(record.quests, q.id) && (q.state == QuestState::Offered || q.state == QuestState::Active)) {
            parts.push_back(q.state == QuestState::Offered ? "a quest on offer" : "a quest under way");
        }
    }
    for (const DisasterCondition& c : disasters_->active()) {
        if (devHas(record.disasters, static_cast<int>(c.kind)) && c.endsAt > time_.seconds) {
            parts.push_back(std::string("the ") + disasterKindName(c.kind));
        }
    }
    for (const NatureCondition& c : nature_->active()) {
        if (devHas(record.weather, c.incident)) {
            const Def* def = defs_->find("Incidents", c.incident);
            parts.push_back("the " + (def != nullptr ? def->label() : c.incident));
        }
    }
    int mad = 0;
    for (const Entity e : record.mad) {
        const Animal* animal = reg.valid(e) ? reg.try_get<Animal>(e) : nullptr;
        const Health* health = animal != nullptr ? reg.try_get<Health>(e) : nullptr;
        mad += animal != nullptr && animal->temper == AnimalTemper::Manhunter && (health == nullptr || !health->dead) ? 1 : 0;
    }
    count(mad, "mad animal", "mad animals");
    const DefId disease = record.disease.empty() ? DefId{} : health_->diseaseId(record.disease);
    int ill = 0;
    for (const Entity e : record.ill) {
        const Health* health = reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
        ill += health != nullptr && !health->dead && health_->diseaseSeverity(e, disease) > 0.0f ? 1 : 0;
    }
    count(ill, "sick person", "sick people");
    int blighted = 0;
    for (const BlightedPlant& b : disasters_->blighted()) {
        blighted += devHas(record.blighted, b.cell) ? 1 : 0;
    }
    count(blighted, "blighted plant", "blighted plants");
    const DefId plant = record.plant.empty() ? DefId{} : defs_->idOf("Things", record.plant);
    int plants = 0;
    for (const CellPos& c : record.plants) {
        plants += plants_->has(c) && plants_->defAt(c) == plant ? 1 : 0;
    }
    count(plants, "plant", "plants");
    std::string out;
    for (const std::string& part : parts) {
        out += (out.empty() ? "" : ", ") + part;
    }
    return out;
}

// ---- Clearing ----------------------------------------------------------------------------------

// A pawn is gone with what it came with; what it took from the colony stays where it stood.
bool Sim::devRemovePawn(Entity pawn) {
    entt::registry& reg = things_->registry();
    if (!things_->spawned(pawn)) {
        return false;
    }
    const Colonist* person = reg.try_get<Colonist>(pawn);
    if ((person != nullptr && person->protagonist) || reg.all_of<PlayerControl>(pawn)) {
        return false;  // never the body the player is in
    }
    raids_->dropLoot(pawn);
    const uint32_t event = reg.all_of<DevSpawned>(pawn) ? reg.get<DevSpawned>(pawn).event : 0;
    if (const Carrying* carrying = reg.try_get<Carrying>(pawn)) {
        const Entity item = carrying->thing;
        const bool own = reg.valid(item) && reg.all_of<DevSpawned>(item);
        reg.remove<Carrying>(pawn);
        if (reg.valid(item) && (own || !things_->spawnAt(item, cellOf(reg.get<Position>(pawn))))) {
            things_->destroy(item);
        }
    }
    if (event != 0) {
        if (const Gear* gear = reg.try_get<Gear>(pawn)) {
            std::vector<Entity> items = gear->apparel;
            items.insert(items.end(), gear->stowed.begin(), gear->stowed.end());
            items.insert(items.end(), gear->inventory.begin(), gear->inventory.end());
            items.push_back(gear->weapon);
            for (const Entity item : items) {
                if (reg.valid(item) && !reg.all_of<DevSpawned>(item)) {
                    combat_->unequip(pawn, item);
                }
            }
        }
    }
    riding_->leaveWith(pawn);
    mentalBreaks_->forget(pawn);
    raids_->removeForGood(pawn);
    return true;
}

void Sim::devRemoveSquads(const std::vector<uint32_t>& ids) {
    entt::registry& reg = things_->registry();
    std::vector<uint32_t> landers;
    for (const Shuttle& s : landing_->shuttles()) {
        if (s.squad != 0 && devHas(ids, s.squad)) {
            landers.push_back(s.id);
        }
    }
    for (const uint32_t lander : landers) {
        landing_->cancel(lander);
    }
    std::vector<Entity> gone;
    std::vector<Entity> camp;
    for (const Squad& squad : raids_->state().squads) {
        if (devHas(ids, squad.id)) {
            for (const SiegeBuild& build : squad.siege.builds) {
                camp.push_back(build.built);
            }
        }
    }
    for (const auto [e, raider] : reg.view<const Raider>().each()) {
        const Health* health = reg.try_get<Health>(e);
        if (devHas(ids, raider.squad) && (health == nullptr || !health->dead)) {
            gone.push_back(e);
        }
    }
    std::sort(gone.begin(), gone.end());
    for (const Entity e : gone) {
        devRemovePawn(e);
    }
    for (const Entity e : camp) {
        if (things_->spawned(e)) {
            devRemoveThing(e);
        }
    }
    raids_->dropSquads(ids);
}

void Sim::devRemoveThing(Entity thing) {
    jobs_->forget(thing);
    raids_->forget(thing);
    convoys_->forget(thing);
    things_->destroy(thing);
}

bool Sim::clearDevEvent(uint32_t id, std::string& error) {
    followDevEvents();  // whoever came since the last look
    const auto it = std::find_if(devEvents_.records.begin(), devEvents_.records.end(), [&](const DevEventRecord& r) { return r.id == id; });
    if (it == devEvents_.records.end()) {
        error = "nothing of that event is left";
        return false;
    }
    const DevEventRecord record = *it;
    entt::registry& reg = things_->registry();
    // The quests first, so none of them sees its people vanish and calls it a loss.
    for (const uint32_t quest : record.quests) {
        quests_->dropQuest(quest);
    }
    std::vector<uint32_t> shuttles;
    for (const Shuttle& s : landing_->shuttles()) {
        if ((s.visit != 0 && devHas(record.visits, s.visit)) || (s.quest != 0 && devHas(record.quests, s.quest))) {
            shuttles.push_back(s.id);
        }
    }
    for (const uint32_t shuttle : shuttles) {
        landing_->cancel(shuttle);
    }
    trade_->dropVisits(record.visits);
    clusters_->forgetAll(record.clusters, record.falls);
    devRemoveSquads(record.squads);
    for (const bool pawns : {true, false}) {  // the pawns first: what they drop or wear is settled by then
        for (const auto& [e, event] : devTagged(reg, id)) {
            (void)event;
            if (!reg.valid(e)) {
                continue;
            }
            if (reg.all_of<ArtilleryShell>(e)) {
                reg.destroy(e);
            } else if (reg.all_of<Mover>(e) == pawns && !devTaken(e)) {
                if (pawns) {
                    devRemovePawn(e);
                } else {
                    devRemoveThing(e);
                }
            }
        }
    }
    for (const int kind : record.disasters) {
        disasters_->endNow(static_cast<DisasterKind>(kind));
    }
    for (const std::string& spell : record.weather) {
        nature_->endNow(spell);
    }
    disasters_->cureBlight(record.blighted);
    for (const Entity e : record.mad) {
        animals_->calm(e);
    }
    if (const DefId disease = record.disease.empty() ? DefId{} : health_->diseaseId(record.disease); disease.valid()) {
        for (const Entity e : record.ill) {
            health_->cure(e, disease);
        }
    }
    if (const DefId plant = record.plant.empty() ? DefId{} : defs_->idOf("Things", record.plant); plant.valid()) {
        for (const CellPos& c : record.plants) {
            if (plants_->has(c) && plants_->defAt(c) == plant) {
                plants_->remove(c);
            }
        }
    }
    std::erase_if(devEvents_.records, [&](const DevEventRecord& r) { return r.id == id; });
    for (const auto& [e, event] : devTagged(reg, id)) {
        (void)event;
        reg.remove<DevSpawned>(e);  // what the colony took is the colony's
    }
    markDevPeople();
    return true;
}

void Sim::clearDevEnemies() {
    entt::registry& reg = things_->registry();
    std::vector<uint32_t> squads;
    for (const Squad& squad : raids_->state().squads) {
        if (!fighters_->alliedWithPlayer(squad.side)) {
            squads.push_back(squad.id);
        }
    }
    raids_->dropPending();
    std::vector<uint32_t> clusters;
    std::vector<uint32_t> falls;
    for (const MechCluster& c : clusters_->clusters()) {
        clusters.push_back(c.id);
    }
    for (const SkyFall& f : clusters_->falls()) {
        falls.push_back(f.id);
    }
    clusters_->forgetAll(clusters, falls);
    devRemoveSquads(squads);
    std::vector<Entity> pawns;
    std::vector<Entity> buildings;
    std::vector<Entity> mad;
    for (const auto [e, thing] : reg.view<const Thing>().each()) {
        if (!things_->spawned(e)) {
            continue;
        }
        const Health* health = reg.try_get<Health>(e);
        if (monsters_->isHive(thing.def)) {
            buildings.push_back(e);
        } else if (health != nullptr && health->dead) {
            continue;  // the fallen stay where they fell
        } else if (const Animal* animal = reg.try_get<Animal>(e)) {
            if (animal->wild && monsters_->isInsect(thing.def)) {
                pawns.push_back(e);
            } else if (animal->temper != AnimalTemper::Calm) {
                mad.push_back(e);
            }
        } else if (reg.all_of<ClusterPart>(e) && !reg.all_of<Mover>(e)) {
            buildings.push_back(e);
        } else if (const Faction* side = reg.try_get<Faction>(e);
                   side != nullptr && reg.all_of<Mover>(e) && side->id != kWildFaction && !fighters_->alliedWithPlayer(side->id) &&
                   !reg.any_of<Visitor, Prisoner>(e)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    std::sort(buildings.begin(), buildings.end());
    std::sort(mad.begin(), mad.end());
    for (const Entity e : pawns) {
        devRemovePawn(e);
    }
    for (const Entity e : buildings) {
        if (reg.valid(e)) {
            devRemoveThing(e);
        }
    }
    for (const Entity e : mad) {
        animals_->calm(e);
    }
    followDevEvents();
}

void Sim::applyDevEventCommand(const DevEventCommand& command, uint64_t id) {
    std::string error;
    switch (command.action) {
        case DevEventAction::Fire:
            if (!fireDevEvent(command, error)) {
                commandFailed(id, error);
            }
            return;
        case DevEventAction::Clear:
            if (!clearDevEvent(command.record, error)) {
                commandFailed(id, error);
            }
            return;
        case DevEventAction::ClearEnemies:
            clearDevEnemies();
            return;
    }
    commandFailed(id, "no such event action");
}

void Sim::stepDevEvents() {
    if (time_.steps % DevEventState::kFollowSteps == 0) {
        followDevEvents();
    }
}

}  // namespace colony
