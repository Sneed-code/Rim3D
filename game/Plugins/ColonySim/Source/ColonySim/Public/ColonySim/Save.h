#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Sim.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// Saving and loading the whole game state. See docs/design/saves.md.
//
// A save is a versioned binary file: the settings, the clock and random stream, every thing with
// all its components, the applied command log, commands still queued, and the state-hash
// checkpoints. Things name their defs by `defName`, never by id, so adding defs doesn't break a
// save. What can be rebuilt is left out: the map's ground (generated again from the seed and
// checked against a hash in the file) and regions.
//
// Loading a save and running on gives the same state hash, step for step, as never saving.

// Writes the sim as it is now. Commands submitted but not yet applied are included and apply at
// the next step after loading.
COLONY_API std::vector<uint8_t> saveSim(const Sim& sim);

struct SaveLoadResult {
    std::unique_ptr<Sim> sim;  // null if the load failed
    std::string error;         // one line saying why, empty on success
    // Things worth knowing that didn't stop the load: other sim version, other data files.
    std::vector<std::string> warnings;
};

// Makes a sim from a save, using `defs` (the data files of this run) for the defs it names.
// Fails, with a message, on a damaged or truncated file, a format this build can't read, a
// def that no longer exists, or a map generator that now gives a different map.
// The loaded sim's events are empty: Unreal rebuilds its view from a snapshot.
// `place`: the land a joined tile's map was cut out of (docs/design/joined-world.md); the colony's sim gives it for its other maps.
struct LandPlace {
    const OuterLand* land = nullptr;
    int x = 0;
    int y = 0;
    float z = 0.0f;
};
COLONY_API SaveLoadResult loadSim(const std::vector<uint8_t>& bytes, std::shared_ptr<const DefDatabase> defs, const LandPlace& place = {});

// A readable JSON dump for debugging: the same content as the binary save, with names. Not a
// save format; nothing reads it back.
COLONY_API std::string saveToJson(const Sim& sim);
// The same dump of a save file's bytes, with no defs needed. Returns false with `error` set if
// the bytes aren't a readable save.
COLONY_API bool saveFileToJson(const std::vector<uint8_t>& bytes, std::string& json, std::string& error);

// Moves things that are off their map (a caravan's pawns and goods) from one sim to another with all
// their parts, as a save keeps them, and the items they wear, hold and carry (W5, docs/design/other-maps.md).
// `into` gives, per root, an empty entity of `to` to fill (an `AwayPawn` placeholder, whose ties to
// pawns of `to` come back) or kNoEntity for a new one. A name of anything that doesn't move becomes
// kNoEntity (memories of it are dropped). `made` gets the roots' entities in `to`. With `keepPawns`, a
// pawn root stays in `from` as an entity with only an `AwayPawn` part (its ties as it left) instead of
// being destroyed. False, with nothing moved, for a thing on its map or not there.
COLONY_API bool moveOffMapThings(Sim& from, const std::vector<Entity>& roots, Sim& to, const std::vector<Entity>& into,
                                 bool keepPawns, std::vector<Entity>& made, std::string& error);

COLONY_API bool readSaveFile(const std::string& path, std::vector<uint8_t>& out, std::string& error);
COLONY_API bool writeSaveFile(const std::string& path, const std::vector<uint8_t>& bytes, std::string& error);

}  // namespace colony
