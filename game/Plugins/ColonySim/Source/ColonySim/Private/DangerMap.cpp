#include "ColonySim/DangerMap.h"

#include "ColonySim/Cover.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
float dangerBlockMiddle(int block, int cells) {
    const int first = block * kDangerBlock;
    const int last = std::min(cells, first + kDangerBlock);
    return (static_cast<float>(first) + static_cast<float>(last)) * 0.5f;
}

}  // namespace

DangerMaps::DangerMaps(Map& map)
    : map_(map),
      blocksWide_((map.width() + kDangerBlock - 1) / kDangerBlock),
      blocksHigh_((map.height() + kDangerBlock - 1) / kDangerBlock) {}

void DangerMaps::rebuild(FactionId faction, const std::vector<DangerSource>& sources) {
    // Guns in one block share a sight check from the first of them (callers list them in a fixed order).
    struct Group {
        float x = 0.0f;
        float y = 0.0f;
        float range = 0.0f;
        uint32_t guns = 0;
    };
    std::map<uint32_t, Group> groups;
    for (const DangerSource& s : sources) {
        const int cx = static_cast<int>(std::floor(s.x));
        const int cy = static_cast<int>(std::floor(s.y));
        if (s.range <= 0.0f || s.guns == 0 || !map_.onGround(CellPos{cx, cy, 0})) {
            continue;
        }
        const uint32_t key = static_cast<uint32_t>((cy / kDangerBlock) * blocksWide_ + cx / kDangerBlock);
        Group& g = groups[key];
        if (g.guns == 0) {
            g.x = static_cast<float>(cx) + 0.5f;
            g.y = static_cast<float>(cy) + 0.5f;
        }
        g.range = std::max(g.range, s.range);
        g.guns += s.guns;
    }

    const size_t count = static_cast<size_t>(blocksWide_) * static_cast<size_t>(blocksHigh_);
    scratch_.assign(count, 0);
    bool any = false;
    const Cover& cover = map_.cover();
    for (const auto& [key, g] : groups) {
        (void)key;
        const Viewpoint from{g.x, g.y, 0, Stance::Standing};
        const uint32_t add = std::min<uint32_t>(255u, static_cast<uint32_t>(kDangerPerSource) * g.guns);
        const float reach = g.range + static_cast<float>(kDangerBlock) * 0.5f;
        const int bx0 = std::max(0, static_cast<int>(std::floor((g.x - reach) / kDangerBlock)));
        const int bx1 = std::min(blocksWide_ - 1, static_cast<int>(std::floor((g.x + reach) / kDangerBlock)));
        const int by0 = std::max(0, static_cast<int>(std::floor((g.y - reach) / kDangerBlock)));
        const int by1 = std::min(blocksHigh_ - 1, static_cast<int>(std::floor((g.y + reach) / kDangerBlock)));
        const float rangeSquared = g.range * g.range;
        for (int by = by0; by <= by1; ++by) {
            const float my = dangerBlockMiddle(by, map_.height());
            for (int bx = bx0; bx <= bx1; ++bx) {
                const float mx = dangerBlockMiddle(bx, map_.width());
                const float dx = mx - g.x;
                const float dy = my - g.y;
                if (dx * dx + dy * dy > rangeSquared) {
                    continue;
                }
                uint8_t& v = scratch_[static_cast<size_t>(by) * static_cast<size_t>(blocksWide_) + static_cast<size_t>(bx)];
                if (v == 255) {
                    continue;  // can't get worse
                }
                // The middle of the block, snapped to a cell's middle so the end cell is a real one.
                const CellPos mid{static_cast<int>(std::floor(mx)), static_cast<int>(std::floor(my)), 0};
                ++sightChecks_;
                if (!cover.lineOfSight(from, Viewpoint::at(mid, Stance::Standing))) {
                    continue;
                }
                v = static_cast<uint8_t>(std::min<uint32_t>(255u, v + add));
                any = true;
            }
        }
    }

    const auto it = maps_.find(faction);
    if (!any) {
        if (it != maps_.end()) {
            maps_.erase(it);
            ++changes_;
        }
        return;
    }
    if (it != maps_.end() && it->second == scratch_) {
        return;
    }
    maps_[faction].swap(scratch_);
    ++changes_;
}

void DangerMaps::clear(FactionId faction) {
    if (maps_.erase(faction) != 0) {
        ++changes_;
    }
}

const uint8_t* DangerMaps::blocks(FactionId faction) const {
    const auto it = maps_.find(faction);
    return it == maps_.end() ? nullptr : it->second.data();
}

std::vector<FactionId> DangerMaps::factions() const {
    std::vector<FactionId> out;
    for (const auto& [faction, values] : maps_) {
        (void)values;
        out.push_back(faction);
    }
    return out;
}

uint8_t DangerMaps::dangerAt(FactionId faction, CellPos c) const {
    const uint8_t* b = blocks(faction);
    if (b == nullptr || !map_.onGround(c)) {
        return 0;
    }
    return b[static_cast<size_t>(c.y / kDangerBlock) * static_cast<size_t>(blocksWide_) + static_cast<size_t>(c.x / kDangerBlock)];
}

void DangerMaps::hashState(StateHasher& h) const {
    h.add(changes_);
    h.add(static_cast<uint64_t>(maps_.size()));
    for (const auto& [faction, values] : maps_) {
        h.add(faction);
        h.add(reinterpret_cast<const char*>(values.data()), values.size());
    }
}

DangerSavedState DangerMaps::saveState() const {
    DangerSavedState out;
    out.changes = changes_;
    for (const auto& [faction, values] : maps_) {
        DangerSavedMap& m = out.maps.emplace_back();
        m.faction = faction;
        for (size_t i = 0; i < values.size(); ++i) {
            if (values[i] != 0) {
                m.blocks.push_back(static_cast<uint32_t>(i));
                m.values.push_back(values[i]);
            }
        }
    }
    return out;
}

bool DangerMaps::loadState(const DangerSavedState& state, std::string& error) {
    const size_t count = static_cast<size_t>(blocksWide_) * static_cast<size_t>(blocksHigh_);
    std::map<FactionId, std::vector<uint8_t>> maps;
    for (const DangerSavedMap& m : state.maps) {
        if (m.blocks.size() != m.values.size() || m.blocks.empty() || maps.count(m.faction) != 0) {
            error = "the save's danger map is damaged";
            return false;
        }
        std::vector<uint8_t>& values = maps[m.faction];
        values.assign(count, 0);
        for (size_t i = 0; i < m.blocks.size(); ++i) {
            if (m.blocks[i] >= count || m.values[i] == 0) {
                error = "the save's danger map is damaged";
                return false;
            }
            values[m.blocks[i]] = m.values[i];
        }
    }
    maps_ = std::move(maps);
    changes_ = state.changes;
    return true;
}

}  // namespace colony
