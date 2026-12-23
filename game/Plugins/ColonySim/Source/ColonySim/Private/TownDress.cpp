// The looks of a faction's town by rules (docs/design/faction-towns.md).
#include "ColonySim/TownDress.h"

#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Towns.h"

#include <algorithm>
#include <cmath>
#include <utility>

// The sim builds without exceptions, so the JSON library must not throw (see Replay.cpp).
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using TownDressJson = nlohmann::json;

const TownDressJson& townDressAt(const TownDressJson& j, const std::string& key) {
    static const TownDressJson none;
    if (!j.is_object()) {
        return none;
    }
    const auto it = j.find(key);
    return it != j.end() ? *it : none;
}
// The kind's own entry, or the one for every kind.
const TownDressJson& townDressFor(const TownDressJson& j, const std::string& kind) {
    const TownDressJson& own = townDressAt(j, kind);
    return own.is_null() ? townDressAt(j, "default") : own;
}
std::string townDressText(const TownDressJson& j, const std::string& key) {
    const TownDressJson& v = townDressAt(j, key);
    return v.is_string() ? v.get<std::string>() : std::string();
}
float townDressNum(const TownDressJson& j, const std::string& key, float fallback) {
    const TownDressJson& v = townDressAt(j, key);
    return v.is_number() ? v.get<float>() : fallback;
}

uint64_t townDressHash(uint64_t seed, const std::string& text, uint64_t salt) {
    uint64_t h = splitMix64(seed ^ salt);
    for (const char c : text) {
        h = splitMix64(h ^ static_cast<uint64_t>(static_cast<unsigned char>(c)));
    }
    return h;
}
uint64_t townDressRoll(uint64_t seed, int x, int y, uint64_t salt) {
    return splitMix64(seed ^ salt ^ (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) ^ static_cast<uint32_t>(y));
}
float townDressShare(uint64_t roll) { return static_cast<float>(roll >> 40) / 16777216.0f; }

const TownDressJson& townDressPick(const TownDressJson& list, uint64_t roll) {
    static const TownDressJson none;
    if (!list.is_array() || list.empty()) {
        return none;
    }
    float total = 0.0f;
    for (const TownDressJson& e : list) total += townDressNum(e, "weight", 1.0f);
    float at = townDressShare(roll) * total;
    for (const TownDressJson& e : list) {
        at -= townDressNum(e, "weight", 1.0f);
        if (at < 0.0f) return e;
    }
    return list.back();
}

const TownDressJson& townDressFace(const TownDressJson& dress, const std::string& kind, uint64_t seed, const std::string& plot) {
    return townDressPick(townDressFor(townDressAt(dress, "faces"), kind), townDressHash(seed, plot, 0x66616365ULL));
}

// One of a list of names.
std::string townDressName(const TownDressJson& list, uint64_t roll) {
    if (!list.is_array() || list.empty()) {
        return std::string();
    }
    const TownDressJson& e = list[static_cast<size_t>(roll % list.size())];
    return e.is_string() ? e.get<std::string>() : std::string();
}

// A side of a building: the way out of it, and the yaw of a piece whose front looks that way.
struct TownDressSide {
    int outX, outY;    // out of the building
    int leftX, leftY;  // to the left as one looks at the side from outside, in cells. On screen east is to the left of south.
    float yaw;
};
constexpr TownDressSide kTownDressSides[4] = {{0, -1, 1, 0, 0.0f}, {1, 0, 0, 1, 90.0f}, {0, 1, -1, 0, 180.0f}, {-1, 0, 0, -1, 270.0f}};  // S E N W

constexpr float kTownDressFace = 0.125f;  // from the middle of a wall's cell to its face

class TownDresser {
public:
    TownDresser(const TownDressJson& dress, const TownDressPlan& plan, const TownDressSight& sight) : dress_(dress), plan_(plan), sight_(sight) {}

    std::vector<SiteDressPiece> run() {
        for (const TownDressHouse& h : plan_.houses) {
            if (h.rect.sizeX >= 3 && h.rect.sizeY >= 3) {
                walls(h);
                roof(h);
                awnings(h);
                crown(h);
                lines(h);
                inside(h);
            }
        }
        rampart();
        ground();
        return std::move(out_);
    }

private:
    void put(const std::string& mesh, float x, float y, float z, float yaw, bool overhead = false, float tall = 1.0f) {
        if (mesh.empty()) {
            return;
        }
        SiteDressPiece p;
        p.mesh = mesh;
        p.x = x;
        p.y = y;
        p.z = z;
        p.yaw = yaw;
        p.overhead = overhead;
        p.tall = tall;
        out_.push_back(std::move(p));
    }

    // The cell at step `i` along side `s` of a rect, from its left end as seen from outside.
    static CellPos cellOn(const CellRect& r, int s, int i) {
        const int x1 = r.minX + r.sizeX - 1, y1 = r.minY + r.sizeY - 1;
        switch (s) {
            case 0: return CellPos{x1 - i, r.minY, 0};
            case 1: return CellPos{x1, y1 - i, 0};
            case 2: return CellPos{r.minX + i, y1, 0};
            default: return CellPos{r.minX, r.minY + i, 0};
        }
    }
    static int lengthOf(const CellRect& r, int s) { return s % 2 == 0 ? r.sizeX : r.sizeY; }

    void onFace(const std::string& mesh, CellPos c, int s, float z = 0.0f) {
        const TownDressSide& side = kTownDressSides[s];
        put(mesh, static_cast<float>(c.x) + 0.5f + static_cast<float>(side.outX) * kTownDressFace,
            static_cast<float>(c.y) + 0.5f + static_cast<float>(side.outY) * kTownDressFace, z, side.yaw);
    }

