#include "ColonySim/LavaField.h"

#include "ColonySim/Hash.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr int kLavaCells = LavaField::kChunk * LavaField::kChunk;
constexpr int kLavaDx[8] = {1, 0, -1, 0, 1, -1, -1, 1};
constexpr int kLavaDy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
// Eight sides of one length round a square's middle: so a round puddle stays round and a slope off the grid's way counts the same.
constexpr float kLavaSide = 0.41421356f;

// e to the x near enough, with nothing but products: quick, and the same on every machine.
float lavaExp(float x) {
    float v = 1.0f + x / 64.0f;
    for (int i = 0; i < 6; ++i) {
        v *= v;
    }
    return v;
}

int lavaSlot(int x, int y) { return (y % LavaField::kChunk) * LavaField::kChunk + x % LavaField::kChunk; }

}  // namespace

LavaField::LavaField(int width, int height, std::function<Floor(int, int)> floor)
    : width_(width), height_(height), wide_((width + kChunk - 1) / kChunk), high_((height + kChunk - 1) / kChunk), floor_(std::move(floor)),
      grid_(static_cast<size_t>(wide_) * static_cast<size_t>(high_), nullptr) {}

const LavaField::Chunk* LavaField::chunk(int cx, int cy) const {
    return cx < 0 || cy < 0 || cx >= wide_ || cy >= high_ ? nullptr : grid_[static_cast<size_t>(cy * wide_ + cx)];
}

LavaField::Chunk& LavaField::make(int cx, int cy) {
    Chunk*& slot = grid_[static_cast<size_t>(cy * wide_ + cx)];
    if (slot == nullptr) {
        auto made = std::make_unique<Chunk>();
        made->cx = cx;
        made->cy = cy;
        slot = made.get();
        chunks_[cy * wide_ + cx] = std::move(made);
    }
    return *slot;
}

void LavaField::refresh(Chunk& c) {
    for (int i = 0; i < kLavaCells; ++i) {
        const int x = c.cx * kChunk + i % kChunk, y = c.cy * kChunk + i / kChunk;
        c.floor[static_cast<size_t>(i)] = x < width_ && y < height_ ? floor_(x, y) : Floor{};
    }
    c.fresh = true;
}

const LavaCell* LavaField::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) {
        return nullptr;
    }
    const Chunk* c = grid_[static_cast<size_t>(y / kChunk * wide_ + x / kChunk)];
    return c != nullptr ? &c->cells[static_cast<size_t>(lavaSlot(x, y))] : nullptr;
}

LavaCell* LavaField::edit(int x, int y) { return const_cast<LavaCell*>(std::as_const(*this).at(x, y)); }

void LavaField::pour(int x, int y, float metres, float heat) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_ || metres <= 0.0f) {
        return;
    }
    Chunk& c = make(x / kChunk, y / kChunk);
    LavaCell& cell = c.cells[static_cast<size_t>(lavaSlot(x, y))];
    const float all = cell.melt + metres;
    cell.heat = std::max(cell.melt > 0.0f ? (cell.heat * cell.melt + heat * metres) / all : heat, numbers.solid);
    cell.melt = all;
    cell.crust *= 1.0f - std::min(0.1f, 8.0f * metres);
    c.awake = true;
    c.still = 0;
    ++c.version;
}

void LavaField::noteCell(int x, int y) {
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (x + dx >= 0 && y + dy >= 0 && x + dx < width_ && y + dy < height_) {
                if (Chunk* c = grid_[static_cast<size_t>((y + dy) / kChunk * wide_ + (x + dx) / kChunk)]) {
                    c->fresh = false;
                    c->still = 0;
                }
            }
        }
    }
}

void LavaField::noteAll() {
    for (auto& [key, c] : chunks_) {
        c->fresh = false;
    }
}

