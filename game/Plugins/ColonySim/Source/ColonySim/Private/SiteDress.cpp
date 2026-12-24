#include "ColonySim/SiteDress.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

enum class DressWhere : uint8_t { WallFoot, Corner, Floor, Beside, WallFace, WallRun, OuterRun, Ceiling, Beam, RoofSkin };

struct DressRule {
    std::vector<std::string> pieces;
    DressWhere where = DressWhere::Floor;
    std::vector<std::string> beside;  // Beside: next to one of these buildings
    float chance = 0.0f;              // for each cell (Floor), side (WallFoot, WallFace, Beside) or corner
    float patch = 0.0f;               // metres: comes in patches about this big instead of evenly; 0: evenly
    float scaleLo = 1.0f;
    float scaleHi = 1.0f;
    float heightLo = 0.0f;            // WallFace: the piece's top edge
    float heightHi = 0.0f;
    bool under = false;               // may lie under furniture too (stains)
    // WallRun, OuterRun: how a run ends on its left and right, as one looks at the wall. An empty name: the plain piece.
    std::string stop[2];              // where the wall ends or a door is
    std::string inner[2];             // against a wall coming towards the onlooker
    std::string outer[2];             // OuterRun: round the corner of the building
    std::string door;                 // OuterRun: over a door
    int least = 1;                    // WallRun: no run shorter than this
    // Beam
    std::string end;                  // from the wall to the middle of the first cell
    int every = 3;                    // metres from one to the next
    int longest = 9;
    float open = 0.0f;                // how much of it is still there where the roof is gone: ribs, slabs along the walls
    // RoofSkin
    std::string edge;                 // its outer side to the north
    std::string corner;               // outer sides to the north and east
    std::string hollow;               // only the corner to the north-east is outside
};

// North, east, south, west: the wall is on that side.
constexpr int kDressDx[4] = {0, 1, 0, -1};
constexpr int kDressDy[4] = {1, 0, -1, 0};
constexpr float kDressYaw[4] = {0.0f, -90.0f, 180.0f, 90.0f};

uint64_t dressMix(uint64_t seed, int x, int y, size_t rule, int side) {
    uint64_t h = splitMix64(seed ^ 0x5D7E55ULL);
    h = splitMix64(h ^ static_cast<uint32_t>(x));
    h = splitMix64(h ^ static_cast<uint32_t>(y));
    return splitMix64(h ^ (static_cast<uint64_t>(rule) * 8 + static_cast<uint64_t>(side)));
}

// Smooth noise, 0 to 1, over cells of `size` metres.
float dressNoise(uint64_t seed, size_t rule, float x, float y, float size) {
    const float u = x / size;
    const float v = y / size;
    const int x0 = static_cast<int>(std::floor(u));
    const int y0 = static_cast<int>(std::floor(v));
    const auto at = [&](int i, int j) { return static_cast<float>(dressMix(seed, i, j, rule, 7) >> 40) / 16777216.0f; };
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float a = ease(u - static_cast<float>(x0));
    const float b = ease(v - static_cast<float>(y0));
    const float low = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * a;
    const float high = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * a;
    return low + (high - low) * b;
}

