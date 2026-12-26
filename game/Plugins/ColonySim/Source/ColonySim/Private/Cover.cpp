#include "ColonySim/Cover.h"

#include "ColonySim/Gas.h"

#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/SkyRocks.h"

#include <algorithm>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kCoverFar = 1.0e30f;

}  // namespace

Cover::Cover(const Map& map) : map_(map) {}

void Cover::markDirty(CellPos c) {
    if (built_ && map_.onGround(c)) {
        dirty_.push_back(c);
    }
}

void Cover::computeCell(int index) {
    const CellPos c = map_.cellAt(index);
    const float ground = map_.groundHeight(c);
    for (int d = 0; d < kDir8Count; ++d) {
        const Dir8Step step = dir8Step(static_cast<Dir8>(d));
        const CellPos n{c.x + step.dx, c.y + step.dy, c.level};
        uint8_t dm = 0;
        if (map_.onGround(n)) {
            const uint8_t obstacle = map_.obstacleDm(n);
            if (obstacle == kObstacleTallDm) {
                dm = kObstacleTallDm;
            } else {
                // Taller than the ground in `c`: a building, or a rise in the ground.
                const float height = map_.groundHeight(n) + static_cast<float>(obstacle) * 0.1f - ground;
                const long tenths = std::lround(height * 10.0f);
                dm = static_cast<uint8_t>(std::clamp(tenths, 0L, static_cast<long>(kObstacleTallDm) - 1));
            }
        }
        coverDm_[static_cast<size_t>(index) * kDir8Count + static_cast<size_t>(d)] = dm;
    }
    ++cellsRecomputed_;
}

void Cover::update() {
    const int cells = map_.width() * map_.height();
    if (!built_) {
        coverDm_.assign(static_cast<size_t>(cells) * kDir8Count, 0);
        for (int i = 0; i < cells; ++i) {
            computeCell(i);
        }
        built_ = true;
        dirty_.clear();
        return;
    }
    if (dirty_.empty()) {
        return;
    }
    // A changed cell changes its own cover and that of the eight cells around it.
    scratch_.clear();
    for (const CellPos& c : dirty_) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                if (map_.onGround(n)) {
                    scratch_.push_back(map_.index(n));
                }
            }
        }
    }
    dirty_.clear();
    std::sort(scratch_.begin(), scratch_.end());
    scratch_.erase(std::unique(scratch_.begin(), scratch_.end()), scratch_.end());
    for (const int i : scratch_) {
        computeCell(i);
    }
}

float Cover::coverHeight(CellPos c, Dir8 d) {
    update();
    if (c.level >= Map::kSkyLevel && map_.inBounds(c)) {
        return static_cast<float>(skyCover(c, static_cast<int>(d))) * 0.1f;
    }
    if (!map_.onGround(c)) {
        return 0.0f;
    }
    return static_cast<float>(coverDm_[static_cast<size_t>(map_.index(c)) * kDir8Count + static_cast<size_t>(d)]) * 0.1f;
}

float Cover::coverFraction(CellPos c, Dir8 d, Stance stance) {
    return std::min(1.0f, coverHeight(c, d) / bodyHeight(stance));
}

const uint8_t* Cover::around(CellPos c) {
    update();
    if (c.level >= Map::kSkyLevel && map_.inBounds(c)) {
        for (int d = 0; d < kDir8Count; ++d) {
            skyAround_[static_cast<size_t>(d)] = skyCover(c, d);
        }
        return skyAround_.data();
    }
    return map_.onGround(c) ? &coverDm_[static_cast<size_t>(map_.index(c)) * kDir8Count] : nullptr;
}

float Cover::coverAgainst(CellPos c, Stance stance, float fromX, float fromY) {
    const float dx = fromX - (static_cast<float>(c.x) + 0.5f);
    const float dy = fromY - (static_cast<float>(c.y) + 0.5f);
    if (dx == 0.0f && dy == 0.0f) {
        return 0.0f;
    }
    return coverFraction(c, dir8Toward(dx, dy), stance);
}

