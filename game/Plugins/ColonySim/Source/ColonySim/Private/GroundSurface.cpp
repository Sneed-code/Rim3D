#include "ColonySim/GroundSurface.h"

#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

// A hash of a lattice point to 0..1, for the bumps of flat ground (not the sim's Rng: nothing here is game state).
float groundSurfaceLattice(int x, int y, uint64_t seed) {
    uint64_t h = seed ^ (static_cast<uint64_t>(static_cast<uint32_t>(x)) * 0x9E3779B97F4A7C15ULL) ^
                 (static_cast<uint64_t>(static_cast<uint32_t>(y)) * 0xC2B2AE3D27D4EB4FULL);
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDULL;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ULL;
    h ^= h >> 33;
    return static_cast<float>(h >> 40) / static_cast<float>(1ULL << 24);
}

// Smooth value noise, -1 to 1, with lattice points `cell` metres apart.
float groundSurfaceNoise(float x, float y, float cell, uint64_t seed) {
    const float qx = x / cell;
    const float qy = y / cell;
    const float fx0 = std::floor(qx);
    const float fy0 = std::floor(qy);
    const int ix = static_cast<int>(fx0);
    const int iy = static_cast<int>(fy0);
    float fx = qx - fx0;
    float fy = qy - fy0;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float a = groundSurfaceLattice(ix, iy, seed);
    const float b = groundSurfaceLattice(ix + 1, iy, seed);
    const float c = groundSurfaceLattice(ix, iy + 1, seed);
    const float d = groundSurfaceLattice(ix + 1, iy + 1, seed);
    const float v = (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
    return v * 2.0f - 1.0f;
}

uint8_t groundSurfaceByte(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

constexpr float kGroundWetMm = 0.05f;    // less than this counts as dry
constexpr float kGroundWornMin = 0.004f; // less wear than this is grown back

}  // namespace

void GroundSurface::reset(int cellsX, int cellsY, const std::vector<float>& groundM, const std::vector<SurfaceKind>& kinds,
                          const std::vector<uint8_t>& covered, uint64_t seed) {
    width_ = std::max(cellsX, 0);
    height_ = std::max(cellsY, 0);
    const size_t count = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    water_.assign(count, 0.0f);
    hollowMm_.assign(count, 0.0f);
    capacity_.assign(count, 0.0f);
    wear_.assign(count, 0.0f);
    kind_.assign(count, SurfaceKind::None);
    covered_.assign(count, 0);
    rowWet_.assign(static_cast<size_t>(height_), 0);
    rowWorn_.assign(static_cast<size_t>(height_), 0);
    if (groundM.size() < count || kinds.size() < count) {
        return;
    }
    std::copy(kinds.begin(), kinds.begin() + static_cast<std::ptrdiff_t>(count), kind_.begin());
    if (covered.size() >= count) {
        std::copy(covered.begin(), covered.begin() + static_cast<std::ptrdiff_t>(count), covered_.begin());
    }
    // A hollow is how far a cell lies under the average of the 5 x 5 cells around it (the ones that hold water at all),
    // plus the bumps of flat ground.
    constexpr int kReach = 2;
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const int i = index(x, y);
            if (kind_[static_cast<size_t>(i)] == SurfaceKind::None) {
                continue;
            }
            float sum = 0.0f;
            int n = 0;
            for (int dy = -kReach; dy <= kReach; ++dy) {
                for (int dx = -kReach; dx <= kReach; ++dx) {
                    const int nx = x + dx;
                    const int ny = y + dy;
                    if (!inside(nx, ny) || kind_[static_cast<size_t>(index(nx, ny))] == SurfaceKind::None) {
                        continue;
                    }
                    sum += groundM[static_cast<size_t>(index(nx, ny))];
                    ++n;
                }
            }
            const float hollow = n > 0 ? sum / static_cast<float>(n) - groundM[static_cast<size_t>(i)] : 0.0f;
            const float bumps = tuning_.microReliefM * groundSurfaceNoise(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f,
                                                                          std::max(tuning_.microCellM, 0.5f), seed);
            hollowMm_[static_cast<size_t>(i)] = std::clamp(hollow + bumps, 0.0f, tuning_.maxHollowM) * 1000.0f;
            updateCapacity(i);
        }
    }
}