    bool besideDoor(CellPos c, int s) const {
        const TownDressSide& side = kTownDressSides[s];
        return sight_.door(c.x + side.leftX, c.y + side.leftY) || sight_.door(c.x - side.leftX, c.y - side.leftY);
    }
    // Where a house has its windows: the same metres outside and in.
    bool windowAt(const TownDressHouse& h, int s, int i) const {
        const int every = std::max(2, static_cast<int>(townDressNum(dress_, "windowEvery", 4.0f)));
        const int shift = static_cast<int>(townDressRoll(plan_.seed, h.rect.minX + s, h.rect.minY, 0x77696EULL) % static_cast<uint64_t>(every));
        return i % every == shift && i > 1 && i < lengthOf(h.rect, s) - 2 && !besideDoor(cellOn(h.rect, s, i), s);
    }

    void walls(const TownDressHouse& h) {
        const TownDressJson& face = townDressFace(dress_, h.kind, plan_.seed, h.id);
        const TownDressJson& pieces = townDressAt(face, "pieces");
        const std::string window = townDressText(face, "window");
        const std::string corner = townDressText(face, "corner");
        const std::string door = [&] {
            const TownDressJson& d = townDressFor(townDressAt(dress_, "door"), h.kind);
            return d.is_string() ? d.get<std::string>() : std::string();
        }();
        for (int s = 0; s < 4; ++s) {
            const int n = lengthOf(h.rect, s);
            for (int i = 0; i < n; ++i) {
                const CellPos c = cellOn(h.rect, s, i);
                if (sight_.door(c.x, c.y)) {
                    onFace(door, c, s);
                    continue;
                }
                if (!sight_.wall(c.x, c.y)) continue;
                if (i == 0) {
                    // Each corner once, on the side it is the left end of: the piece wraps round to the next side.
                    put(corner, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, 0.0f, kTownDressSides[s].yaw);
                }
                if (i == 0 || i == n - 1) continue;
                const uint64_t roll = townDressRoll(plan_.seed, c.x, c.y, 0x77616C6CULL);
                const bool beside = besideDoor(c, s);
                const bool win = !window.empty() && windowAt(h, s, i);
                onFace(win ? window : townDressName(pieces, roll), c, s);
                if (beside) extra("beside", c, s, 0x62657369ULL);
                if (win) extra("under", c, s, 0x756E6465ULL);
                if (win || beside) continue;
                extra("hang", c, s, 0x68616E67ULL);
                extra("foot", c, s, 0x666F6F74ULL);
            }
        }
    }

    void extra(const char* list, CellPos c, int s, uint64_t salt) {
        const TownDressJson& groups = townDressAt(dress_, list);
        if (!groups.is_array()) return;
        for (size_t g = 0; g < groups.size(); ++g) {
            const uint64_t roll = townDressRoll(plan_.seed, c.x, c.y, salt + g);
            if (townDressShare(roll) < townDressNum(groups[g], "chance", 0.0f)) {
                onFace(townDressName(townDressAt(groups[g], "pieces"), splitMix64(roll)), c, s);
                return;
            }
        }
    }

    // ---- roofs ----
    // A roof is laid from the outside in: a tile at `along` metres from the left end of a side and `in` metres from its
    // outer edge. It is there while the cell under it (the nearest one of the room, over a wall) is roofed.
    struct RoofSide {
        const CellRect* r;
        int s;
    };
    bool covered(const CellRect& r, float x, float y) const {
        const int cx = std::clamp(static_cast<int>(std::floor(x)), r.minX + 1, r.minX + r.sizeX - 2);
        const int cy = std::clamp(static_cast<int>(std::floor(y)), r.minY + 1, r.minY + r.sizeY - 2);
        return sight_.roofed(cx, cy);
    }
    void tile(const std::string& mesh, const RoofSide& on, float along, float in, float z, float turn = 0.0f, float tall = 1.0f) {
        const TownDressSide& side = kTownDressSides[on.s];
        const CellRect& r = *on.r;
        const float x0 = static_cast<float>(on.s == 0 || on.s == 1 ? r.minX + r.sizeX : r.minX);
        const float y0 = static_cast<float>(on.s == 1 || on.s == 2 ? r.minY + r.sizeY : r.minY);
        const float x = x0 - static_cast<float>(side.leftX) * along - static_cast<float>(side.outX) * in;
        const float y = y0 - static_cast<float>(side.leftY) * along - static_cast<float>(side.outY) * in;
        // The middle of the tile says which cell it lies over.
        if (covered(r, x - static_cast<float>(side.outX) * 0.5f, y - static_cast<float>(side.outY) * 0.5f)) {
            put(mesh, x, y, z, side.yaw + turn, true, tall);
        }
    }

    // Boards from the wall's top up to the slope: whole metres and a rest.
    void boards(const std::string& mesh, const RoofSide& on, float along, float up) {
        float z = kTownWallTop;
        for (; up >= 1.0f; up -= 1.0f, z += 1.0f) tile(mesh, on, along, kTownFillIn, z);
        if (up > 0.01f) tile(mesh, on, along, kTownFillIn, z, 0.0f, up);
    }

