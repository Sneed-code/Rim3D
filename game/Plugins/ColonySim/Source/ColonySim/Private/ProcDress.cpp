#include "ColonySim/ProcDress.h"

#include "ColonySim/Floors.h"
#include "ColonySim/ForestGen.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/TerrainDress.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace colony {

const char* dressDrawName(uint8_t draw) {
    static constexpr std::array<const char*, 15> kNames = {"", "ButtressRoot", "MangroveRoot", "FallenLog", "TreeStump", "DeadfallBranch", "LianaVine", "Epiphyte",
        "BracketFungi", "TrunkMoss", "LeafLitterDecal", "UnderstoryAccent", "", "BambooDebris", "CoastalDrift"};  // forest::PropGroup's order; 12 is rock
    static_assert(kNames.size() == forest::kPropGroupCount + 1);
    return draw < kNames.size() ? kNames[draw] : "";
}

PlantPick dressPick(const PlantLibrary& library, const PlantSites& sites, const ProcPiece& piece, uint64_t seed) {
    if (piece.draw == 0 || library.empty() || sites.empty()) {
        return {};
    }
    const int draw = library.drawIndex(dressDrawName(piece.draw));
    if (draw < 0) {
        return {};
    }
    const PlantSite site = sites.at(piece.x, piece.y, 1.0f);
    // Two pieces of one tree stand close together: its height keeps them apart.
    const uint64_t own = seed ^ splitMix64(static_cast<uint64_t>(static_cast<int64_t>(piece.z * 8.0f)) * 131ULL + piece.tint);
    for (uint64_t t = 0; t < 8; ++t) {
        const PlantAge age = ((own >> 7) + t) % 3 == 0 ? PlantAge::Old : PlantAge::Grown;
        const PlantPick pick = library.pick(draw, site, piece.x, piece.y, age, own + t * 977ULL);
        if (!pick.valid()) {
            return {};
        }
        if (library.species()[static_cast<size_t>(pick.species)].attach == piece.attach) {
            return pick;
        }
    }
    return {};
}

void ProcDress::start(int width, int height) {
    width_ = width;
    height_ = height;
    nx_ = (width + kChunk - 1) / kChunk;
    ny_ = (height + kChunk - 1) / kChunk;
    next_ = 0;
    chunks_.assign(static_cast<size_t>(nx_) * static_cast<size_t>(ny_), Chunk{});
    names_.clear();
    paths_.clear();
    dug_ = {};
    dugHas_.clear();
    dugKinds_.clear();
}

uint16_t ProcDress::kind(const std::string& name, const std::string& meshPath) {
    const auto it = std::find(names_.begin(), names_.end(), name);
    if (it != names_.end()) {
        return static_cast<uint16_t>(it - names_.begin());
    }
    names_.push_back(name);
    paths_.push_back(meshPath);
    return static_cast<uint16_t>(names_.size() - 1);
}

void ProcDress::add(const ProcPiece& piece) {
    const int x = static_cast<int>(std::floor(piece.x));
    const int y = static_cast<int>(std::floor(piece.y));
    if (x < 0 || y < 0 || x >= width_ || y >= height_) {
        return;
    }
    Chunk& chunk = chunks_[slot(x / kChunk, y / kChunk)];
    chunk.all.insert(chunk.all.begin() + static_cast<std::ptrdiff_t>(chunk.made), piece);
    ++chunk.made;
}

void ProcDress::setDugRock(const DugRockRules& rules, std::vector<uint8_t> has, uint64_t seed, const TerrainDress* terrain) {
    dug_ = rules;
    dugHas_ = std::move(has);
    dugSeed_ = seed;
    terrain_ = terrain;
    dugKinds_.clear();
    for (const auto* list : {&dug_.ceilings, &dug_.floors, &dug_.feet, &dug_.pebbles}) {
        for (const auto& [name, mesh] : *list) {
            dugKinds_.push_back(kind(name, mesh));
        }
    }
}

