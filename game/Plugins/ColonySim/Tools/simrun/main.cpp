// simrun: runs the sim with no graphics, prints a summary and can write a
// top-down PNG of the map.
//   simrun --seed 42 --size 512 --days 1 --png map.png
//   simrun --seed 42 --size 1024 --days 1 --pawns 20 --items 300   (Stage 0 sim speed test)
//   simrun --seed 42 --size 512 --days 0 --regions regions.png   (picture of regions and groups)
//   simrun --seed 42 --size 512 --days 0 --sight sight.png   (what a pawn sees among test walls)
//   simrun --size 64 --days 0 --light light.png --hour 22   (light at that hour round lamps and a roofed room)
//   simrun --replay bug.replay.json            (plays a replay and says whether it matched)
//   simrun --replay scenario.json --record out.replay.json
//   simrun --seed 42 --size 1024 --days 1 --pawns 100 --items 2000 --data game/Plugins/ColonySim/Tests/data
//                                     (pathfinding load test, with the test fixture defs; S3)
//   simrun --seed 42 --days 1 --pawns 10 --items 100 --save game.save   (writes a save after the run)
//   simrun --load game.save --days 1 --save later.save    (continues a save; --days defaults to 0)
//   simrun --load game.save --days 0 --save-json game.json   (readable dump of a save)
//   simrun --seed 42 --size 128 --days 60 --weather   (a line a day: season, temperatures, weather, snow; E1)
//   simrun --seed 42 --size 128 --days 2 --day-minutes 120   (a 2-hour day: --days counts game days)
//   simrun --scenario colony [--seed 42] [--size 512] [--days 5] [--verbose]   (the colony test, C10;
//                                     exit 1 if a check fails, docs/design/colony-scenario.md)
//   simrun --perf [--seed 42] [--size 1024] [--days 1] [--budget MS]   (the sim cost check, S9: 30 colonists, 300 tame animals, crops
//                                     and rooms; a table of what each system costs per step, exit 1 over --budget; docs/design/sim-cost.md)
//   simrun --scenario year [--seed 42] [--days 60] [--narrator NAME] [--start CrashlandedRainforest]   (C25: the colony year with the narrator; docs/design/colony-scenario.md)
//   simrun --scenario crowd --people 200 --days 1   (a settlement of hundreds, run by departments and stock orders)
//   simrun --scenario year --biome Desert --soak --soak-reload 24 --soak-dump out/desert   (the bug watch: reports stuck and starving
//                                     pawns, broken numbers and visits that never end; a copy made by saving and loading every
//                                     24 game hours plays along and must stay the same game; docs/design/colony-scenario.md)
//   simrun --scenario house [--seed 42] [--days 3] [--png house.png] [--verbose]   (the two-storey house, M4: builds, sleeps and hauls
//                                     across two levels, writes house-level0.png and house-level1.png; docs/design/house-scenario.md)
//   simrun --shopfronts out.json [--shopfronts-in frontages.json | --shopfronts-street HA[:40]] [--seed 42] [--hour 20]
//          (signs, shop fronts and graffiti for a street's frontages as JSON; docs/design/shop-fronts.md)
//   simrun --shoprow row.json [--seed 42] [--shoprow-lots 5]   (a shop row from the Shop Row kit as JSON; docs/design/shop-row.md)
//   simrun --joined [--seed 42] [--size 1000] [--battle 100] [--png joined.png]   (one connected world: a walk into the next tile and
//                                     home, what live tiles cost; --joined-walk [--budget MS] stops after the walk; docs/design/joined-world.md)
//   simrun --world world.png [--seed 42] [--world-size 120x60] [--world-scale 40] [--check]   (the world map: biomes, rivers, roads, settlements; docs/design/world-map.md)
//   simrun --seed 42 --on-world [--world-tile N] [--world-size WxH] --start Crashlanded --days 1   (the game on a world, W2:
//                                     the start tile's biome, climate and map seed; prints the tile; docs/design/world-map.md)
//   simrun --seed 42 --home --size 1000 --start Crashlanded --days 1   (the one start location of a new game)
//   simrun --seed 42 --on-world --start Crashlanded --caravan --days 8 --check   (a caravan, W4: two colonists take the
//                                     survival meals to the nearest settlement and come home; docs/design/caravans.md)
//   simrun --seed 42 --on-world --start Crashlanded --caravan --visit --days 8 --check   (W5: at the settlement they walk
//                                     onto its map, stay half a day and leave from there; --visit-png FILE draws that map;
//                                     docs/design/other-maps.md)
//   simrun --power [--days 3] [--verbose]   (the power check, E5: solar, batteries, lamps and a switch; docs/design/power.md)
//   simrun --seed 42 --size 1024 --days 3 --animals [--animal-percent 300] --check   (wild animals, N1:
//                                     herds by biome, a report of them, checks they stay on walkable ground)
//   simrun --seed 42 --size 256 --days 3 --farm 500 --check   (a farm of tame chickens, N4: they are fed every hour; reports
//                                     eggs, chicks and what a step costs on the minute the breeding pass runs; docs/design/breeding.md)
//   simrun --seed 42 --size 256 --days 1 --start Crashlanded --fire --check   (a grass fire lit near the colonists, E4: they put it out;
//                                     reports fires, peak size, burnt-up things, pawns that caught fire; docs/design/fire.md)
// --replay takes the settings and commands from the file and runs to its endStep (--days
// overrides). --record writes what this run did as a replay, with its state hashes.
// --check makes it exit with 1 if any job or path search failed.
// Defs load from --data (default: the repo's data folder). The hauling test needs the Things defs
// Human and Steel and the WorkTypes def Hauling, which data/defs provides. Its pawns haul items
// scattered over the map to a stockpile zone in the middle through the job system (C1).
#include "ColonyScenario.h"
#include "CrowdScenario.h"
#include "BattleScenario.h"
#include "MountedBattle.h"
#include "JoinedScenario.h"
#include "PerfScenario.h"
#include "HouseScenario.h"
#include "PowerScenario.h"
#include "WildlifeScenario.h"
#include "WorldMap.h"
#include "DifficultyTable.h"
#include "EconomyRun.h"
#include "FactionRaids.h"
#include "RaidSoak.h"
#include "RailMaps.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/LairMesh.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Breeding.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/FieldCare.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/ShopFronts.h"
#include "ColonySim/ShopRow.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/ThreatMap.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Things.h"
#include "ColonySim/Version.h"
#include "ColonySim/Weather.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Options {
    float coastDeg = std::numeric_limits<float>::quiet_NaN();  // --coast DEG[,SHARE]: force a sea coast that way
    float coastShare = 0.25f;
    uint64_t seed = 42;
    int size = 1024;
    bool sizeGiven = false;
    double days = 1.0;
    bool daysGiven = false;
    int dayMinutes = colony::kBaseDayMinutes;  // --day-minutes: the day length (docs/design/day-length.md)
    int pawns = 0;
    int items = 0;
    int pathBudget = colony::Pathfinder::kDefaultBudget;
    std::string start;  // a Scenarios def; prints the colonists it makes
    std::string reroll;  // with --start: slots to reroll before the game starts, e.g. "0,2"
    std::string scenario;  // "colony": the scripted colony test (C10)
    crowdscenario::Options crowd;  // --scenario crowd: --people N, --no-departments
    colonyscenario::SoakOptions soak;  // --soak, --soak-reload HOURS, --soak-dump PATH, --biome NAME
    bool year = false;     // --year: the colony scenario with animals and a farm, for long runs
    bool verbose = false;  // --scenario, --power: an hourly line on stderr
    int wildlife = -1;  // --wildlife <heads hunted a day>
    bool wildNumbers = false;
    bool power = false;    // --power: the power check (E5)
    bool perf = false;     // --perf: the sim cost check (S9)
    int mountedBattle = 0; // --mounted-battle N: N a side on foot, on horses and on wheels (riding.md)
    double budget = 0.0;   // --budget MS: --perf fails if the average step costs more
    std::string shopRow;   // --shoprow FILE: lay a shop row from --seed and write it as JSON (docs/design/shop-row.md)
    int shopRowLots = 5;   // --shoprow-lots N
    std::string shopFronts;        // --shopfronts FILE: dress frontages with shop fronts, signs and graffiti, write JSON
    std::string shopFrontsIn;      // --shopfronts-in FILE: the frontages (else a test street)
    std::string shopFrontsStreet = "HA:30";  // --shopfronts-street DISTRICT[:COUNT]
    bool joined = false;   // --joined: the one connected world's walk and costs (docs/design/joined-world.md)
    bool joinedQuick = false;
    std::string railDir;   // --rail DIR: pictures of the railway's maps (RailMaps.h)
    std::string worldPng;  // --world FILE: make the world map of --seed and draw it (docs/design/world-map.md)
    int worldWidth = 0;    // --world-size WxH (0: the def's)
    int worldHeight = 0;
    int worldScale = 16;   // --world-scale N: pixels a tile in --world's picture (the game's own has 40)
    bool onWorld = false;  // --on-world: play on a world (SimSettings::world); --world-tile N picks its start tile
    int worldTile = -1;
    bool home = false;  // --home: the one start location every new game has (docs/design/start-location.md)
    bool caravan = false;  // --caravan: two colonists go to the nearest settlement and back (W4)
    bool visit = false;    // --visit: with --caravan, they walk onto the settlement's map and leave from it (W5)
    std::string visitPng;  // --visit-png: the visited map, drawn at the end
    std::vector<std::string> dig;  // --dig X,Y,W,H: rock dug out of the --dress-json export, for previews of tunnels
    std::string visitDress;  // --visit-dress: the visited map as --dress-json writes it (crops, fences too)
    bool check = false;  // exit 1 if a job or a path search failed
    bool weather = false;  // print a line a day of the weather (E1)
    int gather = 0;      // mark rock to mine and plants to harvest this many cells round the middle
    int animals = 0;     // wild animals as a percent of the biome's density (0: none; --animals alone means 100)
    int farm = 0;        // --farm N: N tame chickens, fed every hour (N4)
    bool fire = false;   // --fire: light a grass fire near the first colonist ten minutes in (E4)
    double raid = -1.0;  // start a pirate raid of this many points at the first step (0: the colony's threat points)
    std::string raidStrategy = "Assault";  // --raid-strategy NAME: Assault, Sappers, DropPods, Thieves, Kidnappers, Siege or Auto (F12, sieges.md)
    int battle = 0;      // --battle N: big battles of N a side, one per seed (docs/design/big-battles.md)
    int battleSeeds = 1;  // --seeds N: how many of them, from --seed on
    int battleAllies = 0;  // --allies N: friends that come to help the first side
    bool battleCommanded = false;  // --commanded: the first side is the player's, under one squad order
    int battleCommanders = 3;  // --commander off|first|second|both: whose raid (or army) has a commander (docs/design/commander.md)
    std::string battleStyle;   // --style NAME: how the first side's commander fights, with --commanded
    bool battleOrders = false;  // --orders: print what the commanders say
    int battleSteps = 3600;  // --steps N: at most this long each
    int factionRaids = 0;       // --faction-raids N: every hostile faction against three bases over N seeds
    std::string raidFaction;    // --raid-faction X: only this one
    float factionPoints = 900.0f;  // --faction-points P
    int raidSoak = 0;    // --raid-soak N: the F7 soak over N seeds from --seed
    int difficultyTable = 0;  // --difficulty-table N: raids of N seeds a colony
    int economyDays = 0;  // --economy N: the towns' trade alone, for N days
    int difficultyFights = 0;  // --fights N: and N of them fought out
    bool armed = false;  // give every colonist an assault rifle first (not a command: not in replays)
    bool medics = false; // --medics: the first colonist is the alarm's Medic, the second its Firefighter (F10)
    std::string narrator;    // --narrator NAME: a SetNarratorCommand at the first step (T1)
    std::string difficulty;  // --difficulty NAME: with it
    std::string dressJson, region;
    bool lair = false;     // --lair: the great insect lair under the map (docs/design/insect-lair.md)
    std::vector<colony::CellPos> lairBlasts;  // --lair-blast: a mortar shell's burst down there, before it is written
    std::string lairJson;  // --lair-json: its drawn shape, its pieces, who is in it, and the ground round its hole
    std::string png;
    std::string regionsPng;
    std::string replay;
    std::string record;
    std::string sightPng;
    std::string lightPng;
    double lightHour = 22.0;  // --light: the hour of day to draw
    std::string load;
    std::string save;
    std::string saveJson;
    bool hasOutdoor = false;  // --outdoor C: hold the outdoor temperature fixed (docs/design/temperature.md)
    double outdoor = 0.0;
    int64_t roundtrip = 0;  // --roundtrip N: every N game seconds save, load, compare, and run both 600 steps on
#ifdef COLONY_DATA_DIR
    std::string data = COLONY_DATA_DIR;
#else
    std::string data = "data";
#endif
};

