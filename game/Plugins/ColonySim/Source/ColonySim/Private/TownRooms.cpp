// The insides of a faction town's houses by rules (docs/design/faction-towns.md).
#include "ColonySim/TownRooms.h"

#include "ColonySim/Random.h"
#include "ColonySim/TownGen.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

// The sim builds without exceptions, so the JSON library must not throw (see Replay.cpp).
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using TownRoomJson = nlohmann::json;

const TownRoomJson& townRoomAt(const TownRoomJson& j, const char* key) {
    static const TownRoomJson none;
    const auto it = j.is_object() ? j.find(key) : j.end();
    return j.is_object() && it != j.end() ? *it : none;
}

// Sides of a room as rotations: a thing turned `rot` has its back to this side, its front looks the other way.
constexpr int kTownRoomBackX[4] = {0, -1, 0, 1};  // North, East, South, West
constexpr int kTownRoomBackY[4] = {1, 0, -1, 0};

class TownRoomPlanner {
public:
    TownRoomPlanner(const DefDatabase& defs, const TownRoomAsk& ask, const TownRoomJson& style)
        : defs_(defs), ask_(ask), style_(style), w_(ask.rect.sizeX - 2), h_(ask.rect.sizeY - 2), x0_(ask.rect.minX + 1), y0_(ask.rect.minY + 1) {
        roll_ = splitMix64(ask.seed ^ 0x726F6F6DULL);
        for (const char c : ask.plot) roll_ = splitMix64(roll_ ^ static_cast<uint64_t>(static_cast<unsigned char>(c)));
    }