bool ProcDress::dig(size_t slot, const Map& map) {
    if (!dug_.on()) {
        return false;
    }
    Chunk& chunk = chunks_[slot];
    if (chunk.dugAt == map.terrainRevision()) {
        return false;
    }
    const int x0 = static_cast<int>(slot) % nx_ * kChunk, y0 = static_cast<int>(slot) / nx_ * kChunk;
    // Did anything change on it or close by since?
    constexpr int kBlock = Map::kUpperChunk;
    const int pitch = (width_ + kBlock - 1) / kBlock;
    const std::vector<uint64_t>& blocks = map.terrainBlocks();
    bool stale = chunk.dugAt == ~uint64_t{0};
    for (int by = std::max(0, y0 - kDugRockReach) / kBlock; by <= std::min(height_ - 1, y0 + kChunk - 1 + kDugRockReach) / kBlock && !stale; ++by) {
        for (int bx = std::max(0, x0 - kDugRockReach) / kBlock; bx <= std::min(width_ - 1, x0 + kChunk - 1 + kDugRockReach) / kBlock && !stale; ++bx) {
            stale = blocks[static_cast<size_t>(by * pitch + bx)] > chunk.dugAt;
        }
    }
    chunk.dugAt = map.terrainRevision();
    if (!stale) {
        return false;
    }
    std::vector<ProcPiece> laid;
    dugRock(map, terrain_, dug_, dugHas_, dugKinds_, dugSeed_, x0, y0, std::min(width_, x0 + kChunk), std::min(height_, y0 + kChunk), laid);
    const auto old = chunk.all.begin() + static_cast<std::ptrdiff_t>(chunk.made);
    if (std::equal(old, chunk.all.end(), laid.begin(), laid.end())) {
        return false;
    }
    chunk.all.erase(old, chunk.all.end());
    chunk.all.insert(chunk.all.end(), laid.begin(), laid.end());
    chunk.hidden.resize(chunk.made);
    return true;
}

void ProcDress::refresh(Chunk& chunk, const Map& map, const Plants& plants, const Floors& floors) {
    const bool dug = dig(static_cast<size_t>(&chunk - chunks_.data()), map);
    if (chunk.all.empty() && !dug) {
        return;
    }
    const bool first = chunk.version == 0;
    chunk.hidden.resize(chunk.all.size(), 0);
    bool changed = first || dug;
    for (size_t i = 0; i < chunk.all.size(); ++i) {
        const ProcPiece& p = chunk.all[i];
        const CellPos own{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
        bool hide = false;
        switch (p.hold) {
            case ProcPiece::Hold::Ground: hide = map.buildingAt(own) != kNoEntity || floors.at(own).valid(); break;
            case ProcPiece::Hold::Tree: hide = !plants.isTree(map.cellAt(p.holder)); break;
            case ProcPiece::Hold::Building: hide = map.buildingAt(map.cellAt(p.holder)) == kNoEntity; break;
            case ProcPiece::Hold::Fixed: hide = map.buildingAt(own) != kNoEntity; break;
            case ProcPiece::Hold::Column: hide = map.buildingAt(own) != kNoEntity || !map.hasStandingSolid(own); break;
            case ProcPiece::Hold::Cave:
                hide = map.buildingAt(own) != kNoEntity || floors.at(own).valid() || map.roof(own) == Roof::None || map.scar(own) >= Map::kScarLoose;
                break;
            case ProcPiece::Hold::Rock: hide = map.terrain(map.cellAt(p.holder)) != Terrain::Rock; break;
            case ProcPiece::Hold::Ceiling: hide = map.roof(own) != Roof::Thick || map.scar(own) >= Map::kScarLoose; break;
            case ProcPiece::Hold::DugFloor: {
                hide = map.buildingAt(own) != kNoEntity || map.scar(own) >= Map::kScarLoose;
                const int reach = static_cast<int>(std::ceil(0.45f * dug_.floorM * p.sx - 0.5f));
                for (int v = -reach; v <= reach && !hide; ++v) {
                    for (int u = -reach; u <= reach && !hide; ++u) {
                        const CellPos c{own.x + u, own.y + v, 0};
                        hide = map.inBounds(c) && floors.at(c).valid();
                    }
                }
                break;
            }
        }
        if ((chunk.hidden[i] != 0) != hide) {
            chunk.hidden[i] = hide ? 1 : 0;
            changed = true;
        }
    }
    if (!changed) {
        return;
    }
    chunk.shown.clear();
    for (size_t i = 0; i < chunk.all.size(); ++i) {
        if (chunk.hidden[i] == 0) {
            chunk.shown.push_back(chunk.all[i]);
        }
    }
    ++chunk.version;
}

void ProcDress::refreshAll(const Map& map, const Plants& plants, const Floors& floors) {
    for (Chunk& chunk : chunks_) {
        chunk.dugAt = ~uint64_t{0};  // the rock of a loaded map came without a new revision
    }
    refreshSome(map, plants, floors, static_cast<int>(chunks_.size()));
}

void ProcDress::refreshSome(const Map& map, const Plants& plants, const Floors& floors, int chunks) {
    const int n = std::min(chunks, static_cast<int>(chunks_.size()));
    for (int i = 0; i < n; ++i) {
        refresh(chunks_[next_], map, plants, floors);
        next_ = (next_ + 1) % chunks_.size();
    }
}

size_t ProcDress::pieceCount() const {
    size_t n = 0;
    for (const Chunk& c : chunks_) {
        n += c.all.size();
    }
    return n;
}

size_t ProcDress::shownCount() const {
    size_t n = 0;
    for (const Chunk& c : chunks_) {
        n += c.shown.size();
    }
    return n;
}

}  // namespace colony