bool parseOptions(int argc, char** argv, Options& out) {
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (std::strcmp(arg, "--seed") == 0 && hasValue) {
            out.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(arg, "--size") == 0 && hasValue) {
            out.size = std::atoi(argv[++i]);
            out.sizeGiven = true;
        } else if (std::strcmp(arg, "--days") == 0 && hasValue) {
            out.days = std::atof(argv[++i]);
            out.daysGiven = true;
        } else if (std::strcmp(arg, "--day-minutes") == 0 && hasValue) {
            out.dayMinutes = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--pawns") == 0 && hasValue) {
            out.pawns = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--items") == 0 && hasValue) {
            out.items = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--path-budget") == 0 && hasValue) {
            out.pathBudget = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--start") == 0 && hasValue) {
            out.start = argv[++i];
        } else if (std::strcmp(arg, "--reroll") == 0 && hasValue) {
            out.reroll = argv[++i];
        } else if (std::strcmp(arg, "--scenario") == 0 && hasValue) {
            out.scenario = argv[++i];
        } else if (std::strcmp(arg, "--joined") == 0 || std::strcmp(arg, "--joined-walk") == 0) {
            out.joined = true;
            out.joinedQuick = std::strcmp(arg, "--joined-walk") == 0;
        } else if (std::strcmp(arg, "--perf") == 0) {
            out.perf = true;
        } else if (std::strcmp(arg, "--mounted-battle") == 0 && hasValue) {
            out.mountedBattle = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--budget") == 0 && hasValue) {
            out.budget = std::atof(argv[++i]);
        } else if (std::strcmp(arg, "--shoprow") == 0 && hasValue) {
            out.shopRow = argv[++i];
        } else if (std::strcmp(arg, "--shopfronts") == 0 && hasValue) {
            out.shopFronts = argv[++i];
        } else if (std::strcmp(arg, "--shopfronts-in") == 0 && hasValue) {
            out.shopFrontsIn = argv[++i];
        } else if (std::strcmp(arg, "--shopfronts-street") == 0 && hasValue) {
            out.shopFrontsStreet = argv[++i];
        } else if (std::strcmp(arg, "--shoprow-lots") == 0 && hasValue) {
            out.shopRowLots = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--rail") == 0 && hasValue) {
            out.railDir = argv[++i];
        } else if (std::strcmp(arg, "--world") == 0 && hasValue) {
            out.worldPng = argv[++i];
        } else if (std::strcmp(arg, "--world-size") == 0 && hasValue) {
            std::sscanf(argv[++i], "%dx%d", &out.worldWidth, &out.worldHeight);
        } else if (std::strcmp(arg, "--world-scale") == 0 && hasValue) {
            out.worldScale = std::clamp(std::atoi(argv[++i]), 4, 64);
        } else if (std::strcmp(arg, "--on-world") == 0) {
            out.onWorld = true;
        } else if (std::strcmp(arg, "--home") == 0) {
            out.onWorld = true;
            out.home = true;
        } else if (std::strcmp(arg, "--world-tile") == 0 && hasValue) {
            out.onWorld = true;
            out.worldTile = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--caravan") == 0) {
            out.caravan = true;
        } else if (std::strcmp(arg, "--visit") == 0) {
            out.visit = true;
        } else if (std::strcmp(arg, "--visit-dress") == 0 && i + 1 < argc) {
            out.visitDress = argv[++i];
        } else if (std::strcmp(arg, "--visit-png") == 0 && i + 1 < argc) {
            out.visitPng = argv[++i];
        } else if (std::strcmp(arg, "--power") == 0) {
            out.power = true;
        } else if (std::strcmp(arg, "--verbose") == 0) {
            out.verbose = true;
        } else if (std::strcmp(arg, "--gather") == 0 && hasValue) {
            out.gather = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--people") == 0 && hasValue) {
            out.crowd.people = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--crowd-save") == 0 && hasValue) {
            out.crowd.save = argv[++i];
        } else if (std::strcmp(arg, "--no-departments") == 0) {
            out.crowd.departments = false;
        } else if (std::strcmp(arg, "--soak") == 0) {
            out.soak.on = true;
        } else if (std::strcmp(arg, "--soak-reload") == 0 && hasValue) {
            out.soak.on = true;
            out.soak.reloadHours = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--soak-dump") == 0 && hasValue) {
            out.soak.on = true;
            out.soak.dumpBase = argv[++i];
        } else if (std::strcmp(arg, "--biome") == 0 && hasValue) {
            out.soak.biome = argv[++i];
        } else if (std::strcmp(arg, "--year") == 0) {
            out.year = true;
        } else if (std::strcmp(arg, "--animals") == 0) {
            out.animals = std::max(out.animals, 100);
        } else if (std::strcmp(arg, "--wildlife") == 0 && hasValue) {
            out.wildlife = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--wild-numbers") == 0) {
            out.wildNumbers = true;
        } else if (std::strcmp(arg, "--fire") == 0) {
            out.fire = true;
        } else if (std::strcmp(arg, "--farm") == 0 && hasValue) {
            out.farm = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--animal-percent") == 0 && hasValue) {
            out.animals = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--battle") == 0 && hasValue) {
            out.battle = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--seeds") == 0 && hasValue) {
            out.battleSeeds = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--commanded") == 0) {
            out.battleCommanded = true;
        } else if (std::strcmp(arg, "--allies") == 0 && hasValue) {
            out.battleAllies = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--commander") == 0 && hasValue) {
            const std::string who = argv[++i];
            out.battleCommanders = who == "off" ? 0 : who == "first" ? 1 : who == "second" ? 2 : 3;
        } else if (std::strcmp(arg, "--style") == 0 && hasValue) {
            out.battleStyle = argv[++i];
        } else if (std::strcmp(arg, "--orders") == 0) {
            out.battleOrders = true;
        } else if (std::strcmp(arg, "--steps") == 0 && hasValue) {
            out.battleSteps = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--faction-raids") == 0 && hasValue) {
            out.factionRaids = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--raid-faction") == 0 && hasValue) {
            out.raidFaction = argv[++i];
        } else if (std::strcmp(arg, "--faction-points") == 0 && hasValue) {
            out.factionPoints = static_cast<float>(std::atof(argv[++i]));
        } else if (std::strcmp(arg, "--raid-soak") == 0 && hasValue) {
            out.raidSoak = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--difficulty-table") == 0 && hasValue) {
            out.difficultyTable = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--economy") == 0 && hasValue) {
            out.economyDays = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--fights") == 0 && hasValue) {
            out.difficultyFights = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--raid-strategy") == 0 && hasValue) {
            out.raidStrategy = argv[++i];
        } else if (std::strcmp(arg, "--raid") == 0 && hasValue) {
            out.raid = std::atof(argv[++i]);
        } else if (std::strcmp(arg, "--armed") == 0) {
            out.armed = true;
        } else if (std::strcmp(arg, "--medics") == 0) {
            out.medics = true;
        } else if (std::strcmp(arg, "--narrator") == 0 && hasValue) {
            out.narrator = argv[++i];
        } else if (std::strcmp(arg, "--difficulty") == 0 && hasValue) {
            out.difficulty = argv[++i];
        } else if (std::strcmp(arg, "--check") == 0) {
            out.check = true;
        } else if (std::strcmp(arg, "--weather") == 0) {
            out.weather = true;
        } else if (std::strcmp(arg, "--coast") == 0 && hasValue) {
            const char* text = argv[++i];
            out.coastDeg = static_cast<float>(std::atof(text));
            if (const char* comma = std::strchr(text, ',')) {
                out.coastShare = static_cast<float>(std::atof(comma + 1));
            }
        } else if (std::strcmp(arg, "--dig") == 0 && hasValue) {
            out.dig.emplace_back(argv[++i]);
        } else if (std::strcmp(arg, "--lair") == 0) {
            out.lair = true;
        } else if (std::strcmp(arg, "--lair-json") == 0 && hasValue) {
            out.lair = true;
            out.lairJson = argv[++i];
        } else if (std::strcmp(arg, "--lair-blast") == 0 && hasValue) {
            colony::CellPos at{0, 0, colony::Map::kDeepLevel};
            if (std::sscanf(argv[++i], "%d,%d", &at.x, &at.y) != 2) {
                return false;
            }
            out.lairBlasts.push_back(at);
        } else if (std::strcmp(arg, "--dress-json") == 0 && hasValue) {
            out.dressJson = argv[++i];
        } else if (std::strcmp(arg, "--region") == 0 && hasValue) {
            out.region = argv[++i];
        } else if (std::strcmp(arg, "--png") == 0 && hasValue) {
            out.png = argv[++i];
        } else if (std::strcmp(arg, "--regions") == 0 && hasValue) {
            out.regionsPng = argv[++i];
        } else if (std::strcmp(arg, "--sight") == 0 && hasValue) {
            out.sightPng = argv[++i];
        } else if (std::strcmp(arg, "--light") == 0 && hasValue) {
            out.lightPng = argv[++i];
        } else if (std::strcmp(arg, "--hour") == 0 && hasValue) {
            out.lightHour = std::atof(argv[++i]);
        } else if (std::strcmp(arg, "--data") == 0 && hasValue) {
            out.data = argv[++i];
        } else if (std::strcmp(arg, "--replay") == 0 && hasValue) {
            out.replay = argv[++i];
        } else if (std::strcmp(arg, "--record") == 0 && hasValue) {
            out.record = argv[++i];
        } else if (std::strcmp(arg, "--load") == 0 && hasValue) {
            out.load = argv[++i];
        } else if (std::strcmp(arg, "--save") == 0 && hasValue) {
            out.save = argv[++i];
        } else if (std::strcmp(arg, "--save-json") == 0 && hasValue) {
            out.saveJson = argv[++i];
        } else if (std::strcmp(arg, "--roundtrip") == 0 && hasValue) {
            out.roundtrip = std::atoll(argv[++i]);
        } else if (std::strcmp(arg, "--outdoor") == 0 && hasValue) {
            out.hasOutdoor = true;
            out.outdoor = std::atof(argv[++i]);
        } else {
            std::fprintf(stderr,
                         "usage: simrun [--seed N] [--size CELLS] [--days D] [--pawns N] [--items N] "
                         "[--path-budget N] [--start SCENARIO] [--gather RADIUS] [--animals] [--animal-percent N] [--farm N] [--scenario colony [--verbose]] [--power] [--raid POINTS [--raid-strategy NAME]] [--armed] [--narrator NAME [--difficulty NAME]] [--check] [--weather] [--coast DEG[,SHARE]] [--dress-json FILE --region X,Y,W,H [--dig X,Y,W,H]...] [--lair [--lair-json FILE]] [--png FILE] [--regions FILE] [--sight FILE] [--light FILE [--hour H]] [--data DIR] "
                         "[--path-budget N] [--start SCENARIO] [--gather RADIUS] [--animals] [--animal-percent N] [--farm N] [--fire] [--scenario colony|house|year|crowd [--verbose] [--people N] [--no-departments]] [--power] [--perf [--budget MS]] [--mounted-battle N] [--rail DIR] [--lair-blast X,Y]... [--world FILE [--world-size WxH] [--world-scale N]] [--home] [--on-world [--world-tile N] [--caravan [--visit [--visit-png FILE] [--visit-dress FILE]]]] [--raid POINTS [--raid-strategy NAME]] [--armed] [--medics] [--raid-soak SEEDS] [--battle PER_SIDE [--commanded] [--allies N] [--commander off|first|second|both] [--style NAME] [--orders] [--seeds N] [--steps N] [--budget MS]] [--check] [--weather] [--coast DEG[,SHARE]] [--dress-json FILE --region X,Y,W,H [--dig X,Y,W,H]...] [--lair [--lair-json FILE]] [--png FILE] [--regions FILE] [--sight FILE] [--light FILE [--hour H]] [--data DIR] "
                         "[--replay FILE] [--record FILE] [--load FILE] [--save FILE] [--save-json FILE] [--outdoor CELSIUS] [--roundtrip SECONDS]\n");
            return false;
        }
    }
    return out.size > 0 && out.size <= 4096 && out.days >= 0.0 && out.pawns >= 0 && out.items >= 0 && out.pathBudget > 0 && out.animals >= 0 && out.farm >= 0;
}

// Row-major cells [ground, top, terrain, bare, scree, moss, fern, grass, wet].
// Piece positions are world metres, including when the export starts away from the origin.
bool writeDressJson(const colony::Sim& sim, const std::string& path, const std::string& region) {
    const auto& map = sim.map();
    colony::TerrainDress dress = sim.terrainDress();
    dress.refresh(map);
    int x0 = 0, y0 = 0, w = map.width(), h = map.height();
    if (!region.empty()) {
        std::istringstream input(region);
        char a, b, c;
        if (!(input >> x0 >> a >> y0 >> b >> w >> c >> h) || a != ',' || b != ',' || c != ',' ||
            input.peek() != std::char_traits<char>::eof() || x0 < 0 || y0 < 0 || w <= 0 || h <= 0 ||
            w > map.width() - x0 || h > map.height() - y0) {
            return false;
        }
    }
    std::ofstream out(path);
    if (!out) return false;
    out << std::setprecision(9) << "{\"x\":" << x0 << ",\"y\":" << y0 << ",\"w\":" << w << ",\"h\":" << h
        << ",\"table\":" << (std::isfinite(map.waterTable()) ? map.waterTable() : 0) << ",\"names\":[";
    bool first = true;
    for (const auto& name : dress.pieceNames()) {
        if (!first) out << ',';
        first = false;
        out << std::quoted(name);
    }
    // The rock's drawn surface, corner by corner ((w + 1) x (h + 1), null where there is none), and the map's rock.
    out << "],\"rock\":" << std::quoted(dress.rockName()) << ",\"skin\":[";
    for (int y = y0; dress.naturalCliffs() && y <= y0 + h; ++y) {
        for (int x = x0; x <= x0 + w; ++x) {
            if (x > x0 || y > y0) out << ',';
            const float z = dress.rockSkin(x, y);
            if (std::isnan(z)) out << "null"; else out << z;
        }
    }
    // The ground as it is drawn and walked on (Map::heightAt), four points to a metre.
    out << "],\"fine\":[";
    for (int y = 0; y <= h * 4; ++y) {
        for (int x = 0; x <= w * 4; ++x) {
            out << (x > 0 || y > 0 ? "," : "") << map.heightAt(static_cast<float>(x0) + 0.25f * static_cast<float>(x), static_cast<float>(y0) + 0.25f * static_cast<float>(y));
        }
    }
    out << "],\"cells\":[";
    first = true;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const colony::CellPos c{x,y};
            const float z = map.groundHeight(c);
            const auto t = map.terrain(c);
            const auto v = dress.cover(c);
            if (!first) out << ',';
            first = false;
            out << "\n[" << z << ',' << (t == colony::Terrain::Rock ? z + map.rockHeight(c) : z) << ',' << static_cast<int>(t)
                << ',' << +v.bareRock << ',' << +v.scree << ',' << +v.moss << ',' << +v.fern << ',' << +v.grass << ',' << +v.wet << ']';
        }
    }
    out << "],\"pieces\":[";
    first = true;
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const auto& p : dress.chunk(cx, cy)) {
                if (p.x < static_cast<float>(x0) || p.x >= static_cast<float>(x0 + w) ||
                    p.y < static_cast<float>(y0) || p.y >= static_cast<float>(y0 + h)) continue;
                if (!first) out << ',';
                first = false;
                out << "\n[" << p.kind << ',' << +p.flags << ',' << +p.moss << ',' << +p.wet << ',' << +p.weather << ',' << +p.tint
                    << ',' << p.x << ',' << p.y << ',' << p.z << ',' << p.yawDeg << ',' << p.sx << ',' << p.sy << ',' << p.sz << ',' << p.leanDeg << ']';
            }
        }
    }
    // Crops and fences, for farm previews (docs/design/coast-farms.md).
    out << "],\"crops\":[";
    first = true;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const colony::CellPos c{x, y};
            if (!sim.plants().has(c) || !sim.defs().get(sim.plants().defAt(c)).flag("plant.isCrop")) continue;
            if (!first) out << ',';
            first = false;
            out << "\n[" << std::quoted(sim.defs().get(sim.plants().defAt(c)).defName()) << ',' << x << ',' << y << ',' << sim.plants().growth(c) << ']';
        }
    }
    // Wild plants (trees, bushes, grass), for textured previews.
    out << "],\"plants\":[";
    first = true;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const colony::CellPos c{x, y};
            if (!sim.plants().has(c) || sim.defs().get(sim.plants().defAt(c)).flag("plant.isCrop")) continue;
            if (!first) out << ',';
            first = false;
            out << "\n[" << std::quoted(sim.defs().get(sim.plants().defAt(c)).defName()) << ',' << x << ',' << y << ',' << sim.plants().growth(c) << ']';
        }
    }
    out << "],\"fences\":[";
    first = true;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const colony::Entity b = map.buildingAt(colony::CellPos{x, y});
            if (b == colony::kNoEntity || !sim.things().registry().all_of<colony::Thing>(b)) continue;
            const std::string& name = sim.defs().get(sim.things().registry().get<colony::Thing>(b).def).defName();
            if (name != "Fence" && name != "FenceGate" && name != "Wall" && name != "Door") continue;
            if (!first) out << ',';
            first = false;
            out << "\n[" << std::quoted(name) << ',' << x << ',' << y << ']';
        }
    }
    // The generated land's own pieces (caves, ruins, forest): docs/design/procgen.md.
    out << "],\"procNames\":[";
    first = true;
    colony::ProcDress laid;  // brought up to date with what --dig took away
    if (sim.procgen()) {
        laid = sim.procgen()->dress();
        laid.refreshAll(map, sim.plants(), sim.floors());
    }
    const colony::ProcDress* proc = sim.procgen() ? &laid : nullptr;
    if (proc) {
        for (const std::string& name : proc->kindNames()) {
            if (!first) out << ',';
            first = false;
            out << std::quoted(name);
        }
    }
    out << "],\"proc\":[";
    first = true;
    for (int cy = 0; proc && cy < proc->chunksY(); ++cy) {
        for (int cx = 0; cx < proc->chunksX(); ++cx) {
            for (const colony::ProcPiece& p : proc->chunk(cx, cy)) {
                if (p.x < static_cast<float>(x0) || p.x >= static_cast<float>(x0 + w) || p.y < static_cast<float>(y0) ||
                    p.y >= static_cast<float>(y0 + h)) continue;
                if (!first) out << ',';
                first = false;
                out << "\n[" << p.kind << ',' << +p.flags << ',' << +p.moss << ',' << +p.wet << ',' << +p.weather << ',' << +p.tint << ',' << p.x
                    << ',' << p.y << ',' << p.z << ',' << p.yawDeg << ',' << p.leanDeg << ',' << p.rollDeg << ',' << p.sx << ',' << p.sy << ',' << p.sz << ']';
            }
        }
    }
    // Cells dug out under the mountain.
    out << "],\"hollow\":[";
    first = true;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const colony::CellPos c{x, y};
            if (map.terrain(c) == colony::Terrain::Rock || map.roof(c) != colony::Roof::Thick) continue;
            if (!first) out << ',';
            first = false;
            out << '[' << x << ',' << y << ']';
        }
    }
    out << "],\"falls\":[";
    first = true;
    for (const auto& f : map.waterfalls()) {
        if (f.x < static_cast<float>(x0) || f.x >= static_cast<float>(x0 + w) ||
            f.y < static_cast<float>(y0) || f.y >= static_cast<float>(y0 + h)) continue;
        if (!first) out << ',';
        first = false;
        out << '[' << f.x << ',' << f.y << ',' << f.nx << ',' << f.ny << ',' << f.topM << ',' << f.bottomM << ',' << f.widthM << ']';
    }
    out << "]}\n";
    out.close();
    return out.good();
}