    void roof(const TownDressHouse& h) {
        const TownDressJson& look = townDressPick(townDressFor(townDressAt(dress_, "roofs"), h.kind), townDressHash(plan_.seed, h.id, 0x726F6F66ULL));
        const std::string kind = townDressText(look, "kind");
        const std::string set = townDressText(look, "set");
        const float rise = townDressNum(look, "rise", 0.5f);
        const CellRect& r = h.rect;
        if (kind == "Hip" || kind == "Gable") {
            // The long sides carry the ridge; a square one runs front to back.
            const bool alongX = r.sizeX > r.sizeY || (r.sizeX == r.sizeY && (h.facing == 'E' || h.facing == 'W'));
            const int half = (alongX ? r.sizeY : r.sizeX) / 2;
            const int length = alongX ? r.sizeX : r.sizeY;
            const float top = kTownWallTop + static_cast<float>(half) * rise;
            for (int s = 0; s < 4; ++s) {
                const RoofSide on{&r, s};
                const int n = lengthOf(r, s);
                const bool main = (s % 2 == 0) == alongX;
                if (kind == "Gable" && !main) {
                    // The end: boards up to the slope, a slanted one on top.
                    for (int i = 0; i < n; ++i) {
                        const int up = std::min(i, n - 1 - i);
                        const float mid = static_cast<float>(i) + 0.5f;
                        boards(set + "_Fill", on, mid, static_cast<float>(up) * rise);
                        tile(set + (i < half ? "_Tri_L" : "_Tri_R"), on, mid, kTownFillIn, kTownWallTop + static_cast<float>(up) * rise);
                    }
                    continue;
                }
                for (int k = 0; k < half; ++k) {
                    const float z = kTownWallTop + static_cast<float>(k) * rise;
                    const int cut = kind == "Hip" ? k : 0;
                    if (kind == "Hip") {
                        tile(set + "_Hip", on, static_cast<float>(k) + 0.5f, static_cast<float>(k), z);
                    } else {
                        tile(set + "_Verge_L", on, 0.0f, static_cast<float>(k), z);
                        tile(set + "_Verge_R", on, static_cast<float>(n), static_cast<float>(k), z);
                    }
                    const int from = kind == "Hip" ? cut + 1 : 0, to = kind == "Hip" ? n - cut - 1 : n;
                    for (int i = from; i < to; ++i) {
                        slope(set, on, static_cast<float>(i) + 0.5f, static_cast<float>(k), z);
                    }
                }
                for (int i = 0; i < n; ++i) {
                    tile(set + "_Eave", on, static_cast<float>(i) + 0.5f, 0.0f, kTownWallTop);
                }
                if (kind == "Hip") {
                    tile(set + "_EaveHip", on, 0.0f, 0.0f, kTownWallTop);
                } else {
                    tile(set + "_EaveVerge_L", on, 0.0f, 0.0f, kTownWallTop);
                    tile(set + "_EaveVerge_R", on, static_cast<float>(n), 0.0f, kTownWallTop);
                }
            }
            // The ridge, and what stands on its ends.
            const RoofSide on{&r, alongX ? 0 : 1};
            const int from = kind == "Hip" ? half : 0, to = kind == "Hip" ? length - half : length;
            for (int i = from; i < to; ++i) {
                tile(set + "_Ridge", on, static_cast<float>(i) + 0.5f, static_cast<float>(half), top);
            }
            const float end = kind == "Hip" ? 0.0f : kTownVerge;
            tile(set + "_Finial", on, static_cast<float>(from) - end, static_cast<float>(half), top, 90.0f);
            if (to > from) tile(set + "_Finial", on, static_cast<float>(to) + end, static_cast<float>(half), top, 270.0f);
        } else if (kind == "Shed") {
            // High over the front door, low at the back.
            const int front = h.facing == 'S' ? 0 : h.facing == 'E' ? 1 : h.facing == 'N' ? 2 : 3;
            const RoofSide back{&r, (front + 2) % 4};
            const int n = lengthOf(r, back.s), deep = lengthOf(r, (back.s + 1) % 4);
            for (int i = 0; i < n; ++i) {
                const float mid = static_cast<float>(i) + 0.5f;
                for (int k = 0; k < deep; ++k) slope(set, back, mid, static_cast<float>(k), kTownWallTop + static_cast<float>(k) * rise);
                tile(set + "_Eave", back, mid, 0.0f, kTownWallTop);
                tile(set + "_Top", back, mid, static_cast<float>(deep), kTownWallTop + static_cast<float>(deep) * rise);
                boards(set + "_Fill", RoofSide{&r, front}, mid, static_cast<float>(deep) * rise);
            }
            for (int k = 0; k < deep; ++k) {
                const float z = kTownWallTop + static_cast<float>(k) * rise;
                tile(set + "_Verge_L", back, 0.0f, static_cast<float>(k), z);
                tile(set + "_Verge_R", back, static_cast<float>(n), static_cast<float>(k), z);
                // The sides under the slope: on the one to the left of the back the low end is on the right.
                const RoofSide left{&r, (back.s + 1) % 4}, right{&r, (back.s + 3) % 4};
                const float a = static_cast<float>(deep - k) - 0.5f, b = static_cast<float>(k) + 0.5f;
                boards(set + "_Fill", left, a, static_cast<float>(k) * rise);
                boards(set + "_Fill", right, b, static_cast<float>(k) * rise);
                tile(set + "_Tri_R", left, a, kTownFillIn, z);
                tile(set + "_Tri_L", right, b, kTownFillIn, z);
            }
        } else if (kind == "Flat") {
            const RoofSide on{&r, 0};
            for (int y = 0; y < r.sizeY; ++y) {
                for (int x = 0; x < r.sizeX; ++x) {
                    tile(set + "_Flat", on, static_cast<float>(x) + 0.5f, static_cast<float>(y), kTownWallTop);
                    if (x > 1 && y > 1 && x < r.sizeX - 2 && y < r.sizeY - 2) onRoof(on, x, y, kTownWallTop);
                }
            }
            for (int s = 0; s < 4; ++s) {
                const RoofSide edge{&r, s};
                for (int i = 1; i < lengthOf(r, s) - 1; ++i) {
                    tile(set + "_Parapet", edge, static_cast<float>(i) + 0.5f, 0.0f, kTownWallTop);
                }
                tile(set + "_ParapetCorner", edge, 0.0f, 0.0f, kTownWallTop);
            }
            const TownDressJson& tops = townDressAt(dress_, "top");
            if (const std::string crown = townDressText(tops, h.kind); !crown.empty()) {
                const float cx = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f, cy = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f;
                if (covered(r, cx, cy)) {
                    put(crown, cx, cy, kTownWallTop, h.facing == 'S' ? 0.0f : h.facing == 'E' ? 90.0f : h.facing == 'N' ? 180.0f : 270.0f, true);
                }
            }
        }
    }

