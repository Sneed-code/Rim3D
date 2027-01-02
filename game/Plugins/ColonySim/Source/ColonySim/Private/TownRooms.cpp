// The insides of a faction town's houses by rules (docs/design/faction-towns.md).
#include "ColonySim/TownRooms.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Map.h"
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
        const uint64_t roll = roll_;
        const int most = std::clamp(ask_.storeys, 1, Construction::kWallStoreys);
        int below = most > 1 ? 0 : ask_.beds;  // beds on the ground floor
        for (int turn = 0; turn < 2; ++turn) {
            out_.clear();
            hole_ = CellRect{0, 0, 0, 0, 0};
            left_ = ask_.beds - below;
            int last = most;
            for (storey_ = 0; storey_ < last; ++storey_) {
                roll_ = storey_ == 0 ? roll : splitMix64(roll ^ static_cast<uint64_t>(storey_));
                clear();
                if (storey_ == 0) enter();
                if (storey_ > 0) arrive();
                if (storey_ + 1 < last && !stairs()) last = storey_ + 1;
                sleep(storey_ == 0 ? below : left_);
                furnish();
            }
            if (left_ <= 0) break;
            below = ask_.beds - (ask_.beds - below - left_);  // no room for them all upstairs: the rest sleep below
        }
        return std::move(out_);
    }

