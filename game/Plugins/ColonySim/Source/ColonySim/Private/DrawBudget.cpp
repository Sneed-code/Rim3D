#include "ColonySim/DrawBudget.h"

#include <algorithm>
#include <cstddef>
#include <unordered_map>

namespace colony {
namespace draw {

namespace {

constexpr float kOutOfViewM = 25.0f;     // a lamp off screen counts as this much farther
constexpr float kKeepLight = 0.85f;      // and one that has a light (or shadows) as this much nearer
constexpr float kKeepLightM = 1.0f;

int floorDiv(int a, int b) {
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

}  // namespace

std::vector<TileRect> mergeTiles(std::vector<Tile> tiles, int block) {
    block = std::max(1, block);
    // Block by block, row by row inside each.
    std::stable_sort(tiles.begin(), tiles.end(), [block](const Tile& a, const Tile& b) {
        const int ay = floorDiv(a.y, block);
        const int by = floorDiv(b.y, block);
        if (ay != by) {
            return ay < by;
        }
        const int ax = floorDiv(a.x, block);
        const int bx = floorDiv(b.x, block);
        if (ax != bx) {
            return ax < bx;
        }
        return a.y != b.y ? a.y < b.y : a.x < b.x;
    });
    std::vector<TileRect> out;
    const std::size_t cells = static_cast<std::size_t>(block) * static_cast<std::size_t>(block);
    std::vector<int> at(cells, -1);  // the block's cells: which tile
    std::size_t i = 0;
    while (i < tiles.size()) {
        const int bx = floorDiv(tiles[i].x, block);
        const int by = floorDiv(tiles[i].y, block);
        std::fill(at.begin(), at.end(), -1);
        std::size_t end = i;
        for (; end < tiles.size() && floorDiv(tiles[end].x, block) == bx && floorDiv(tiles[end].y, block) == by; ++end) {
            int& cell = at[static_cast<std::size_t>((tiles[end].y - by * block) * block + (tiles[end].x - bx * block))];
            if (cell < 0) {
                cell = static_cast<int>(end);
            }
        }
        const auto lookAt = [&](int x, int y, uint64_t look) {
            const int t = at[static_cast<std::size_t>(y * block + x)];
            return t >= 0 && tiles[static_cast<std::size_t>(t)].look == look;
        };
        for (int y = 0; y < block; ++y) {
            for (int x = 0; x < block; ++x) {
                const int first = at[static_cast<std::size_t>(y * block + x)];
                if (first < 0) {
                    continue;
                }
                const uint64_t look = tiles[static_cast<std::size_t>(first)].look;
                int w = 1;
                while (x + w < block && lookAt(x + w, y, look)) {
                    ++w;
                }
                int h = 1;
                for (bool grows = true; grows && y + h < block;) {
                    for (int k = 0; k < w && grows; ++k) {
                        grows = lookAt(x + k, y + h, look);
                    }
                    h += grows ? 1 : 0;
                }
                for (int yy = y; yy < y + h; ++yy) {
                    for (int xx = x; xx < x + w; ++xx) {
                        at[static_cast<std::size_t>(yy * block + xx)] = -1;
                    }
                }
                out.push_back(TileRect{bx * block + x, by * block + y, w, h, look});
            }
        }
        i = end;
    }
    return out;
}

void LightBudget::reset(int slots) {
    slots_.assign(static_cast<std::size_t>(std::max(0, slots)), LightSlot{});
    started_ = false;
}

void LightBudget::update(const std::vector<LightWant>& wants, int maxLights, int maxShadows, float seconds, float fadeSeconds) {
    std::unordered_map<uint64_t, int> wantOf;
    wantOf.reserve(wants.size());
    for (std::size_t i = 0; i < wants.size(); ++i) {
        wantOf.emplace(wants[i].key, static_cast<int>(i));
    }
    // Where each held lamp is now; a lamp that is gone frees its slot.
    std::vector<int> slotOf(wants.size(), -1);
    for (std::size_t s = 0; s < slots_.size(); ++s) {
        LightSlot& slot = slots_[s];
        if (slot.want < 0) {
            continue;
        }
        const auto found = wantOf.find(slot.key);
        if (found == wantOf.end()) {
            slot = LightSlot{};
            continue;
        }
        slot.want = found->second;
        slotOf[static_cast<std::size_t>(found->second)] = static_cast<int>(s);
    }
    struct Ranked {
        float score;
        int want;
    };
    std::vector<Ranked> ranked;
    ranked.reserve(wants.size());
    for (std::size_t i = 0; i < wants.size(); ++i) {
        const LightWant& w = wants[i];
        if (wantOf.at(w.key) != static_cast<int>(i)) {
            continue;  // the same lamp given twice
        }
        float score = std::max(0.0f, w.distance) + (w.inView ? 0.0f : kOutOfViewM);
        if (slotOf[i] >= 0) {
            score = score * kKeepLight - kKeepLightM;
        }
        ranked.push_back(Ranked{score, static_cast<int>(i)});
    }
    std::sort(ranked.begin(), ranked.end(), [&wants](const Ranked& a, const Ranked& b) {
        return a.score != b.score ? a.score < b.score : wants[static_cast<std::size_t>(a.want)].key < wants[static_cast<std::size_t>(b.want)].key;
    });
    const std::size_t most = std::min(ranked.size(), static_cast<std::size_t>(std::clamp(maxLights, 0, static_cast<int>(slots_.size()))));
    std::vector<bool> chosen(wants.size(), false);
    for (std::size_t r = 0; r < most; ++r) {
        chosen[static_cast<std::size_t>(ranked[r].want)] = true;
    }
    // The first lights of all come on at once (a game that just loaded); after that everything fades.
    const float step = !started_ || fadeSeconds <= 0.0f ? 1.0f : std::max(0.0f, seconds) / fadeSeconds;
    for (LightSlot& slot : slots_) {
        if (slot.want < 0) {
            continue;
        }
        slot.leaving = !chosen[static_cast<std::size_t>(slot.want)];
        slot.shown = std::clamp(slot.shown + (slot.leaving ? -step : step), 0.0f, 1.0f);
        if (slot.shown <= 0.0f && !chosen[static_cast<std::size_t>(slot.want)]) {
            slotOf[static_cast<std::size_t>(slot.want)] = -1;
            slot = LightSlot{};
        }
    }
    std::size_t next = 0;
    for (std::size_t r = 0; r < most; ++r) {
        const int want = ranked[r].want;
        if (slotOf[static_cast<std::size_t>(want)] >= 0) {
            continue;
        }
        while (next < slots_.size() && slots_[next].want >= 0) {
            ++next;
        }
        if (next >= slots_.size()) {
            break;  // the rest wait for one to fade out
        }
        slots_[next] = LightSlot{wants[static_cast<std::size_t>(want)].key, want, std::min(1.0f, step), false};
        slotOf[static_cast<std::size_t>(want)] = static_cast<int>(next);
    }
    started_ = started_ || !wants.empty();
    // Shadows to the nearest, kept the same way.
    std::vector<Ranked> shade;
    for (std::size_t r = 0; r < most; ++r) {
        const std::size_t want = static_cast<std::size_t>(ranked[r].want);
        if (slotOf[want] < 0 || !wants[want].mayShadow) {
            continue;
        }
        float score = std::max(0.0f, wants[want].distance) + (wants[want].inView ? 0.0f : kOutOfViewM);
        if (slots_[static_cast<std::size_t>(slotOf[want])].shadows) {
            score = score * kKeepLight - kKeepLightM;
        }
        shade.push_back(Ranked{score, ranked[r].want});
    }
    std::stable_sort(shade.begin(), shade.end(), [](const Ranked& a, const Ranked& b) { return a.score < b.score; });
    for (LightSlot& slot : slots_) {
        slot.shadows = slot.shadows && slot.want >= 0 && !chosen[static_cast<std::size_t>(slot.want)];  // one fading out keeps its own
    }
    for (std::size_t s = 0; s < shade.size() && s < static_cast<std::size_t>(std::max(0, maxShadows)); ++s) {
        slots_[static_cast<std::size_t>(slotOf[static_cast<std::size_t>(shade[s].want)])].shadows = true;
    }
}

}  // namespace draw
}  // namespace colony
