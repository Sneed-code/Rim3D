# Standalone build of the sim, its tests and the simrun tool, without Unreal.
#   cmake -S game/Plugins/ColonySim -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --parallel
#   ctest --test-dir build --output-on-failure
cmake_minimum_required(VERSION 3.22)
project(ColonySim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Same rules as Unreal: no exceptions, no RTTI. Warnings are errors.
add_library(colonysim_flags INTERFACE)
if(MSVC)
  # /bigobj: Save.cpp has more sections than a default object file holds (Unreal builds with it too).
  target_compile_options(colonysim_flags INTERFACE /W4 /WX /permissive- /GR- /EHs-c- /external:W0 /bigobj)
  target_compile_definitions(colonysim_flags INTERFACE _HAS_EXCEPTIONS=0 _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(colonysim_flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wfloat-conversion -Werror -fno-exceptions -fno-rtti)
endif()

file(GLOB_RECURSE SIM_SOURCES CONFIGURE_DEPENDS Source/ColonySim/Private/*.cpp)
# RiverKit (Public/RiverKit) is a self-contained water library kept in one folder so it can be copied to other games.
file(GLOB RIVERKIT_SOURCES CONFIGURE_DEPENDS Source/ColonySim/Public/RiverKit/*.cpp)
list(APPEND SIM_SOURCES ${RIVERKIT_SOURCES})
list(FILTER SIM_SOURCES EXCLUDE REGEX ".*ColonySimModule\\.cpp$")
add_library(colonysim STATIC ${SIM_SOURCES})
target_include_directories(colonysim PUBLIC Source/ColonySim/Public)
target_link_libraries(colonysim PUBLIC colonysim_flags)
# Vendored libraries are system headers (no warnings). EnTT appears in public sim headers;
# nlohmann/json is used inside Defs.cpp only.
target_include_directories(colonysim SYSTEM PUBLIC ThirdParty)

add_library(colonysim_thirdparty INTERFACE)
target_include_directories(colonysim_thirdparty SYSTEM INTERFACE ThirdParty)

add_executable(simrun Tools/simrun/main.cpp Tools/simrun/ColonyScenario.cpp Tools/simrun/CrowdScenario.cpp Tools/simrun/SoakWatch.cpp Tools/simrun/HouseScenario.cpp Tools/simrun/PowerScenario.cpp Tools/simrun/DifficultyTable.cpp Tools/simrun/RaidSoak.cpp Tools/simrun/FactionRaids.cpp Tools/simrun/RailMaps.cpp Tools/simrun/WorldMap.cpp Tools/simrun/PerfScenario.cpp Tools/simrun/BattleScenario.cpp Tools/simrun/MountedBattle.cpp Tools/simrun/EconomyRun.cpp Tools/simrun/WildlifeScenario.cpp Tools/simrun/JoinedScenario.cpp)
target_link_libraries(simrun PRIVATE colonysim colonysim_thirdparty)
target_compile_definitions(simrun PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data")
add_executable(siteplan Tools/siteplan/main.cpp)
target_link_libraries(siteplan PRIVATE colonysim)
target_compile_definitions(siteplan PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data")

# Plans a faction's town and what it is dressed with, as JSON (docs/design/faction-towns.md).
add_executable(townplan Tools/townplan/main.cpp)
target_link_libraries(townplan PRIVATE colonysim)
target_compile_definitions(townplan PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data")

# The living soundscape's check and mixer (docs/design/soundscape.md).
add_executable(soundscape Tools/soundscape/main.cpp)
target_link_libraries(soundscape PRIVATE colonysim)
target_compile_definitions(soundscape PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data")

# Runs the city district rules on a layout tile and writes the placement as JSON (tools/citygen/district/README.md).
add_executable(district Tools/district/main.cpp)
target_link_libraries(district PRIVATE colonysim colonysim_thirdparty)

# Plays melee moves through the sim and writes every step, for the films and the measuring (docs/design/melee-film.md).
add_executable(duel Tools/duel/main.cpp)
target_link_libraries(duel PRIVATE colonysim colonysim_thirdparty)
target_compile_definitions(duel PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data")

# The cloth rule: checks every hang, makes the films and the poses for pictures (docs/design/cloth.md).
find_package(Threads REQUIRED)
add_executable(cloth Tools/cloth/main.cpp Tools/cloth/worn.cpp)
target_link_libraries(cloth PRIVATE colonysim colonysim_thirdparty Threads::Threads)
target_compile_definitions(cloth PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data")

# Draws a great temple from a seed: as JSON for the pictures (tools/temple), or thousands of them to see that every one can be finished.
add_executable(templeplan Tools/templeplan/main.cpp)
target_link_libraries(templeplan PRIVATE colonysim)

enable_testing()
add_test(NAME soundscape_report COMMAND soundscape --seed 42 --size 256 --stats)
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS Tests/*.cpp)
add_executable(colonysim_tests ${TEST_SOURCES})
target_link_libraries(colonysim_tests PRIVATE colonysim colonysim_thirdparty)
target_compile_definitions(colonysim_tests PRIVATE COLONY_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../data"
                           COLONY_TEST_SAVES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests/saves")
add_test(NAME unit COMMAND colonysim_tests)
add_test(NAME townplan_sound COMMAND townplan all 1 --count 60)
add_test(NAME siteplan_sound COMMAND siteplan all 1000 --count 1000)
add_test(NAME templeplan_sound COMMAND templeplan 1 --count 1500)
add_test(NAME simrun_smoke COMMAND simrun --seed 1 --size 64 --days 1 --png ${CMAKE_BINARY_DIR}/smoke.png)
add_test(NAME simrun_regions COMMAND simrun --seed 1 --size 128 --days 0 --regions ${CMAKE_BINARY_DIR}/regions.png)
add_test(NAME simrun_plants COMMAND simrun --seed 42 --size 256 --days 3 --check --png ${CMAKE_BINARY_DIR}/plants.png)
# Light and darkness (E3): a roofed room, lamps and a campfire at night; the picture is the check.
add_test(NAME simrun_light COMMAND simrun --seed 42 --size 128 --days 0 --light ${CMAKE_BINARY_DIR}/light.png --hour 22)
add_test(NAME simrun_sight COMMAND simrun --seed 1 --size 128 --days 0 --sight ${CMAKE_BINARY_DIR}/sight.png)
# Mining, chopping and harvesting (C3): the Crashlanded colonists work the marked rock and plants for two days.
add_test(NAME simrun_gather COMMAND simrun --seed 42 --size 256 --days 2 --start Crashlanded --gather 60 --check
         --png ${CMAKE_BINARY_DIR}/gather.png)
# Food, rest and schedules (C6): the Crashlanded colonists live three days on their starting food, nobody dies.
add_test(NAME simrun_needs COMMAND simrun --seed 42 --size 128 --days 3 --start Crashlanded --check)
# Raids (F6): pirates walk in, the alarm sounds, the armed colonists fight, and the raid ends
# (beaten, routed or gone) within 0.4 of a day (a routed raider with a ruined leg limps off slowly since body zones:
# people are downed only below a quarter of a leg, docs/design/body-health.md).
add_test(NAME simrun_raid COMMAND simrun --seed 2 --size 256 --days 0.4 --start Crashlanded --raid 300 --armed --check)
# Medics, firefighters and rescue under fire (F10): the same raid with a Medic and a Firefighter; it still ends.
# (0.6 days: a colony that loses waits until the raiders give up.)
add_test(NAME simrun_medics COMMAND simrun --seed 5 --size 256 --days 0.6 --start Crashlanded --raid 300 --armed --medics --check)
# Orrin's first big threat, a raid, comes between day 11 and 15.6 of a new colony (T1, docs/design/narrator.md).
# Save round trips in a busy game (docs/design/saves.md): every 3 game hours simrun saves, loads a copy, checks the
# hash and the file, and runs both 600 steps on; the copy must never go its own way.
add_test(NAME simrun_roundtrip COMMAND simrun --seed 4 --size 256 --days 2.2 --start Crashlanded --animals --armed
         --narrator Maren --difficulty Rough --roundtrip 10800)
add_test(NAME simrun_roundtrip_rain COMMAND simrun --seed 1 --size 256 --days 1.8 --start Crashlanded --animals --armed
         --narrator Orrin --difficulty Rough --roundtrip 10800)
add_test(NAME simrun_narrator COMMAND simrun --seed 42 --size 128 --days 15.7 --start Crashlanded --narrator Orrin --armed --check)
# Raid soak (F7, docs/design/raid-soak.md): firefights and raids over a few seeds. The nightly workflow runs many more.
add_test(NAME simrun_raid_soak COMMAND simrun --seed 1 --raid-soak 3)
# Pirates raid four kinds of base, with their plans and without (docs/design/factions.md): fails when a raid is stuck.
add_test(NAME simrun_faction_raids COMMAND simrun --seed 1 --faction-raids 1 --raid-faction Pirate --faction-points 900)

# Big battles (docs/design/big-battles.md): 100 a side, one of them an army under one squad order. The budget is far over what
# it costs (about 3 ms on the cloud box) and only catches a step that has become several times dearer.
add_test(NAME simrun_big_battle COMMAND simrun --battle 100 --commanded --steps 600 --budget 25)

# One connected world: a colonist walks into the next tile and home again (docs/design/joined-world.md).
add_test(NAME simrun_joined COMMAND simrun --joined-walk --size 500 --budget 33)
# The towns' trade alone over four years on three worlds (docs/design/economy.md): fails when a town starves or runs dry, when
# goods pile up without end, or when somebody can live off trading in circles.
add_test(NAME simrun_economy COMMAND simrun --seed 1 --economy 240)

# The world map (docs/design/world-map.md): a planet of tiles with biomes, rivers, roads and settlements; the picture is the check.
add_test(NAME simrun_world COMMAND simrun --seed 42 --world ${CMAKE_BINARY_DIR}/world.png --check)
add_test(NAME simrun_rail COMMAND simrun --seed 42 --rail ${CMAKE_BINARY_DIR} --check)
add_test(NAME simrun_world_seed7 COMMAND simrun --seed 7 --world ${CMAKE_BINARY_DIR}/world7.png --world-size 180x90 --check)
# The game on a world (W2): the Crashlanded colonists land on the seed's suggested temperate forest tile and live a day.
add_test(NAME simrun_on_world COMMAND simrun --seed 42 --size 128 --days 1 --on-world --start Crashlanded --check)

# Caravans (W4, docs/design/caravans.md): two colonists take survival meals to the nearest settlement
# 4 or more tiles away and come home, nobody lost.
add_test(NAME simrun_caravan COMMAND simrun --seed 42 --size 128 --days 3 --on-world --start Crashlanded --caravan --check)
# Other maps (W5, docs/design/other-maps.md): the same caravan walks onto the settlement's map, stays half a day and
# comes home from there; the map is kept.
add_test(NAME simrun_visit COMMAND simrun --seed 42 --size 128 --days 5 --on-world --start Crashlanded --caravan --visit --check)

# Temperature (E2, docs/design/temperature.md): the Crashlanded colonists live two days in 4 degrees weather
# (just above the safe range their T-shirts and pants give them) and nobody falls ill or dies. Seed 43: on seed 42
# the colonists include a nudist, who dies of the cold in his skin, as he should.
add_test(NAME simrun_temperature COMMAND simrun --seed 43 --size 128 --days 2 --start Crashlanded --outdoor 4 --check)

# The colony scenario (C10, docs/design/colony-scenario.md): six colonists build a room, mine, chop, pick berries and
# cook for five days; fails if anyone dies or starves, stands stuck for a game hour, or a mark is left undone.
# A second seed, because the first run on seed 7 found a bug seed 3 did not. (Seeds 42 and 5 hit a rare job failure,
# see BACKLOG.)
add_test(NAME colony_scenario COMMAND simrun --scenario colony --seed 3 --size 512)
add_test(NAME colony_scenario_seed7 COMMAND simrun --scenario colony --seed 7 --size 512)

# The two-storey house (M4, docs/design/house-scenario.md): six colonists build a house with stairs and an upper floor,
# sleep upstairs and haul up and down for three days.
add_test(NAME house_scenario COMMAND simrun --scenario house --seed 42 --size 512)
add_test(NAME house_scenario_seed7 COMMAND simrun --scenario house --seed 7 --size 512)

# The power check (E5, docs/design/power.md): solar, batteries, lamps and a switch for three days.
add_test(NAME power_check COMMAND simrun --power)

# Replays: play the scripted scenario and record it, then play the recording and check every
# state hash matches. CI compares the recordings from Linux and Windows (docs/design/bridge.md).
set(REPLAY_TEST_DATA ${CMAKE_CURRENT_SOURCE_DIR}/Tests/data)
set(REPLAY_RECORDED ${CMAKE_BINARY_DIR}/haul-and-build.recorded.json)
add_test(NAME replay_record COMMAND simrun --data ${REPLAY_TEST_DATA}
         --replay ${CMAKE_CURRENT_SOURCE_DIR}/Tests/replays/haul-and-build.json --record ${REPLAY_RECORDED})
add_test(NAME replay_check COMMAND simrun --data ${REPLAY_TEST_DATA} --replay ${REPLAY_RECORDED})
set_tests_properties(replay_record PROPERTIES FIXTURES_SETUP replay_recording)
set_tests_properties(replay_check PROPERTIES FIXTURES_REQUIRED replay_recording)

# The same for building (C4), on the game's real data: blueprints, deliveries, frames, a deconstruct.
set(BUILD_REPLAY_RECORDED ${CMAKE_BINARY_DIR}/colony-build.recorded.json)
add_test(NAME replay_build_record COMMAND simrun
         --replay ${CMAKE_CURRENT_SOURCE_DIR}/Tests/replays/colony-build.json --record ${BUILD_REPLAY_RECORDED})
add_test(NAME replay_build_check COMMAND simrun --replay ${BUILD_REPLAY_RECORDED})
set_tests_properties(replay_build_record PROPERTIES FIXTURES_SETUP build_replay_recording)
set_tests_properties(replay_build_check PROPERTIES FIXTURES_REQUIRED build_replay_recording)

# And for rooms (C5): colonists wall in a room with a door, a bed and a table, walking through the
# door as they go; the room ends up roofed with a bedroom role.
set(ROOMS_REPLAY_RECORDED ${CMAKE_BINARY_DIR}/colony-rooms.recorded.json)
add_test(NAME replay_rooms_record COMMAND simrun
         --replay ${CMAKE_CURRENT_SOURCE_DIR}/Tests/replays/colony-rooms.json --record ${ROOMS_REPLAY_RECORDED})
add_test(NAME replay_rooms_check COMMAND simrun --replay ${ROOMS_REPLAY_RECORDED})
set_tests_properties(replay_rooms_record PROPERTIES FIXTURES_SETUP rooms_replay_recording)
set_tests_properties(replay_rooms_check PROPERTIES FIXTURES_REQUIRED rooms_replay_recording)

# And for bills and cooking (C7): a stove with bills in every mode, cooks fetching berries.
set(COOK_REPLAY_RECORDED ${CMAKE_BINARY_DIR}/colony-cook.recorded.json)
add_test(NAME replay_cook_record COMMAND simrun
         --replay ${CMAKE_CURRENT_SOURCE_DIR}/Tests/replays/colony-cook.json --record ${COOK_REPLAY_RECORDED})
add_test(NAME replay_cook_check COMMAND simrun --replay ${COOK_REPLAY_RECORDED})
set_tests_properties(replay_cook_record PROPERTIES FIXTURES_SETUP cook_replay_recording)
set_tests_properties(replay_cook_check PROPERTIES FIXTURES_REQUIRED cook_replay_recording)

# Saves: run 0.05 days and save, then load that and run 0.05 more and save, and compare with a
# straight run of 0.1 days. The two files must be identical, byte for byte. CI also compares the
# straight run's save from Linux and Windows (docs/design/saves.md).
set(SAVE_RUN_ARGS --data ${REPLAY_TEST_DATA} --seed 7 --size 128 --pawns 8 --items 80)
add_test(NAME save_first_half COMMAND simrun ${SAVE_RUN_ARGS} --days 0.05 --save ${CMAKE_BINARY_DIR}/first-half.save)
add_test(NAME save_second_half COMMAND simrun --data ${REPLAY_TEST_DATA} --load ${CMAKE_BINARY_DIR}/first-half.save
         --days 0.05 --save ${CMAKE_BINARY_DIR}/loaded.save --save-json ${CMAKE_BINARY_DIR}/loaded.save.json)
add_test(NAME save_straight_run COMMAND simrun ${SAVE_RUN_ARGS} --days 0.1 --save ${CMAKE_BINARY_DIR}/straight.save)
add_test(NAME save_compare COMMAND ${CMAKE_COMMAND} -E compare_files ${CMAKE_BINARY_DIR}/loaded.save ${CMAKE_BINARY_DIR}/straight.save)
set_tests_properties(save_first_half PROPERTIES FIXTURES_SETUP save_first_half)
set_tests_properties(save_second_half PROPERTIES FIXTURES_REQUIRED save_first_half FIXTURES_SETUP save_loaded)
set_tests_properties(save_straight_run PROPERTIES FIXTURES_SETUP save_straight)
set_tests_properties(save_compare PROPERTIES FIXTURES_REQUIRED "save_loaded;save_straight")

# Wild animals (N1, docs/design/animal-life.md): herds by biome graze, sleep and walk for two days; fails if
# none were placed, one stands on ground it can't walk, or the wild herd falls under half its density.
# (The 1 km run with about 300 animals, `--size 1024 --days 1 --animals`, is for the nightly job.)
add_test(NAME simrun_animals COMMAND simrun --seed 42 --size 512 --days 2 --animals --check
         --png ${CMAKE_BINARY_DIR}/animals.png)

# A chicken farm (N4, docs/design/breeding.md): tame hens and roosters mate, lay and cost the breeding pass next to nothing.
# (`--farm 500 --days 3` is the nightly one; 100 chickens over a day and a half keep CI quick.)
add_test(NAME simrun_farm COMMAND simrun --seed 42 --size 128 --days 1.6 --farm 100 --check)

# Fire (E4, docs/design/fire.md): a grass fire lit near the Crashlanded colonists is beaten out, nobody dies.
add_test(NAME simrun_fire COMMAND simrun --seed 42 --size 256 --days 1 --start Crashlanded --fire --check)

# Pathfinding load test (S3): 100 pawns hauling on a 1 km map for a day, no failed job or search.
add_test(NAME simrun_paths COMMAND simrun --seed 42 --size 1024 --days 1 --pawns 100 --items 2000 --check
         --data ${CMAKE_CURRENT_SOURCE_DIR}/Tests/data)

# The sim cost check (S9, docs/design/sim-cost.md): 30 colonists and 300 tame animals on a 1 km map. Two game
# minutes' worth here keeps CI quick and only catches a step that has become several times dearer; the nightly
# workflow runs a whole day against the real budget.
add_test(NAME simrun_perf COMMAND simrun --perf --days 0.02 --budget 10)