    // A roof tile, and now and then something lying on it (a tyre holding the sheet down).
    void slope(const std::string& set, const RoofSide& on, float along, float in, float z) {
        const size_t before = out_.size();
        const uint64_t roll = townDressRoll(plan_.seed, on.r->minX * 64 + static_cast<int>(along * 2.0f), on.r->minY * 64 + static_cast<int>(in) + on.s * 4096, 0x74696C65ULL);
        tile(set + (roll % 3 == 0 ? "_Slope_B" : "_Slope"), on, along, in, z);
        if (out_.size() == before) return;
        const TownDressJson& groups = townDressAt(dress_, "roofTop");
        if (!groups.is_array()) return;
        for (const TownDressJson& g : groups) {
            if (townDressShare(splitMix64(roll)) < townDressNum(g, "chance", 0.0f)) {
                tile(townDressName(townDressAt(g, "pieces"), splitMix64(roll ^ 77)), on, along, in, z);
                return;
            }
        }
    }
    void onRoof(const RoofSide& on, int x, int y, float z) {
        const TownDressJson& groups = townDressAt(dress_, "roofTop");
        if (!groups.is_array() || x % 3 != 0 || y % 3 != 0) return;  // never two side by side
        const uint64_t roll = townDressRoll(plan_.seed, on.r->minX + x, on.r->minY + y, 0x746F70ULL);
        for (const TownDressJson& g : groups) {
            if (townDressShare(roll) < townDressNum(g, "chance", 0.0f) * 9.0f) {
                tile(townDressName(townDressAt(g, "pieces"), splitMix64(roll)), on, static_cast<float>(x) + 0.5f, static_cast<float>(y), z);
                return;
            }
        }
    }

    // ---- what makes a house look lived in ----
    // Awnings along the front: whole runs of them, over everybody's heads.
    void awnings(const TownDressHouse& h) {
        const TownDressJson& look = townDressPick(townDressFor(townDressAt(dress_, "awning"), h.kind), townDressHash(plan_.seed, h.id, 0x61776E67ULL));
        const TownDressJson& pieces = townDressAt(look, "pieces");
        if (!pieces.is_array() || pieces.empty()) return;
        const int s = h.facing == 'S' ? 0 : h.facing == 'E' ? 1 : h.facing == 'N' ? 2 : 3;
        const int n = lengthOf(h.rect, s);
        const uint64_t roll = townDressHash(plan_.seed, h.id, 0x72756E73ULL);
        // From one corner to somewhere past the door, or the other way round.
        const int run = std::min(n - 2, n / 2 + 1 + static_cast<int>(roll % 3));
        const bool left = (roll >> 8) % 2 == 0;
        for (int i = 1; i < n - 1; ++i) {
            const CellPos c = cellOn(h.rect, s, i);
            if ((left ? i > run : i < n - 1 - run) || (!sight_.wall(c.x, c.y) && !sight_.door(c.x, c.y))) continue;
            const TownDressSide& side = kTownDressSides[s];
            put(townDressName(pieces, townDressRoll(plan_.seed, c.x, c.y, 0x7461ULL)), static_cast<float>(c.x) + 0.5f + static_cast<float>(side.outX) * kTownDressFace,
                static_cast<float>(c.y) + 0.5f + static_cast<float>(side.outY) * kTownDressFace, 0.0f, side.yaw, true);
        }
    }

    // One big thing on a roof (a freight container, a tank, a lookout), so that no two houses have the same outline. Its
    // legs reach down through the slope; it stands over the middle, or a third along a long house.
    void crown(const TownDressHouse& h) {
        const CellRect& r = h.rect;
        const TownDressJson& look = townDressPick(townDressFor(townDressAt(dress_, "crown"), h.kind), townDressHash(plan_.seed, h.id, 0x63726F77ULL));
        const std::string name = townDressName(townDressAt(look, "pieces"), townDressHash(plan_.seed, h.id, 0x6E616D65ULL));
        if (name.empty() || std::min(r.sizeX, r.sizeY) < static_cast<int>(townDressNum(look, "room", 5.0f))) return;
        const uint64_t roll = townDressHash(plan_.seed, h.id, 0x7369646555ULL);
        const bool alongX = r.sizeX >= r.sizeY;
        const float off = static_cast<float>(std::abs(r.sizeX - r.sizeY)) * 0.5f * (roll % 2 == 0 ? 0.6f : -0.6f);
        const float x = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f + (alongX ? off : 0.0f);
        const float y = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f + (alongX ? 0.0f : off);
        if (!covered(r, x, y)) return;
        const TownDressJson& roofs = townDressPick(townDressFor(townDressAt(dress_, "roofs"), h.kind), townDressHash(plan_.seed, h.id, 0x726F6F66ULL));
        const float half = townDressText(roofs, "kind") == "Shed" ? static_cast<float>(h.facing == 'S' || h.facing == 'N' ? r.sizeY : r.sizeX) * 0.5f
                                                                 : static_cast<float>(std::min(r.sizeX, r.sizeY)) * 0.5f;
        put(name, x, y, kTownWallTop + half * townDressNum(roofs, "rise", 0.0f), alongX ? 0.0f : 90.0f, true);
    }