void dressReadList(const Def& rules, const std::string& list, bool nested, std::vector<DressRule>& out) {
    const Def* def = &rules;
    for (size_t i = 0; i < def->count(list.c_str()); ++i) {
        const std::string at = list + "." + std::to_string(i) + ".";
        const auto path = [&](const char* name) { return at + name; };
        if (const std::string style = def->text(path("style").c_str()); !style.empty()) {
            if (!nested) {  // a style holds rules, not other styles
                dressReadList(rules, "styles." + style, true, out);
            }
            continue;
        }
        DressRule r;
        const std::string pieces = path("pieces");
        for (size_t p = 0; p < def->count(pieces.c_str()); ++p) {
            r.pieces.push_back(def->textAt(pieces.c_str(), p));
        }
        const std::string beside = path("beside");
        for (size_t p = 0; p < def->count(beside.c_str()); ++p) {
            r.beside.push_back(def->textAt(beside.c_str(), p));
        }
        const std::string where = def->text(path("where").c_str());
        r.where = where == "wallFoot" ? DressWhere::WallFoot
                  : where == "corner" ? DressWhere::Corner
                  : where == "beside" ? DressWhere::Beside
                  : where == "wallFace" ? DressWhere::WallFace
                  : where == "wallRun"  ? DressWhere::WallRun
                  : where == "outerRun" ? DressWhere::OuterRun
                  : where == "ceiling"  ? DressWhere::Ceiling
                  : where == "beam"     ? DressWhere::Beam
                  : where == "roofSkin" ? DressWhere::RoofSkin
                                        : DressWhere::Floor;
        for (size_t side = 0; side < 2; ++side) {
            r.stop[side] = def->textAt(path("stop").c_str(), side);
            r.inner[side] = def->textAt(path("inner").c_str(), side);
            r.outer[side] = def->textAt(path("outer").c_str(), side);
        }
        r.door = def->text(path("door").c_str());
        r.least = std::max(1, static_cast<int>(def->integer(path("least").c_str(), 1)));
        r.end = def->text(path("end").c_str());
        r.every = std::max(1, static_cast<int>(def->integer(path("every").c_str(), 3)));
        r.longest = std::max(1, static_cast<int>(def->integer(path("longest").c_str(), 9)));
        r.open = static_cast<float>(def->number(path("open").c_str()));
        r.edge = def->text(path("edge").c_str());
        r.corner = def->text(path("corner").c_str());
        r.hollow = def->text(path("hollow").c_str());
        r.chance = static_cast<float>(def->number(path("chance").c_str(), 1.0));
        r.patch = static_cast<float>(def->number(path("patch").c_str()));
        r.scaleLo = static_cast<float>(def->numberAt(path("scale").c_str(), 0, 1.0));
        r.scaleHi = static_cast<float>(def->numberAt(path("scale").c_str(), 1, 1.0));
        // A mark on a wall hangs from its top edge; pipes, beams and ceilings are modelled at their own height.
        const double usual = r.where == DressWhere::WallFace ? 1.6 : 0.0;
        r.heightLo = static_cast<float>(def->numberAt(path("height").c_str(), 0, usual));
        r.heightHi = static_cast<float>(def->numberAt(path("height").c_str(), 1, usual));
        r.under = def->flag(path("under").c_str());
        if (!r.pieces.empty()) {
            out.push_back(std::move(r));
        }
    }
}

std::vector<DressRule> dressRules(const DefDatabase& defs, const std::string& kind) {
    std::vector<DressRule> out;
    if (const Def* def = defs.find("Rules", "SiteDressRules")) {
        dressReadList(*def, "kinds." + kind, false, out);
        if (out.empty()) {
            dressReadList(*def, "styles." + kind, true, out);
        }
    }
    return out;
}

// The rules that look further than one cell and its neighbours: runs along walls, beams, ceilings and a building's skin.
class DressStructure {
public:
    DressStructure(const CellRect& area, uint64_t seed, const SiteDressSight& sight, float reach, std::vector<SiteDressPiece>& out)
        : area_(area), seed_(seed), sight_(sight), reach_(reach), out_(out) {}