SurfaceKind GroundSurface::kindOf(const Map& map, const Floors* floors, int x, int y) {
    const CellPos cell{x, y, 0};
    if (map.passage(cell) == Passage::Blocked) {
        return SurfaceKind::None;
    }
    if (floors != nullptr && floors->at(cell).valid()) {
        return map.terrain(cell) == Terrain::Rock ? SurfaceKind::None : SurfaceKind::Hard;
    }
    switch (map.terrain(cell)) {
        case Terrain::Soil: return SurfaceKind::Soil;
        case Terrain::Sand: return SurfaceKind::Sand;
        case Terrain::Mud: return SurfaceKind::Mud;
        case Terrain::Marsh: return SurfaceKind::Marsh;
        case Terrain::RoughStone: return SurfaceKind::Hard;
        case Terrain::Water:
        case Terrain::ShallowWater:
        case Terrain::Rock:
        case Terrain::Air:
        case Terrain::UpperFloor: return SurfaceKind::None;
    }
    return SurfaceKind::None;
}

void GroundSurface::resetFrom(const Map& map, const Floors* floors, uint64_t seed) {
    const int w = map.width();
    const int h = map.height();
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<float> ground(count);
    std::vector<SurfaceKind> kinds(count);
    std::vector<uint8_t> covered(count);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            ground[i] = map.groundHeight(x, y);
            kinds[i] = kindOf(map, floors, x, y);
            covered[i] = map.roof(CellPos{x, y, 0}) != Roof::None ? 1 : 0;
        }
    }
    reset(w, h, ground, kinds, covered, seed);
}

void GroundSurface::updateCapacity(int i) {
    const size_t s = static_cast<size_t>(i);
    capacity_[s] = kind_[s] == SurfaceKind::None ? 0.0f : hollowMm_[s] + wear_[s] * tuning_.rutDepthM * 1000.0f;
    water_[s] = std::min(water_[s], capacity_[s]);
}

void GroundSurface::setKind(int x, int y, SurfaceKind kind) {
    if (!inside(x, y)) {
        return;
    }
    const int i = index(x, y);
    const bool wasWet = water_[static_cast<size_t>(i)] > kGroundWetMm;
    const bool wasWorn = wear_[static_cast<size_t>(i)] > kGroundWornMin;
    kind_[static_cast<size_t>(i)] = kind;
    if (kind == SurfaceKind::None || kind == SurfaceKind::Hard) {
        wear_[static_cast<size_t>(i)] = 0.0f;
    }
    updateCapacity(i);
    rowWet_[static_cast<size_t>(y)] += (water_[static_cast<size_t>(i)] > kGroundWetMm ? 1 : 0) - (wasWet ? 1 : 0);
    rowWorn_[static_cast<size_t>(y)] += (wear_[static_cast<size_t>(i)] > kGroundWornMin ? 1 : 0) - (wasWorn ? 1 : 0);
}

void GroundSurface::setCovered(int x, int y, bool covered) {
    if (inside(x, y)) {
        covered_[static_cast<size_t>(index(x, y))] = covered ? 1 : 0;
    }
}

void GroundSurface::stepRows(int rowBegin, int rowEnd, float seconds, float rainRate, float temperatureC) {
    rowBegin = std::max(rowBegin, 0);
    rowEnd = std::min(rowEnd, height_);
    if (seconds <= 0.0f || rowBegin >= rowEnd) {
        return;
    }
    const float hours = seconds / 3600.0f;
    const float rainMm = std::max(rainRate, 0.0f) * tuning_.rainMmPerHour * hours;
    const float evaporateMm = tuning_.evaporateMmPerHour * std::clamp(temperatureC / 25.0f, 0.0f, 2.0f) * hours;
    const float regrow = tuning_.regrowDays > 0.0f ? seconds / (tuning_.regrowDays * 86400.0f) : 0.0f;
    const float maxHollowMm = std::max(tuning_.maxHollowM * 1000.0f, 1.0f);
    for (int y = rowBegin; y < rowEnd; ++y) {
        int wet = 0;
        int worn = 0;
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(index(x, y));
            const SurfaceKind k = kind_[i];
            if (k == SurfaceKind::None) {
                continue;
            }
            float& w = wear_[i];
            if (w > 0.0f) {
                const float before = w;
                w = std::max(w - regrow, 0.0f);
                if (w <= kGroundWornMin) {
                    w = 0.0f;
                }
                if (w != before) {
                    updateCapacity(static_cast<int>(i));
                }
                worn += w > 0.0f ? 1 : 0;
            }
            float& water = water_[i];
            const float cap = capacity_[i];
            if (rainMm > 0.0f && covered_[i] == 0 && cap > 0.0f) {
                water += rainMm * (1.0f + tuning_.runoffGain * std::min(cap / maxHollowMm, 1.0f));
            }
            if (water > 0.0f) {
                water -= (tuning_.soakMmPerHour[static_cast<size_t>(k)] * hours + evaporateMm);
                water = std::clamp(water, 0.0f, cap);
                wet += water > kGroundWetMm ? 1 : 0;
            }
        }
        rowWet_[static_cast<size_t>(y)] = wet;
        rowWorn_[static_cast<size_t>(y)] = worn;
    }
}

