#pragma once

#include "ColonySim/Grid.h"

#include <string>

namespace colony {

// What the player asked for when making an event happen from the developer menu (DevEvents.h, docs/design/dev-events.md).
// RaidSystem holds it (`wish()`) only while that one command runs, so it is never saved; null the rest of the time, when
// everything draws as it always does. Whoever looks for a way in or a landing place asks it: a new event that uses
// RaidSystem::findEntry, AnimalSystem::arrive or NatureEvents' spots follows it without doing anything.
struct SpawnWish {
    std::string faction;   // Factions defName; empty: drawn as usual
    std::string way;       // one of the event's ways (DevEventInfo::ways); empty: as usual
    int edge = -1;         // 0 north, 1 east, 2 south, 3 west; -1: as usual
    bool hasCell = false;  // here, or as near as there is room
    CellPos cell;
};

}  // namespace colony