    void lay(const DressRule& r, size_t index) {
        // One cell more all round: the outside of a wall at the edge.
        for (int y = area_.minY - 1; y <= area_.minY + area_.sizeY; ++y) {
            for (int x = area_.minX - 1; x <= area_.minX + area_.sizeX; ++x) {
                switch (r.where) {
                    case DressWhere::WallRun:
                    case DressWhere::OuterRun:
                        for (int side = 0; side < 4; ++side) {
                            run(r, index, x, y, side);
                        }
                        break;
                    case DressWhere::Ceiling: ceiling(r, index, x, y); break;
                    case DressWhere::Beam: beam(r, index, x, y); break;
                    case DressWhere::RoofSkin: skin(r, index, x, y); break;
                    default: break;
                }
            }
        }
    }

private:
    bool floor(int x, int y) const {
        const SiteDressCell c = sight_.cell(x, y);
        return c == SiteDressCell::Floor || c == SiteDressCell::Taken;
    }
    bool joined(int x, int y) const {  // a wall, or a door in one
        const SiteDressCell c = sight_.cell(x, y);
        return c == SiteDressCell::Wall || c == SiteDressCell::Door;
    }
    bool roofed(int x, int y) const { return sight_.roofed && floor(x, y) && sight_.roofed(x, y); }
    // Under the building's roof: its roofed floors and the walls and doors round them.
    bool covered(int x, int y) const {
        if (roofed(x, y)) {
            return true;
        }
        if (!joined(x, y)) {
            return false;
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (roofed(x + dx, y + dy)) {
                    return true;
                }
            }
        }
        return false;
    }

    void put(const DressRule& r, const std::string& mesh, float x, float y, float yaw, bool overhead) {
        if (mesh.empty()) {
            return;
        }
        SiteDressPiece p;
        p.mesh = mesh;
        p.x = x;
        p.y = y;
        p.z = r.heightLo;
        p.yaw = yaw;
        p.overhead = overhead;
        out_.push_back(std::move(p));
    }
    const std::string& any(const DressRule& r, Rng& rng) const { return r.pieces[rng.below(static_cast<uint32_t>(r.pieces.size()))]; }

    bool outside(int x, int y) const { return !floor(x, y) && !joined(x, y); }
    // The last bit of a broken wall, open on three sides or four: no skin holds on to that.
    bool stump(int x, int y) const {
        int open = 0;
        for (int side = 0; side < 4; ++side) {
            open += outside(x + kDressDx[side], y + kDressDy[side]) ? 1 : 0;
        }
        return open >= 3;
    }

    // The wall on that side of the cell can carry a run: whole across the cell, so nothing would hang in the air past its end.
    bool carries(const DressRule& r, int x, int y, int side) const {
        const int wx = x + kDressDx[side];
        const int wy = y + kDressDy[side];
        if (sight_.cell(wx, wy) != SiteDressCell::Wall) {
            return false;
        }
        if (r.where == DressWhere::OuterRun) {
            return sight_.cell(x, y) == SiteDressCell::Outside && !stump(wx, wy);
        }
        const int rx = kDressDy[side];
        const int ry = -kDressDx[side];
        return floor(x, y) && joined(wx + rx, wy + ry) && joined(wx - rx, wy - ry);
    }

    // The piece for that end of a run; empty for the plain one.
    std::string endOf(const DressRule& r, int x, int y, int side, int which) const {
        // Left (0) or right, looking at the wall in the game: Unreal's y runs to the right of its x, so facing north east is left.
        const int way = which == 0 ? 1 : -1;
        const int ax = kDressDy[side] * way;
        const int ay = -kDressDx[side] * way;
        const size_t w = static_cast<size_t>(which);
        if (sight_.cell(x + ax, y + ay) == SiteDressCell::Wall) {
            return r.inner[w].empty() ? r.stop[w] : r.inner[w];
        }
        if (r.where == DressWhere::OuterRun) {
            const int wx = x + kDressDx[side];
            const int wy = y + kDressDy[side];
            if (joined(wx + ax, wy + ay)) {
                return {};  // a door: the skin goes on over it
            }
            if (joined(wx + kDressDx[side], wy + kDressDy[side])) {
                return r.outer[w];
            }
        }
        return r.stop[w];
    }

    void run(const DressRule& r, size_t index, int x, int y, int side) {
        const float yaw = kDressYaw[side];
        const auto atWall = [&](int cx, int cy, const std::string& mesh) {
            put(r, mesh, static_cast<float>(cx) + 0.5f + static_cast<float>(kDressDx[side]) * reach_, static_cast<float>(cy) + 0.5f + static_cast<float>(kDressDy[side]) * reach_, yaw, false);
        };
        if (r.where == DressWhere::OuterRun && !r.door.empty() && sight_.cell(x, y) == SiteDressCell::Outside &&
            sight_.cell(x + kDressDx[side], y + kDressDy[side]) == SiteDressCell::Door) {
            atWall(x, y, r.door);
        }
        const int rx = kDressDy[side];
        const int ry = -kDressDx[side];
        if (!carries(r, x, y, side) || carries(r, x - rx, y - ry, side)) {
            return;  // not where one starts
        }
        int length = 1;
        while (length < 512 && carries(r, x + rx * length, y + ry * length, side)) {
            ++length;
        }
        Rng whole(dressMix(seed_, x, y, index, side));
        if (length < r.least || whole.unit() >= r.chance) {
            return;
        }
        for (int i = 0; i < length; ++i) {
            const int cx = x + rx * i;
            const int cy = y + ry * i;
            std::string mesh = i == 0 ? endOf(r, cx, cy, side, 1) : std::string();
            if (mesh.empty() && i == length - 1) {
                mesh = endOf(r, cx, cy, side, 0);
            }
            if (mesh.empty()) {
                Rng rng(dressMix(seed_, cx, cy, index, side + 4));
                mesh = any(r, rng);
            }
            atWall(cx, cy, mesh);
        }
    }

    bool byWall(int x, int y) const {
        for (int side = 0; side < 4; ++side) {
            if (sight_.cell(x + kDressDx[side], y + kDressDy[side]) == SiteDressCell::Wall) {
                return true;
            }
        }
        return false;
    }

    void ceiling(const DressRule& r, size_t index, int x, int y) {
        const bool whole = covered(x, y);
        if (!whole && !(r.open > 0.0f && floor(x, y) && byWall(x, y))) {
            return;
        }
        Rng rng(dressMix(seed_, x, y, index, 0));
        if (rng.unit() < (whole ? r.chance : r.open)) {
            const std::string& mesh = any(r, rng);
            put(r, mesh, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, 90.0f * static_cast<float>(rng.below(4)), true);
        }
    }

    bool spans(const DressRule& r, int x, int y) const { return r.open > 0.0f ? floor(x, y) : roofed(x, y); }

    // How many floor cells lie from here on that way before something else does.
    int stretch(const DressRule& r, int x, int y, int dx, int dy, int most) const {
        int n = 0;
        while (n <= most && spans(r, x + dx * (n + 1), y + dy * (n + 1))) {
            ++n;
        }
        return n;
    }

    // From wall to wall the short way across a room, `every` metres apart.
    void beam(const DressRule& r, size_t index, int x, int y) {
        if (!spans(r, x, y)) {
            return;
        }
        for (int axis = 0; axis < 2; ++axis) {
            const int ax = axis == 0 ? 1 : 0;
            const int ay = 1 - ax;
            if (spans(r, x - ax, y - ay)) {
                continue;  // it starts at the wall
            }
            const int span = stretch(r, x, y, ax, ay, r.longest) + 1;
            const int before = stretch(r, x, y, -ay, -ax, 64);
            int across = 0;  // the room's other way, where it is longest
            for (int i = 0; i < span; ++i) {
                const int cx = x + ax * i;
                const int cy = y + ay * i;
                across = std::max(across, stretch(r, cx, cy, -ay, -ax, 64) + stretch(r, cx, cy, ay, ax, 64) + 1);
            }
            if (span > r.longest || span > across || (span == across && axis != 0) || before % r.every != r.every / 2) {
                continue;
            }
            const int side = axis == 0 ? 3 : 2;  // the wall it starts from: west or south
            const int ex = x + ax * (span - 1);
            const int ey = y + ay * (span - 1);
            DressRule wall = r;
            wall.where = DressWhere::WallRun;
            if (!carries(wall, x, y, side) || !carries(wall, ex, ey, side - 2)) {
                continue;  // a door, or nothing to rest on
            }
            Rng rng(dressMix(seed_, x, y, index, axis));
            if (rng.unit() >= (roofed(x, y) ? r.chance : r.open)) {
                continue;
            }
            const float mx = static_cast<float>(x) + 0.5f;
            const float my = static_cast<float>(y) + 0.5f;
            const float far = static_cast<float>(span - 1) + reach_;
            put(r, r.end, mx - static_cast<float>(ax) * reach_, my - static_cast<float>(ay) * reach_, kDressYaw[side], true);
            put(r, r.end, mx + static_cast<float>(ax) * far, my + static_cast<float>(ay) * far, kDressYaw[side - 2], true);
            for (int i = 0; i + 1 < span; ++i) {
                const float along = static_cast<float>(i) + 0.5f;
                put(r, any(r, rng), mx + static_cast<float>(ax) * along, my + static_cast<float>(ay) * along, kDressYaw[side], true);
            }
        }
    }

    // The roof of a ship: over its roofed rooms, and as a torn rim along the outer walls of rooms that lost theirs.
    void skin(const DressRule& r, size_t index, int x, int y) {
        if (!floor(x, y) && !joined(x, y)) {
            return;
        }
        const bool whole = covered(x, y);
        if ((!whole && !joined(x, y)) || stump(x, y)) {
            return;
        }
        const auto outSide = [&](int side) { return outside(x + kDressDx[side % 4], y + kDressDy[side % 4]); };
        const float mx = static_cast<float>(x) + 0.5f;
        const float my = static_cast<float>(y) + 0.5f;
        for (int side = 0; side < 4; ++side) {
            if (outSide(side) && outSide(side + 1)) {
                return put(r, r.corner, mx, my, kDressYaw[side], true);
            }
        }
        for (int side = 0; side < 4; ++side) {
            if (outSide(side)) {
                return put(r, r.edge, mx, my, kDressYaw[side], true);
            }
        }
        for (int side = 0; side < 4; ++side) {
            const int turn = (side + 1) % 4;
            if (outside(x + kDressDx[side] + kDressDx[turn], y + kDressDy[side] + kDressDy[turn])) {
                return put(r, r.hollow, mx, my, kDressYaw[side], true);
            }
        }
        if (whole) {
            Rng rng(dressMix(seed_, x, y, index, 0));
            put(r, any(r, rng), mx, my, 0.0f, true);
        }
    }

    const CellRect& area_;
    uint64_t seed_;
    const SiteDressSight& sight_;
    float reach_;
    std::vector<SiteDressPiece>& out_;
};