// Does the cell (x, y) block a line whose height above sea level is heightA where it enters the
// cell and heightB where it leaves? The line is straight, so its lowest point in the cell is one
// of the two.
bool Cover::cellBlocks(int x, int y, float heightA, float heightB, int level) const {
    const CellPos c{x, y, level};
    if (!map_.inBounds(c)) {
        return true;
    }
    if (level == Map::kDeepLevel && map_.terrain(c) == Terrain::Air) {
        return !map_.mouthCell(c);  // solid earth
    }
    const uint8_t obstacle = map_.obstacleDm(c);
    if (obstacle == kObstacleTallDm) {
        return true;
    }
    const float top = map_.groundHeight(c) + static_cast<float>(obstacle) * 0.1f;
    return std::min(heightA, heightB) < top;
}

uint8_t Cover::skyCover(CellPos c, int dir) const {
    const Dir8Step step = dir8Step(static_cast<Dir8>(dir));
    const CellPos n{c.x + step.dx, c.y + step.dy, c.level};
    if (!map_.inBounds(n) || map_.terrain(n) == Terrain::Air) {
        return 0;
    }
    const uint8_t obstacle = map_.obstacleDm(n);
    if (obstacle == kObstacleTallDm) {
        return kObstacleTallDm;
    }
    const float height = map_.groundHeight(n) + static_cast<float>(obstacle) * 0.1f - map_.groundHeight(c);
    return static_cast<uint8_t>(std::clamp(std::lround(height * 10.0f), 0L, static_cast<long>(kObstacleTallDm) - 1));
}

bool Cover::skySight(const Viewpoint& from, const Viewpoint& to) const {
    const float z0 = map_.heightAt(from.x, from.y, from.level) + eyeHeight(from.stance);
    const float z1 = map_.heightAt(to.x, to.y, to.level) + eyeHeight(to.stance);
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = z1 - z0;
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (length < 0.01f) {
        return true;
    }
    const int steps = static_cast<int>(length / 0.7f) + 1;
    for (int i = 1; i < steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const float z = z0 + dz * t;
        const CellPos up{static_cast<int>(std::floor(from.x + dx * t)), static_cast<int>(std::floor(from.y + dy * t)), Map::kSkyLevel};
        const CellPos down{up.x, up.y, 0};
        if (!map_.inBounds(up)) {
            return false;
        }
        // Lumps of ore and whatever stands on the tops, then rock, walls and rises on the ground.
        if (const uint8_t obstacle = map_.obstacleDm(up); obstacle > 0 && map_.terrain(up) != Terrain::Air) {
            const float foot = map_.groundHeight(up);
            if (z > foot - 0.5f && z < foot + (obstacle == kObstacleTallDm ? 2.4f : static_cast<float>(obstacle) * 0.1f)) {
                return false;
            }
        }
        const uint8_t obstacle = map_.obstacleDm(down);
        const float top = map_.groundHeight(down) + (map_.terrain(down) == Terrain::Rock ? map_.rockHeight(down) : obstacle == kObstacleTallDm ? Map::kLevelHeightM : static_cast<float>(obstacle) * 0.1f);
        if (z < top) {
            return false;
        }
    }
    const float trim = std::min(0.4f, 0.5f / length);
    return !map_.skyRocks().hit(from.x + dx * trim, from.y + dy * trim, z0 + dz * trim, to.x - dx * trim, to.y - dy * trim, z1 - dz * trim);
}