// The insect lair as Unreal draws it, for the previews (tools/lairkit/lair_scene.py): filled first, if nobody has woken it.
bool writeLairJson(colony::Sim& sim, const std::string& path) {
    const colony::Map& map = sim.map();
    if (!map.hasDeepLevel()) {
        return false;
    }
    if (!sim.lair().state().filled) {
        sim.lair().fill();
    }
    const colony::InsectLair& lair = map.lair();
    std::ofstream out(path);
    if (!out) return false;
    out << std::setprecision(6) << "{\"hole\":[" << lair.entrance().x << ',' << lair.entrance().y << "],\"mouth\":[" << lair.mouthDx() << ',' << lair.mouthDy() << "],\"rooms\":[";
    const char* comma = "";
    for (const colony::LairRoom& r : lair.rooms()) {
        out << comma << "[" << std::quoted(colony::lairRoomName(r.kind)) << ',' << r.x << ',' << r.y << ',' << r.z << ',' << r.rx << ',' << r.ry << ',' << r.highM << ',' << r.steps << ']';
        comma = ",";
    }
    out << "],\"tunnels\":[";
    comma = "";
    for (const colony::LairTunnel& t : lair.tunnels()) {
        out << comma << "[" << (t.main ? 1 : 0);
        for (const auto& q : t.path) {
            out << ",[" << q[0] << ',' << q[1] << ',' << q[2] << ',' << q[3] << ']';
        }
        out << ']';
        comma = ",";
    }
    out << "],\"blocks\":[";
    comma = "";
    for (const colony::CellRect& b : colony::lairBlocks(lair)) {
        const colony::LairMesh mesh = colony::lairMesh(lair, b, 0.4f);
        out << comma << "{\"p\":[";
        for (size_t k = 0; k < mesh.position.size(); ++k) {
            out << (k > 0 ? "," : "") << mesh.position[k][0] << ',' << mesh.position[k][1] << ',' << mesh.position[k][2];
        }
        out << "],\"i\":[";
        for (size_t k = 0; k < mesh.index.size(); ++k) {
            out << (k > 0 ? "," : "") << mesh.index[k];
        }
        out << "]}";
        comma = ",";
    }
    out << "],\"growth\":[";
    comma = "";
    for (const colony::CellRect& b : colony::lairBlocks(lair)) {
        const colony::LairGrowth grown = colony::lairGrowth(lair, b, 0.26f);
        out << comma << "{\"p\":[";
        for (size_t k = 0; k < grown.mesh.position.size(); ++k) {
            const auto& at = grown.mesh.position[k];
            out << (k > 0 ? "," : "") << at[0] << ',' << at[1] << ',' << at[2];
        }
        const auto numbers = [&](const char* name, const auto& list) {
            out << "],\"" << name << "\":[";
            for (size_t k = 0; k < list.size(); ++k) {
                out << (k > 0 ? "," : "") << list[k];
            }
        };
        numbers("i", grown.mesh.index);
        numbers("film", grown.film);
        numbers("thick", grown.thick);
        numbers("rope", grown.rope);
        numbers("wet", grown.wet);
        out << "]}";
        comma = ",";
    }
    const auto pieces = [&](const char* name, const std::vector<colony::LairPiece>& list) {
        out << "],\"" << name << "\":[";
        comma = "";
        for (const colony::LairPiece& q : list) {
            out << comma << "[" << std::quoted(q.name) << ',' << q.x << ',' << q.y << ',' << q.z << ',' << q.yawDeg << ',' << q.scale << ',' << q.scaleUp << ',' << q.room << ',' << q.upX << ',' << q.upY << ']';
            comma = ",";
        }
    };
    pieces("pieces", colony::lairPieces(lair));
    std::vector<colony::LairPiece> litter;
    for (const colony::CellRect& b : colony::lairBlocks(lair)) {
        const std::vector<colony::LairPiece> here = colony::lairLitter(lair, b);
        litter.insert(litter.end(), here.begin(), here.end());
    }
    pieces("litter", litter);
    pieces("boulders", colony::lairMouthRocks(map));
    out << "],\"lid\":[";
    comma = "";
    const colony::LairMesh lid = colony::lairMouthLid(map);
    for (const uint32_t k : lid.index) {
        out << comma << lid.position[k][0] << ',' << lid.position[k][1] << ',' << lid.position[k][2];
        comma = ",";
    }
    out << "],\"things\":[";
    comma = "";
    const entt::registry& reg = sim.things().registry();
    for (const auto [e, thing, pos] : reg.view<const colony::Thing, const colony::Position>().each()) {
        if (pos.level != colony::Map::kDeepLevel) {
            continue;
        }
        const colony::Posture* posture = reg.try_get<colony::Posture>(e);
        out << comma << "[" << std::quoted(sim.defs().get(thing.def).defName()) << ',' << pos.x << ',' << pos.y << ',' << map.heightAt(pos.x, pos.y, pos.level) << ','
            << (posture != nullptr ? posture->facingX : 1.0f) << ',' << (posture != nullptr ? posture->facingY : 0.0f) << ']';
        comma = ",";
    }
    // The ground round the hole, corner by corner, and its rock: 0 open, else its height over the ground; -1 the lair's own.
    const int reach = 44;
    const int x0 = std::max(0, lair.entrance().x - reach);
    const int y0 = std::max(0, lair.entrance().y - reach);
    const int w = std::min(map.width() - x0, 2 * reach);
    const int h = std::min(map.height() - y0, 2 * reach);
    out << "],\"ground\":{\"x\":" << x0 << ",\"y\":" << y0 << ",\"w\":" << w << ",\"h\":" << h << ",\"z\":[";
    for (int y = y0; y <= y0 + h; ++y) {
        for (int x = x0; x <= x0 + w; ++x) {
            out << (x > x0 || y > y0 ? "," : "") << map.groundHeight(x, y);
        }
    }
    // The same ground as it is drawn and walked on (Map::heightAt), four points to a metre.
    out << "],\"fine\":[";
    for (int y = 0; y <= h * 4; ++y) {
        for (int x = 0; x <= w * 4; ++x) {
            out << (x > 0 || y > 0 ? "," : "") << map.heightAt(static_cast<float>(x0) + 0.25f * static_cast<float>(x), static_cast<float>(y0) + 0.25f * static_cast<float>(y));
        }
    }
    out << "],\"rock\":[";
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            const colony::CellPos c{x, y, 0};
            const bool inner = (lair.onSeam(x, y) && lair.pastSeam(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) > 0.0f) || lair.mouthRock(x, y);
            out << (x > x0 || y > y0 ? "," : "") << (inner ? -1.0f : map.terrain(c) == colony::Terrain::Rock ? map.rockHeight(c) : 0.0f);
        }
    }
    out << "]}}\n";
    return static_cast<bool>(out);
}

bool writeMapPng(const colony::Sim& sim, const std::string& path) {
    const colony::Map& map = sim.map();
    const int w = map.width();
    const int h = map.height();
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float r = 0.0f;
            float g = 0.0f;
            float b = 0.0f;
            switch (map.terrain(x, y)) {
                case colony::Terrain::Water: r = 40; g = 90; b = 170; break;
                case colony::Terrain::Sand: r = 210; g = 195; b = 140; break;
                case colony::Terrain::Soil: r = 90; g = 130; b = 60; break;
                case colony::Terrain::Rock: r = 120; g = 115; b = 110; break;
                case colony::Terrain::RoughStone: r = 150; g = 140; b = 125; break;
                case colony::Terrain::ShallowWater: r = 90; g = 150; b = 205; break;
                case colony::Terrain::Marsh: r = 70; g = 110; b = 80; break;
                case colony::Terrain::Mud: r = 105; g = 85; b = 55; break;
                case colony::Terrain::Air:
                case colony::Terrain::UpperFloor: break;  // upper levels only, never on the ground
            }
            // Ore shows brighter than the rock round it: steel blue, silver white, components orange.
            const colony::DefId rock = sim.mineables().defAt(colony::CellPos{x, y, 0});
            if (rock.valid() && sim.mineables().isOre(rock)) {
                const std::string& ore = sim.defs().get(rock).defName();
                if (ore == "Ore_Steel") { r = 90; g = 150; b = 230; }
                else if (ore == "Ore_Silver") { r = 240; g = 240; b = 250; }
                else if (ore == "Ore_Copper") { r = 200; g = 115; b = 60; }
                else { r = 240; g = 140; b = 40; }
            }
            const float shade = 0.6f + 0.4f * (map.groundHeight(x, y) / 60.0f);
            const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3;
            pixels[i] = static_cast<unsigned char>(r * shade);
            pixels[i + 1] = static_cast<unsigned char>(g * shade);
            pixels[i + 2] = static_cast<unsigned char>(b * shade);
        }
    }
    // Plants: trees dark green, berry bushes purple, other bushes and brambles olive, flowers
    // yellow-white, grass a little greener and darker than the ground. A plant that is still
    // growing is shown fainter.
    const colony::Plants& plants = sim.plants();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const colony::CellPos c{x, y, 0};
            if (!plants.has(c)) {
                continue;
            }
            const std::string& name = sim.defs().get(plants.defAt(c)).defName();
            float r = 60;
            float g = 125;
            float b = 40;
            if (name.find("Tree") != std::string::npos) {
                r = 15; g = 70; b = 25;
            } else if (name == "Plant_Berry") {
                r = 120; g = 40; b = 130;
            } else if (name == "Plant_Bush" || name == "Plant_Brambles") {
                r = 90; g = 100; b = 30;
            } else if (name == "Plant_Dandelion") {
                r = 235; g = 230; b = 150;
            } else if (sim.defs().get(plants.defAt(c)).flag("plant.isCrop")) {
                // Crops in rows: rice light green, corn gold, the rest a warm green (docs/design/coast-farms.md).
                const bool row = (x + y / 3) % 2 == 0;
                r = name == "Plant_Corn" ? 200.0f : name == "Plant_Rice" ? 150.0f : 120.0f;
                g = name == "Plant_Corn" ? 170.0f : 190.0f;
                b = row ? 40.0f : 70.0f;
            }
            const float grown = 0.5f + 0.5f * plants.growth(c);
            const size_t i = static_cast<size_t>(map.index(c)) * 3;
            pixels[i] = static_cast<unsigned char>(pixels[i] + (r - pixels[i]) * grown);
            pixels[i + 1] = static_cast<unsigned char>(pixels[i + 1] + (g - pixels[i + 1]) * grown);
            pixels[i + 2] = static_cast<unsigned char>(pixels[i + 2] + (b - pixels[i + 2]) * grown);
        }
    }
    // Roads (roads-bridges.md): packed dirt tan, flagstone grey, broken asphalt dark; bridge decks brown-orange.
    for (const auto& [index, floor] : sim.floors().all()) {
        const std::string& name = sim.defs().get(floor).defName();
        unsigned char r = 0;
        unsigned char g = 0;
        unsigned char b = 0;
        if (name == "PackedDirt") { r = 196; g = 160; b = 110; }
        else if (name == "Flagstone") { r = 175; g = 170; b = 160; }
        else if (name == "BrokenAsphalt") { r = 60; g = 60; b = 62; }
        else { continue; }
        const size_t i = static_cast<size_t>(index) * 3;
        pixels[i] = r;
        pixels[i + 1] = g;
        pixels[i + 2] = b;
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (map.hasDeck(colony::CellPos{x, y, 0})) {
                const size_t i = static_cast<size_t>(map.index(colony::CellPos{x, y, 0})) * 3;
                pixels[i] = 230;
                pixels[i + 1] = 120;
                pixels[i + 2] = 40;
            }
        }
    }
    // Built roofs (rooms.md): the ground under them tinted warm.
    for (const colony::CellPos& c : sim.rooms().thinRoofCells()) {
        const size_t i = static_cast<size_t>(map.index(c)) * 3;
        pixels[i] = static_cast<unsigned char>((pixels[i] + 190) / 2);
        pixels[i + 1] = static_cast<unsigned char>((pixels[i + 1] + 110) / 2);
        pixels[i + 2] = static_cast<unsigned char>((pixels[i + 2] + 80) / 2);
    }
    // Upper floors (levels.md): the ground under them tinted pale blue, once per floor over it.
    for (const colony::CellPos& c : map.upperFloorCells()) {
        const size_t i = static_cast<size_t>(map.index(c)) * 3;
        pixels[i] = static_cast<unsigned char>((pixels[i] + 170) / 2);
        pixels[i + 1] = static_cast<unsigned char>((pixels[i + 1] + 200) / 2);
        pixels[i + 2] = static_cast<unsigned char>((pixels[i + 2] + 235) / 2);
    }
    // Buildings dark grey, items yellow, pawns red (drawn last, on top). Ground level only.
    const auto mark = [&](const colony::Position& pos, unsigned char r, unsigned char g, unsigned char b) {
        const colony::CellPos c = colony::cellOf(pos);
        if (!map.onGround(c)) {
            return;
        }
        const size_t i = static_cast<size_t>(map.index(c)) * 3;
        pixels[i] = r;
        pixels[i + 1] = g;
        pixels[i + 2] = b;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (map.buildingAt(colony::CellPos{x, y, 0}) != colony::kNoEntity && !map.hasDeck(colony::CellPos{x, y, 0})) {
                mark(colony::Position{static_cast<float>(x), static_cast<float>(y), 0}, 60, 60, 60);
            }
        }
    }
    // Stockpile zones in pale blue, under the items stored in them.
    for (const colony::StockpileZone& zone : sim.zones().stockpiles()) {
        for (const colony::CellPos& c : zone.cells) {
            mark(colony::Position{static_cast<float>(c.x), static_cast<float>(c.y), 0}, 150, 190, 230);
        }
    }
    const entt::registry& reg = sim.things().registry();
    for (const colony::ThingCategory category : {colony::ThingCategory::Item, colony::ThingCategory::Pawn}) {
        reg.view<const colony::Thing, const colony::Position>().each(
            [&](entt::entity e, const colony::Thing& thing, const colony::Position& pos) {
                if (thing.category != category) {
                    return;
                }
                if (category == colony::ThingCategory::Item) {
                    mark(pos, 255, 220, 0);
                } else if (reg.all_of<colony::Animal>(e)) {
                    // Animals: a 3 by 3 block (a single pixel looks like a dandelion), white,
                    // predators magenta, the dead dark grey, with a black middle.
                    const colony::Health* health = reg.try_get<colony::Health>(e);
                    unsigned char r = 250;
                    unsigned char g = 250;
                    unsigned char b = 250;
                    if (health != nullptr && health->dead) {
                        r = g = b = 90;
                    } else if (sim.defs().get(thing.def).flag("race.predator")) {
                        r = 230; g = 40; b = 230;
                    }
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            const bool middle = dx == 0 && dy == 0;
                            mark(colony::Position{pos.x + static_cast<float>(dx), pos.y + static_cast<float>(dy), pos.level},
                                 middle ? 0 : r, middle ? 0 : g, middle ? 0 : b);
                        }
                    }
                } else {
                    mark(pos, 230, 20, 20);
                }
            });
    }
    return stbi_write_png(path.c_str(), w, h, 3, pixels.data(), w * 3) != 0;
}