bool dressIsStructure(DressWhere where) {
    return where == DressWhere::WallRun || where == DressWhere::OuterRun || where == DressWhere::Ceiling || where == DressWhere::Beam || where == DressWhere::RoofSkin;
}

}  // namespace

std::vector<SiteDressPiece> dressSite(const DefDatabase& defs, const std::string& kind, const CellRect& area, uint64_t seed, const SiteDressSight& sight) {
    std::vector<SiteDressPiece> out;
    const std::vector<DressRule> rules = dressRules(defs, kind);
    // From the middle of a floor cell to the face of the wall in the next cell.
    const float reach = 0.5f + (1.0f - std::clamp(sight.wallThickness, 0.05f, 1.0f)) * 0.5f;
    for (int y = area.minY; y < area.minY + area.sizeY; ++y) {
        for (int x = area.minX; x < area.minX + area.sizeX; ++x) {
            const SiteDressCell here = sight.cell(x, y);
            if (here != SiteDressCell::Floor && here != SiteDressCell::Taken) {
                continue;
            }
            const float cx = static_cast<float>(x) + 0.5f;
            const float cy = static_cast<float>(y) + 0.5f;
            for (size_t i = 0; i < rules.size(); ++i) {
                const DressRule& r = rules[i];
                if (dressIsStructure(r.where)) {
                    continue;
                }
                if (here == SiteDressCell::Taken && !r.under && r.where != DressWhere::WallFace) {
                    continue;
                }
                float chance = r.chance;
                if (r.patch > 0.0f) {
                    chance *= std::clamp((dressNoise(seed, i, cx, cy, r.patch) - 0.45f) * 5.0f, 0.0f, 1.0f);
                }
                const auto put = [&](Rng& rng, float px, float py, float pz, float yaw) {
                    SiteDressPiece p;
                    p.mesh = r.pieces[rng.below(static_cast<uint32_t>(r.pieces.size()))];
                    p.scale = rng.range(r.scaleLo, r.scaleHi);
                    p.x = px;
                    p.y = py;
                    p.z = pz;
                    p.yaw = yaw;
                    out.push_back(std::move(p));
                };
                if (r.where == DressWhere::Floor) {
                    Rng rng(dressMix(seed, x, y, i, 0));
                    if (rng.unit() < chance) {
                        const float px = cx + rng.range(-0.32f, 0.32f);
                        const float py = cy + rng.range(-0.32f, 0.32f);
                        put(rng, px, py, 0.0f, rng.range(0.0f, 360.0f));
                    }
                    continue;
                }
                for (int side = 0; side < 4; ++side) {
                    const int nx = x + kDressDx[side];
                    const int ny = y + kDressDy[side];
                    const float dx = static_cast<float>(kDressDx[side]);
                    const float dy = static_cast<float>(kDressDy[side]);
                    const SiteDressCell next = sight.cell(nx, ny);
                    if (r.where == DressWhere::Beside) {
                        if (next != SiteDressCell::Taken || std::find(r.beside.begin(), r.beside.end(), sight.thing(nx, ny)) == r.beside.end()) {
                            continue;
                        }
                    } else if (next != SiteDressCell::Wall) {
                        continue;
                    }
                    Rng rng(dressMix(seed, x, y, i, side));
                    if (rng.unit() >= chance) {
                        continue;
                    }
                    if (r.where == DressWhere::Corner) {
                        // The corner with the next side round (north and east, east and south, ...).
                        const int turn = (side + 1) % 4;
                        if (sight.cell(x + kDressDx[turn], y + kDressDy[turn]) != SiteDressCell::Wall) {
                            continue;
                        }
                        put(rng, cx + (dx + static_cast<float>(kDressDx[turn])) * reach, cy + (dy + static_cast<float>(kDressDy[turn])) * reach, 0.0f, kDressYaw[side]);
                    } else if (r.where == DressWhere::WallFace) {
                        const float along = rng.range(-0.3f, 0.3f);
                        put(rng, cx + dx * reach + dy * along, cy + dy * reach + dx * along, rng.range(r.heightLo, r.heightHi), kDressYaw[side]);
                    } else if (r.where == DressWhere::Beside) {
                        const float along = rng.range(-0.3f, 0.3f);
                        const float out2 = rng.range(0.1f, 0.35f);
                        put(rng, cx + dx * out2 + dy * along, cy + dy * out2 + dx * along, 0.0f, kDressYaw[side] + rng.range(-25.0f, 25.0f));
                    } else {
                        put(rng, cx + dx * reach, cy + dy * reach, 0.0f, kDressYaw[side]);
                    }
                }
            }
        }
    }
    DressStructure structure(area, seed, sight, reach, out);
    for (size_t i = 0; i < rules.size(); ++i) {
        if (dressIsStructure(rules[i].where)) {
            structure.lay(rules[i], i);
        }
    }
    return out;
}