float Cover::darkAlong(const Viewpoint& from, const Viewpoint& to) const {
    float total = 0.0f;
    for (const DarkBall& d : darks_) {
        if ((d.side != 0 && d.side == from.side) || (from.level != d.level && to.level != d.level)) {
            continue;
        }
        const float dx = to.x - from.x;
        const float dy = to.y - from.y;
        const float z0 = map_.heightAt(from.x, from.y, Map::footLevel(from.level)) + from.lift + eyeHeight(from.stance);
        const float z1 = map_.heightAt(to.x, to.y, Map::footLevel(to.level)) + to.lift + eyeHeight(to.stance);
        const float dz = z1 - z0;
        const float a = dx * dx + dy * dy + dz * dz;
        if (a < 1.0e-4f) {
            continue;
        }
        // The stretch of the line inside the ball, then what of it lies in cells the dark got to.
        const float ox = from.x - d.x;
        const float oy = from.y - d.y;
        const float oz = z0 - d.z;
        const float b = ox * dx + oy * dy + oz * dz;
        const float c = ox * ox + oy * oy + oz * oz - d.radius * d.radius;
        const float root = b * b - a * c;
        if (root <= 0.0f) {
            continue;
        }
        const float s = std::sqrt(root);
        const float t0 = std::max(0.0f, (-b - s) / a);
        const float t1 = std::min(1.0f, (-b + s) / a);
        const float length = std::sqrt(a) * (t1 - t0);
        if (length <= 0.0f) {
            continue;
        }
        const int pieces = std::max(1, static_cast<int>(std::ceil(length / 0.4f)));
        const int middleX = static_cast<int>(std::floor(d.x));
        const int middleY = static_cast<int>(std::floor(d.y));
        const int wide = 2 * d.half + 1;
        for (int i = 0; i < pieces; ++i) {
            const float t = t0 + (t1 - t0) * (static_cast<float>(i) + 0.5f) / static_cast<float>(pieces);
            const int cx = static_cast<int>(std::floor(from.x + dx * t)) - middleX + d.half;
            const int cy = static_cast<int>(std::floor(from.y + dy * t)) - middleY + d.half;
            if (cx >= 0 && cy >= 0 && cx < wide && cy < wide && d.cells[static_cast<size_t>(cy * wide + cx)] != 0) {
                total += length / static_cast<float>(pieces);
            }
        }
    }
    return total;
}

float Cover::smokeAlong(const Viewpoint& from, const Viewpoint& to) const {
    if (gas_ == nullptr || !gas_->hasSmoke() || from.level != 0 || to.level != 0) {
        return 0.0f;
    }
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    int x = static_cast<int>(std::floor(from.x));
    int y = static_cast<int>(std::floor(from.y));
    const int endX = static_cast<int>(std::floor(to.x));
    const int endY = static_cast<int>(std::floor(to.y));
    const int stepX = dx > 0.0f ? 1 : -1;
    const int stepY = dy > 0.0f ? 1 : -1;
    const float deltaX = dx != 0.0f ? 1.0f / std::fabs(dx) : kCoverFar;
    const float deltaY = dy != 0.0f ? 1.0f / std::fabs(dy) : kCoverFar;
    float nextX = dx > 0.0f ? (static_cast<float>(x + 1) - from.x) / dx : dx < 0.0f ? (from.x - static_cast<float>(x)) / -dx : kCoverFar;
    float nextY = dy > 0.0f ? (static_cast<float>(y + 1) - from.y) / dy : dy < 0.0f ? (from.y - static_cast<float>(y)) / -dy : kCoverFar;
    float t = 0.0f;
    float total = 0.0f;
    const int maxSteps = std::abs(endX - x) + std::abs(endY - y) + 2;
    for (int i = 0; i <= maxSteps; ++i) {
        const bool last = x == endX && y == endY;
        const float leave = last ? 1.0f : std::min(1.0f, std::min(nextX, nextY));
        const uint8_t smoke = gas_->density(CellPos{x, y, 0}, GasKind::Smoke);
        total += static_cast<float>(smoke) / 255.0f * std::max(0.0f, leave - t) * length;
        if (last || leave >= 1.0f) {
            break;
        }
        t = leave;
        if (nextX < nextY) {
            x += stepX;
            nextX += deltaX;
        } else {
            y += stepY;
            nextY += deltaY;
        }
    }
    return total;
}