    // Washing, wires and flags from a house to the one across the way. A piece's name ends in the cells it reaches over.
    void lines(const TownDressHouse& h) {
        const TownDressJson& look = townDressAt(dress_, "across");
        const TownDressJson& pieces = townDressAt(look, "pieces");
        if (!pieces.is_array() || pieces.empty()) return;
        const int least = static_cast<int>(townDressNum(look, "min", 2.0f)), most = static_cast<int>(townDressNum(look, "max", 7.0f));
        const float chance = townDressNum(look, "chance", 0.5f);
        for (int s = 0; s < 2; ++s) {  // south and east: the house across looks back
            const TownDressSide& side = kTownDressSides[s];
            const int n = lengthOf(h.rect, s);
            for (int i = 1 + static_cast<int>(townDressRoll(plan_.seed, h.rect.minX, h.rect.minY, 0x6C696E65ULL + static_cast<uint64_t>(s)) % 2); i < n - 1; i += 2) {
                const CellPos c = cellOn(h.rect, s, i);
                const uint64_t roll = townDressRoll(plan_.seed, c.x, c.y, 0x6163726FULL);
                if (!sight_.wall(c.x, c.y) || townDressShare(roll) >= chance) continue;
                int gap = 0;
                while (gap <= most && !built(c.x + side.outX * (gap + 1), c.y + side.outY * (gap + 1))) ++gap;
                const int tx = c.x + side.outX * (gap + 1), ty = c.y + side.outY * (gap + 1);
                if (gap < least || gap > most || !sight_.wall(tx, ty) || !houseAt(tx, ty)) continue;
                const std::string name = townDressName(pieces, splitMix64(roll));
                if (name.empty()) continue;
                put(name + "_" + std::to_string(gap), static_cast<float>(c.x) + 0.5f + static_cast<float>(side.outX) * kTownDressFace,
                    static_cast<float>(c.y) + 0.5f + static_cast<float>(side.outY) * kTownDressFace, 0.0f, side.yaw, true);
            }
        }
    }
    bool built(int x, int y) const { return sight_.wall(x, y) || sight_.door(x, y) || sight_.roofed(x, y); }
    bool houseAt(int x, int y) const {
        return std::any_of(plan_.houses.begin(), plan_.houses.end(), [&](const TownDressHouse& o) { return o.rect.contains(CellPos{x, y, 0}); });
    }

    // ---- inside ----
    // The other face of every wall with what hangs on it and stands at its foot (all inside the wall's own cell, so never
    // in the way), beams from wall to wall with things hanging from them over everybody's heads, a rug, and what lies
    // about on the floor. The furniture itself is real and stands in the sim (TownRooms.h).
    void inside(const TownDressHouse& h) {
        const TownDressJson& look = townDressFor(townDressAt(dress_, "inside"), h.kind);
        if (!look.is_object()) return;
        const CellRect& r = h.rect;
        const TownDressJson& faces = townDressAt(look, "face");
        const std::string window = townDressText(look, "window"), door = townDressText(look, "door"), corner = townDressText(look, "corner"), cove = townDressText(look, "cove");
        for (int s = 0; s < 4; ++s) {
            const TownDressSide& side = kTownDressSides[s];
            const int n = lengthOf(r, s);
            for (int i = 1; i < n; ++i) {
                const CellPos c = cellOn(r, s, i);
                const float x = static_cast<float>(c.x) + 0.5f - static_cast<float>(side.outX) * kTownDressFace;
                const float y = static_cast<float>(c.y) + 0.5f - static_cast<float>(side.outY) * kTownDressFace;
                const float yaw = side.yaw + 180.0f;
                if (sight_.door(c.x, c.y)) {
                    put(door, x, y, 0.0f, yaw);
                    put(cove, x, y, 0.0f, yaw, true);
                    continue;
                }
                if (!sight_.wall(c.x, c.y)) continue;
                if (i == n - 1) {  // the left end as seen from the room: the piece turns the corner
                    put(corner, x + static_cast<float>(side.leftX) * kTownDressFace, y + static_cast<float>(side.leftY) * kTownDressFace, 0.0f, yaw);
                    continue;
                }
                put(cove, x, y, 0.0f, yaw, true);
                const bool win = !window.empty() && windowAt(h, s, i);
                put(win ? window : townDressName(faces, townDressRoll(plan_.seed, c.x, c.y, 0x696E77ULL)), x, y, 0.0f, yaw);
                // Something as high as a shelf has its metre of wall to itself.
                const std::string tall = win ? std::string() : oneOf(townDressAt(look, "stand"), c, 0x696E73ULL + static_cast<uint64_t>(s));
                if (!tall.empty()) {
                    put(tall, x, y, 0.0f, yaw);
                    continue;
                }
                put(oneOf(townDressAt(look, "foot"), c, 0x696E66ULL + static_cast<uint64_t>(s)), x, y, 0.0f, yaw);
                if (!win) put(oneOf(townDressAt(look, "hang"), c, 0x696E68ULL + static_cast<uint64_t>(s)), x, y, 0.0f, yaw);
            }
        }
        beams(h, townDressAt(look, "beam"));
        floor(h, look);
    }