void LavaField::update(float seconds) {
    const LavaNumbers& n = numbers;
    const int64_t turn = ++updates_;
    // One that has come to rest is looked at now and then.
    const auto resting = [turn](const Chunk& c) { return c.still >= kStill && (turn + c.cx + c.cy * 3) % kLazy != 0; };
    // Lava next to a chunk that isn't there yet may run into it.
    std::vector<std::pair<int, int>> wanted;
    for (auto& [key, held] : chunks_) {
        Chunk& c = *held;
        if (!c.awake) {
            continue;
        }
        bool side[4] = {false, false, false, false};
        for (int i = 0; i < kChunk; ++i) {
            side[0] = side[0] || c.cells[static_cast<size_t>(i * kChunk + kChunk - 1)].melt > 0.0f;
            side[1] = side[1] || c.cells[static_cast<size_t>((kChunk - 1) * kChunk + i)].melt > 0.0f;
            side[2] = side[2] || c.cells[static_cast<size_t>(i * kChunk)].melt > 0.0f;
            side[3] = side[3] || c.cells[static_cast<size_t>(i)].melt > 0.0f;
        }
        for (int d = 0; d < 8; ++d) {
            const bool needs = (kLavaDx[d] == 0 || side[kLavaDx[d] > 0 ? 0 : 2]) && (kLavaDy[d] == 0 || side[kLavaDy[d] > 0 ? 1 : 3]);
            const int nx = c.cx + kLavaDx[d], ny = c.cy + kLavaDy[d];
            if (needs && nx >= 0 && ny >= 0 && nx < wide_ && ny < high_ && grid_[static_cast<size_t>(ny * wide_ + nx)] == nullptr) {
                wanted.emplace_back(nx, ny);
            }
        }
    }
    for (const auto& [cx, cy] : wanted) {
        make(cx, cy);
    }
    for (auto& [key, held] : chunks_) {
        if (!held->fresh) {
            refresh(*held);
        }
    }
    // What each square hands on, from how it stood before the update.
    for (auto& [key, held] : chunks_) {
        Chunk& c = *held;
        if (!c.awake || resting(c)) {
            continue;
        }
        for (int i = 0; i < kLavaCells; ++i) {
            const LavaCell& here = c.cells[static_cast<size_t>(i)];
            if (here.melt <= n.thin) {
                continue;
            }
            const Floor& under = c.floor[static_cast<size_t>(i)];
            const int x = c.cx * kChunk + i % kChunk, y = c.cy * kChunk + i / kChunk;
            const float bed = under.height + here.rock;
            const float top = bed + here.melt;
            const float lost = 1.0f - here.heat;
            const float nu = n.runny * lavaExp(n.stiffen * lost);
            const float hold = n.yield * lavaExp(n.yieldStiffen * lost);
            float out[8];
            float sum = 0.0f;
            for (int d = 0; d < 8; ++d) {
                out[d] = 0.0f;
                const int nx = x + kLavaDx[d], ny = y + kLavaDy[d];
                const float way = d < 4 ? 1.0f : 1.41421356f;
                float nBed = bed, nTop = bed;
                if (nx >= 0 && ny >= 0 && nx < width_ && ny < height_) {
                    const Chunk* to = grid_[static_cast<size_t>(ny / kChunk * wide_ + nx / kChunk)];
                    if (to == nullptr) {
                        continue;
                    }
                    const size_t slot = static_cast<size_t>(lavaSlot(nx, ny));
                    nBed = to->floor[slot].height + to->cells[slot].rock;
                    nTop = nBed + to->cells[slot].melt;
                }  // the map's edge: it runs off as over level ground
                const float drop = top - nTop;
                if (drop <= 0.0f) {
                    continue;
                }
                const float slope = drop / way;
                // Only what stands over the higher of the two beds can cross.
                const float deep = std::min(here.melt, top - std::max(bed, nBed));
                const float least = hold / slope;
                if (deep <= least) {
                    continue;
                }
                const float a = least / deep;
                const float steep = slope / std::sqrt(1.0f + slope * slope);
                float speed = n.gravity * steep * deep * deep / (3.0f * nu) * (1.0f - 1.5f * a + 0.5f * a * a * a);
                speed = std::min(speed, n.fastest);
                const float moved = std::min(speed * deep * kLavaSide * seconds / way, 0.11f * drop);
                out[d] = moved;
                sum += moved;
            }
            if (sum <= 0.0f) {
                continue;
            }
            // A wave in it runs three times as fast as it does itself, and neither may pass a whole cell an update: it would stand in ribs.
            const float most = 0.32f * here.melt;
            const float share = sum > most ? most / sum : 1.0f;
            c.dMelt[static_cast<size_t>(i)] -= sum * share;
            c.dHeat[static_cast<size_t>(i)] -= sum * share * here.heat;
            for (int d = 0; d < 8; ++d) {
                if (out[d] <= 0.0f) {
                    continue;
                }
                const float moved = out[d] * share;
                const float pace = moved / (std::max(here.melt, 0.05f) * seconds) * (d < 4 ? 1.0f : 0.70710678f);
                c.dvx[static_cast<size_t>(i)] += pace * static_cast<float>(kLavaDx[d]);
                c.dvy[static_cast<size_t>(i)] += pace * static_cast<float>(kLavaDy[d]);
                const int nx = x + kLavaDx[d], ny = y + kLavaDy[d];
                if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_) {
                    gone_ += static_cast<double>(moved);
                    continue;
                }
                Chunk* to = grid_[static_cast<size_t>(ny / kChunk * wide_ + nx / kChunk)];
                const size_t slot = static_cast<size_t>(lavaSlot(nx, ny));
                to->dMelt[slot] += moved;
                to->dHeat[slot] += moved * here.heat;
                to->awake = true;
                if (moved > 2.0e-5f) {
                    c.still = 0;
                    to->still = 0;
                }
            }
        }
    }
    for (auto& [key, held] : chunks_) {
        Chunk& c = *held;
        if (!c.awake || resting(c)) {
            continue;
        }
        const float cooling = c.still >= kStill ? seconds * static_cast<float>(kLazy) : seconds;
        c.still = std::min(c.still + 1, kStill);
        bool hot = false, looks = false;
        for (size_t i = 0; i < static_cast<size_t>(kLavaCells); ++i) {
            LavaCell& cell = c.cells[i];
            if (cell.melt <= 0.0f && cell.heat <= 0.0f && c.dMelt[i] == 0.0f) {
                continue;
            }
            if (c.dMelt[i] != 0.0f) {
                const float melt = std::max(0.0f, cell.melt + c.dMelt[i]);
                const float all = cell.melt * cell.heat + c.dHeat[i];
                if (melt > 1.0e-6f) {
                    cell.heat = std::clamp(all / melt, 0.0f, 1.0f);
                }
                cell.melt = melt;
                // Its own shares are handed out in dvx, dvy: eased, so what is drawn doesn't flicker.
            }
            cell.vx += (c.dvx[i] - cell.vx) * 0.25f;
            cell.vy += (c.dvy[i] - cell.vy) * 0.25f;
            const float speed = std::sqrt(cell.vx * cell.vx + cell.vy * cell.vy);
            c.dMelt[i] = c.dHeat[i] = c.dvx[i] = c.dvy[i] = 0.0f;
            const float before = cell.heat;
            if (cell.melt > 0.0f) {
                cell.crust = std::clamp(cell.crust + (n.crustGrow * (1.0f - cell.crust) - n.crustTear * speed * cell.crust) * cooling, 0.0f, 1.0f);
                const Floor& under = c.floor[i];
                const float bed = under.height + cell.rock;
                const float wet = under.water > bed ? n.quench : 1.0f;
                const float open = wet > 1.0f ? 1.0f : 1.0f - n.crustKeeps * cell.crust;
                cell.heat -= n.cool * (0.35f + 0.65f * cell.heat) * open * wet / std::max(cell.melt, 0.12f) * cooling;
                if (cell.heat < n.solid) {
                    cell.rock += cell.melt;
                    cell.melt = 0.0f;
                    cell.crust = 1.0f;
                    cell.vx = cell.vy = 0.0f;
                    cell.heat = std::min(cell.heat, n.solid);
                    looks = true;
                }
            } else {
                cell.heat = std::max(0.0f, cell.heat - n.rockCool * cooling);
                cell.vx = cell.vy = 0.0f;
            }
            hot = hot || cell.heat > 0.0f || cell.melt > 0.0f;
            looks = looks || (cell.melt > 0.0f && c.still < kStill) || std::floor(before * 24.0f) != std::floor(cell.heat * 24.0f);
        }
        c.awake = hot;
        c.version += looks ? 1u : 0u;
    }
}

