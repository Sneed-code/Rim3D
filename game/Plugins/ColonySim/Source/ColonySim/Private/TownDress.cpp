// The looks of a faction's town by rules (docs/design/faction-towns.md).
#include "ColonySim/TownDress.h"

#include "ColonySim/Construction.h"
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

// What a building is for (TownPurposes def, filled in by TownGen.cpp); nothing for a style's own.
const TownDressJson& townDressPurpose(const TownDressJson& style, const std::string& purpose) {
    static const TownDressJson none;
    return purpose.empty() ? none : townDressAt(townDressAt(style, "purposes"), purpose);
}

// The entry for what it is built of (`built`: "Stone", "Boards"), where the style has one, before the kind's.
const TownDressJson& townDressBuilt(const TownDressJson& lists, const TownDressJson& purpose, const std::string& kind) {
    const TownDressJson& own = townDressAt(lists, townDressText(purpose, "built"));
    return own.is_array() ? own : townDressFor(lists, kind);
}

const TownDressJson& townDressFace(const TownDressJson& dress, const TownDressJson& purpose, const std::string& kind, uint64_t seed, const std::string& plot) {
    return townDressPick(townDressBuilt(townDressAt(dress, "faces"), purpose, kind), townDressHash(seed, plot, 0x66616365ULL));
}

// One of a list of names.
std::string townDressName(const TownDressJson& list, uint64_t roll) {
    if (!list.is_array() || list.empty()) {
        return std::string();
    }
    const TownDressJson& e = list[static_cast<size_t>(roll % list.size())];
    return e.is_string() ? e.get<std::string>() : std::string();
}

constexpr float kTownShedRise = 0.3f;  // the steepest roof of a single slope, metres up for a metre in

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
    TownDresser(const TownDressJson& style, const TownDressPlan& plan, const TownDressSight& sight)
        : style_(style), dress_(townDressAt(style, "dress")), plan_(plan), sight_(sight) {}

    std::vector<SiteDressPiece> run() {
        for (size_t i = 0; i < plan_.houses.size(); ++i) {
            const TownDressHouse& h = plan_.houses[i];
            if (h.rect.sizeX < 3 || h.rect.sizeY < 3) continue;
            rules_ = &townDressPurpose(style_, h.purpose);
            choose(i);
            if (flag("open")) {
                beamsRound(h);
                roof(h);
                strew(h);
                continue;
            }
            storey_ = 0;
            walls(h);
            storeys(h);
            storey_ = floors_ - 1;
            roof(h);
            crown(h);
            storey_ = 0;
            awnings(h);
            lines(h);
            for (storey_ = 0; storey_ < (sight_.wallUp ? floors_ : 1); ++storey_) {
                lift_ = kTownWallTop * static_cast<float>(storey_);
                inside(h);
                rails(h);
            }
            storey_ = 0;
            lift_ = 0.0f;
            strew(h);
        }
        rules_ = &none_;
        base_ = kTownWallTop;
        floors_ = 1;
        steep_ = 1.0f;
        rampart();
        landings();
        ground();
        return std::move(out_);
    }

