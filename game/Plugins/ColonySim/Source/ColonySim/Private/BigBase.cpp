#include "ColonySim/BigBase.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony {

namespace {

// Each block of 5 x 5 rooms is built of its own stuff, as bases grow.
const char* const kBigBaseStuff[] = {"BlocksSandstone", "BlocksGranite", "WoodLog", "Steel", "BlocksMarble", "BlocksSlate"};
struct BigBaseFloor {
    const char* def;
    const char* stuff;
};
const BigBaseFloor kBigBaseFloors[] = {{"WoodFloor", ""}, {"StoneTile", "BlocksSandstone"}, {"Concrete", ""}, {"Flagstone", "BlocksGranite"}, {"SterileTile", ""}};

struct BigBasePiece {
    const char* def;
    int dx;
    int dy;
    Rot4 rot;
    const char* stuff;
};

// What stands in the rooms, by kind of room (cells from the room's south-west inside corner; what does not fit is left out).
const std::vector<std::vector<BigBasePiece>>& bigBaseRooms() {
    static const std::vector<std::vector<BigBasePiece>> rooms = {
        // Bedroom
        {{"DoubleBed", 0, 3, Rot4::North, "WoodLog"}, {"Bookcase", 4, 4, Rot4::South, "WoodLog"}, {"PottedPalm", 6, 0, Rot4::North, ""}, {"CoffeeTable", 3, 1, Rot4::North, "WoodLog"},
         {"SideTableRadio", 2, 4, Rot4::North, "WoodLog"}},
        // Workshop
        {{"MachiningTable", 0, 4, Rot4::South, "Steel"}, {"StonecutterTable", 4, 4, Rot4::South, "Steel"}, {"ElectricSmithy", 4, 0, Rot4::North, "Steel"}, {"Stool", 1, 2, Rot4::North, "WoodLog"},
         {"Stool", 5, 2, Rot4::North, "WoodLog"}},
        // Lounge
        {{"BilliardsTable", 1, 1, Rot4::North, "WoodLog"}, {"PokerTable", 4, 0, Rot4::North, "WoodLog"}, {"FlatscreenTelevision", 4, 4, Rot4::South, "Steel"}, {"PottedMonstera", 6, 4, Rot4::North, ""},
         {"Stool", 3, 1, Rot4::North, "WoodLog"}, {"Stool", 6, 1, Rot4::North, "WoodLog"}},
        // Kitchen and dining
        {{"ElectricStove", 0, 4, Rot4::South, "Steel"}, {"ButcherTable", 4, 4, Rot4::South, "Steel"}, {"Table2x4", 3, 0, Rot4::North, "WoodLog"}, {"Stool", 2, 0, Rot4::North, "WoodLog"},
         {"Stool", 2, 2, Rot4::North, "WoodLog"}, {"Stool", 5, 0, Rot4::North, "WoodLog"}, {"Stool", 5, 2, Rot4::North, "WoodLog"}},
        // Hospital
        {{"HospitalBed", 0, 3, Rot4::North, "Steel"}, {"HospitalBed", 2, 3, Rot4::North, "Steel"}, {"HospitalBed", 4, 3, Rot4::North, "Steel"}, {"MultiAnalyzer", 5, 0, Rot4::North, "Steel"}},
        // Store room: goods only
        {},
        // Laboratory
        {{"DrugLab", 0, 4, Rot4::South, "Steel"}, {"ServerRack", 5, 4, Rot4::South, "Steel"}, {"ServerRack", 6, 4, Rot4::South, "Steel"}, {"DeskComputer", 3, 0, Rot4::North, "Steel"},
         {"FloorVase", 0, 0, Rot4::North, ""}},
    };
    return rooms;
}

DefId bigBaseStuffId(const Sim& sim, const char* stuff) {
    return stuff[0] ? sim.defs().idOf("Things", stuff) : DefId{};
}

// Makes it finished, made of its stuff at its stuff's hit points.
Entity bigBaseSpawn(Sim& sim, const char* def, const char* stuffName, CellPos cell, Rot4 rot) {
    const DefId id = sim.defs().idOf("Things", def);
    if (!id.valid()) {
        return kNoEntity;
    }
    const Def& d = sim.defs().get(id);
    const CellRect rect = footprintRect(cell, std::max(1, static_cast<int>(d.numberAt("size", 0, 1.0))), std::max(1, static_cast<int>(d.numberAt("size", 1, 1.0))), rot);
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, cell.level};
            if (!sim.map().inBounds(c) || sim.map().buildingAt(c) != kNoEntity) {
                return kNoEntity;
            }
        }
    }
    const Entity made = sim.things().spawn(id, cell, 1, rot);
    const DefId stuff = bigBaseStuffId(sim, stuffName);
    if (made != kNoEntity && stuff.valid()) {
        entt::registry& registry = sim.things().registry();
        registry.emplace_or_replace<BuiltOf>(made, BuiltOf{stuff});
        if (HitPoints* hp = registry.try_get<HitPoints>(made)) {
            hp->max = std::max(1, static_cast<int>(std::lround(hp->max * sim.defs().get(stuff).number("stuffProps.statFactors.MaxHitPoints", 1.0))));
            hp->current = hp->max;
        }
    }
    return made;
}

const char* bigBaseStuffAt(const BigBaseSpec& spec, int x, int y) {
    const int block = x / ((spec.roomWidth + 1) * 5) + 2 * (y / ((spec.roomHeight + 1) * 5));
    return kBigBaseStuff[static_cast<std::size_t>(block) % std::size(kBigBaseStuff)];
}

}  // namespace

