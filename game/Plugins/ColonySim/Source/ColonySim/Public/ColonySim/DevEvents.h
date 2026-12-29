#pragma once

#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/SpawnWish.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

// The developer menu that makes any event happen (sneed 2026-12-23, docs/design/dev-events.md): F10 > Developer options >
// Spawn an event. The list is read from the data every time it is asked for, so an incident, quest, chapter or commander
// anybody adds is in it by itself. What can be chosen for an incident is its def's `choose`:
//   {"faction": "canRaid", "way": ["Assault", "Landers"], "edge": true, "spot": true}
// `faction` is the Factions flag of those that can send it; a def with `points` always offers a size.

// A faction an event can come from.
struct DevEventFaction {
    std::string faction;  // Factions defName
    std::string label;
    bool hostile = false;
    bool landers = false;  // it has craft of its own for this
    float power = 0.0f;    // combat power of one of its fighters on average: points / power is about how many come
};

// One line of the list.
struct DevEventInfo {
    std::string key;    // "incident:RaidEnemy", "quest:HoldTheLine", "story:Story_LongMercy", "boss:Mech_Furnace"
    std::string label;
    std::string group;  // the heading it stands under, in plain words
    std::string note;   // what it is, where the data says
    std::string why;    // why it can't happen at all yet; empty when it can
    float points = 0.0f;  // the size it would have now; 0: it has no size
    bool threat = false;  // "Nobody turns hostile" stops it
    bool canStart = false;  // a side quest that can begin at once, as if the player had said yes
    bool edge = false;
    bool spot = false;
    std::vector<DevEventFaction> factions;                 // empty: no choice
    std::vector<std::pair<std::string, std::string>> ways;  // SpawnWish::way and its name in plain words; empty: no choice
    // The menu's own words where the usual ones don't fit (empty: the usual ones).
    std::string factionAsk;   // the heading over `factions`
    std::string anyFaction;   // no choice made there
    std::string wayAsk;       // the same over `ways`
    std::string anyWay;
    std::string anyPlace;
    std::string each;         // `points` counts these: "targets", "on each side"; empty: it is a raid's size
    int most = 0;             // the highest count that can be asked for
};

// On everything a developer event put on the map (entity ids get used again, so a list of ids alone would not do).
struct DevSpawned {
    uint32_t event = 0;
};

// One event the menu made, for as long as anything of it is left.
struct DevEventRecord {
    uint32_t id = 0;
    std::string key;
    std::string label;
    int64_t at = 0;  // game second
    std::vector<uint32_t> squads;
    std::vector<uint32_t> visits;
    std::vector<uint32_t> quests;
    std::vector<uint32_t> clusters;
    std::vector<uint32_t> falls;       // what is falling from the sky and belongs to no cluster
    std::vector<int> disasters;        // DisasterKind
    std::vector<std::string> weather;  // NatureEvents' spells, by incident
    std::vector<Entity> mad;           // the map's own animals it drove mad
    std::vector<Entity> ill;
    std::string disease;               // Hediffs defName: what they caught
    std::vector<CellPos> blighted;
    std::vector<CellPos> plants;
    std::string plant;                 // Things defName: what it made grow there
};

// Saved as a whole (section "devEvents"), with every DevSpawned.
struct DevEventState {
    uint32_t next = 1;
    std::vector<DevEventRecord> records;  // oldest first
    static constexpr size_t kKept = 60;   // older ones can't be cleared any more
    static constexpr int kFollowSteps = 30;
};

// "Fights and targets", our own events (DevFights.cpp): DevEventInfo::key. For the fight SpawnWish::way is the other side's faction.
inline constexpr const char* kDevFightSides = "fight:sides";
inline constexpr const char* kDevFightTargets = "fight:targets";

}  // namespace colony