    // One piece of the first group that comes up, or none.
    std::string oneOf(const TownDressJson& groups, CellPos c, uint64_t salt) const {
        for (size_t g = 0; groups.is_array() && g < groups.size(); ++g) {
            const uint64_t roll = townDressRoll(plan_.seed, c.x, c.y, salt + 16 * g);
            if (townDressShare(roll) < townDressNum(groups[g], "chance", 0.0f)) return townDressName(townDressAt(groups[g], "pieces"), splitMix64(roll));
        }
        return std::string();
    }

    void beams(const TownDressHouse& h, const TownDressJson& look) {
        const std::string piece = townDressText(look, "piece");
        if (piece.empty()) return;
        const CellRect& r = h.rect;
        const bool alongX = r.sizeX <= r.sizeY;  // from one long wall to the other
        const int every = std::max(2, static_cast<int>(townDressNum(look, "every", 2.0f)));
        const int count = (alongX ? r.sizeY : r.sizeX) - 2, across = (alongX ? r.sizeX : r.sizeY) - 2;
        for (int k = (count - 1) % every / 2; k < count; k += every) {
            for (int s = alongX ? 1 : 0; s < 4; s += 2) {
                const TownDressSide& side = kTownDressSides[s];
                const int x = alongX ? (s == 1 ? r.minX + r.sizeX - 1 : r.minX) : r.minX + 1 + k;
                const int y = alongX ? r.minY + 1 + k : (s == 0 ? r.minY : r.minY + r.sizeY - 1);
                if (!built(x, y) || !sight_.roofed(x - side.outX, y - side.outY)) continue;
                put(piece + "_End", static_cast<float>(x) + 0.5f - static_cast<float>(side.outX) * kTownDressFace,
                    static_cast<float>(y) + 0.5f - static_cast<float>(side.outY) * kTownDressFace, 0.0f, side.yaw + 180.0f, true);
            }
            for (int i = 0; i < across; ++i) {
                const CellPos c{r.minX + 1 + (alongX ? i : k), r.minY + 1 + (alongX ? k : i), 0};
                if (!sight_.roofed(c.x, c.y)) continue;
                const float x = static_cast<float>(c.x) + 0.5f, y = static_cast<float>(c.y) + 0.5f, yaw = alongX ? 0.0f : 90.0f;
                put(piece, x, y, 0.0f, yaw, true);
                put(oneOf(townDressAt(look, "hung"), c, 0x68756EULL), x, y, 0.0f, yaw, true);
            }
        }
    }

    void floor(const TownDressHouse& h, const TownDressJson& look) {
        const CellRect room{h.rect.minX + 1, h.rect.minY + 1, h.rect.sizeX - 2, h.rect.sizeY - 2, 0};
        const float cx = static_cast<float>(room.minX) + static_cast<float>(room.sizeX) * 0.5f, cy = static_cast<float>(room.minY) + static_cast<float>(room.sizeY) * 0.5f;
        const bool alongX = room.sizeX >= room.sizeY;
        const float deep = static_cast<float>(alongX ? room.sizeY : room.sizeX), wide = static_cast<float>(alongX ? room.sizeX : room.sizeY);
        float rugX = 0.0f, rugY = 0.0f;  // half its size
        const TownDressJson& rugs = townDressAt(look, "rug");
        const uint64_t pick = townDressHash(plan_.seed, h.id, 0x727567ULL);
        for (size_t k = 0; rugs.is_array() && k < rugs.size(); ++k) {
            const TownDressJson& rug = rugs[static_cast<size_t>((pick + k) % rugs.size())];
            const float w = townDressNum(rug, "long", 2.0f), d = townDressNum(rug, "wide", 1.0f);  // the long side along X
            if (w > wide || d > deep || !sight_.roofed(static_cast<int>(cx), static_cast<int>(cy))) continue;
            // Down the length of a long hall as often as it fits.
            const int times = std::max(1, std::min(static_cast<int>(townDressNum(rug, "most", 1.0f)), static_cast<int>(wide / (w + 0.4f))));
            for (int i = 0; i < times; ++i) {
                const float off = (static_cast<float>(i) - static_cast<float>(times - 1) * 0.5f) * (w + 0.4f);
                put(townDressText(rug, "piece"), cx + (alongX ? off : 0.0f), cy + (alongX ? 0.0f : off), 0.0f, alongX ? 0.0f : 90.0f);
            }
            const float all = (static_cast<float>(times) * (w + 0.4f) - 0.4f) * 0.5f;
            rugX = alongX ? all : d * 0.5f;
            rugY = alongX ? d * 0.5f : all;
            break;
        }
        for (int y = room.minY; y < room.minY + room.sizeY; ++y) {
            for (int x = room.minX; x < room.minX + room.sizeX; ++x) {
                const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                if (sight_.wall(x, y) || !sight_.roofed(x, y)) continue;
                put(oneOf(townDressAt(look, "ceiling"), CellPos{x, y, 0}, 0x6365696CULL), px, py, 0.0f, 0.0f, true);
                if (std::abs(px - cx) < rugX + 0.3f && std::abs(py - cy) < rugY + 0.3f) continue;
                const uint64_t roll = townDressRoll(plan_.seed, x, y, 0x666C6FULL);
                put(oneOf(townDressAt(look, "strewn"), CellPos{x, y, 0}, 0x737472ULL), px, py, 0.0f, 90.0f * static_cast<float>(roll % 4) + static_cast<float>((roll >> 8) % 21) - 10.0f);
            }
        }
    }