    std::vector<TownRoomPiece> run() {
        if (w_ < 2 || h_ < 2) return {};
        cells_.assign(static_cast<size_t>(w_ * h_), Cell::Free);
        // The way in: the cell inside each door and the one after it.
        for (const CellPos& d : ask_.doors) {
            for (int s = 0; s < 4; ++s) {
                const int x = d.x - x0_ + kTownRoomBackX[s], y = d.y - y0_ + kTownRoomBackY[s];
                if (!in(x, y)) continue;
                doors_.push_back(y * w_ + x);
                set(x, y, Cell::Way);
                if (in(x + kTownRoomBackX[s], y + kTownRoomBackY[s])) set(x + kTownRoomBackX[s], y + kTownRoomBackY[s], Cell::Way);
            }
        }
        const TownRoomJson& bedText = townRoomAt(style_, "bed");
        const std::string bed = bedText.is_string() ? bedText.get<std::string>() : std::string("Bed");
        for (int i = 0; i < ask_.beds; ++i) {
            // With a gap to the next bed as long as there is room, then side by side.
            if (!wall(bed, 1) && !wall(bed, 0)) break;
        }
        const TownRoomJson& own = townRoomAt(townRoomAt(style_, "furnish"), ask_.purpose.c_str());
        const TownRoomJson& list = own.is_array() ? own : townRoomAt(townRoomAt(style_, "furnish"), ask_.kind.c_str());
        // Lamps first, while there are corners.
        for (const bool lamps : {true, false}) {
            for (size_t i = 0; list.is_array() && i < list.size(); ++i) {
                const std::string name = list[i].is_string() ? list[i].get<std::string>() : std::string();
                const Def* def = defs_.find("Things", name);
                const std::string where = placeOf(name);
                if (def == nullptr || (where == "Corner") != lamps) continue;
                if (lamps && corner(name)) continue;
                if (def->flag("building.isSittable") && seat(name)) continue;
                if (where == "Middle" && middle(name)) continue;
                wall(name, 0);
            }
        }
        return std::move(out_);
    }

private:
    enum class Cell : uint8_t { Free, Way, Taken };

    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w_ && y < h_; }
    Cell at(int x, int y) const { return in(x, y) ? cells_[static_cast<size_t>(y * w_ + x)] : Cell::Taken; }
    void set(int x, int y, Cell c) { cells_[static_cast<size_t>(y * w_ + x)] = c; }
    // Same house, same thing, same cell: same number.
    uint64_t chance(int x, int y, int rot) const {
        return splitMix64(roll_ ^ (static_cast<uint64_t>(out_.size()) << 24) ^ static_cast<uint64_t>(y * 64 + x) ^ (static_cast<uint64_t>(rot) << 16));
    }
    std::string placeOf(const std::string& name) const {
        const TownRoomJson& places = townRoomAt(style_, "rooms");
        for (const char* place : {"Middle", "Corner"}) {
            const TownRoomJson& names = townRoomAt(places, place);
            if (names.is_array() && std::find(names.begin(), names.end(), TownRoomJson(name)) != names.end()) return place;
        }
        return "Wall";
    }
    CellRect footprint(const std::string& name, int x, int y, int rot) const {
        const Def* def = defs_.find("Things", name);
        const int sx = def != nullptr ? std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))) : 1;
        const int sy = def != nullptr ? std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0))) : 1;
        return footprintRect(CellPos{x, y, 0}, sx, sy, static_cast<Rot4>(rot));
    }

    // Puts it down if it is free there and everybody can still get everywhere.
    bool put(const std::string& name, int x, int y, int rot) {
        const CellRect r = footprint(name, x, y, rot);
        for (int cy = r.minY; cy < r.minY + r.sizeY; ++cy) {
            for (int cx = r.minX; cx < r.minX + r.sizeX; ++cx) {
                if (at(cx, cy) != Cell::Free) return false;
            }
        }
        const std::vector<Cell> before = cells_;
        for (int cy = r.minY; cy < r.minY + r.sizeY; ++cy) {
            for (int cx = r.minX; cx < r.minX + r.sizeX; ++cx) set(cx, cy, Cell::Taken);
        }
        std::vector<CellRect> all = rects_;
        all.push_back(r);
        if (!walkable(all)) {
            cells_ = before;
            return false;
        }
        rects_ = std::move(all);
        out_.push_back(TownRoomPiece{name, CellPos{x0_ + x, y0_ + y, 0}, static_cast<Rot4>(rot)});
        return true;
    }

    // Every free cell can be walked to from the first door, and from there everything that stands here can be touched.
    bool walkable(const std::vector<CellRect>& all) const {
        std::vector<uint8_t> seen(cells_.size(), 0);
        std::vector<int> open;
        if (!doors_.empty()) {
            open.push_back(doors_.front());
            seen[static_cast<size_t>(doors_.front())] = 1;
        }
        while (!open.empty()) {
            const int i = open.back();
            open.pop_back();
            for (int s = 0; s < 4; ++s) {
                const int x = i % w_ + kTownRoomBackX[s], y = i / w_ + kTownRoomBackY[s];
                if (at(x, y) == Cell::Taken || seen[static_cast<size_t>(y * w_ + x)] != 0) continue;
                seen[static_cast<size_t>(y * w_ + x)] = 1;
                open.push_back(y * w_ + x);
            }
        }
        for (size_t i = 0; i < cells_.size(); ++i) {
            if (cells_[i] != Cell::Taken && seen[i] == 0) return false;
        }
        return std::all_of(all.begin(), all.end(), [&](const CellRect& r) {
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    for (int s = 0; s < 4; ++s) {
                        const int nx = x + kTownRoomBackX[s], ny = y + kTownRoomBackY[s];
                        if (in(nx, ny) && seen[static_cast<size_t>(ny * w_ + nx)] != 0) return true;
                    }
                }
            }
            return false;
        });
    }

    struct Try {
        int x, y, rot;
        int64_t cost;
    };
    bool best(const std::string& name, std::vector<Try>& tries) {
        std::sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.cost != b.cost ? a.cost < b.cost : std::pair(a.y, a.x) < std::pair(b.y, b.x); });
        return std::any_of(tries.begin(), tries.end(), [&](const Try& t) { return put(name, t.x, t.y, t.rot); });
    }

    // Its back to a wall. `gap`: so many cells free on both its sides.
    bool wall(const std::string& name, int gap) {
        std::vector<Try> tries;
        for (int rot = 0; rot < 4; ++rot) {
            const CellRect size = footprint(name, 0, 0, rot);
            for (int y = 0; y + size.sizeY <= h_; ++y) {
                for (int x = 0; x + size.sizeX <= w_; ++x) {
                    const bool back = rot == 0 ? y + size.sizeY == h_ : rot == 1 ? x == 0 : rot == 2 ? y == 0 : x + size.sizeX == w_;
                    if (!back) continue;
                    bool crowded = false;
                    for (int g = 1; g <= gap; ++g) {
                        for (int cy = 0; cy < size.sizeY && rot % 2 == 0; ++cy) crowded = crowded || blocked(x - g, y + cy) || blocked(x + size.sizeX - 1 + g, y + cy);
                        for (int cx = 0; cx < size.sizeX && rot % 2 == 1; ++cx) crowded = crowded || blocked(x + cx, y - g) || blocked(x + cx, y + size.sizeY - 1 + g);
                    }
                    if (crowded) continue;
                    // From the corners inwards, so that the middle of a wall stays for what comes later.
                    const int along = rot % 2 == 0 ? std::min(x, w_ - x - size.sizeX) : std::min(y, h_ - y - size.sizeY);
                    tries.push_back({x, y, rot, static_cast<int64_t>(along) * 3 + static_cast<int64_t>(chance(x, y, rot) % 7)});
                }
            }
        }
        return best(name, tries);
    }
    bool blocked(int x, int y) const { return in(x, y) && at(x, y) == Cell::Taken; }

    // As near to the room's middle as can be, with room to walk round it.
    bool middle(const std::string& name) {
        std::vector<Try> tries;
        const int rot = w_ >= h_ ? 0 : 1;
        const CellRect size = footprint(name, 0, 0, rot);
        for (int y = 0; y + size.sizeY <= h_; ++y) {
            for (int x = 0; x + size.sizeX <= w_; ++x) {
                const int dx = std::abs(2 * x + size.sizeX - w_), dy = std::abs(2 * y + size.sizeY - h_);
                int tight = 0;
                for (const CellRect& r : hearts_) {
                    if (x < r.minX + r.sizeX + 2 && r.minX < x + size.sizeX + 2 && y < r.minY + r.sizeY + 2 && r.minY < y + size.sizeY + 2) tight = 100;
                }
                tries.push_back({x, y, rot, static_cast<int64_t>(dx + dy) * 2 + tight + static_cast<int64_t>(chance(x, y, rot) % 3)});
            }
        }
        if (!best(name, tries)) return false;
        hearts_.push_back(rects_.back());
        return true;
    }

    // At a table or a fire, looking at it.
    bool seat(const std::string& name) {
        std::vector<Try> tries;
        for (size_t i = 0; i < hearts_.size(); ++i) {
            const CellRect r = hearts_[i];
            for (int y = r.minY - 1; y <= r.minY + r.sizeY; ++y) {
                for (int x = r.minX - 1; x <= r.minX + r.sizeX; ++x) {
                    const bool outX = x < r.minX || x >= r.minX + r.sizeX, outY = y < r.minY || y >= r.minY + r.sizeY;
                    if (outX == outY || at(x, y) != Cell::Free) continue;
                    const int rot = outY ? (y < r.minY ? 2 : 0) : (x < r.minX ? 1 : 3);
                    // The last table first, and its sides in turn.
                    int same = 0;
                    for (const auto& [heart, side] : seats_) same += heart == i && side == rot ? 1 : 0;
                    tries.push_back({x, y, rot, static_cast<int64_t>(hearts_.size() - i) * 1000 + same * 100 + static_cast<int64_t>(chance(x, y, rot) % 50)});
                }
            }
        }
        if (!best(name, tries)) return false;
        const int rot = static_cast<int>(out_.back().rot);
        const int x = out_.back().cell.x - x0_ - kTownRoomBackX[rot], y = out_.back().cell.y - y0_ - kTownRoomBackY[rot];
        for (size_t i = 0; i < hearts_.size(); ++i) {
            if (hearts_[i].contains(CellPos{x, y, 0})) seats_.push_back({i, rot});
        }
        return true;
    }

    bool corner(const std::string& name) {
        std::vector<Try> tries;
        for (const int x : {0, w_ - 1}) {
            for (const int y : {0, h_ - 1}) tries.push_back({x, y, y == 0 ? 2 : 0, static_cast<int64_t>(chance(x, y, 0) % 64)});
        }
        return best(name, tries);
    }

    const DefDatabase& defs_;
    const TownRoomAsk& ask_;
    const TownRoomJson& style_;
    const int w_, h_, x0_, y0_;
    uint64_t roll_ = 0;
    std::vector<Cell> cells_;
    std::vector<int> doors_;        // the cells inside them
    std::vector<CellRect> rects_;   // what stands here
    std::vector<CellRect> hearts_;  // tables and fires: what one sits at
    std::vector<std::pair<size_t, int>> seats_;
    std::vector<TownRoomPiece> out_;
};

}  // namespace

std::vector<TownRoomPiece> furnishTownRoom(const DefDatabase& defs, const TownRoomAsk& ask) {
    const TownRoomJson style = TownRoomJson::parse(townStyleJson(defs, ask.style), nullptr, false);
    if (!style.is_object()) {
        return {};
    }
    return TownRoomPlanner(defs, ask, style).run();
}

}  // namespace colony