bool Cover::lineOfSight(const Viewpoint& from, const Viewpoint& to, bool throughSmoke) const {
    if (!throughSmoke && (smokeAlong(from, to) >= kSmokeSightMetres || darkAlong(from, to) >= kSmokeSightMetres)) {
        ++sightQueries_;
        return false;
    }
    ++sightQueries_;
    const CellPos a{static_cast<int>(std::floor(from.x)), static_cast<int>(std::floor(from.y)), from.level};
    const CellPos b{static_cast<int>(std::floor(to.x)), static_cast<int>(std::floor(to.y)), to.level};
    if (map_.hasSkyLevel() && (a.level == Map::kSkyLevel || b.level == Map::kSkyLevel)) {
        return map_.inBounds(a) && map_.inBounds(b) && skySight(from, to);
    }
    const bool deep = map_.hasDeepLevel() && (a.level == Map::kDeepLevel || b.level == Map::kDeepLevel);
    if (deep && a.level != b.level) {
        // In or out of the insect lair: only through its mouth, and clear on both sides of it.
        float t = 0.0f;
        if ((a.level != 0 && b.level != 0) || !map_.inBounds(a) || !map_.inBounds(b) || !map_.throughMouth(from.x, from.y, to.x, to.y, t) ||
            (a.level == 0) != (map_.lair().pastSeam(from.x, from.y) < 0.0f)) {
            return false;
        }
        const float eye = eyeHeight(from.stance) + (eyeHeight(to.stance) - eyeHeight(from.stance)) * t;
        const Stance half = eye > 0.5f * (eyeHeight(Stance::Standing) + eyeHeight(Stance::Crouching)) ? Stance::Standing : Stance::Crouching;
        const float x = from.x + (to.x - from.x) * t;
        const float y = from.y + (to.y - from.y) * t;
        return lineOfSight(from, Viewpoint{x, y, a.level, half}, true) && lineOfSight(Viewpoint{x, y, b.level, half}, to, true);
    }
    if (!deep && (!map_.onGround(a) || !map_.onGround(b))) {
        return false;
    }
    if (deep && (!map_.inBounds(a) || !map_.inBounds(b))) {
        return false;
    }
    if (a == b) {
        return true;
    }

    const float eyeA = map_.groundHeight(a) + eyeHeight(from.stance) + from.lift;
    const float eyeB = map_.groundHeight(b) + eyeHeight(to.stance) + to.lift;
    const auto heightAt = [&](float t) { return eyeA + (eyeB - eyeA) * t; };

    // Walk the cells the line crosses (Amanatides and Woo). t runs from 0 at `from` to 1 at `to`.
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const int stepX = dx > 0.0f ? 1 : -1;
    const int stepY = dy > 0.0f ? 1 : -1;
    const float deltaX = dx != 0.0f ? 1.0f / std::fabs(dx) : kCoverFar;
    const float deltaY = dy != 0.0f ? 1.0f / std::fabs(dy) : kCoverFar;
    float nextX = dx > 0.0f ? (static_cast<float>(a.x + 1) - from.x) / dx
                  : dx < 0.0f ? (from.x - static_cast<float>(a.x)) / -dx
                              : kCoverFar;
    float nextY = dy > 0.0f ? (static_cast<float>(a.y + 1) - from.y) / dy
                  : dy < 0.0f ? (from.y - static_cast<float>(a.y)) / -dy
                              : kCoverFar;
    int x = a.x;
    int y = a.y;
    const int maxSteps = std::abs(b.x - a.x) + std::abs(b.y - a.y) + 2;
    for (int i = 0; i < maxSteps; ++i) {
        const float enter = std::min(nextX, nextY);
        if (nextX == nextY) {
            // The line goes through a corner. It only passes if one of the two cells it touches
            // there is open: it can't squeeze between two diagonal blockers.
            const float h = heightAt(enter);
            if (cellBlocks(x + stepX, y, h, h, a.level) && cellBlocks(x, y + stepY, h, h, a.level)) {
                return false;
            }
            x += stepX;
            y += stepY;
            nextX += deltaX;
            nextY += deltaY;
        } else if (nextX < nextY) {
            x += stepX;
            nextX += deltaX;
        } else {
            y += stepY;
            nextY += deltaY;
        }
        if (x == b.x && y == b.y) {
            return true;
        }
        const float leave = std::min(1.0f, std::min(nextX, nextY));
        if (cellBlocks(x, y, heightAt(enter), heightAt(leave), a.level)) {
            return false;
        }
    }
    return false;
}

}  // namespace colony