void GroundSurface::setWear(const std::vector<float>& wear) {
    if (wear.size() != wear_.size()) {
        return;
    }
    for (int y = 0; y < height_; ++y) {
        int worn = 0;
        for (int x = 0; x < width_; ++x) {
            const int i = index(x, y);
            const size_t at = static_cast<size_t>(i);
            const bool soft = kind_[at] != SurfaceKind::None && kind_[at] != SurfaceKind::Hard;
            const float now = soft && wear[at] > kGroundWornMin ? std::min(wear[at], 1.0f) : 0.0f;
            if (now != wear_[at]) {
                wear_[at] = now;
                updateCapacity(i);
            }
            worn += now > 0.0f ? 1 : 0;
        }
        rowWorn_[static_cast<size_t>(y)] = worn;
    }
}

void GroundSurface::footstep(float x, float y, float weight) {
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    if (!inside(cx, cy)) {
        return;
    }
    const int i = index(cx, cy);
    const SurfaceKind k = kind_[static_cast<size_t>(i)];
    if (k == SurfaceKind::None || k == SurfaceKind::Hard) {
        return;
    }
    float& w = wear_[static_cast<size_t>(i)];
    const bool wasWorn = w > kGroundWornMin;
    w = std::min(w + tuning_.stepWear * std::max(weight, 0.0f), 1.0f);
    if (!wasWorn && w > kGroundWornMin) {
        ++rowWorn_[static_cast<size_t>(cy)];
    }
    updateCapacity(i);
}

float GroundSurface::waterMm(int x, int y) const { return inside(x, y) ? water_[static_cast<size_t>(index(x, y))] : 0.0f; }
float GroundSurface::capacityMm(int x, int y) const { return inside(x, y) ? capacity_[static_cast<size_t>(index(x, y))] : 0.0f; }
float GroundSurface::wear(int x, int y) const { return inside(x, y) ? wear_[static_cast<size_t>(index(x, y))] : 0.0f; }
SurfaceKind GroundSurface::kind(int x, int y) const { return inside(x, y) ? kind_[static_cast<size_t>(index(x, y))] : SurfaceKind::None; }

float GroundSurface::puddle(int x, int y) const {
    if (!inside(x, y)) {
        return 0.0f;
    }
    const size_t i = static_cast<size_t>(index(x, y));
    // A hollow full to the brim covers the cell; a shallow one only its lowest part. Deep hollows show more water for
    // the same fill, so the share is weighted by how deep the hollow is against a 2 cm dip.
    if (capacity_[i] <= 0.0f || water_[i] <= kGroundWetMm) {
        return 0.0f;
    }
    const float fill = water_[i] / capacity_[i];
    return std::clamp(fill * std::min(capacity_[i] / 20.0f, 1.0f), 0.0f, 1.0f);
}

int GroundSurface::wetCells() const {
    int n = 0;
    for (const int r : rowWet_) {
        n += r;
    }
    return n;
}

int GroundSurface::wornCells() const {
    int n = 0;
    for (const int r : rowWorn_) {
        n += r;
    }
    return n;
}

void GroundSurface::writeTexels(uint8_t* out, int rowBegin, int rowEnd) const {
    rowBegin = std::max(rowBegin, 0);
    rowEnd = std::min(rowEnd, height_);
    for (int y = rowBegin; y < rowEnd; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(index(x, y));
            const SurfaceKind k = kind_[i];
            const float ownMud = k == SurfaceKind::Mud ? 1.0f : (k == SurfaceKind::Marsh ? 0.7f : 0.0f);
            uint8_t* t = out + (static_cast<size_t>(y - rowBegin) * static_cast<size_t>(width_) + static_cast<size_t>(x)) * 4;
            t[0] = groundSurfaceByte(ownMud);                // B
            t[1] = groundSurfaceByte(wear_[i]);              // G
            t[2] = groundSurfaceByte(puddle(x, y));          // R
            t[3] = groundSurfaceByte(water_[i] / 3.0f);      // A: damp while a few millimetres are left
        }
    }
}

}  // namespace colony