private:
    bool flag(const char* key) const {
        const TownDressJson& v = townDressAt(*rules_, key);
        return v.is_boolean() && v.get<bool>();
    }
    // A house's own list of the kind before the style's.
    const TownDressJson& listOf(const char* key) const {
        const TownDressJson& own = townDressAt(*rules_, key);
        return own.is_array() ? own : townDressAt(dress_, key);
    }

    // Which roof a house gets: of the style's, one of the form its purpose asks for if there is one, and not the one a
    // house close by has got already as long as there is another.
    void choose(size_t index) {
        const TownDressHouse& h = plan_.houses[index];
        const TownDressJson& all = townDressBuilt(townDressAt(dress_, "roofs"), *rules_, h.kind);
        const std::string form = townDressText(*rules_, "roof");
        TownDressJson fits = TownDressJson::array();
        for (size_t i = 0; all.is_array() && i < all.size(); ++i) {
            if (form.empty() || townDressText(all[i], "kind") == form) fits.push_back(all[i]);
        }
        if (fits.empty()) fits = all;
        floors_ = std::clamp(static_cast<int>(townDressNum(*rules_, "storeys", 1.0f)), 1, Construction::kWallStoreys);
        if (floors_ > 1) {  // a roof of one slope is for low houses, if there is another
            TownDressJson two = TownDressJson::array();
            for (const TownDressJson& f : fits) {
                if (townDressText(f, "kind") != "Shed") two.push_back(f);
            }
            if (!two.empty()) fits = std::move(two);
        }
        const TownDressJson& pitch = townDressAt(*rules_, "steep");
        const float low = pitch.is_array() && pitch.size() == 2 ? pitch[0].get<float>() : 1.0f, high = pitch.is_array() && pitch.size() == 2 ? pitch[1].get<float>() : low;
        Look best;
        for (uint64_t k = 0; k < 6; ++k) {
            const uint64_t roll = townDressHash(plan_.seed, h.id, 0x726F6F66ULL + k);
            Look look;
            look.roof = townDressPick(fits, roll);
            look.step = static_cast<int>(splitMix64(roll) % 3);
            look.steep = low + (high - low) * static_cast<float>(look.step) * 0.5f;
            if (k == 0) best = look;
            const bool same = std::any_of(looks_.begin(), looks_.end(), [&](const std::pair<size_t, Look>& o) {
                const CellRect& a = plan_.houses[o.first].rect;
                const CellRect& b = h.rect;
                const bool close = a.minX < b.minX + b.sizeX + 7 && b.minX < a.minX + a.sizeX + 7 && a.minY < b.minY + b.sizeY + 7 && b.minY < a.minY + a.sizeY + 7;
                return close && o.second.step == look.step && o.second.roof == look.roof;
            });
            if (!same) {
                best = look;
                break;
            }
        }
        look_ = best.roof;
        steep_ = best.steep;
        lean_ = flag("lean");
        base_ = kTownWallTop * static_cast<float>(floors_);
        // One slope over the whole house climbs twice as high as two: it stays flatter.
        if (const float rise = townDressNum(look_, "rise", 0.0f); !lean_ && rise > 0.0f && townDressText(look_, "kind") == "Shed") steep_ = std::min(steep_, kTownShedRise / rise);
        looks_.push_back({index, std::move(best)});
    }

    // Beams from post to post where a shed has no walls.
    void beamsRound(const TownDressHouse& h) {
        const std::string beam = townDressText(style_, "beam").empty() ? std::string("TP_BeamWood") : townDressText(style_, "beam");
        const float top = lean_ ? kTownLeanEave + 0.02f : base_;
        const int wall = h.facing == 'S' ? 0 : h.facing == 'E' ? 1 : h.facing == 'N' ? 2 : 3;
        for (int s = 0; s < 4; ++s) {
            if (lean_ && s % 2 == wall % 2) {
                if (s == wall) continue;
            } else if (lean_) {
                continue;  // its sides rise with the roof
            }
            for (int i = 0; i < lengthOf(h.rect, s); ++i) {
                const CellPos c = cellOn(h.rect, s, i);
                if (sight_.roofed(c.x, c.y)) put(beam, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, top, kTownDressSides[s].yaw, true);
            }
        }
    }

    // The outside of the floors above the first. Where nobody can say what stands up there (no `wallUp`) it is all there while
    // the wall under it is, over a ceiling of boards.
    void storeys(const TownDressHouse& h) {
        if (floors_ < 2) return;
        const TownDressJson& own = townDressFace(dress_, *rules_, h.kind, plan_.seed, h.id);
        const TownDressJson& upper = townDressAt(townDressAt(dress_, "faces"), "Upper");
        const TownDressJson& face = upper.is_array() && townDressAt(*rules_, "built").is_null() ? townDressPick(upper, townDressHash(plan_.seed, h.id, 0x7570ULL)) : own;
        const TownDressJson& pieces = townDressAt(face, "pieces");
        const std::string window = townDressText(face, "window"), corner = townDressText(face, "corner");
        for (int f = 1; f < floors_; ++f) {
            storey_ = f;
            const float z = kTownWallTop * static_cast<float>(f);
            for (int s = 0; s < 4; ++s) {
                const TownDressSide& side = kTownDressSides[s];
                const int n = lengthOf(h.rect, s);
                for (int i = 0; i < n; ++i) {
                    const CellPos c = cellOn(h.rect, s, i);
                    if (sight_.wallUp ? !wallAt(c.x, c.y) : !sight_.wall(c.x, c.y) && !sight_.door(c.x, c.y)) continue;
                    const float x = static_cast<float>(c.x) + 0.5f, y = static_cast<float>(c.y) + 0.5f;
                    if (i == 0) put(corner, x, y, z, side.yaw);
                    if (i == 0 || i == n - 1) continue;
                    const bool win = !window.empty() && windowUp(h, s, i);
                    const std::string name = win ? window : townDressName(pieces, townDressRoll(plan_.seed, c.x, c.y, 0x75707065ULL + static_cast<uint64_t>(f)));
                    put(name, x + static_cast<float>(side.outX) * kTownDressFace, y + static_cast<float>(side.outY) * kTownDressFace, z, side.yaw);
                }
            }
        }
        storey_ = 0;
        if (sight_.wallUp) return;
        const std::string ceiling = townDressText(style_, "ceiling").empty() ? std::string("TP_Ceiling") : townDressText(style_, "ceiling");
        if (ceiling == "-") return;  // its rooms have one of their own
        for (int y = h.rect.minY + 1; y < h.rect.minY + h.rect.sizeY - 1; ++y) {
            for (int x = h.rect.minX + 1; x < h.rect.minX + h.rect.sizeX - 1; ++x) {
                if (sight_.roofed(x, y)) put(ceiling, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, kTownWallTop, h.rect.sizeX >= h.rect.sizeY ? 90.0f : 0.0f, true);
            }
        }
    }

    // What the work leaves on the ground round a building: shavings, scrap, straw.
    void strew(const TownDressHouse& h) {
        const TownDressJson& look = townDressAt(*rules_, "strew");
        const TownDressJson& pieces = townDressAt(look, "pieces");
        if (!pieces.is_array() || pieces.empty() || !sight_.ground) return;
        const float chance = townDressNum(look, "chance", 0.3f);
        const bool within = flag("open");
        for (int y = h.rect.minY - 2; y < h.rect.minY + h.rect.sizeY + 2; ++y) {
            for (int x = h.rect.minX - 2; x < h.rect.minX + h.rect.sizeX + 2; ++x) {
                const uint64_t roll = townDressRoll(plan_.seed, x, y, 0x73747265ULL);
                if (townDressShare(roll) >= chance) continue;
                const bool mine = h.rect.contains(CellPos{x, y, 0});
                if (mine ? !within || sight_.wall(x, y) : sight_.ground(x, y) == TownGround::None) continue;
                const uint64_t more = splitMix64(roll);
                SiteDressPiece p;
                p.mesh = townDressName(pieces, more);
                p.x = static_cast<float>(x) + 0.5f + (townDressShare(splitMix64(more ^ 3)) - 0.5f) * 0.5f;
                p.y = static_cast<float>(y) + 0.5f + (townDressShare(splitMix64(more ^ 5)) - 0.5f) * 0.5f;
                p.yaw = 360.0f * townDressShare(splitMix64(more ^ 9));
                p.scale = 0.8f + 0.4f * townDressShare(splitMix64(more ^ 13));
                if (!p.mesh.empty()) out_.push_back(std::move(p));
            }
        }
    }

    void put(const std::string& mesh, float x, float y, float z, float yaw, bool overhead = false, float tall = 1.0f) {
        if (mesh.empty()) {
            return;
        }
        SiteDressPiece p;
        p.mesh = mesh;
        p.x = x;
        p.y = y;
        p.z = z + lift_;
        p.yaw = yaw;
        p.overhead = overhead;
        p.storey = storey_;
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

    void onFace(const std::string& mesh, CellPos c, int s, float z = 0.0f, bool overhead = false) {
        const TownDressSide& side = kTownDressSides[s];
        put(mesh, static_cast<float>(c.x) + 0.5f + static_cast<float>(side.outX) * kTownDressFace,
            static_cast<float>(c.y) + 0.5f + static_cast<float>(side.outY) * kTownDressFace, z, side.yaw, overhead);
    }

    bool besideDoor(CellPos c, int s) const {
        const TownDressSide& side = kTownDressSides[s];
        return sight_.door(c.x + side.leftX, c.y + side.leftY) || sight_.door(c.x - side.leftX, c.y - side.leftY);
    }
    // Where a house has its windows: the same metres outside and in.
    bool windowAt(const TownDressHouse& h, int s, int i) const {
        const float own = townDressNum(*rules_, "windowEvery", townDressNum(dress_, "windowEvery", 4.0f));
        if (own <= 0.0f) return false;
        const int every = std::max(2, static_cast<int>(own));
        const int shift = static_cast<int>(townDressRoll(plan_.seed, h.rect.minX + s, h.rect.minY, 0x77696EULL) % static_cast<uint64_t>(every));
        return i % every == shift && i > 1 && i < lengthOf(h.rect, s) - 2 && !besideDoor(cellOn(h.rect, s, i), s);
    }

    // Upstairs: two in a row of four metres, under each other from floor to floor.
    bool windowUp(const TownDressHouse& h, int s, int i) const {
        return townDressNum(*rules_, "windowEvery", 1.0f) > 0.0f && i > 1 && i < lengthOf(h.rect, s) - 2 && (i + s) % 3 == 0;
    }

    // What stands on the storey being dressed.
    bool wallAt(int x, int y) const { return storey_ == 0 ? sight_.wall(x, y) : sight_.wallUp && sight_.wallUp(x, y, storey_); }
    bool doorAt(int x, int y) const { return storey_ == 0 && sight_.door(x, y); }
    bool roofedAt(int x, int y) const { return storey_ == 0 || !sight_.roofedUp ? sight_.roofed(x, y) : sight_.roofedUp(x, y, storey_); }
    bool floorAt(int x, int y) const { return storey_ == 0 || (sight_.floorUp && sight_.floorUp(x, y, storey_)); }
    // Stairs that come up into this storey (`up` 0) or go on up from it (1) through this cell: 1 + their Rot4, 0 for none.
    int stairsAt(int x, int y, int up) const { return sight_.stairsUp && storey_ + up > 0 && storey_ + up < floors_ ? sight_.stairsUp(x, y, storey_ + up) : 0; }
    uint64_t salted(uint64_t salt) const { return salt + (static_cast<uint64_t>(storey_) << 32); }

    void walls(const TownDressHouse& h) {
        const TownDressJson& face = townDressFace(dress_, *rules_, h.kind, plan_.seed, h.id);
        const std::string sign = townDressAt(style_, "noSigns").is_null() ? townDressText(*rules_, "sign") : std::string();
        const std::string bars = townDressText(*rules_, "bars");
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
                if (beside && sight_.door(c.x + kTownDressSides[s].leftX, c.y + kTownDressSides[s].leftY) && !sign.empty()) {
                    onFace(sign, c, s, 0.0f, true);  // over everybody's head, on the right of the door
                }
                if (win && !bars.empty()) onFace(bars, c, s);
                if (beside) extra("beside", c, s, 0x62657369ULL);
                if (win) extra("under", c, s, 0x756E6465ULL);
                if (win || beside) continue;
                extra("hang", c, s, 0x68616E67ULL);
                extra("foot", c, s, 0x666F6F74ULL);
            }
        }
    }

    void extra(const char* list, CellPos c, int s, uint64_t salt) {
        const TownDressJson& groups = listOf(list);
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
        return roofedAt(cx, cy);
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
        float z = base_;
        for (; up >= 1.0f; up -= 1.0f, z += 1.0f) tile(mesh, on, along, kTownFillIn, z);
        if (up > 0.01f) tile(mesh, on, along, kTownFillIn, z, 0.0f, up);
    }

    void roof(const TownDressHouse& h) {
        const std::string kind = townDressText(look_, "kind");
        const std::string set = townDressText(look_, "set");
        const float rise = townDressNum(look_, "rise", 0.5f) * steep_;
        const CellRect& r = h.rect;
        if (lean_) {
            lean(h, set, kind == "Flat");
            return;
        }
        if (kind == "Hip" || kind == "Gable") {
            // The long sides carry the ridge; a square one runs front to back.
            const bool alongX = r.sizeX > r.sizeY || (r.sizeX == r.sizeY && (h.facing == 'E' || h.facing == 'W'));
            const int half = (alongX ? r.sizeY : r.sizeX) / 2;
            const int length = alongX ? r.sizeX : r.sizeY;
            const float top = base_ + static_cast<float>(half) * rise;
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
                        tile(set + (i < half ? "_Tri_L" : "_Tri_R"), on, mid, kTownFillIn, base_ + static_cast<float>(up) * rise, 0.0f, steep_);
                    }
                    continue;
                }
                for (int k = 0; k < half; ++k) {
                    const float z = base_ + static_cast<float>(k) * rise;
                    const int cut = kind == "Hip" ? k : 0;
                    if (kind == "Hip") {
                        tile(set + "_Hip", on, static_cast<float>(k) + 0.5f, static_cast<float>(k), z, 0.0f, steep_);
                    } else {
                        tile(set + "_Verge_L", on, 0.0f, static_cast<float>(k), z, 0.0f, steep_);
                        tile(set + "_Verge_R", on, static_cast<float>(n), static_cast<float>(k), z, 0.0f, steep_);
                    }
                    const int from = kind == "Hip" ? cut + 1 : 0, to = kind == "Hip" ? n - cut - 1 : n;
                    for (int i = from; i < to; ++i) {
                        slope(set, on, static_cast<float>(i) + 0.5f, static_cast<float>(k), z);
                    }
                }
                for (int i = 0; i < n; ++i) {
                    tile(set + "_Eave", on, static_cast<float>(i) + 0.5f, 0.0f, base_, 0.0f, steep_);
                }
                if (kind == "Hip") {
                    tile(set + "_EaveHip", on, 0.0f, 0.0f, base_, 0.0f, steep_);
                } else {
                    tile(set + "_EaveVerge_L", on, 0.0f, 0.0f, base_, 0.0f, steep_);
                    tile(set + "_EaveVerge_R", on, static_cast<float>(n), 0.0f, base_, 0.0f, steep_);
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
                for (int k = 0; k < deep; ++k) slope(set, back, mid, static_cast<float>(k), base_ + static_cast<float>(k) * rise);
                tile(set + "_Eave", back, mid, 0.0f, base_, 0.0f, steep_);
                tile(set + "_Top", back, mid, static_cast<float>(deep), base_ + static_cast<float>(deep) * rise);
                boards(set + "_Fill", RoofSide{&r, front}, mid, static_cast<float>(deep) * rise);
            }
            for (int k = 0; k < deep; ++k) {
                const float z = base_ + static_cast<float>(k) * rise;
                tile(set + "_Verge_L", back, 0.0f, static_cast<float>(k), z, 0.0f, steep_);
                tile(set + "_Verge_R", back, static_cast<float>(n), static_cast<float>(k), z, 0.0f, steep_);
                // The sides under the slope: on the one to the left of the back the low end is on the right.
                const RoofSide left{&r, (back.s + 1) % 4}, right{&r, (back.s + 3) % 4};
                const float a = static_cast<float>(deep - k) - 0.5f, b = static_cast<float>(k) + 0.5f;
                boards(set + "_Fill", left, a, static_cast<float>(k) * rise);
                boards(set + "_Fill", right, b, static_cast<float>(k) * rise);
                tile(set + "_Tri_R", left, a, kTownFillIn, z, 0.0f, steep_);
                tile(set + "_Tri_L", right, b, kTownFillIn, z, 0.0f, steep_);
            }
        } else if (kind == "Flat") {
            const RoofSide on{&r, 0};
            for (int y = 0; y < r.sizeY; ++y) {
                for (int x = 0; x < r.sizeX; ++x) {
                    tile(set + "_Flat", on, static_cast<float>(x) + 0.5f, static_cast<float>(y), base_);
                    if (x > 1 && y > 1 && x < r.sizeX - 2 && y < r.sizeY - 2) onRoof(on, x, y, base_);
                }
            }
            for (int s = 0; s < 4; ++s) {
                const RoofSide edge{&r, s};
                for (int i = 1; i < lengthOf(r, s) - 1; ++i) {
                    tile(set + "_Parapet", edge, static_cast<float>(i) + 0.5f, 0.0f, base_);
                }
                tile(set + "_ParapetCorner", edge, 0.0f, 0.0f, base_);
            }
            const TownDressJson& tops = townDressAt(dress_, "top");
            if (const std::string crown = h.purpose.empty() || !townDressAt(*rules_, "crown").is_array() ? townDressText(tops, h.kind) : std::string(); !crown.empty()) {
                const float cx = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f, cy = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f;
                if (covered(r, cx, cy)) {
                    put(crown, cx, cy, base_, h.facing == 'S' ? 0.0f : h.facing == 'E' ? 90.0f : h.facing == 'N' ? 180.0f : 270.0f, true);
                }
            }
        }
    }

    // A roof tile, and now and then something lying on it (a tyre holding the sheet down).
    void slope(const std::string& set, const RoofSide& on, float along, float in, float z) {
        const size_t before = out_.size();
        const uint64_t roll = townDressRoll(plan_.seed, on.r->minX * 64 + static_cast<int>(along * 2.0f), on.r->minY * 64 + static_cast<int>(in) + on.s * 4096, 0x74696C65ULL);
        tile(set + (roll % 3 == 0 ? "_Slope_B" : "_Slope"), on, along, in, z, 0.0f, steep_);
        if (out_.size() == before) return;
        const TownDressJson& groups = townDressAt(dress_, "roofTop");
        if (!groups.is_array()) return;
        for (const TownDressJson& g : groups) {
            if (townDressShare(splitMix64(roll)) < townDressNum(g, "chance", 0.0f)) {
                tile(townDressName(townDressAt(g, "pieces"), splitMix64(roll ^ 77)), on, along, in, z, 0.0f, steep_);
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

    // A lean-to: a slope from the house's wall down to its posts, too low to have anything on it.
    void lean(const TownDressHouse& h, const std::string& set, bool flat) {
        const int house = h.facing == 'S' ? 0 : h.facing == 'E' ? 1 : h.facing == 'N' ? 2 : 3;
        const RoofSide back{&h.rect, (house + 2) % 4};
        const int n = lengthOf(h.rect, back.s), deep = lengthOf(h.rect, (back.s + 1) % 4);
        const float rise = 0.18f;
        steep_ = rise / std::max(0.05f, townDressNum(look_, "rise", 0.5f));
        for (int i = 0; i < n; ++i) {
            const float mid = static_cast<float>(i) + 0.5f;
            // The last tile ends at the wall's face.
            for (int k = 0; k < deep; ++k) {
                const float in = static_cast<float>(k) + kTownFillIn;
                if (flat) {
                    tile(set + "_Flat", back, mid, in, kTownLeanEave + 0.2f);
                } else {
                    slope(set, back, mid, in, kTownLeanEave + static_cast<float>(k) * rise);
                }
            }
            if (!flat) tile(set + "_Eave", back, mid, kTownFillIn, kTownLeanEave, 0.0f, steep_);
        }
        for (int k = 0; !flat && k < deep; ++k) {
            const float z = kTownLeanEave + static_cast<float>(k) * rise, in = static_cast<float>(k) + kTownFillIn;
            tile(set + "_Verge_L", back, 0.0f, in, z, 0.0f, steep_);
            tile(set + "_Verge_R", back, static_cast<float>(n), in, z, 0.0f, steep_);
        }
    }

    // ---- what makes a house look lived in ----
    // Awnings along the front: whole runs of them, over everybody's heads.
    void awnings(const TownDressHouse& h) {
        const TownDressJson& own = townDressAt(*rules_, "awning");
        if (own.is_null() && !townDressText(*rules_, "sign").empty() && townDressAt(style_, "noSigns").is_null()) return;  // its sign hangs there
        const TownDressJson& look = townDressPick(own.is_array() ? own : townDressFor(townDressAt(dress_, "awning"), h.kind), townDressHash(plan_.seed, h.id, 0x61776E67ULL));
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
        const TownDressJson& own = townDressAt(*rules_, "crown");
        const TownDressJson& look = townDressPick(own.is_array() ? own : townDressFor(townDressAt(dress_, "crown"), h.kind), townDressHash(plan_.seed, h.id, 0x63726F77ULL));
        const std::string name = townDressName(townDressAt(look, "pieces"), townDressHash(plan_.seed, h.id, 0x6E616D65ULL));
        if (name.empty() || std::min(r.sizeX, r.sizeY) < static_cast<int>(townDressNum(look, "room", 5.0f))) return;
        if (const std::string on = townDressText(look, "on"); !on.empty() && on != townDressText(look_, "kind")) return;  // a bed lies on a flat roof only
        const uint64_t roll = townDressHash(plan_.seed, h.id, 0x7369646555ULL);
        const bool alongX = r.sizeX >= r.sizeY;
        const float off = static_cast<float>(std::abs(r.sizeX - r.sizeY)) * 0.5f * (roll % 2 == 0 ? 0.6f : -0.6f);
        const float x = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f + (alongX ? off : 0.0f);
        const float y = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f + (alongX ? 0.0f : off);
        if (!covered(r, x, y)) return;
        const float half = townDressText(look_, "kind") == "Shed" ? static_cast<float>(h.facing == 'S' || h.facing == 'N' ? r.sizeY : r.sizeX) * 0.5f
                                                                 : static_cast<float>(std::min(r.sizeX, r.sizeY)) * 0.5f;
        const float up = townDressText(look_, "kind") == "Flat" ? 0.0f : half * townDressNum(look_, "rise", 0.0f) * steep_;
        put(name, x, y, base_ + up, alongX ? 0.0f : 90.0f, true);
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
    bool built(int x, int y) const { return wallAt(x, y) || doorAt(x, y) || roofedAt(x, y); }
    bool houseAt(int x, int y) const {
        return std::any_of(plan_.houses.begin(), plan_.houses.end(), [&](const TownDressHouse& o) { return o.rect.contains(CellPos{x, y, 0}); });
    }

    // ---- inside ----
    // The other face of every wall with what hangs on it and stands at its foot (all inside the wall's own cell, so never
    // in the way), beams from wall to wall with things hanging from them over everybody's heads, a rug, and what lies
    // about on the floor. The furniture itself is real and stands in the sim (TownRooms.h).
    void inside(const TownDressHouse& h) {
        const std::string above = storey_ > 0 ? townDressText(*rules_, "above") : std::string();  // people live over a shop
        const TownDressJson& look = townDressFor(townDressAt(dress_, "inside"), above.empty() ? h.kind : above);
        if (!look.is_object()) return;
        const float under = storey_ + 1 < floors_ && sight_.wallUp ? -kTownSlab : 0.0f;  // what meets the ceiling meets the floor above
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
                if (doorAt(c.x, c.y)) {
                    put(door, x, y, 0.0f, yaw);
                    put(cove, x, y, under, yaw, true);
                    continue;
                }
                if (!wallAt(c.x, c.y)) continue;
                if (i == n - 1) {  // the left end as seen from the room: the piece turns the corner
                    put(corner, x + static_cast<float>(side.leftX) * kTownDressFace, y + static_cast<float>(side.leftY) * kTownDressFace, 0.0f, yaw);
                    continue;
                }
                put(cove, x, y, under, yaw, true);
                const bool win = !window.empty() && (storey_ > 0 ? windowUp(h, s, i) : windowAt(h, s, i));
                put(win ? window : townDressName(faces, townDressRoll(plan_.seed, c.x, c.y, salted(0x696E77ULL))), x, y, 0.0f, yaw);
                // Stairs go up along this metre of wall, or come up through the floor at its foot.
                if (const int ix = c.x - side.outX, iy = c.y - side.outY; stairsAt(ix, iy, 0) != 0 || stairsAt(ix, iy, 1) != 0) continue;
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
        beams(h, townDressAt(look, "beam"), under);
        floor(h, look);
    }

    // One piece of the first group that comes up, or none.
    std::string oneOf(const TownDressJson& groups, CellPos c, uint64_t salt) const {
        for (size_t g = 0; groups.is_array() && g < groups.size(); ++g) {
            const uint64_t roll = townDressRoll(plan_.seed, c.x, c.y, salted(salt + 16 * g));
            if (townDressShare(roll) < townDressNum(groups[g], "chance", 0.0f)) return townDressName(townDressAt(groups[g], "pieces"), splitMix64(roll));
        }
        return std::string();
    }

    void beams(const TownDressHouse& h, const TownDressJson& look, float z) {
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
                if (!built(x, y) || !roofedAt(x - side.outX, y - side.outY) || stairsAt(x - side.outX, y - side.outY, 1) != 0) continue;
                put(piece + "_End", static_cast<float>(x) + 0.5f - static_cast<float>(side.outX) * kTownDressFace,
                    static_cast<float>(y) + 0.5f - static_cast<float>(side.outY) * kTownDressFace, z, side.yaw + 180.0f, true);
            }
            for (int i = 0; i < across; ++i) {
                const CellPos c{r.minX + 1 + (alongX ? i : k), r.minY + 1 + (alongX ? k : i), 0};
                if (!roofedAt(c.x, c.y) || stairsAt(c.x, c.y, 1) != 0) continue;
                const float x = static_cast<float>(c.x) + 0.5f, y = static_cast<float>(c.y) + 0.5f, yaw = alongX ? 0.0f : 90.0f;
                put(piece, x, y, z, yaw, true);
                put(oneOf(townDressAt(look, "hung"), c, 0x68756EULL), x, y, z, yaw, true);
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
        const uint64_t pick = townDressHash(plan_.seed, h.id, salted(0x727567ULL));
        for (size_t k = 0; rugs.is_array() && k < rugs.size(); ++k) {
            const TownDressJson& rug = rugs[static_cast<size_t>((pick + k) % rugs.size())];
            const float w = townDressNum(rug, "long", 2.0f), d = townDressNum(rug, "wide", 1.0f);  // the long side along X
            if (w > wide || d > deep || !roofedAt(static_cast<int>(cx), static_cast<int>(cy))) continue;
            // Down the length of a long hall as often as it fits.
            const int times = std::max(1, std::min(static_cast<int>(townDressNum(rug, "most", 1.0f)), static_cast<int>(wide / (w + 0.4f))));
            // Never over the hole the stairs come up through, nor under their foot.
            const float half = (static_cast<float>(times) * (w + 0.4f) - 0.4f) * 0.5f, hx = alongX ? half : d * 0.5f, hy = alongX ? d * 0.5f : half;
            bool whole = true;
            for (int y = static_cast<int>(std::floor(cy - hy + 0.05f)); y <= static_cast<int>(std::floor(cy + hy - 0.05f)); ++y) {
                for (int x = static_cast<int>(std::floor(cx - hx + 0.05f)); x <= static_cast<int>(std::floor(cx + hx - 0.05f)); ++x) {
                    whole = whole && floorAt(x, y) && stairsAt(x, y, 0) == 0 && stairsAt(x, y, 1) == 0;
                }
            }
            if (!whole) continue;
            for (int i = 0; i < times; ++i) {
                const float off = (static_cast<float>(i) - static_cast<float>(times - 1) * 0.5f) * (w + 0.4f);
                put(townDressText(rug, "piece"), cx + (alongX ? off : 0.0f), cy + (alongX ? 0.0f : off), 0.0f, alongX ? 0.0f : 90.0f);
            }
            rugX = hx;
            rugY = hy;
            break;
        }
        for (int y = room.minY; y < room.minY + room.sizeY; ++y) {
            for (int x = room.minX; x < room.minX + room.sizeX; ++x) {
                const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                if (wallAt(x, y) || !roofedAt(x, y) || stairsAt(x, y, 1) != 0) continue;
                put(oneOf(townDressAt(look, "ceiling"), CellPos{x, y, 0}, 0x6365696CULL), px, py, storey_ + 1 < floors_ && sight_.wallUp ? -kTownSlab : 0.0f, 0.0f, true);
                if (!floorAt(x, y) || stairsAt(x, y, 0) != 0) continue;
                if (std::abs(px - cx) < rugX + 0.3f && std::abs(py - cy) < rugY + 0.3f) continue;
                const uint64_t roll = townDressRoll(plan_.seed, x, y, salted(0x666C6FULL));
                put(oneOf(townDressAt(look, "strewn"), CellPos{x, y, 0}, 0x737472ULL), px, py, 0.0f, 90.0f * static_cast<float>(roll % 4) + static_cast<float>((roll >> 8) % 21) - 10.0f);
            }
        }
    }

    // A rail on every edge of the hole in this floor that isn't a wall's, but for the one people step off the stairs at.
    void rails(const TownDressHouse& h) {
        const std::string rail = townDressText(style_, "rail");
        if (rail.empty() || storey_ == 0) return;
        constexpr int kOff[4] = {2, 1, 0, 3};  // the side (kTownDressSides) one steps off at, by the stairs' Rot4
        for (int y = h.rect.minY + 1; y < h.rect.minY + h.rect.sizeY - 1; ++y) {
            for (int x = h.rect.minX + 1; x < h.rect.minX + h.rect.sizeX - 1; ++x) {
                const int rot = stairsAt(x, y, 0);
                for (int s = 0; rot != 0 && s < 4; ++s) {
                    const TownDressSide& side = kTownDressSides[s];
                    const int nx = x + side.outX, ny = y + side.outY;
                    if (s == kOff[(rot - 1) % 4] || !floorAt(nx, ny) || stairsAt(nx, ny, 0) != 0) continue;
                    put(rail, static_cast<float>(x) + 0.5f + static_cast<float>(side.outX) * 0.5f, static_cast<float>(y) + 0.5f + static_cast<float>(side.outY) * 0.5f, 0.0f, side.yaw);
                }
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

    // ---- the landing places of a town in the air: one large flat piece each, a different one of `pieces` every time ----
    void landings() {
        const TownDressJson& pieces = townDressAt(townDressAt(dress_, "landing"), "pieces");
        if (!pieces.is_array() || pieces.empty()) return;
        for (size_t i = 0; i < plan_.landings.size(); ++i) {
            const CellRect& r = plan_.landings[i];
            put(pieces[i % pieces.size()].get<std::string>(), static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f,
                static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f, 0.0f, 90.0f * static_cast<float>((plan_.seed >> i) % 4));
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

    static constexpr float kTownSlab = 0.21f;     // an upper floor's thickness, and a little
    static constexpr float kTownFillIn = 0.375f;  // from the building's edge to the walls' faces
    static constexpr float kTownVerge = 0.4f;     // how far a roof stands out over its ends

    static constexpr float kTownLeanEave = 2.02f;  // a lean-to's low side, over a post's head

    struct Look {
        TownDressJson roof;
        int step = 0;  // how steep, of three
        float steep = 1.0f;
    };

    const TownDressJson none_;
    const TownDressJson& style_;
    const TownDressJson& dress_;
    const TownDressPlan& plan_;
    const TownDressSight& sight_;
    std::vector<SiteDressPiece> out_;
    // Of the house being dressed: its purpose's rules, its roof, where the roof starts and how much steeper it is.
    const TownDressJson* rules_ = &none_;
    TownDressJson look_;
    float base_ = kTownWallTop;
    int floors_ = 1;     // how many storeys it has
    int storey_ = 0;     // the one being dressed
    float lift_ = 0.0f;  // its floor over the ground, for what is inside
    float steep_ = 1.0f;
    bool lean_ = false;
    std::vector<std::pair<size_t, Look>> looks_;
};

}  // namespace

std::string townWallOf(const std::string& styleJson, const std::string& kind, uint64_t seed, const std::string& plot, const std::string& purpose) {
    const TownDressJson style = TownDressJson::parse(styleJson, nullptr, false);
    if (style.is_discarded()) {
        return std::string();
    }
    const std::string own = townDressText(townDressFace(townDressAt(style, "dress"), townDressPurpose(style, purpose), kind, seed, plot), "wall");
    return own.empty() ? townDressText(style, "wall") : own;
}

std::string townDoorOf(const std::string& styleJson, const std::string& kind, const std::string& purpose) {
    const TownDressJson style = TownDressJson::parse(styleJson, nullptr, false);
    if (style.is_discarded()) {
        return "Door";
    }
    if (const std::string leaf = townDressText(townDressPurpose(style, purpose), "leaf"); !leaf.empty()) {
        return leaf;
    }
    const TownDressJson& own = townDressFor(townDressAt(townDressAt(style, "dress"), "leaf"), kind);
    return own.is_string() ? own.get<std::string>() : std::string("Door");
}

std::vector<SiteDressPiece> dressTown(const DefDatabase& defs, const TownDressPlan& plan, const TownDressSight& sight) {
    const TownDressJson style = TownDressJson::parse(townStyleJson(defs, plan.style), nullptr, false);
    if (style.is_discarded() || !sight.wall || !sight.door || !sight.roofed) {
        return {};
    }
    return TownDresser(style, plan, sight).run();
}

std::vector<SiteDressPiece> dressTown(const Sim& sim, const Town& town) {
    if (town.style.empty() || !town.onMap) {
        return {};
    }
    TownDressPlan plan;
    plan.style = town.style;
    plan.seed = town.styleSeed;
    plan.wall = CellRect{town.mapX + town.wallX, town.mapY + town.wallY, town.wallW, town.wallH, town.mapLevel};
    for (const TownSite& s : town.sites) {
        const CellRect r{town.mapX + s.x, town.mapY + s.y, s.w, s.h, town.mapLevel};
        if (s.kind == TownSiteKind::Gate) {
            plan.gate = r;
        } else if (s.kind == TownSiteKind::Landing) {
            plan.landings.push_back(r);
        } else if (s.kind != TownSiteKind::Field && s.kind != TownSiteKind::Square && s.kind != TownSiteKind::Yard && s.kind != TownSiteKind::Tower && s.kind != TownSiteKind::Landing) {
            plan.houses.push_back(TownDressHouse{s.plot, townSiteKindName(s.kind), r, s.facing.empty() ? 'S' : s.facing[0], townPurposeOf(s.preset)});
        }
    }
    const Map& map = sim.map();
    const auto& reg = sim.things().registry();
    const auto is = [&](int x, int y, bool door, int storey = 0) {
        const CellPos c{x, y, town.mapLevel + storey};
        const Entity e = (storey == 0 || c.level < Map::kLevels) && map.inBounds(c) ? map.buildingAt(c) : kNoEntity;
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
    // A roof, or the floor of the storey over it, or the stairs up to that.
    const auto over = [&map](CellPos c) {
        const CellPos up{c.x, c.y, c.level + 1};
        return map.inBounds(c) && (map.roof(c) != Roof::None || (up.level < Map::kLevels && (map.upperFloor(up) || map.stairwell(up))));
    };
    sight.roofed = [over, level = town.mapLevel](int x, int y) { return over(CellPos{x, y, level}); };
    if (town.mapLevel < Map::kLevels) {
        sight.wallUp = [is](int x, int y, int storey) { return is(x, y, false, storey); };
        sight.roofedUp = [over, level = town.mapLevel](int x, int y, int storey) { return level + storey < Map::kLevels && over(CellPos{x, y, level + storey}); };
        sight.floorUp = [&map, level = town.mapLevel](int x, int y, int storey) {
            const CellPos c{x, y, level + storey};
            return c.level < Map::kLevels && map.inBounds(c) && map.upperFloor(c);
        };
        sight.stairsUp = [&](int x, int y, int storey) {
            const CellPos c{x, y, town.mapLevel + storey - 1};
            const Entity e = c.level < Map::kLevels && map.inBounds(c) ? map.buildingAt(c) : kNoEntity;
            const Footprint* print = e != kNoEntity ? reg.try_get<Footprint>(e) : nullptr;
            return print != nullptr && sim.defs().get(reg.get<Thing>(e).def).has("building.climb") ? 1 + static_cast<int>(print->rotation) : 0;
        };
    }
    // Fields are ploughed, not strewn with stones; a laid floor is a lane, or the square where the plan has it.
    std::vector<CellRect> fields, squares;
    for (const TownSite& s : town.sites) {
        const CellRect r{town.mapX + s.x, town.mapY + s.y, s.w, s.h, town.mapLevel};
        if (s.kind == TownSiteKind::Field) fields.push_back(r);
        if (s.kind == TownSiteKind::Square) squares.push_back(r);
    }
    const auto among = [](const std::vector<CellRect>& list, CellPos c) {
        return std::any_of(list.begin(), list.end(), [c](const CellRect& r) { return r.contains(c); });
    };
    sight.ground = [&](int x, int y) {
        const CellPos c{x, y, town.mapLevel};
        if (!map.inBounds(c) || map.buildingAt(c) != kNoEntity || map.roof(c) != Roof::None || !map.groundWalkable(c) || among(fields, c)) {
            return TownGround::None;
        }
        if (!sim.floors().at(c).valid()) return TownGround::Bare;
        return among(squares, c) ? TownGround::Square : TownGround::Lane;
    };
    return dressTown(sim.defs(), plan, sight);
}

}  // namespace colony