BigBaseCounts setUpBigBase(Sim& sim, const BigBaseSpec& spec) {
    BigBaseCounts counts;
    const int sizeX = bigBaseSizeX(spec);
    const int sizeY = bigBaseSizeY(spec);
    const int stepX = spec.roomWidth + 1;
    const int stepY = spec.roomHeight + 1;
    for (int y = -1; y <= sizeY; ++y) {
        for (int x = -1; x <= sizeX; ++x) {
            const CellPos c{spec.corner.x + x, spec.corner.y + y, 0};
            if (sim.map().inBounds(c) && sim.plants().has(c)) {
                sim.plants().remove(c);
            }
        }
    }
    // Walls all round and between the rooms, a door in the middle of each room's south wall.
    std::vector<CellPos> windows;
    for (int y = 0; y < sizeY; ++y) {
        for (int x = 0; x < sizeX; ++x) {
            const bool alongX = y % stepY == 0;
            const bool alongY = x % stepX == 0;
            if (!alongX && !alongY) {
                continue;
            }
            const CellPos c{spec.corner.x + x, spec.corner.y + y, 0};
            const char* stuff = bigBaseStuffAt(spec, std::min(x, sizeX - 2), std::min(y, sizeY - 2));
            if (alongX && !alongY && y < sizeY - 1 && x % stepX == stepX / 2) {
                counts.doors += bigBaseSpawn(sim, "Door", "WoodLog", c, Rot4::North) != kNoEntity ? 1 : 0;
                continue;
            }
            const bool made = bigBaseSpawn(sim, "Wall", stuff, c, Rot4::North) != kNoEntity;
            counts.walls += made ? 1 : 0;
            const bool outer = x == 0 || y == 0 || x == sizeX - 1 || y == sizeY - 1;
            const bool middle = (alongX ? x % stepX == 2 || x % stepX == stepX - 2 : y % stepY == stepY / 2) && !(alongX && alongY);
            if (made && outer && middle) {
                windows.push_back(c);
            }
        }
    }
    for (const CellPos c : windows) {
        counts.windows += sim.windows().add(c) ? 1 : 0;
    }
    const std::vector<std::vector<BigBasePiece>>& kinds = bigBaseRooms();
    for (int ry = 0; ry < spec.roomsY; ++ry) {
        for (int rx = 0; rx < spec.roomsX; ++rx) {
            ++counts.rooms;
            const CellPos in{spec.corner.x + rx * stepX + 1, spec.corner.y + ry * stepY + 1, 0};
            const int kind = (rx * 3 + ry * 5) % static_cast<int>(kinds.size());
            const BigBaseFloor& laid = kBigBaseFloors[static_cast<std::size_t>(rx + ry * 2) % std::size(kBigBaseFloors)];
            const DefId floor = sim.defs().idOf("Terrain", laid.def);
            const DefId floorStuff = bigBaseStuffId(sim, laid.stuff);
            for (int y = 0; y < spec.roomHeight; ++y) {
                for (int x = 0; x < spec.roomWidth; ++x) {
                    counts.floors += floor.valid() && sim.floors().set(CellPos{in.x + x, in.y + y, 0}, floor, floorStuff) ? 1 : 0;
                }
            }
            for (const BigBasePiece& p : kinds[static_cast<std::size_t>(kind)]) {
                if (p.dx < spec.roomWidth && p.dy < spec.roomHeight) {
                    counts.furniture += bigBaseSpawn(sim, p.def, p.stuff, CellPos{in.x + p.dx, in.y + p.dy, 0}, p.rot) != kNoEntity ? 1 : 0;
                }
            }
            const Entity torch = bigBaseSpawn(sim, "TorchLamp", "", CellPos{in.x, in.y + 1, 0}, Rot4::North);
            if (torch != kNoEntity) {
                if (sim.things().registry().all_of<Fuel>(torch)) {
                    sim.jobs().fuel().add(torch, static_cast<int>(sim.jobs().fuel().specOf(torch).capacity));
                }
                ++counts.lamps;
            }
            const bool store = kinds[static_cast<std::size_t>(kind)].empty();
            static const char* const kGoods[] = {"Steel", "WoodLog", "BlocksGranite", "ComponentIndustrial"};
            for (int i = 0; i < (store ? 20 : 2); ++i) {
                const CellPos c = store ? CellPos{in.x + 1 + i % 5, in.y + i / 5, 0} : CellPos{in.x + spec.roomWidth - 1, in.y + 2 + i, 0};
                const DefId good = sim.defs().idOf("Things", kGoods[static_cast<std::size_t>(i + rx) % std::size(kGoods)]);
                if (good.valid() && sim.map().inBounds(c) && sim.map().buildingAt(c) == kNoEntity) {
                    const int stack = std::max(1, static_cast<int>(sim.defs().get(good).integer("stackLimit", 1)));
                    counts.stacks += sim.things().spawn(good, c, stack) != kNoEntity ? 1 : 0;
                }
            }
        }
    }
    return counts;
}

CellPos editBigBase(Sim& sim, const BigBaseSpec& spec, int edit) {
    // Walls between rooms, one after another over the whole base, never one with a door or a corner.
    const int place = edit / 2;
    const int rx = 1 + (place * 3) % std::max(1, spec.roomsX - 1);
    const int ry = (place * 7) % spec.roomsY;
    const int x = rx * (spec.roomWidth + 1);
    const int y = ry * (spec.roomHeight + 1) + 1 + place % spec.roomHeight;
    const CellPos c{spec.corner.x + x, spec.corner.y + y, 0};
    if (edit % 2 == 0) {
        const Entity wall = sim.map().buildingAt(c);
        if (wall != kNoEntity) {
            sim.things().destroy(wall);
        }
    } else {
        bigBaseSpawn(sim, "Wall", bigBaseStuffAt(spec, x, y), c, Rot4::North);
    }
    return c;
}

}  // namespace colony