    // ---- the ground ----
    // Everything here lies flat enough to walk over. `edge` pieces lie on the line between a path and the land, their front
    // to the path; `litter` groups are strewn, turned and sized by chance; `pave` is a pattern measured from the gate, so
    // that the avenue and the square are laid as one.
    void ground() {
        if (!sight_.ground) return;
        const TownDressJson& litter = townDressAt(dress_, "litter");
        const TownDressJson& edge = townDressAt(dress_, "edge");
        const TownDressJson& pave = townDressAt(dress_, "pave");
        const TownDressJson& border = townDressAt(dress_, "border");
        if (litter.is_null() && edge.is_null() && pave.is_null() && border.is_null()) return;
        CellRect all = plan_.wall;
        if (all.sizeX < 3) return;
        all.minX -= kTownDressOutside;
        all.minY -= kTownDressOutside;
        all.sizeX += 2 * kTownDressOutside;
        all.sizeY += 2 * kTownDressOutside;
        for (int y = all.minY; y < all.minY + all.sizeY; ++y) {
            for (int x = all.minX; x < all.minX + all.sizeX; ++x) {
                const TownGround here = sight_.ground(x, y);
                if (here == TownGround::None) continue;
                const bool outside = !plan_.wall.contains(CellPos{x, y, 0});
                const bool trod = here != TownGround::Bare;
                bool wall = false;
                for (int s = 0; s < 4; ++s) {
                    const TownDressSide& side = kTownDressSides[s];
                    const int nx = x + side.outX, ny = y + side.outY;
                    wall = wall || sight_.wall(nx, ny);
                    const TownGround there = sight_.ground(nx, ny);
                    if (!trod && (there == TownGround::Lane || there == TownGround::Square)) {
                        along(edge, x, y, s, 0x65646765ULL);
                    } else if (here == TownGround::Square && there == TownGround::Bare) {
                        along(border, x, y, s, 0x626F7264ULL);
                    }
                }
                if (trod && pave.is_object()) paving(pave, x, y);
                strew(litter, x, y, trod ? "path" : "bare", wall, outside);
                if (here == TownGround::Square) strew(litter, x, y, "square", wall, outside);
            }
        }
    }
    void along(const TownDressJson& look, int x, int y, int s, uint64_t salt) {
        const uint64_t roll = townDressRoll(plan_.seed, x, y, salt + static_cast<uint64_t>(s));
        if (!look.is_object() || townDressShare(roll) >= townDressNum(look, "chance", 1.0f)) return;
        const TownDressSide& side = kTownDressSides[s];
        put(townDressName(townDressAt(look, "pieces"), splitMix64(roll)), static_cast<float>(x) + 0.5f + static_cast<float>(side.outX) * 0.5f,
            static_cast<float>(y) + 0.5f + static_cast<float>(side.outY) * 0.5f, 0.0f, side.yaw);
    }
    void paving(const TownDressJson& look, int x, int y) {
        const int every = std::max(2, static_cast<int>(townDressNum(look, "every", 4.0f)));
        const auto step = [every](int v) { return ((v % every) + every) % every; };
        const int px = step(x - plan_.gate.minX - plan_.gate.sizeX / 2 + every / 2), py = step(y - plan_.wall.minY);
        const float cx = static_cast<float>(x) + 0.5f, cy = static_cast<float>(y) + 0.5f;
        if (px == 0 && py == 0) {
            put(townDressText(look, "cross"), cx, cy, 0.0f, 0.0f);
        } else if (px == 0 || py == 0) {
            put(townDressText(look, "band"), cx, cy, 0.0f, px == 0 ? 90.0f : 0.0f);
        } else {
            const uint64_t roll = townDressRoll(plan_.seed, x, y, 0x70617665ULL);
            put(townDressName(townDressAt(look, "plain"), roll), cx, cy, 0.0f, 90.0f * static_cast<float>((roll >> 16) % 4));
        }
    }
    void strew(const TownDressJson& groups, int x, int y, const char* on, bool wall, bool outside) {
        if (!groups.is_array()) return;
        for (size_t g = 0; g < groups.size(); ++g) {
            const TownDressJson& look = groups[g];
            const std::string where = townDressText(look, "on");  // "bare", "path", "square" (besides "path"), or "wall": bare ground against a wall
            if (where == "wall" ? !(wall && on[0] == 'b') : where != on) continue;
            const uint64_t roll = townDressRoll(plan_.seed, x, y, 0x6C697474ULL + g);
            if (townDressShare(roll) >= townDressNum(look, outside ? "outside" : "chance", 0.0f)) continue;
            const uint64_t more = splitMix64(roll);
            SiteDressPiece p;
            p.mesh = townDressName(townDressAt(look, "pieces"), more);
            p.x = static_cast<float>(x) + 0.5f + (townDressShare(splitMix64(more)) - 0.5f) * 0.6f;
            p.y = static_cast<float>(y) + 0.5f + (townDressShare(splitMix64(more ^ 5)) - 0.5f) * 0.6f;
            p.yaw = 360.0f * townDressShare(splitMix64(more ^ 9));
            p.scale = 0.8f + 0.5f * townDressShare(splitMix64(more ^ 13));
            if (!p.mesh.empty()) out_.push_back(std::move(p));
        }
    }