// Regions picture: each region in its own colour, so the 16 m blocks and the cuts inside them
// show. Regions outside the biggest reachability group are drawn dark, doors white, and cells
// with no region (water, rock, walls) in a dim version of their terrain colour.
bool writeRegionsPng(colony::Sim& sim, const std::string& path) {
    const colony::Map& map = sim.map();
    colony::Regions& regions = sim.regions();
    const int w = map.width();
    const int h = map.height();
    uint32_t mainGroup = colony::kNoGroup;
    int mainCells = 0;
    for (uint32_t g = 0; g < regions.groupCount(); ++g) {
        if (regions.groupCellCount(g) > mainCells) {
            mainCells = regions.groupCellCount(g);
            mainGroup = g;
        }
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const colony::CellPos c{x, y, 0};
            const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3;
            const colony::RegionId id = regions.regionAt(c);
            unsigned char rgb[3] = {0, 0, 0};
            if (id == colony::kNoRegion) {
                switch (map.terrain(c)) {
                    case colony::Terrain::Water: rgb[0] = 20; rgb[1] = 35; rgb[2] = 70; break;
                    case colony::Terrain::Rock: rgb[0] = 45; rgb[1] = 45; rgb[2] = 45; break;
                    default: rgb[0] = 90; rgb[1] = 20; rgb[2] = 20; break;  // a wall or other blocking building
                }
            } else if (regions.region(id).kind == colony::RegionKind::Door) {
                rgb[0] = rgb[1] = rgb[2] = 255;
            } else {
                const uint64_t hash = colony::splitMix64(id);
                const bool inMain = regions.region(id).group == mainGroup;
                for (int k = 0; k < 3; ++k) {
                    const int v = 110 + static_cast<int>((hash >> (k * 8)) & 0x7F);  // 110..237
                    rgb[k] = static_cast<unsigned char>(inMain ? v : v / 3);
                }
            }
            pixels[i] = rgb[0];
            pixels[i + 1] = rgb[1];
            pixels[i + 2] = rgb[2];
        }
    }
    return stbi_write_png(path.c_str(), w, h, 3, pixels.data(), w * 3) != 0;
}

// Sight picture: scatters test walls (red) and sandbags (orange) around the middle of the map,
// then shows what a standing pawn (white) there can see within 60 m (bright) and what a crouching
// pawn can see (medium); the rest is dark. Also times the cover build and a threat map of 40
// armed pawns, which is what the fighter AI will ask for a few times a second.
bool writeSightPng(colony::Sim& sim, const std::string& path, uint64_t seed) {
    colony::Map& map = const_cast<colony::Map&>(sim.map());
    const int w = map.width();
    const int h = map.height();
    colony::Cover& cover = sim.cover();
    colony::Rng rng(seed ^ 0x5163ULL);

    // The pawn stands where the most ground around it can be walked (nearest the middle on a tie),
    // so the picture isn't mostly mountain.
    colony::CellPos centre{w / 2, h / 2, 0};
    int bestOpen = -1;
    for (int y = 16; y < h - 16; y += 8) {
        for (int x = 16; x < w - 16; x += 8) {
            int open = 0;
            for (int dy = -16; dy <= 16; dy += 4) {
                for (int dx = -16; dx <= 16; dx += 4) {
                    open += map.walkable(colony::CellPos{x + dx, y + dy, 0}) ? 1 : 0;
                }
            }
            const int far = std::abs(x - w / 2) + std::abs(y - h / 2);
            const int score = open * 4096 - far;
            if (map.walkable(colony::CellPos{x, y, 0}) && score > bestOpen) {
                bestOpen = score;
                centre = colony::CellPos{x, y, 0};
            }
        }
    }
    const int radius = std::min(60, std::min(w, h) / 2 - 1);
    for (int i = 0; i < 60; ++i) {
        const bool wall = i % 3 != 0;
        const bool horizontal = rng.below(2) == 0;
        const int length = 3 + static_cast<int>(rng.below(8));
        const int x = centre.x - radius + static_cast<int>(rng.below(static_cast<uint32_t>(2 * radius)));
        const int y = centre.y - radius + static_cast<int>(rng.below(static_cast<uint32_t>(2 * radius)));
        for (int k = 0; k < length; ++k) {
            const colony::CellPos c{x + (horizontal ? k : 0), y + (horizontal ? 0 : k), 0};
            if (map.walkable(c) && !(c == centre)) {
                map.setBuilding(c, colony::kNoEntity, wall ? colony::Passage::Blocked : colony::Passage::Open,
                                wall ? colony::kObstacleTallDm : colony::obstacleFromFill(0.55));
            }
        }
    }

    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    cover.update();
    const auto t1 = Clock::now();
    colony::ThreatMap& threat = sim.threatMap(1);
    int placed = 0;
    for (int tries = 0; tries < 4000 && placed < 40; ++tries) {
        const int x = centre.x - 100 + static_cast<int>(rng.below(200));
        const int y = centre.y - 100 + static_cast<int>(rng.below(200));
        if (map.walkable(colony::CellPos{x, y, 0})) {
            threat.addSource(colony::Viewpoint::at(colony::CellPos{x, y, 0}), 40.0f, 1.0f);
            ++placed;
        }
    }
    const auto t2 = Clock::now();
    int exposed = 0;
    int walkable = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const colony::CellPos c{x, y, 0};
            walkable += map.walkable(c) ? 1 : 0;
            exposed += threat.threatAt(c) > 0.0f ? 1 : 0;
        }
    }
    std::printf("{\"coverBuildMs\":%.2f,\"threatSources\":%d,\"threatMs\":%.2f,\"exposedCells\":%d,\"walkableCells\":%d}\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count(), placed,
                std::chrono::duration<double, std::milli>(t2 - t1).count(), exposed, walkable);

    std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
    const colony::Viewpoint standing = colony::Viewpoint::at(centre, colony::Stance::Standing);
    const colony::Viewpoint crouching = colony::Viewpoint::at(centre, colony::Stance::Crouching);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const colony::CellPos c{x, y, 0};
            const size_t i = (static_cast<size_t>(h - 1 - y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3;
            unsigned char rgb[3];
            const uint8_t dm = map.obstacleDm(c);
            const float dx = static_cast<float>(x - centre.x);
            const float dy = static_cast<float>(y - centre.y);
            const bool inRange = dx * dx + dy * dy <= static_cast<float>(radius * radius);
            if (map.terrain(c) == colony::Terrain::Rock) {
                rgb[0] = rgb[1] = rgb[2] = 60;
            } else if (dm == colony::kObstacleTallDm) {
                rgb[0] = 200; rgb[1] = 40; rgb[2] = 40;
            } else if (dm > 0) {
                rgb[0] = 230; rgb[1] = 140; rgb[2] = 30;
            } else if (map.terrain(c) == colony::Terrain::Water) {
                rgb[0] = 20; rgb[1] = 35; rgb[2] = 70;
            } else if (inRange && cover.lineOfSight(standing, colony::Viewpoint::at(c, colony::Stance::Standing))) {
                const bool low = cover.lineOfSight(crouching, colony::Viewpoint::at(c, colony::Stance::Crouching));
                rgb[0] = low ? 235 : 160; rgb[1] = low ? 235 : 190; rgb[2] = low ? 140 : 90;
            } else {
                rgb[0] = 35; rgb[1] = 50; rgb[2] = 35;
            }
            if (colony::CellPos{x, y, 0} == centre) {
                rgb[0] = rgb[1] = rgb[2] = 255;
            }
            pixels[i] = rgb[0];
            pixels[i + 1] = rgb[1];
            pixels[i + 2] = rgb[2];
        }
    }
    return stbi_write_png(path.c_str(), w, h, 3, pixels.data(), w * 3) != 0;
}

// Light picture (docs/design/light.md): builds a walled, roofed room with a torch lamp inside, a torch
// lamp and a campfire outside (one of them behind a wall) on the nearest open ground to the middle,
// runs the game to `hour` of the day and draws the light of every cell, six pixels a cell. Cells under
// a roof get a blue tint, lamps are red dots.
// --shopfronts: dress frontages (from --shopfronts-in, or a test street) and write the result as JSON.
int runShopFronts(const Options& options, const colony::DefDatabase* defs) {
    if (!defs) {
        std::fprintf(stderr, "--shopfronts needs the data folder (--data)\n");
        return 1;
    }
    colony::shopfronts::Rules rules;
    if (!rules.load(*defs)) {
        for (const std::string& e : rules.errors) {
            std::fprintf(stderr, "%s\n", e.c_str());
        }
        return 1;
    }
    std::vector<colony::shopfronts::Frontage> frontages;
    if (!options.shopFrontsIn.empty()) {
        std::ifstream in(options.shopFrontsIn, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        if (!in || !colony::shopfronts::frontagesFromJson(text.str(), frontages)) {
            std::fprintf(stderr, "cannot read frontages from %s\n", options.shopFrontsIn.c_str());
            return 1;
        }
    } else {
        const std::string& spec = options.shopFrontsStreet;
        const size_t colon = spec.find(':');
        const std::string district = spec.substr(0, colon);
        const int count = colon == std::string::npos ? 30 : std::atoi(spec.c_str() + colon + 1);
        frontages = colony::shopfronts::testStreet(district, count > 0 ? count : 30, options.seed);
    }
    const int hour = static_cast<int>(options.lightHour);
    const auto fronts = colony::shopfronts::dress(frontages, rules, options.seed, hour);
    const std::string json = colony::shopfronts::toJson(frontages, fronts, options.seed, hour);
    std::FILE* f = std::fopen(options.shopFronts.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "cannot write %s\n", options.shopFronts.c_str());
        return 1;
    }
    std::fwrite(json.data(), 1, json.size(), f);
    std::fclose(f);
    size_t signs = 0;
    size_t paint = 0;
    for (const auto& s : fronts) {
        signs += s.signs.size();
        paint += s.paint.size();
    }
    std::printf("{\"frontages\":%zu,\"signs\":%zu,\"paint\":%zu}\n", fronts.size(), signs, paint);
    return 0;
}