private:
    enum class Cell : uint8_t { Free, Way, Taken };

    void clear() {
        cells_.assign(static_cast<size_t>(w_ * h_), Cell::Free);
        doors_.clear();
        rects_.clear();
        hearts_.clear();
        seats_.clear();
    }

    void enter() {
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
    }

    // Upstairs: the hole the stairs come up through, and the cell one steps off at.
    void arrive() {
        for (int y = hole_.minY; y < hole_.minY + hole_.sizeY; ++y) {
            for (int x = hole_.minX; x < hole_.minX + hole_.sizeX; ++x) set(x, y, Cell::Taken);
        }
        doors_.push_back(head_);
        set(head_ % w_, head_ / w_, Cell::Way);
    }

    // Stairs up: their foot and head clear, along a wall if they can, their foot not right at the door. In a hut too small
    // for that they may cross the way in, never the cell inside the door.
    bool stairs() {
        if (climb()) return true;
        const std::vector<Cell> before = cells_;
        for (size_t i = 0; i < cells_.size(); ++i) {
            if (cells_[i] == Cell::Way && std::find(doors_.begin(), doors_.end(), static_cast<int>(i)) == doors_.end()) cells_[i] = Cell::Free;
        }
        if (climb()) return true;
        cells_ = before;
        return false;
    }

    bool climb() {
        const TownRoomJson& kinds = townRoomAt(style_, "stairs");
        for (size_t k = 0; kinds.is_array() && k < kinds.size(); ++k) {
            const std::string name = kinds[k].is_string() ? kinds[k].get<std::string>() : std::string();
            if (defs_.find("Things", name) == nullptr) continue;
            std::vector<Try> tries;
            for (int rot = 0; rot < 4; ++rot) {
                const CellRect r = footprint(name, 0, 0, rot);
                for (int y = 0; y + r.sizeY <= h_; ++y) {
                    for (int x = 0; x + r.sizeX <= w_; ++x) {
                        const bool alongY = rot % 2 == 0;
                        const bool wall = alongY ? x == 0 || x + r.sizeX == w_ : y == 0 || y + r.sizeY == h_;
                        const CellPos foot = stairEnd(CellRect{x, y, r.sizeX, r.sizeY, 0}, rot, false);
                        int near = 0;
                        for (const int d : doors_) near = std::max(near, 4 - std::abs(d % w_ - foot.x) - std::abs(d / w_ - foot.y));
                        tries.push_back({x, y, rot, (wall ? 0 : 60) + std::max(0, near) * 6 + static_cast<int64_t>(chance(x, y, rot) % 5)});
                    }
                }
            }
            std::sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.cost != b.cost ? a.cost < b.cost : std::pair(a.y, a.x) < std::pair(b.y, b.x); });
            for (const Try& t : tries) {
                const CellRect r = footprint(name, t.x, t.y, t.rot);
                const CellPos foot = stairEnd(r, t.rot, false), head = stairEnd(r, t.rot, true);
                if (at(foot.x, foot.y) == Cell::Taken || !in(head.x, head.y) || !openAbove(r, head)) continue;
                const Cell was = at(foot.x, foot.y);
                set(foot.x, foot.y, Cell::Way);
                if (!put(name, t.x, t.y, t.rot)) {
                    set(foot.x, foot.y, was);
                    continue;
                }
                out_.back().stairs = true;
                hole_ = r;
                head_ = head.y * w_ + head.x;
                return true;
            }
        }
        return false;
    }

    // The cell one steps onto them from (`up` false), or off them at the top.
    static CellPos stairEnd(const CellRect& r, int rot, bool up) {
        const bool far = (rot == 0 || rot == 1) == up;
        if (rot % 2 == 0) return CellPos{r.minX, far ? r.minY + r.sizeY : r.minY - 1, 0};
        return CellPos{far ? r.minX + r.sizeX : r.minX - 1, r.minY, 0};
    }

    // With this hole in the floor above, every cell of it can still be walked to from the head of the stairs.
    bool openAbove(const CellRect& hole, CellPos head) {
        std::vector<Cell> now(cells_.size(), Cell::Free);
        std::vector<int> doors{head.y * w_ + head.x};
        std::swap(cells_, now);
        std::swap(doors_, doors);
        for (int y = hole.minY; y < hole.minY + hole.sizeY; ++y) {
            for (int x = hole.minX; x < hole.minX + hole.sizeX; ++x) set(x, y, Cell::Taken);
        }
        const bool open = walkable({});
        std::swap(cells_, now);
        std::swap(doors_, doors);
        return open;
    }

    void sleep(int beds) {
        const TownRoomJson& bedText = townRoomAt(style_, "bed");
        const std::string bed = bedText.is_string() ? bedText.get<std::string>() : std::string("Bed");
        for (int i = 0; i < beds; ++i) {
            // With a gap to the next bed as long as there is room, then side by side.
            if (!wall(bed, 1) && !wall(bed, 0)) break;
            if (storey_ > 0) --left_;
        }
    }

    // What stands on this floor by the style's lists.
    const TownRoomJson& listHere() const {
        const TownRoomJson& own = townRoomAt(townRoomAt(style_, "furnish"), ask_.purpose.c_str());
        if (storey_ == 0) return own.is_array() ? own : townRoomAt(townRoomAt(style_, "furnish"), ask_.kind.c_str());
        const TownRoomJson& up = townRoomAt(townRoomAt(townRoomAt(style_, "purposes"), ask_.purpose.c_str()), "upstairs");
        return up.is_array() && !up.empty() ? up[std::min(up.size(), static_cast<size_t>(storey_)) - 1] : up;
    }

    void furnish() {
        const TownRoomJson& list = listHere();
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
    }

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
        const Def* def = defs_.find("Things", name);
        return def != nullptr && def->flag("building.counter") ? "Middle" : "Wall";  // served over: room on both its sides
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
        // Served over: one stands behind it and one before it, so nothing else comes there.
        const Def* def = defs_.find("Things", name);
        std::vector<std::pair<int, int>> ways;
        for (int i = 0; def != nullptr && def->flag("building.counter") && i < (rot % 2 == 0 ? r.sizeX : r.sizeY); ++i) {
            for (const bool far : {false, true}) {
                ways.push_back(rot % 2 == 0 ? std::pair(r.minX + i, far ? r.minY + r.sizeY : r.minY - 1) : std::pair(far ? r.minX + r.sizeX : r.minX - 1, r.minY + i));
            }
        }
        if (std::any_of(ways.begin(), ways.end(), [&](const std::pair<int, int>& c) { return at(c.first, c.second) == Cell::Taken; })) return false;
        const std::vector<Cell> before = cells_;
        for (const auto& [wx, wy] : ways) set(wx, wy, Cell::Way);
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
        out_.push_back(TownRoomPiece{name, CellPos{x0_ + x, y0_ + y, storey_}, static_cast<Rot4>(rot)});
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
        if (const Def* def = defs_.find("Things", name); def == nullptr || !def->flag("building.counter")) hearts_.push_back(rects_.back());
        return true;
    }

    // At a table or a fire, looking at it.
    bool seat(const std::string& name) {
        std::vector<Try> tries;
        // A loom or a potter's wheel without its stool comes first: before its front, looking at it.
        for (size_t i = 0; i < out_.size(); ++i) {
            const Def* def = defs_.find("Things", out_[i].thing);
            if (def == nullptr || out_[i].cell.level != storey_ || !def->flag("building.workSeat")) continue;
            const int rot = static_cast<int>(out_[i].rot);
            const CellRect r = footprint(out_[i].thing, out_[i].cell.x - x0_, out_[i].cell.y - y0_, rot);
            const int fx = -kTownRoomBackX[rot], fy = -kTownRoomBackY[rot];
            const int x = fx != 0 ? (fx > 0 ? r.minX + r.sizeX : r.minX - 1) : r.minX + (r.sizeX - 1) / 2;
            const int y = fy != 0 ? (fy > 0 ? r.minY + r.sizeY : r.minY - 1) : r.minY + (r.sizeY - 1) / 2;
            if (at(x, y) == Cell::Free && put(name, x, y, (rot + 2) % 4)) return true;
        }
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
    int storey_ = 0;
    int left_ = 0;                  // beds still to find room for upstairs
    CellRect hole_;                 // in the floor above, over the stairs
    int head_ = 0;                  // the cell there one steps off them at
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

int townStoreysOf(const std::string& styleJson, const std::string& purpose) {
    const TownRoomJson style = TownRoomJson::parse(styleJson, nullptr, false);
    const TownRoomJson& n = townRoomAt(townRoomAt(townRoomAt(style, "purposes"), purpose.c_str()), "storeys");
    return n.is_number() ? std::clamp(static_cast<int>(n.get<double>()), 1, Construction::kWallStoreys) : 1;
}

int townTopLevel(const Map& map, const CellRect& house) {
    int top = house.level;
    if (house.level >= Map::kLevels || house.sizeX < 3 || house.sizeY < 3) return top;
    // Stairs may come up through one corner of the room, never through two.
    while (top + 1 < Map::kLevels) {
        const CellPos a{house.minX + 1, house.minY + 1, top + 1}, b{house.minX + house.sizeX - 2, house.minY + house.sizeY - 2, top + 1};
        if (!(map.inBounds(a) && map.upperFloor(a)) && !(map.inBounds(b) && map.upperFloor(b))) break;
        ++top;
    }
    return top;
}

bool townOver(const CellRect& rect, CellPos c) { return Map::footLevel(c.level) == rect.level && rect.contains(CellPos{c.x, c.y, rect.level}); }

}  // namespace colony