    // ---- the town wall ----
    void rampart() {
        const TownDressJson& ramp = townDressAt(dress_, "rampart");
        if (plan_.wall.sizeX < 3 || plan_.wall.sizeY < 3 || !ramp.is_object()) return;
        const TownDressJson& pieces = townDressAt(ramp, "pieces");
        const std::string corner = townDressText(ramp, "corner");
        for (int s = 0; s < 4; ++s) {
            const int n = lengthOf(plan_.wall, s);
            for (int i = 0; i < n - 1; ++i) {  // a side's last cell is the next side's first
                const CellPos c = cellOn(plan_.wall, s, i);
                if (!sight_.wall(c.x, c.y)) continue;
                const std::string name = i == 0 ? corner : townDressName(pieces, townDressRoll(plan_.seed, c.x, c.y, 0x72616D70ULL));
                put(name, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, 0.0f, kTownDressSides[s].yaw);
            }
        }
        if (plan_.gate.sizeX > 0) {
            // The gate hangs on the wall at both its sides and falls with either.
            const int y = plan_.gate.minY;
            if (sight_.wall(plan_.gate.minX - 1, y) && sight_.wall(plan_.gate.minX + plan_.gate.sizeX, y)) {
                put(townDressText(ramp, "gate"), static_cast<float>(plan_.gate.minX) + static_cast<float>(plan_.gate.sizeX) * 0.5f, static_cast<float>(y) + 0.5f, 0.0f, 0.0f);
            }
        }
    }

    static constexpr float kTownFillIn = 0.375f;  // from the building's edge to the walls' faces
    static constexpr float kTownVerge = 0.4f;     // how far a roof stands out over its ends

    const TownDressJson& dress_;
    const TownDressPlan& plan_;
    const TownDressSight& sight_;
    std::vector<SiteDressPiece> out_;
};

}  // namespace

std::string townWallOf(const std::string& styleJson, const std::string& kind, uint64_t seed, const std::string& plot) {
    const TownDressJson style = TownDressJson::parse(styleJson, nullptr, false);
    if (style.is_discarded()) {
        return std::string();
    }
    const std::string own = townDressText(townDressFace(townDressAt(style, "dress"), kind, seed, plot), "wall");
    return own.empty() ? townDressText(style, "wall") : own;
}

std::string townDoorOf(const std::string& styleJson, const std::string& kind) {
    const TownDressJson style = TownDressJson::parse(styleJson, nullptr, false);
    if (style.is_discarded()) {
        return "Door";
    }
    const TownDressJson& own = townDressFor(townDressAt(townDressAt(style, "dress"), "leaf"), kind);
    return own.is_string() ? own.get<std::string>() : std::string("Door");
}

std::vector<SiteDressPiece> dressTown(const DefDatabase& defs, const TownDressPlan& plan, const TownDressSight& sight) {
    const TownDressJson style = TownDressJson::parse(townStyleJson(defs, plan.style), nullptr, false);
    if (style.is_discarded() || !sight.wall || !sight.door || !sight.roofed) {
        return {};
    }
    return TownDresser(townDressAt(style, "dress"), plan, sight).run();
}

std::vector<SiteDressPiece> dressTown(const Sim& sim, const Town& town) {
    if (town.style.empty() || !town.onMap) {
        return {};
    }
    TownDressPlan plan;
    plan.style = town.style;
    plan.seed = town.styleSeed;
    plan.wall = CellRect{town.mapX + town.wallX, town.mapY + town.wallY, town.wallW, town.wallH, 0};
    for (const TownSite& s : town.sites) {
        const CellRect r{town.mapX + s.x, town.mapY + s.y, s.w, s.h, 0};
        if (s.kind == TownSiteKind::Gate) {
            plan.gate = r;
        } else if (s.kind != TownSiteKind::Field && s.kind != TownSiteKind::Square && s.kind != TownSiteKind::Yard && s.kind != TownSiteKind::Tower) {
            plan.houses.push_back(TownDressHouse{s.plot, townSiteKindName(s.kind), r, s.facing.empty() ? 'S' : s.facing[0]});
        }
    }
    const Map& map = sim.map();
    const auto& reg = sim.things().registry();
    const auto is = [&](int x, int y, bool door) {
        const CellPos c{x, y, 0};
        const Entity e = map.inBounds(c) ? map.buildingAt(c) : kNoEntity;
        const Thing* thing = e != kNoEntity ? reg.try_get<Thing>(e) : nullptr;
        if (thing == nullptr) {
            return false;
        }
        const Def& def = sim.defs().get(thing->def);
        return door ? def.text("thingClass") == "Building_Door" : def.text("thingClass") != "Building_Door" && def.has("visual.link") && def.number("fillPercent") > 0.9;
    };
    TownDressSight sight;
    sight.door = [is](int x, int y) { return is(x, y, true); };
    sight.wall = [is](int x, int y) { return is(x, y, false); };
    sight.roofed = [&sim](int x, int y) { return sim.map().inBounds(CellPos{x, y, 0}) && sim.map().roof(CellPos{x, y, 0}) != Roof::None; };
    // Fields are ploughed, not strewn with stones; a laid floor is a lane, or the square where the plan has it.
    std::vector<CellRect> fields, squares;
    for (const TownSite& s : town.sites) {
        const CellRect r{town.mapX + s.x, town.mapY + s.y, s.w, s.h, 0};
        if (s.kind == TownSiteKind::Field) fields.push_back(r);
        if (s.kind == TownSiteKind::Square) squares.push_back(r);
    }
    const auto among = [](const std::vector<CellRect>& list, CellPos c) {
        return std::any_of(list.begin(), list.end(), [c](const CellRect& r) { return r.contains(c); });
    };
    sight.ground = [&](int x, int y) {
        const CellPos c{x, y, 0};
        if (!map.inBounds(c) || map.buildingAt(c) != kNoEntity || map.roof(c) != Roof::None || !map.groundWalkable(c) || among(fields, c)) {
            return TownGround::None;
        }
        if (!sim.floors().at(c).valid()) return TownGround::Bare;
        return among(squares, c) ? TownGround::Square : TownGround::Lane;
    };
    return dressTown(sim.defs(), plan, sight);
}

}  // namespace colony