std::vector<SiteDressPiece> dressSite(const Sim& sim, const Site& site) {
    const Map& map = sim.map();
    const auto defAt = [&](int x, int y) -> const Def* {
        const CellPos c{x, y, 0};
        const Entity e = map.inBounds(c) ? map.buildingAt(c) : kNoEntity;
        const Thing* thing = e != kNoEntity ? sim.things().registry().try_get<Thing>(e) : nullptr;
        return thing != nullptr ? &sim.defs().get(thing->def) : nullptr;
    };
    SiteDressSight sight;
    sight.cell = [&](int x, int y) {
        const CellPos c{x, y, 0};
        if (!map.inBounds(c)) {
            return SiteDressCell::Outside;
        }
        if (const Def* def = defAt(x, y)) {
            if (def->text("thingClass") == "Building_Door") {
                return SiteDressCell::Door;
            }
            if (def->has("visual.link") && def->number("fillPercent") > 0.9) {  // not a fence: marks would hang in the air
                return SiteDressCell::Wall;
            }
            if (def->flag("building.hangsFromCeiling")) {  // the floor under a lamp is free
                return sim.floors().at(c).valid() ? SiteDressCell::Floor : SiteDressCell::Outside;
            }
            return SiteDressCell::Taken;
        }
        // Only on a laid floor: outside it the land draws its own leaves and stones.
        return sim.floors().at(c).valid() ? SiteDressCell::Floor : SiteDressCell::Outside;
    };
    sight.thing = [&](int x, int y) {
        const Def* def = defAt(x, y);
        return def != nullptr ? def->defName() : std::string();
    };
    sight.roofed = [&](int x, int y) {
        const CellPos c{x, y, 0};
        return map.inBounds(c) && map.roof(c) != Roof::None;
    };
    if (const Def* wall = sim.defs().find("Things", "Wall")) {
        sight.wallThickness = static_cast<float>(wall->number("visual.link.thickness", 0.25));
    }
    return dressSite(sim.defs(), site.kind, site.rect, site.seed, sight);
}

}  // namespace colony