bool LavaField::anyAwake() const {
    return std::any_of(chunks_.begin(), chunks_.end(), [](const auto& c) { return c.second->awake; });
}

size_t LavaField::awake() const {
    return static_cast<size_t>(std::count_if(chunks_.begin(), chunks_.end(), [](const auto& c) { return c.second->awake; }));
}

double LavaField::molten() const {
    double sum = 0.0;
    for (const auto& [key, c] : chunks_) {
        for (const LavaCell& cell : c->cells) {
            sum += static_cast<double>(cell.melt);
        }
    }
    return sum;
}

double LavaField::hard() const {
    double sum = 0.0;
    for (const auto& [key, c] : chunks_) {
        for (const LavaCell& cell : c->cells) {
            sum += static_cast<double>(cell.rock) + static_cast<double>(cell.laid);
        }
    }
    return sum;
}

void LavaField::clear() {
    chunks_.clear();
    std::fill(grid_.begin(), grid_.end(), nullptr);
    gone_ = 0.0;
    updates_ = 0;
}

void LavaField::hashState(StateHasher& h) const {
    h.add(updates_);
    for (const auto& [key, c] : chunks_) {
        h.add(key);
        h.add(c->awake);
        h.add(c->still);
        for (const LavaCell& cell : c->cells) {
            if (cell.any()) {
                for (const float v : {cell.melt, cell.heat, cell.crust, cell.rock, cell.laid, cell.vx, cell.vy}) {
                    h.add(v);
                }
            }
        }
    }
}

}  // namespace colony