bool writeLightPng(colony::Sim& sim, const std::string& path, double hour) {
    const colony::Map& map = sim.map();
    const int w = map.width();
    const int h = map.height();
    constexpr int kAreaW = 30;
    constexpr int kAreaH = 20;
    colony::CellPos origin{-1, -1, 0};
    int bestFar = 1 << 30;
    for (int y = 1; y + kAreaH < h - 1; y += 2) {
        for (int x = 1; x + kAreaW < w - 1; x += 2) {
            const int far = std::abs(x + kAreaW / 2 - w / 2) + std::abs(y + kAreaH / 2 - h / 2);
            if (far >= bestFar) {
                continue;
            }
            bool open = true;
            for (int dy = 0; dy < kAreaH && open; ++dy) {
                for (int dx = 0; dx < kAreaW; ++dx) {
                    open = open && map.walkable(colony::CellPos{x + dx, y + dy, 0});
                }
            }
            if (open) {
                bestFar = far;
                origin = colony::CellPos{x, y, 0};
            }
        }
    }
    if (origin.x < 0) {
        std::fprintf(stderr, "no open ground of %d x %d cells for the light picture (try --size 128)\n", kAreaW, kAreaH);
        return false;
    }
    colony::Things& things = sim.things();
    for (int y = 2; y <= 10; ++y) {
        for (int x = 2; x <= 12; ++x) {
            if (x == 2 || x == 12 || y == 2 || y == 10) {
                things.spawn("Wall", colony::CellPos{origin.x + x, origin.y + y, 0});
            }
        }
    }
    things.spawn("TorchLamp", colony::CellPos{origin.x + 7, origin.y + 6, 0});   // inside the room
    things.spawn("TorchLamp", colony::CellPos{origin.x + 16, origin.y + 6, 0});  // outside, east of the room
    for (int y = 12; y <= 16; ++y) {
        things.spawn("Wall", colony::CellPos{origin.x + 22, origin.y + y, 0});   // a wall casting a shadow
    }
    things.spawn("Campfire", colony::CellPos{origin.x + 20, origin.y + 14, 0});
    sim.stepMany(static_cast<int64_t>(hour * static_cast<double>(colony::kSecondsPerHour)));

    const colony::Lights& lights = sim.lights();
    constexpr int kScale = 6;
    const int pw = w * kScale;
    const int ph = h * kScale;
    std::vector<unsigned char> pixels(static_cast<size_t>(pw) * static_cast<size_t>(ph) * 3);
    int lit = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const colony::CellPos c{x, y, 0};
            const float light = lights.lightAt(c);
            lit += light >= 0.3f ? 1 : 0;
            const bool roofed = map.roof(c) != colony::Roof::None;
            const float v = 30.0f + 225.0f * light;
            unsigned char rgb[3] = {static_cast<unsigned char>(v * (roofed ? 0.8f : 1.0f)),
                                    static_cast<unsigned char>(v * (roofed ? 0.85f : 1.0f)),
                                    static_cast<unsigned char>(roofed ? std::min(255.0f, v * 1.15f + 10.0f) : v * 0.9f)};
            if (map.passage(c) == colony::Passage::Blocked) {
                rgb[0] = rgb[1] = rgb[2] = static_cast<unsigned char>(40.0f + 60.0f * light);
            }
            for (const colony::LightSource& s : lights.sources()) {
                if (s.cell == c) {
                    rgb[0] = 255; rgb[1] = 40; rgb[2] = 40;
                }
            }
            for (int py = 0; py < kScale; ++py) {
                for (int px = 0; px < kScale; ++px) {
                    const size_t i = (static_cast<size_t>(y * kScale + py) * static_cast<size_t>(pw) + static_cast<size_t>(x * kScale + px)) * 3;
                    pixels[i] = rgb[0];
                    pixels[i + 1] = rgb[1];
                    pixels[i + 2] = rgb[2];
                }
            }
        }
    }
    std::printf("{\"hour\":%.1f,\"skyGlow\":%.2f,\"lightSources\":%zu,\"litCells\":%d,\"lightRebuilds\":%llu}\n", hour,
                static_cast<double>(lights.skyGlow()), lights.sources().size(), lit,
                static_cast<unsigned long long>(lights.rebuilds()));
    return stbi_write_png(path.c_str(), pw, ph, 3, pixels.data(), pw * 3) != 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parseOptions(argc, argv, options)) {
        return 2;
    }

    // A shop row of the Shop Row kit as JSON (tools/shoprow/preview.py draws it): no map, no defs.
    if (!options.shopRow.empty()) {
        colony::shoprow::RowSpec spec;
        spec.lots = options.shopRowLots;
        const std::string json = colony::shoprow::toJson(colony::shoprow::generateRow(spec, options.seed));
        std::FILE* f = std::fopen(options.shopRow.c_str(), "wb");
        if (!f) {
            std::fprintf(stderr, "cannot write %s\n", options.shopRow.c_str());
            return 1;
        }
        std::fwrite(json.data(), 1, json.size(), f);
        std::fclose(f);
        return 0;
    }

    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };

    // Defs: a broken data folder is an error; a missing one is fine for map-only runs.
    std::shared_ptr<const colony::DefDatabase> defs;
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::path(options.data) / "defs", ec)) {
        auto loaded = std::make_shared<colony::DefDatabase>();
        std::vector<std::string> errors;
        if (!colony::DefDatabase::loadDirectory(options.data, *loaded, errors)) {
            for (const std::string& e : errors) {
                std::fprintf(stderr, "%s\n", e.c_str());
            }
            return 1;
        }
        defs = std::move(loaded);
    }

    // Shop fronts, signs and graffiti for a street (tools/signs/preview.py draws it).
    if (!options.shopFronts.empty()) {
        return runShopFronts(options, defs.get());
    }

    if (!options.railDir.empty()) {
        return railmaps::run(options.seed, options.railDir, options.check, defs, options.home);
    }
    // The world map: its own thing, no colony map.
    if (!options.worldPng.empty()) {
        return worldmap::run(options.seed, options.worldWidth, options.worldHeight, options.worldPng == "-" ? std::string() : options.worldPng, options.worldScale, options.check, defs, options.home);
    }

    // The power check (E5): its own small map and script; 3 days unless --days says.
    if (options.wildlife >= 0) {
        wildlifescenario::Options w;
        w.seed = options.seed;
        w.size = options.size;
        w.days = options.daysGiven ? options.days : 60.0;
        w.hunted = options.wildlife;
        w.home = options.home;
        w.numbers = options.wildNumbers;
        w.percent = options.animals > 0 ? options.animals : 100;
        return wildlifescenario::run(w, defs);
    }
    if (options.power) {
        return powerscenario::run(options.daysGiven ? options.days : 3.0, defs, options.verbose);
    }

    // How big raids and quests come out for colonies of every size (docs/design/difficulty.md).
    if (options.economyDays > 0) {
        return economyrun::run(options.seed, options.economyDays, options.verbose, defs);
    }
    if (options.difficultyTable > 0) {
        return difficultytable::run(options.seed, options.difficultyTable, options.difficultyFights, defs);
    }

    // The raid soak (F7): firefights and raids over many seeds, from --seed on.
    if (options.factionRaids > 0 && defs) {
        return factionraids::run(options.seed, options.factionRaids, options.factionPoints, 3, options.raidFaction, options.verbose, defs);
    }
    if (options.raidSoak > 0) {
        return raidsoak::run(options.seed, options.raidSoak, defs, options.verbose);
    }

    // Large battles on horses and wheels (riding.md).
    if (options.mountedBattle > 0) {
        if (!defs) {
            std::fprintf(stderr, "--mounted-battle needs the game's defs\n");
            return 2;
        }
        return mountedbattle::run(options.seed, options.sizeGiven ? options.size : 256, options.mountedBattle, 1500, defs);
    }

    if (options.joined) {
        if (!defs) {
            std::fprintf(stderr, "--joined needs the game's defs\n");
            return 2;
        }
        return joinedscenario::run(options.seed, options.sizeGiven ? options.size : 1000, options.battle > 0 ? options.battle : 100, options.budget,
                                   options.joinedQuick, options.png, defs);
    }
    // The sim cost check (S9): 1 km, one game day, unless the options say.
    if (options.battle > 0) {
        if (!defs) {
            std::fprintf(stderr, "--battle needs the game's defs\n");
            return 2;
        }
        return battlescenario::run(options.seed, options.battleSeeds, options.battle, options.battleCommanded, options.battleAllies, options.battleCommanders, options.battleStyle, options.battleOrders, options.battleSteps, options.budget, defs);
    }
    if (options.perf) {
        if (!defs) {
            std::fprintf(stderr, "--perf needs the game's defs\n");
            return 2;
        }
        return perfscenario::run(options.seed, options.sizeGiven ? options.size : 1024, options.daysGiven ? options.days : 1.0, options.budget, defs);
    }

    // The colony scenario (C10) runs its own script on the Crashlanded start; 5 days unless --days says.
    if (options.scenario == "crowd" && defs) {
        options.crowd.verbose = options.verbose;
        return crowdscenario::run(options.seed, options.sizeGiven ? options.size : 512, options.daysGiven ? options.days : 1.0, options.crowd, defs);
    }
    if (!options.scenario.empty()) {
        if ((options.scenario != "colony" && options.scenario != "house" && options.scenario != "year") || !defs) {
            std::fprintf(stderr, "--scenario takes 'colony', 'house' or 'year' and needs the game's defs\n");
            return 2;
        }
        if (options.scenario == "house") {
            std::string pngBase = options.png;
            if (pngBase.size() > 4 && pngBase.compare(pngBase.size() - 4, 4, ".png") == 0) {
                pngBase.resize(pngBase.size() - 4);
            }
            return housescenario::run(options.seed, options.size, options.daysGiven ? options.days : 3.0, defs, options.verbose, pngBase);
        }
        if (options.scenario == "year") {
            // C25: the year run with the narrator, 60 game days unless --days says otherwise.
            return colonyscenario::run(options.seed, options.size, options.daysGiven ? options.days : 60.0, defs, options.verbose, true,
                                       options.narrator.empty() ? "Orrin" : options.narrator, options.start, options.soak);
        }
        return colonyscenario::run(options.seed, options.size, options.daysGiven ? options.days : 5.0, defs, options.verbose, options.year);
    }

    // A replay brings its own settings and commands; otherwise they come from the options.
    colony::Replay replay;
    colony::SimSettings settings{options.seed, options.size, options.pawns, options.items};
    settings.coastDeg = options.coastDeg;
    settings.coastShare = options.coastShare;
    settings.pathBudget = options.pathBudget;
    settings.scenario = options.start;
    settings.wildAnimals = options.animals;
    settings.insectLair = options.lair;
    settings.dayMinutes = options.dayMinutes;
    settings.world.enabled = options.onWorld;
    settings.world.generator = options.home ? colony::World::kHomeGenerator : 0;
    settings.world.width = options.worldWidth;
    settings.world.height = options.worldHeight;
    settings.world.startTile = options.worldTile;
    // --days counts game days: a longer day has more steps in it.
    int64_t steps = static_cast<int64_t>(options.days * static_cast<double>(colony::kSecondsPerDay) * options.dayMinutes /
                                         colony::kBaseDayMinutes);
    if (!options.replay.empty()) {
        std::string error;
        if (!colony::loadReplayFile(options.replay, replay, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        settings = replay.settings;
        if (!options.daysGiven && replay.endStep >= 0) {
            steps = replay.endStep;
        }
        const uint64_t defsHash = defs ? defs->contentHash() : colony::DefDatabase().contentHash();
        if (replay.defsHash != 0 && replay.defsHash != defsHash) {
            std::fprintf(stderr, "warning: the data files differ from the ones this replay was recorded with\n");
        }
        if (!replay.simVersion.empty() && replay.simVersion != colony::kSimVersion) {
            std::fprintf(stderr, "warning: replay recorded by sim %s, this is %s\n", replay.simVersion.c_str(),
                         colony::kSimVersion);
        }
    }

    const auto start = Clock::now();
    std::unique_ptr<colony::Sim> simOwner;
    if (!options.load.empty()) {
        if (!options.replay.empty()) {
            std::fprintf(stderr, "--load and --replay can't be used together\n");
            return 2;
        }
        std::vector<uint8_t> bytes;
        std::string error;
        if (!colony::readSaveFile(options.load, bytes, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        colony::SaveLoadResult loaded = colony::loadSim(bytes, defs);
        if (!loaded.sim) {
            std::fprintf(stderr, "%s: %s\n", options.load.c_str(), loaded.error.c_str());
            return 1;
        }
        for (const std::string& w : loaded.warnings) {
            std::fprintf(stderr, "warning: %s\n", w.c_str());
        }
        simOwner = std::move(loaded.sim);
        settings = simOwner->settings();
        if (!options.daysGiven) {
            steps = 0;
        }
    } else {
        simOwner = std::make_unique<colony::Sim>(settings, defs);
    }
    colony::Sim& sim = *simOwner;
    if (options.hasOutdoor) {
        sim.setOutdoorOverride(static_cast<float>(options.outdoor));
    }
    const auto generated = Clock::now();
    if (!sim.setupErrors().empty()) {
        for (const std::string& e : sim.setupErrors()) {
            std::fprintf(stderr, "%s\n", e.c_str());
        }
        return 1;
    }
    if (!options.reroll.empty() && options.load.empty() && options.replay.empty()) {
        // RerollColonist for each slot named, applied in the first step, before the colonists are listed.
        for (size_t at = 0; at < options.reroll.size();) {
            char* end = nullptr;
            const long slot = std::strtol(options.reroll.c_str() + at, &end, 10);
            sim.submit(colony::RerollColonistCommand{static_cast<int>(slot)});
            at = static_cast<size_t>(end - options.reroll.c_str());
            at += at < options.reroll.size() ? 1 : 0;
        }
        sim.step();
    }
    if (const colony::WorldSite* site = sim.site()) {
        const colony::World& world = *sim.world();
        std::printf("world %llu (%dx%d), tile %d at %d,%d: %s, %s, river %s, road %s, %.1f C, %.0f mm, %d m, map seed %016llx\n",
                    static_cast<unsigned long long>(world.seed()), world.width(), world.height(), site->tile,
                    world.tileX(site->tile), world.tileY(site->tile), site->biome.c_str(), colony::hillinessName(site->hilliness),
                    colony::riverSizeName(site->river), colony::roadKindName(site->road), static_cast<double>(site->temperature),
                    static_cast<double>(site->rainfall), site->elevation, static_cast<unsigned long long>(site->mapSeed));
    }
    if (!settings.scenario.empty()) {
        // The colonists the scenario made, one line each.
        sim.things().registry().view<const colony::Colonist>().each([](const colony::Colonist& c) {
            std::printf("%s%s \"%s\" %s, %d, %s / %s; traits:", c.protagonist ? "* " : "  ", c.firstName.c_str(),
                        c.nickName.c_str(), c.lastName.c_str(), c.age, c.childhood.c_str(), c.adulthood.c_str());
            for (const colony::TraitRecord& t : c.traits) {
                std::printf(" %s(%d)", t.def.c_str(), t.degree);
            }
            std::printf("; skills:");
            for (const colony::SkillRecord& s : c.skills) {
                std::printf(" %s %d%s%s", s.def.c_str(), s.level, s.passion == colony::Passion::Major ? "++" : s.passion == colony::Passion::Minor ? "+" : "",
                            s.disabled ? "x" : "");
            }
            std::printf("\n");
        });
    }

    // --gather: mark the rock to mine and the plants to harvest in a square round the middle (C3).
    size_t gatherMarked = 0;
    if (options.gather > 0) {
        const int mid = sim.map().width() / 2;
        const colony::CellRect area{mid - options.gather, mid - options.gather, 2 * options.gather, 2 * options.gather, 0};
        sim.submit(colony::DesignateCommand{area, colony::DesignationKind::Mine});
        // Leave a pillar every 6 cells, as a player would: a mountain mined out wholesale brings its roof down on the
        // miners (with mining twice as fast since the G2 playtest, that happened inside the two days).
        for (int y = area.minY; y < area.minY + area.sizeY; y += 6) {
            for (int x = area.minX; x < area.minX + area.sizeX; x += 6) {
                sim.submit(colony::CancelDesignationsCommand{colony::CellRect{x, y, 1, 1, 0}, colony::DesignationKind::Mine});
            }
        }
        sim.submit(colony::DesignateCommand{area, colony::DesignationKind::HarvestPlant});
    }

    // --raid: pirates walk in at the first step (F6, docs/design/raids.md); --armed gives the
    // colonists assault rifles first.
    if (options.armed) {
        for (const auto [pawn, colonist] : sim.things().registry().view<const colony::Colonist>().each()) {
            sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", "Gun_AssaultRifle")));
        }
    }
    if (options.raid >= 0.0) {
        sim.submit(colony::StartStrategyRaidCommand{"Pirate", static_cast<float>(options.raid), -1, options.raidStrategy, -1.0f});
    }
    // --medics (F10, docs/design/field-care.md): the first colonist tends and rescues the downed during the fight,
    // the second puts out fires; the rest defend.
    if (options.medics) {
        std::vector<colony::Entity> crew;
        for (const auto [pawn, colonist] : sim.things().registry().view<const colony::Colonist>().each()) {
            crew.push_back(pawn);
        }
        std::sort(crew.begin(), crew.end());
        for (size_t c = 0; c < crew.size() && c < 2; ++c) {
            const colony::DefenseRole role = c == 0 ? colony::DefenseRole::Medic : colony::DefenseRole::Firefighter;
            sim.submit(colony::SetDefenseRoleCommand{crew[c], static_cast<uint8_t>(role), false, colony::CellPos{}});
        }
    }
    // --narrator: the narrator sends incidents from the first step (T1, docs/design/narrator.md); each
    // letter is printed as it comes.
    if (!options.narrator.empty()) {
        sim.submit(colony::SetNarratorCommand{options.narrator, options.difficulty});
    }
    const bool trackRaid = options.raid >= 0.0 || !options.narrator.empty();
    int letters = 0;
    int threatLetters = 0;
    double firstThreatDay = -1.0;
    struct RaidReport {
        int raiders = 0;
        float points = 0.0f;
        int64_t arrived = -1;
        int64_t alarmOn = -1;
        int64_t alarmOff = -1;
        int64_t ended = -1;
        int left = 0;
        int raidersDowned = 0;
        int raidersDied = 0;
        int colonistsDowned = 0;
        int colonistsDied = 0;
        uint64_t raiderShots = 0;
        uint64_t colonyShots = 0;
        std::string states;
        int tendedInFight = 0;  // --medics: tends while the alarm was on
        int dragged = 0;        // downed colonists a fighter carried to cover
        int letGo = 0;          // carries that ended early
    } raid;

    // --farm: tame, grown chickens on a grid in the middle of the map (N4, docs/design/breeding.md).
    int farmPlaced = 0;
    if (options.farm > 0) {
        const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(options.farm))));
        const int x0 = std::max(2, sim.map().width() / 2 - side / 2);
        const int y0 = std::max(2, sim.map().height() / 2 - side / 2);
        for (int i = 0; i < options.farm; ++i) {
            const colony::CellPos cell{x0 + i % side, y0 + i / side, 0};
            const colony::Entity e = sim.things().spawn("Chicken", cell);
            if (e == colony::kNoEntity) {
                continue;
            }
            colony::Animal& a = sim.things().registry().get<colony::Animal>(e);
            a.wild = false;
            a.bornAt = -400 * colony::kSecondsPerDay;
            sim.things().registry().emplace_or_replace<colony::Faction>(e, colony::Faction{colony::kPlayerFaction});
            colony::AnimalCare* care = sim.husbandry().careFor(e);
            care->hasHome = true;
            care->home = cell;
            care->tamedAt = 0;
            ++farmPlaced;
        }
    }
    double passMs = 0.0;
    int64_t passSteps = 0;
    double otherMs = 0.0;
    int64_t otherSteps = 0;

    // Time every step so spikes (long path searches) show up, not just the average.
    colony::ReplayFeeder feeder(replay);
    uint64_t events = 0;
    uint64_t commandsFailed = 0;
    uint64_t ate = 0;     // PawnAte events
    uint64_t wokeUp = 0;  // PawnWokeUp events
    uint64_t died = 0;    // PawnDied events of the colony's own people
    uint64_t animalsDied = 0;  // and of animals
    uint64_t mined = 0;   // CellMined events
    uint64_t felled = 0;  // PlantRemoved events
    uint64_t picked = 0;  // PlantHarvested events
    std::vector<float> stepMs(static_cast<size_t>(steps));
    // --weather: the day's lowest and highest temperature (sampled hourly), its weather changes, and the snow at its end.
    double dayLow = 1.0e9;
    double dayHigh = -1.0e9;
    std::string dayWeather;
    // --fire: the fire counts.
    size_t firePeak = 0;
    uint64_t fireBeaten = 0;
    uint64_t fireBurntOut = 0;
    uint64_t pawnsCaught = 0;
    uint64_t fireLit = 0;
    // --caravan: the trip's moments, game seconds (-1 not yet).
    struct CaravanTrip {
        int settlementTile = -1;
        int64_t formed = -1, departed = -1, arrived = -1, home = -1;
        int64_t entered = -1, left = -1;  // --visit: onto the settlement's map and off it
        int visitors = 0;                 // colonists seen on that map
        // W6: the settlement on that map, seen when they walk on, and the trade made there.
        std::string faction;
        int buildings = 0, beds = 0, doors = 0, residents = 0;
        bool hostile = false, trader = false;
        int soldMeals = 0, silverGot = -1;
        int64_t tradedAt = -1;
        int lost = 0;
        int ate = 0;
        double minFood = 1.0;
        double minRest = 1.0;
        std::string settlement;
    } trip;
    int roundtripChecks = 0;
    int roundtripFails = 0;
    for (int64_t i = 0; i < steps; ++i) {
        feeder.submitDue(sim);
        if (options.caravan && sim.time().seconds == 60 && sim.world() != nullptr) {
            // Two colonists (not the protagonist) and the survival meals set out for the nearest settlement 4 or more tiles away that is no enemy's.
            const colony::World& world = *sim.world();
            const int home = world.startTile();
            int best = -1;
            int bestDist = 1 << 30;
            for (const colony::WorldSettlement& s : world.settlements()) {
                int dx = std::abs(world.tileX(s.tile) - world.tileX(home));
                dx = std::min(dx, world.width() - dx);
                const int dist = std::max(dx, std::abs(world.tileY(s.tile) - world.tileY(home)));
                if (dist >= 4 && dist < bestDist && !sim.trade().hostile(s.faction) && !sim.caravans().findPath(home, s.tile, sim.time().season()).empty()) {
                    bestDist = dist;
                    best = s.tile;
                }
            }
            trip.settlementTile = best;
            colony::CaravanCommand form;
            form.action = "Form";
            form.tile = best;
            for (const auto [e, c, pos] : sim.things().registry().view<const colony::Colonist, const colony::Position>().each()) {
                (void)pos;
                if (!c.protagonist && form.pawns.size() < 2) {
                    form.pawns.push_back(e);
                }
            }
            std::sort(form.pawns.begin(), form.pawns.end());
            for (const auto [e, thing, pos] : sim.things().registry().view<const colony::Thing, const colony::Position>().each()) {
                (void)pos;
                // Full stacks (a stack of survival meals holds 10).
                if (sim.defs().get(thing.def).defName() == "MealSurvivalPack" && sim.things().registry().get<colony::StackCount>(e).count >= 10) {
                    form.items.push_back(e);
                }
            }
            std::sort(form.items.begin(), form.items.end());
            form.items.resize(std::min<size_t>(form.items.size(), 2));
            sim.submit(form);
        }
        // --visit (W6): an hour on the settlement's map, they look at it and sell its trader three meals.
        if (options.visit && trip.entered >= 0 && trip.tradedAt < 0 && sim.time().seconds == trip.entered + colony::kSecondsPerHour) {
            const colony::Sim* there = sim.otherMap(trip.settlementTile);
            if (there != nullptr) {
                trip.tradedAt = sim.time().seconds;
                const entt::registry& reg = there->things().registry();
                for (const auto [e, thing, pos] : reg.view<const colony::Thing, const colony::Position>().each()) {
                    (void)pos;
                    if (thing.category == colony::ThingCategory::Building && !reg.all_of<colony::ConstructionSite>(e)) {
                        const colony::Def& def = there->defs().get(thing.def);
                        ++trip.buildings;
                        trip.beds += def.flag("building.bed") ? 1 : 0;  // each style of town has beds and doors of its own
                        trip.doors += def.text("thingClass") == "Building_Door" ? 1 : 0;
                    }
                }
                colony::Entity negotiator = colony::kNoEntity;
                for (const auto [e, c, pos] : reg.view<const colony::Colonist, const colony::Position>().each()) {
                    (void)c;
                    (void)pos;
                    if (there->fighters().factionOf(e) == colony::kPlayerFaction && (negotiator == colony::kNoEntity || e < negotiator)) {
                        negotiator = e;
                    }
                }
                for (const colony::Visit& v : there->trade().state().visits) {
                    if (v.kind == colony::VisitKind::Settlement) {
                        trip.faction = v.faction;
                        trip.residents = static_cast<int>(v.members.size());
                        trip.hostile = v.phase == colony::VisitPhase::Defending;
                        trip.trader = v.trader != colony::kNoEntity;
                        if (trip.trader && !trip.hostile && there->trade().colonyHas("MealSurvivalPack") >= 3) {
                            colony::TradeCommand deal;
                            deal.map = trip.settlementTile;
                            deal.visit = v.id;
                            deal.negotiator = negotiator;
                            deal.sell.push_back(colony::TradeLine{"MealSurvivalPack", 3});
                            trip.silverGot = there->trade().silverOnMap();
                            sim.submit(deal);
                            trip.soldMeals = 3;
                        }
                    }
                }
            }
        }
        if (options.visit && trip.silverGot >= 0 && trip.tradedAt >= 0 && sim.time().seconds == trip.tradedAt + 1) {
            const colony::Sim* there = sim.otherMap(trip.settlementTile);
            trip.silverGot = there != nullptr ? there->trade().silverOnMap() - trip.silverGot : -1;
        }
        // --visit: half a day on the settlement's map, then they form a caravan there and set out for home.
        if (options.visit && trip.entered >= 0 && trip.left < 0 && sim.time().seconds == trip.entered + 12 * colony::kSecondsPerHour) {
            const colony::Sim* there = sim.otherMap(trip.settlementTile);
            if (there != nullptr) {
                colony::CaravanCommand leave;
                leave.action = "Form";
                leave.map = trip.settlementTile;
                leave.tile = sim.world()->startTile();
                for (const auto [e, c, pos] : there->things().registry().view<const colony::Colonist, const colony::Position>().each()) {
                    (void)c;
                    (void)pos;
                    if (there->fighters().factionOf(e) == colony::kPlayerFaction) {
                        leave.pawns.push_back(e);  // the colony's, not the settlement's people
                    }
                }
                std::sort(leave.pawns.begin(), leave.pawns.end());
                trip.visitors = static_cast<int>(leave.pawns.size());
                sim.submit(leave);
                if (!options.visitDress.empty() && !writeDressJson(*there, options.visitDress, std::string())) {
                    std::fprintf(stderr, "could not write %s\n", options.visitDress.c_str());
                }
                if (!options.visitPng.empty() && !writeMapPng(*there, options.visitPng)) {
                    std::fprintf(stderr, "could not write %s\n", options.visitPng.c_str());
                }
            }
        }
        if (options.fire && sim.time().seconds == 600) {
            // A fire in the grass 6 to 14 cells from the first colonist.
            colony::CellPos from{sim.map().width() / 2, sim.map().height() / 2, 0};
            for (const auto [e, c, pos] : sim.things().registry().view<const colony::Colonist, const colony::Position>().each()) {
                (void)e;
                (void)c;
                from = colony::cellOf(pos);
                break;
            }
            bool lit = false;
            for (int r = 6; r <= 14 && !lit; ++r) {
                for (int d = -r; d <= r && !lit; ++d) {
                    const colony::CellPos cell{from.x + d, from.y + r, 0};
                    if (sim.map().inBounds(cell) && sim.plants().has(cell)) {
                        sim.submit(colony::IgniteCommand{cell, 0.0f, colony::kNoEntity, false});
                        lit = true;
                    }
                }
            }
        }
        if (options.farm > 0 && sim.time().seconds % colony::kSecondsPerHour == 0) {
            std::vector<colony::Entity> animals;
            for (const colony::Entity e : sim.things().registry().view<const colony::Animal>()) {
                animals.push_back(e);
            }
            for (const colony::Entity e : animals) {
                sim.animals().addFood(e, 50.0f);
            }
        }
        // --narrator runs reach the narrator's first threat day (11 or later): the colonists are fed every
        // game hour, since nobody farms in this run and they would starve first.
        if (!options.narrator.empty() && sim.time().seconds % 3600 == 0) {
            for (const auto [pawn, needs] : sim.things().registry().view<colony::Needs>().each()) {
                needs.food = 1.0f;
                needs.malnutrition = 0.0f;
            }
        }
        // --caravan: nobody farms at home in this run, so the colonists left on the map are fed every hour (the
        // caravan's own eat from what it carries).
        if (options.caravan && sim.time().seconds % 3600 == 0) {
            for (const auto [pawn, needs, pos] : sim.things().registry().view<colony::Needs, const colony::Position>().each()) {
                (void)pos;
                needs.food = 1.0f;
                needs.malnutrition = 0.0f;
            }
        }
        // --roundtrip: a copy made by saving and loading must be the same game: same hash and file now, and the
        // same hash after both run on (600 steps, no scripted commands), or something is not saved.
        if (options.roundtrip > 0 && sim.time().seconds > 0 && sim.time().seconds % options.roundtrip == 0) {
            colony::SaveLoadResult copy = colony::loadSim(colony::saveSim(sim), defs);
            if (!copy.sim) {
                std::printf("ROUNDTRIP FAIL at %lld: load refused: %s\n", static_cast<long long>(sim.time().seconds), copy.error.c_str());
                roundtripFails += 1;
            } else {
                const int64_t at = sim.time().seconds;
                if (copy.sim->stateHash() != sim.stateHash()) {
                    std::printf("ROUNDTRIP FAIL at %lld: hash differs right after loading\n", static_cast<long long>(at));
                    if (std::getenv("RT_DUMP") && roundtripFails == 0) {
                        std::ofstream(std::string(std::getenv("RT_DUMP")) + ".a.json") << colony::saveToJson(sim);
                        std::ofstream(std::string(std::getenv("RT_DUMP")) + ".b.json") << colony::saveToJson(*copy.sim);
                        std::string js, er;
                        colony::saveFileToJson(colony::saveSim(sim), js, er);
                        std::ofstream(std::string(std::getenv("RT_DUMP")) + ".c.json") << js;
                    }
                    roundtripFails += 1;
                } else if (colony::saveSim(*copy.sim) != colony::saveSim(sim)) {
                    std::printf("ROUNDTRIP FAIL at %lld: saving the loaded copy gives another file\n", static_cast<long long>(at));
                    roundtripFails += 1;
                } else {
                    for (int k = 0; k < 600; ++k) {
                        sim.step();
                        copy.sim->step();
                        if (sim.stateHash() != copy.sim->stateHash()) {
                            std::printf("ROUNDTRIP FAIL at %lld: the copy went its own way %d steps later\n", static_cast<long long>(at), k + 1);
                            roundtripFails += 1;
                            if (std::getenv("RT_DUMP") && roundtripFails == 1) {
                                std::ofstream(std::string(std::getenv("RT_DUMP")) + ".a.json") << colony::saveToJson(sim);
                                std::ofstream(std::string(std::getenv("RT_DUMP")) + ".b.json") << colony::saveToJson(*copy.sim);
                            }
                            break;
                        }
                    }
                }
                roundtripChecks += 1;
            }
        }
        const bool passStep = options.farm > 0 && sim.time().seconds > 0 && sim.time().seconds % sim.breeding().rules().passSeconds == 0;
        const auto before = Clock::now();
        sim.step();
        if (i == 0) {
            gatherMarked = sim.designations().count();
        }
        stepMs[static_cast<size_t>(i)] = static_cast<float>(ms(before, Clock::now()));
        (passStep ? passMs : otherMs) += static_cast<double>(stepMs[static_cast<size_t>(i)]);
        ++(passStep ? passSteps : otherSteps);
        if (raid.arrived >= 0 && raid.ended < 0 && sim.raids().state().squads.empty()) {
            raid.ended = sim.time().seconds;
        }
        events += sim.events().size();
        firePeak = std::max(firePeak, sim.fire().count());
        for (const colony::Event& e : sim.events()) {
            ate += e.type == colony::EventType::PawnAte ? 1 : 0;
            wokeUp += e.type == colony::EventType::PawnWokeUp ? 1 : 0;
            if (e.type == colony::EventType::PawnDied) {
                // Predators kill prey now (N5): animals that die are counted apart.
                const entt::registry& reg = sim.things().registry();
                if (reg.valid(e.thing) && reg.all_of<colony::Animal>(e.thing)) {
                    ++animalsDied;
                } else if (trackRaid || sim.fighters().factionOf(e.thing) == colony::kPlayerFaction) {
                    ++died;  // robbers after somebody's goods wagon bleed to death too: no fault
                }
            }
            mined += e.type == colony::EventType::CellMined ? 1 : 0;
            felled += e.type == colony::EventType::PlantRemoved ? 1 : 0;
            fireBeaten += e.type == colony::EventType::FireOut && e.message == "beaten" ? 1 : 0;
            fireBurntOut += e.type == colony::EventType::FireOut && e.message != "beaten" ? 1 : 0;
            pawnsCaught += e.type == colony::EventType::PawnCaughtFire ? 1 : 0;
            fireLit += e.type == colony::EventType::FireStarted ? 1 : 0;
            picked += e.type == colony::EventType::PlantHarvested ? 1 : 0;
            if (options.caravan) {
                const int64_t t = sim.time().seconds;
                switch (e.type) {
                    case colony::EventType::CaravanFormed: trip.formed = t; break;
                    case colony::EventType::CaravanDeparted: trip.departed = t; break;
                    case colony::EventType::CaravanMemberLost:
                        ++trip.lost;
                        std::fprintf(stderr, "caravan member lost: %s\n", e.message.c_str());
                        break;
                    case colony::EventType::CaravanEntered: trip.home = t; break;
                    case colony::EventType::CaravanArrived:
                        if (static_cast<int>(e.amount) == trip.settlementTile && trip.arrived < 0) {
                            trip.arrived = t;
                            trip.settlement = e.message;
                            colony::CaravanCommand back;
                            back.action = options.visit ? "Visit" : "Move";
                            back.caravan = e.count;
                            back.tile = sim.world()->startTile();
                            sim.submit(back);
                        }
                        break;
                    case colony::EventType::OtherMapEntered: trip.entered = t; break;
                    case colony::EventType::OtherMapLeft: trip.left = t; break;
                    case colony::EventType::PawnAte:
                        trip.ate += e.count != 0 ? 1 : 0;
                        break;
                    default: break;
                }
            }
            if (e.type == colony::EventType::Letter) {
                const double day = static_cast<double>(sim.time().seconds) / static_cast<double>(colony::kSecondsPerDay);
                ++letters;
                if (e.count == static_cast<int>(colony::LetterKind::ThreatBig)) {
                    ++threatLetters;
                    firstThreatDay = firstThreatDay < 0.0 ? day : firstThreatDay;
                }
                std::printf("day %6.2f letter %s: %s (%.0f points)\n", day,
                            colony::letterKindName(static_cast<colony::LetterKind>(e.count)), e.message.c_str(),
                            static_cast<double>(e.amount));
            }
            if (trackRaid) {
                const int64_t t = sim.time().seconds;
                const bool ours = e.thing != colony::kNoEntity && sim.things().exists(e.thing) &&
                                  sim.fighters().factionOf(e.thing) == colony::kPlayerFaction;
                switch (e.type) {
                    case colony::EventType::RaidArrived:
                        raid.raiders = e.count;
                        raid.points = e.amount;
                        raid.arrived = t;
                        break;
                    case colony::EventType::SquadChanged:
                        raid.states += (raid.states.empty() ? "" : ",") + e.message + "@" + std::to_string(t);
                        break;
                    case colony::EventType::AlarmChanged:
                        (e.message.rfind("on", 0) == 0 ? raid.alarmOn : raid.alarmOff) = t;
                        break;
                    case colony::EventType::PawnLeftMap: ++raid.left; break;
                    case colony::EventType::PawnDowned: ++(ours ? raid.colonistsDowned : raid.raidersDowned); break;
                    case colony::EventType::PawnDied: ++(ours ? raid.colonistsDied : raid.raidersDied); break;
                    case colony::EventType::ShotFired: ++(ours ? raid.colonyShots : raid.raiderShots); break;
                    case colony::EventType::PawnTended: raid.tendedInFight += sim.raids().state().alarm ? 1 : 0; break;
                    case colony::EventType::PawnAction:
                        if (e.action == colony::PawnAction::LayPawn && sim.things().exists(e.thing) &&
                            sim.things().registry().all_of<colony::Fighter>(e.thing)) {
                            ++(e.message == "safe" ? raid.dragged : raid.letGo);
                        }
                        break;
                    default: break;
                }
            }
            if (e.type == colony::EventType::WeatherChanged) {
                dayWeather += (dayWeather.empty() ? "" : ", ") + e.message;
            }
            if (e.type == colony::EventType::CommandFailed) {
                ++commandsFailed;
                std::fprintf(stderr, "step %lld: command %llu failed: %s\n", static_cast<long long>(i),
                             static_cast<unsigned long long>(e.command), e.message.c_str());
            }
        }
        if (options.weather) {
            const int64_t now = sim.time().seconds;
            if (now % colony::kSecondsPerHour == 0) {
                dayLow = std::min(dayLow, sim.weather().outdoorTemperature());
                dayHigh = std::max(dayHigh, sim.weather().outdoorTemperature());
            }
            if (now % colony::kSecondsPerDay == 0) {
                const colony::GameTime t{now - 1};  // the day that just ended
                std::printf("day %2lld %-6s %6.1f..%5.1f C  snow %5.1f%%  %s%s\n", static_cast<long long>(t.dayOfYear() + 1),
                            colony::seasonName(t.season()), dayLow, dayHigh,
                            100.0 * static_cast<double>(sim.weather().snowCellCount()) /
                                static_cast<double>(sim.map().width() * sim.map().height()),
                            dayWeather.empty() ? "(unchanged)" : "-> ", dayWeather.c_str());
                dayLow = 1.0e9;
                dayHigh = -1.0e9;
                dayWeather.clear();
            }
        }
    }
    const auto finished = Clock::now();
    if (options.roundtrip > 0) {
        std::printf("{\"roundtrip\":{\"checks\":%d,\"failed\":%d}}\n", roundtripChecks, roundtripFails);
        if (roundtripFails > 0 || roundtripChecks == 0) {
            return 1;
        }
    }

    double totalMs = 0.0;
    for (const float v : stepMs) {
        totalMs += v;
    }
    const double avgMs = steps > 0 ? totalMs / static_cast<double>(steps) : 0.0;
    std::vector<float> sorted = stepMs;
    std::sort(sorted.begin(), sorted.end());
    const auto percentile = [&sorted](double p) {
        return sorted.empty() ? 0.0 : static_cast<double>(sorted[static_cast<size_t>(p * static_cast<double>(sorted.size() - 1))]);
    };
    // At 3x the sim runs 90 steps per real second; at 60 fps that is 1.5 steps per frame.
    const double msPerFrameAt3x = avgMs * 3.0 * colony::kStepsPerRealSecondAt1x / 60.0;

    const colony::ReplayCheck check = colony::checkReplay(replay, sim);
    const char* replayResult = options.replay.empty() ? "none" : check.compared == 0 ? "unchecked"
                               : check.matched()      ? "matched"
                                                      : "mismatch";

    std::printf("{\"version\":\"%s\",\"seed\":%llu,\"size\":%d,\"day\":%lld,\"mapHash\":\"%016llx\","
                "\"mapGenMs\":%.1f,\"stepMs\":%.1f,\"pawns\":%d,\"items\":%d,\"hauls\":%llu,\"itemsLeft\":%d,"
                "\"failedJobs\":%llu,\"avgStepMs\":%.4f,\"p99StepMs\":%.3f,\"maxStepMs\":%.3f,"
                "\"msPerFrameAt3x\":%.3f,\"defs\":%zu,\"things\":%zu,"
                "\"commands\":%zu,\"commandsFailed\":%llu,\"events\":%llu,\"stateHash\":\"%016llx\","
                "\"replay\":\"%s\",\"hashesCompared\":%d,\"firstMismatch\":%lld}\n",
                colony::kSimVersion, static_cast<unsigned long long>(settings.seed), settings.mapSize,
                static_cast<long long>(sim.time().day()), static_cast<unsigned long long>(sim.map().contentHash()),
                ms(start, generated), ms(generated, finished), settings.pawns, settings.items,
                static_cast<unsigned long long>(sim.stats().hauls), sim.itemsLeft(),
                static_cast<unsigned long long>(sim.stats().failedJobs), avgMs, percentile(0.99), percentile(1.0),
                msPerFrameAt3x, defs ? defs->size() : static_cast<size_t>(0), sim.things().count(),
                sim.commandLog().size(), static_cast<unsigned long long>(commandsFailed),
                static_cast<unsigned long long>(events), static_cast<unsigned long long>(sim.stateHash()), replayResult,
                check.compared, static_cast<long long>(check.firstMismatch));

    {
        const colony::Plants& plants = sim.plants();
        size_t mature = 0;
        size_t trees = 0;
        for (const colony::PlantRecord& r : plants.records()) {
            mature += r.growth >= colony::kPlantFullGrowth ? 1 : 0;
            trees += sim.defs().get(r.def).flag("plant.isTree") ? 1 : 0;
        }
        std::printf("{\"plants\":%zu,\"trees\":%zu,\"maturePlants\":%zu}\n", plants.count(), trees, mature);
    }
    {
        // Enclosed rooms by role, and the built roof (docs/design/rooms.md).
        int enclosed = 0;
        int open = 0;
        int roles[5] = {0, 0, 0, 0, 0};
        for (const colony::Room& room : sim.rooms().rooms()) {
            if (!room.enclosed()) {
                continue;
            }
            ++enclosed;
            open += room.outdoors() ? 1 : 0;
            ++roles[static_cast<int>(room.role)];
        }
        std::printf("{\"rooms\":{\"enclosed\":%d,\"unroofed\":%d,\"bedrooms\":%d,\"barracks\":%d,\"kitchens\":%d,"
                    "\"diningRooms\":%d,\"thinRoofCells\":%zu}}\n",
                    enclosed, open, roles[static_cast<int>(colony::RoomRole::Bedroom)],
                    roles[static_cast<int>(colony::RoomRole::Barracks)], roles[static_cast<int>(colony::RoomRole::Kitchen)],
                    roles[static_cast<int>(colony::RoomRole::DiningRoom)], sim.rooms().thinRoofCells().size());
    }

    if (!options.record.empty()) {
        std::string error;
        if (!colony::saveReplayFile(options.record, colony::recordReplay(sim), error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
    }

    // Pathfinding queue (docs/design/pathfinding.md).
    const colony::PathStats& paths = sim.pathfinder().stats();
    std::printf("{\"pathBudget\":%d,\"pathRequests\":%llu,\"pathRefused\":%llu,\"pathSearches\":%llu,"
                "\"pathFailedSearches\":%llu,\"pathRestarts\":%llu,\"regionsExpanded\":%llu,\"cellsExpanded\":%llu,"
                "\"maxPathWorkInStep\":%llu,\"maxPathQueue\":%u,\"maxPathWaitSteps\":%u}\n",
                settings.pathBudget, static_cast<unsigned long long>(paths.requests),
                static_cast<unsigned long long>(paths.refused), static_cast<unsigned long long>(paths.searches),
                static_cast<unsigned long long>(paths.failedSearches), static_cast<unsigned long long>(paths.restarts),
                static_cast<unsigned long long>(paths.regionsExpanded),
                static_cast<unsigned long long>(paths.cellsExpanded),
                static_cast<unsigned long long>(paths.maxWorkInStep), paths.maxQueue, paths.maxWaitSteps);

    // Temperature (docs/design/temperature.md): the outdoor temperature, the enclosed rooms' range, and how
    // sick the pawns are from cold or heat.
    {
        float coldest = 1000.0f;
        float warmest = -1000.0f;
        int rooms = 0;
        for (const colony::Room& room : sim.rooms().rooms()) {
            if (room.enclosed() && !room.outdoors()) {
                const float t = sim.temperature().roomTemperature(room.id);
                coldest = std::min(coldest, t);
                warmest = std::max(warmest, t);
                ++rooms;
            }
        }
        float worstCold = 0.0f;
        float worstHeat = 0.0f;
        int sick = 0;
        for (const auto [pawn, health] : sim.things().registry().view<const colony::Health>().each()) {
            bool isSick = false;
            for (const colony::EnvironmentHediff& env : health.environment) {
                const std::string& name = sim.defs().get(env.def).defName();
                (name == "Hypothermia" ? worstCold : worstHeat) = std::max(name == "Hypothermia" ? worstCold : worstHeat, env.severity);
                isSick = true;
            }
            sick += isSick ? 1 : 0;
        }
        std::printf("{\"temperature\":{\"outdoor\":%.1f,\"rooms\":%d,\"coldestRoom\":%.1f,\"warmestRoom\":%.1f,"
                    "\"pawnsSick\":%d,\"worstHypothermia\":%.3f,\"worstHeatstroke\":%.3f}}\n",
                    static_cast<double>(sim.temperature().outdoor()), rooms, static_cast<double>(rooms > 0 ? coldest : 0.0f),
                    static_cast<double>(rooms > 0 ? warmest : 0.0f), sick, static_cast<double>(worstCold),
                    static_cast<double>(worstHeat));
    }

    // Needs (docs/design/needs.md): only when some pawn has food and rest.
    {
        int withNeeds = 0;
        int asleep = 0;
        float minFood = 1.0f;
        float minRest = 1.0f;
        for (const auto [pawn, needs] : sim.things().registry().view<const colony::Needs>().each()) {
            ++withNeeds;
            minFood = std::min(minFood, needs.food);
            minRest = std::min(minRest, needs.rest);
            const colony::Worker* worker = sim.things().registry().try_get<colony::Worker>(pawn);
            asleep += worker != nullptr && colony::jobIsLyingDown(worker->job) ? 1 : 0;
        }
        if (withNeeds > 0) {
            std::printf("{\"needs\":{\"pawns\":%d,\"ate\":%llu,\"wokeUp\":%llu,\"died\":%llu,\"asleepNow\":%d,"
                        "\"minFood\":%.3f,\"minRest\":%.3f}}\n",
                        withNeeds, static_cast<unsigned long long>(ate), static_cast<unsigned long long>(wokeUp),
                        static_cast<unsigned long long>(died), asleep, static_cast<double>(minFood), static_cast<double>(minRest));
        }
        // Mood (docs/design/mood.md): the lowest level, the worst break band and how many thoughts count now.
        {
            int withMood = 0;
            int worstBand = 0;
            int thoughtsNow = 0;
            float minMood = 100.0f;
            for (const auto [pawn, mood] : sim.things().registry().view<const colony::Mood>().each()) {
                ++withMood;
                minMood = std::min(minMood, mood.level);
                worstBand = std::max(worstBand, static_cast<int>(mood.band));
                thoughtsNow += static_cast<int>(sim.mood().thoughts(pawn, sim.time().seconds).size());
            }
            if (withMood > 0) {
                std::printf("{\"mood\":{\"pawns\":%d,\"minMood\":%.1f,\"worstBand\":\"%s\",\"thoughtsNow\":%d}}\n", withMood,
                            static_cast<double>(minMood), colony::moodBandName(static_cast<colony::MoodBand>(worstBand)), thoughtsNow);
            }
            if (options.check && withMood != withNeeds) {
                std::fprintf(stderr, "check failed: %d pawns have needs but %d have a mood\n", withNeeds, withMood);
                return 1;
            }
        }
        if (options.check && died > 0 && !trackRaid) {
            std::fprintf(stderr, "check failed: %llu pawn(s) died\n", static_cast<unsigned long long>(died));
            return 1;
        }
    }

    // Mining, chopping and harvesting (docs/design/mining.md): only when something was marked.
    if (options.gather > 0) {
        std::printf("{\"gather\":{\"marked\":%zu,\"mined\":%llu,\"felled\":%llu,\"picked\":%llu,\"stillMarked\":%zu,"
                    "\"rockCellsLeft\":%zu}}\n",
                    gatherMarked, static_cast<unsigned long long>(mined), static_cast<unsigned long long>(felled),
                    static_cast<unsigned long long>(picked), sim.designations().count(), sim.mineables().count());
        if (options.check && gatherMarked > 0 && mined + felled + picked == 0) {
            std::fprintf(stderr, "check failed: %zu cells marked and nothing was mined, felled or picked\n", gatherMarked);
            return 1;
        }
    }

    // Narrator (docs/design/narrator.md): the letters it sent. Nothing hostile comes in the
    // first days (only the first raid may, from day 3).
    if (!options.narrator.empty()) {
        std::printf("{\"narrator\":{\"name\":\"%s\",\"letters\":%d,\"bigThreats\":%d,\"firstThreatDay\":%.2f,"
                    "\"threatPoints\":%.0f,\"wealth\":%.0f}}\n",
                    options.narrator.c_str(), letters, threatLetters, firstThreatDay,
                    static_cast<double>(sim.narrator().threatPoints()), static_cast<double>(sim.raids().colonyWealth()));
        const colony::Def* def = sim.defs().find("Narrators", options.narrator);
        const double first = def != nullptr ? def->number("threatCycle.firstThreatDay") : 0.0;
        if (options.check && firstThreatDay >= 0.0 && firstThreatDay < std::min(first, 3.0)) {
            std::fprintf(stderr, "check failed: the first raid came on day %.2f\n", firstThreatDay);
            return 1;
        }
    }

    // Raid (docs/design/raids.md): who came, how the squad's morale went, how it ended.
    if (trackRaid) {
        std::printf("{\"raid\":{\"raiders\":%d,\"points\":%.0f,\"arrived\":%lld,\"alarmOn\":%lld,\"alarmOff\":%lld,"
                    "\"ended\":%lld,\"squad\":\"%s\",\"leftMap\":%d,\"raidersDowned\":%d,\"raidersDied\":%d,"
                    "\"colonistsDowned\":%d,\"colonistsDied\":%d,\"raiderShots\":%llu,\"colonyShots\":%llu}}\n",
                    raid.raiders, static_cast<double>(raid.points), static_cast<long long>(raid.arrived),
                    static_cast<long long>(raid.alarmOn), static_cast<long long>(raid.alarmOff), static_cast<long long>(raid.ended),
                    raid.states.c_str(), raid.left, raid.raidersDowned, raid.raidersDied, raid.colonistsDowned, raid.colonistsDied,
                    static_cast<unsigned long long>(raid.raiderShots), static_cast<unsigned long long>(raid.colonyShots));
        if (options.medics) {
            // Medics, firefighters and rescue under fire (docs/design/field-care.md).
            std::printf("{\"fieldCare\":{\"tendedInFight\":%d,\"dragsStarted\":%llu,\"dragged\":%d,\"letGo\":%d,\"givenUp\":%llu}}\n",
                        raid.tendedInFight, static_cast<unsigned long long>(sim.fieldCare().drags()), raid.dragged, raid.letGo,
                        static_cast<unsigned long long>(sim.fieldCare().givenUp()));
        }
        if (options.check && options.raid >= 0.0 && (raid.arrived < 0 || raid.ended < 0 || raid.raiderShots + raid.colonyShots == 0)) {
            std::fprintf(stderr, "check failed: the raid didn't arrive, didn't end, or nobody fired a shot\n");
            return 1;
        }
    }

    // Wild animals (docs/design/animal-life.md): only when the run has some.
    if (sim.animals().populated() || sim.animals().livingCount() > 0) {
        const colony::AnimalSystem& animals = sim.animals();
        const auto& reg = sim.things().registry();
        std::map<std::string, int> bySpecies;
        int asleep = 0;
        int offGround = 0;
        int herdsSeen = 0;
        std::set<uint32_t> herds;
        float minFood = 1.0f;
        for (const auto [e, a, pos, thing] : reg.view<const colony::Animal, const colony::Position, const colony::Thing>().each()) {
            const colony::Health* h = reg.try_get<colony::Health>(e);
            if (h != nullptr && h->dead) {
                continue;
            }
            ++bySpecies[sim.defs().get(thing.def).defName()];
            asleep += animals.asleep(e) ? 1 : 0;
            minFood = std::min(minFood, animals.foodShare(e));
            if (a.herd != 0 && herds.insert(a.herd).second) {
                ++herdsSeen;
            }
            const colony::CellPos cell = colony::cellOf(pos);
            if (!sim.map().inBounds(cell) || !sim.map().groundWalkable(cell)) {
                ++offGround;
            }
        }
        std::string species;
        for (const auto& [name, count] : bySpecies) {
            species += (species.empty() ? "\"" : ",\"") + name + "\":" + std::to_string(count);
        }
        std::printf("{\"animals\":{\"living\":%zu,\"wild\":%zu,\"herds\":%d,\"weight\":%.1f,\"targetWeight\":%.1f,"
                    "\"asleepNow\":%d,\"minFood\":%.2f,\"offGround\":%d,\"arrived\":%llu,\"left\":%llu,\"grazed\":%llu,"
                    "\"cleared\":%llu,\"died\":%llu,\"scares\":%llu,\"hunts\":%llu,\"kills\":%llu,\"meals\":%llu,"
                    "\"revenges\":%llu,\"manhunters\":%llu,\"species\":{%s}}}\n",
                    animals.livingCount(), animals.wildCount(), herdsSeen, static_cast<double>(animals.wildWeight()),
                    static_cast<double>(animals.targetWeight()), asleep, static_cast<double>(minFood), offGround,
                    static_cast<unsigned long long>(animals.stats().arrived), static_cast<unsigned long long>(animals.stats().left),
                    static_cast<unsigned long long>(animals.stats().grazed), static_cast<unsigned long long>(animals.stats().cleared),
                    static_cast<unsigned long long>(animalsDied), static_cast<unsigned long long>(animals.stats().scares),
                    static_cast<unsigned long long>(animals.stats().hunts), static_cast<unsigned long long>(animals.stats().kills),
                    static_cast<unsigned long long>(animals.stats().meals), static_cast<unsigned long long>(animals.stats().revenges),
                    static_cast<unsigned long long>(animals.stats().manhunters), species.c_str());
        if (options.check && settings.wildAnimals > 0) {
            if (animals.livingCount() == 0) {
                std::fprintf(stderr, "check failed: no wild animals were placed\n");
                return 1;
            }
            if (offGround > 0) {
                std::fprintf(stderr, "check failed: %d animal(s) stand on ground they can't walk\n", offGround);
                return 1;
            }
            if (animals.wildWeight() < 0.5f * animals.targetWeight()) {
                std::fprintf(stderr, "check failed: the wild herd is at %.1f of %.1f body sizes\n",
                             static_cast<double>(animals.wildWeight()), static_cast<double>(animals.targetWeight()));
                return 1;
            }
        }
    }

    // The farm (N4): the breeding pass runs on the steps whose second is a multiple of passSeconds; the extra a step costs
    // there, spread over the pass interval, is what breeding costs per step.
    if (options.farm > 0) {
        const colony::Breeding& breeding = sim.breeding();
        int hens = 0;
        int chicks = 0;
        const auto& reg = sim.things().registry();
        for (const auto [e, a, thing] : reg.view<const colony::Animal, const colony::Thing>().each()) {
            const colony::Health* h = reg.try_get<colony::Health>(e);
            if (h != nullptr && h->dead) {
                continue;
            }
            hens += breeding.female(e) && sim.animals().isAdult(e) ? 1 : 0;
            chicks += sim.animals().isAdult(e) ? 0 : 1;
        }
        const double passAvg = passSteps > 0 ? passMs / static_cast<double>(passSteps) : 0.0;
        const double otherAvg = otherSteps > 0 ? otherMs / static_cast<double>(otherSteps) : 0.0;
        const double extraPerStep = std::max(0.0, passAvg - otherAvg) / static_cast<double>(breeding.rules().passSeconds);
        std::printf("{\"farm\":{\"placed\":%d,\"hens\":%d,\"chicks\":%d,\"matings\":%llu,\"eggsLaid\":%llu,\"hatched\":%llu,"
                    "\"things\":%zu,\"passStepMs\":%.3f,\"otherStepMs\":%.3f,\"breedingMsPerStep\":%.4f}}\n",
                    farmPlaced, hens, chicks, static_cast<unsigned long long>(breeding.stats().matings),
                    static_cast<unsigned long long>(breeding.stats().eggsLaid), static_cast<unsigned long long>(breeding.stats().hatched),
                    sim.things().count(), passAvg, otherAvg, extraPerStep);
        if (options.check) {
            if (farmPlaced == 0) {
                std::fprintf(stderr, "check failed: no chickens were placed\n");
                return 1;
            }
            if (options.days >= 2.0 && breeding.stats().eggsLaid == 0) {
                std::fprintf(stderr, "check failed: nobody laid an egg in %.1f days\n", options.days);
                return 1;
            }
            if (extraPerStep > 0.5) {
                std::fprintf(stderr, "check failed: breeding costs %.3f ms a step\n", extraPerStep);
                return 1;
            }
        }
    }

    // The caravan (W4, docs/design/caravans.md): to the nearest settlement and home again.
    if (options.caravan) {
        const auto days = [](int64_t a, int64_t b) {
            return a < 0 || b < 0 ? -1.0 : static_cast<double>(b - a) / static_cast<double>(colony::kSecondsPerDay);
        };
        std::printf("{\"caravan\":{\"settlement\":\"%s\",\"tile\":%d,\"leaveHours\":%.2f,\"outDays\":%.2f,\"backDays\":%.2f,"
                    "\"ateOnRoad\":%d,\"membersLost\":%d,\"home\":%s}}\n",
                    trip.settlement.c_str(), trip.settlementTile, days(trip.formed, trip.departed) * 24.0,
                    days(trip.departed, trip.arrived), days(trip.arrived, trip.home), trip.ate, trip.lost,
                    trip.home >= 0 ? "true" : "false");
        if (options.visit) {
            const colony::Sim* there = sim.otherMap(trip.settlementTile);
            std::printf("{\"visit\":{\"map\":%d,\"biome\":\"%s\",\"visitors\":%d,\"stayHours\":%.2f,\"kept\":%s}}\n",
                        there != nullptr ? there->map().width() : 0, there != nullptr ? there->biome().c_str() : "",
                        trip.visitors, days(trip.entered, trip.left) * 24.0, there != nullptr ? "true" : "false");
            std::printf("{\"settlement\":{\"faction\":\"%s\",\"buildings\":%d,\"beds\":%d,\"doors\":%d,\"residents\":%d,"
                        "\"hostile\":%s,\"trader\":%s,\"soldMeals\":%d,\"silverGot\":%d}}\n",
                        trip.faction.c_str(), trip.buildings, trip.beds, trip.doors, trip.residents, trip.hostile ? "true" : "false",
                        trip.trader ? "true" : "false", trip.soldMeals, trip.silverGot);
        }
        if (options.check) {
            const char* failed = sim.world() == nullptr ? "no world (use --on-world)"
                                 : trip.settlementTile < 0 ? "no settlement can be reached"
                                 : trip.formed < 0          ? "the caravan was not formed"
                                 : trip.departed < 0        ? "the caravan never left the map"
                                 : trip.arrived < 0         ? "the caravan never reached the settlement"
                                 : trip.home < 0            ? "the caravan never came home"
                                 : trip.lost > 0            ? "a member left the caravan"
                                 : !options.visit           ? nullptr
                                 : trip.entered < 0         ? "the caravan never walked onto the settlement's map"
                                 : trip.visitors != 2       ? "the colonists were not on the settlement's map"
                                 : trip.buildings < 20 || trip.beds < 1 || trip.doors < 1 ? "the settlement's map has no base"
                                 : trip.residents < 1       ? "nobody lives in the settlement"
                                 : !trip.hostile && trip.trader && trip.silverGot <= 0 ? "the settlement's trader paid nothing for the meals"
                                 : trip.left < 0            ? "the caravan never left the settlement's map"
                                 : sim.otherMap(trip.settlementTile) == nullptr ? "the settlement's map was not kept"
                                                            : nullptr;
            if (failed != nullptr) {
                std::fprintf(stderr, "check failed: %s\n", failed);
                return 1;
            }
        }
    }

    // The fire (E4, docs/design/fire.md): a grass fire near the colonists; they put it out or it burns out.
    if (options.fire) {
        const colony::Fire& fire = sim.fire();
        int colonistsDead = 0;
        for (const auto [e, c, h] : sim.things().registry().view<const colony::Colonist, const colony::Health>().each()) {
            (void)e;
            (void)c;
            colonistsDead += h.dead ? 1 : 0;
        }
        std::printf("{\"fire\":{\"lit\":%llu,\"peakCells\":%zu,\"left\":%zu,\"beatenOut\":%llu,\"burntOut\":%llu,\"thingsBurntUp\":%llu,"
                    "\"pawnsCaughtFire\":%llu,\"colonistsDead\":%d,\"burntCells\":%zu,\"homeCells\":%zu}}\n",
                    static_cast<unsigned long long>(fireLit), firePeak, fire.count(), static_cast<unsigned long long>(fireBeaten),
                    static_cast<unsigned long long>(fireBurntOut), static_cast<unsigned long long>(fire.burntUp()),
                    static_cast<unsigned long long>(pawnsCaught), colonistsDead, fire.burntCells().size(), fire.homeCount());
        if (options.check) {
            if (fireLit == 0) {
                std::fprintf(stderr, "check failed: no fire was lit (no grass near the colonists?)\n");
                return 1;
            }
            if (options.days >= 0.5 && fire.count() != 0) {
                std::fprintf(stderr, "check failed: %zu cells are still on fire after %.1f days\n", fire.count(), options.days);
                return 1;
            }
            if (colonistsDead != 0) {
                std::fprintf(stderr, "check failed: %d colonists died in the fire\n", colonistsDead);
                return 1;
            }
            if (fireBeaten == 0) {
                std::fprintf(stderr, "check failed: nobody beat a fire out\n");
                return 1;
            }
        }
    }

    // Movement (docs/design/movement.md): walks that were given up and asked for again.
    std::printf("{\"repaths\":%llu,\"hauls\":%llu}\n", static_cast<unsigned long long>(sim.stats().repaths),
                static_cast<unsigned long long>(sim.stats().hauls));

    // A walk held up for good is rare (it was a rock corner once); many mean the movement is broken. A doctor chasing
    // a wounded colonist who is still fighting asks again (H1/H2), so a raid scenario gets a little more room.
    const uint64_t repathRoom = 5 + sim.stats().hauls / 100 + (options.raid >= 0.0 || !options.narrator.empty() ? 100 : 0);
    if (options.check && sim.stats().repaths > repathRoom) {
        std::fprintf(stderr, "check failed: %llu repaths for %llu hauls\n",
                     static_cast<unsigned long long>(sim.stats().repaths), static_cast<unsigned long long>(sim.stats().hauls));
        return 1;
    }
    // (Jobs a raid interrupts count as failed ones, so a narrator run doesn't count them.)
    if (options.check && ((options.narrator.empty() && sim.stats().failedJobs > 0) || paths.failedSearches > 0)) {
        std::fprintf(stderr, "check failed: %llu failed jobs, %llu failed path searches\n",
                     static_cast<unsigned long long>(sim.stats().failedJobs),
                     static_cast<unsigned long long>(paths.failedSearches));
        return 1;
    }

    if (!options.save.empty() || !options.saveJson.empty()) {
        std::string error;
        if (!options.save.empty()) {
            const auto before = Clock::now();
            const std::vector<uint8_t> bytes = colony::saveSim(sim);
            const auto saved = Clock::now();
            if (!colony::writeSaveFile(options.save, bytes, error)) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            std::printf("{\"saveBytes\":%zu,\"saveMs\":%.2f}\n", bytes.size(), ms(before, saved));
        }
        if (!options.saveJson.empty()) {
            std::ofstream file(options.saveJson, std::ios::binary | std::ios::trunc);
            const std::string json = colony::saveToJson(sim);
            file.write(json.data(), static_cast<std::streamsize>(json.size()));
            if (!file) {
                std::fprintf(stderr, "could not write %s\n", options.saveJson.c_str());
                return 1;
            }
        }
    }

    if (!options.regionsPng.empty()) {
        const size_t regionCount = sim.regions().regionCount();  // built with the sim, so in mapGenMs
        const size_t groups = sim.regions().groupCount();
        int biggest = 0;
        for (uint32_t g = 0; g < groups; ++g) {
            biggest = std::max(biggest, sim.regions().groupCellCount(g));
        }
        std::printf("{\"regions\":%zu,\"groups\":%zu,\"biggestGroupCells\":%d}\n", regionCount, groups, biggest);
        if (!writeRegionsPng(sim, options.regionsPng)) {
            std::fprintf(stderr, "could not write %s\n", options.regionsPng.c_str());
            return 1;
        }
    }
    if (!options.sightPng.empty() && !writeSightPng(sim, options.sightPng, options.seed)) {
        std::fprintf(stderr, "could not write %s\n", options.sightPng.c_str());
        return 1;
    }
    if (!options.lightPng.empty() && !writeLightPng(sim, options.lightPng, options.lightHour)) {
        std::fprintf(stderr, "could not write %s\n", options.lightPng.c_str());
        return 1;
    }
    for (const std::string& hole : options.dig) {
        auto& map = const_cast<colony::Map&>(sim.map());  // a picture's sake: nothing runs after this
        int hx = 0, hy = 0, hw = 0, hh = 0;
        if (std::sscanf(hole.c_str(), "%d,%d,%d,%d", &hx, &hy, &hw, &hh) != 4) {
            std::fprintf(stderr, "--dig wants X,Y,W,H\n");
            return 2;
        }
        for (int y = hy; y < hy + hh; ++y) {
            for (int x = hx; x < hx + hw; ++x) {
                if (map.onGround({x, y}) && map.terrain(colony::CellPos{x, y}) == colony::Terrain::Rock) {
                    map.setTerrain(colony::CellPos{x, y}, colony::Terrain::RoughStone);
                }
            }
        }
    }
    for (const colony::CellPos& at : options.lairBlasts) {
        colony::Explosion blast;
        blast.x = static_cast<float>(at.x) + 0.5f;
        blast.y = static_cast<float>(at.y) + 0.5f;
        blast.level = at.level;
        blast.radius = 2.9f;
        blast.damage = 60.0f;
        blast.damageType = sim.defs().idOf("DamageTypes", "Bomb");
        sim.combat().explode(blast);
    }
    if (!options.lairJson.empty() && !writeLairJson(sim, options.lairJson)) {
        std::fprintf(stderr, "no insect lair on this map, or could not write %s\n", options.lairJson.c_str());
        return 2;
    }
    if (!options.dressJson.empty() && !writeDressJson(sim, options.dressJson, options.region)) {
        std::fprintf(stderr, "invalid region or could not write %s\n", options.dressJson.c_str());
        return 1;
    }
    if (!options.png.empty() && !writeMapPng(sim, options.png)) {
        std::fprintf(stderr, "could not write %s\n", options.png.c_str());
        return 1;
    }
    if (!check.matched()) {
        std::fprintf(stderr, "replay mismatch: the state first differed at game second %lld\n",
                     static_cast<long long>(check.firstMismatch));
        return 3;
    }
    return 0;
}