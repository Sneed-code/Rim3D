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

enum class DressWhere : uint8_t { WallFoot, Corner, Floor, Beside, WallFace };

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

std::vector<DressRule> dressRules(const DefDatabase& defs, const std::string& kind) {
    std::vector<DressRule> out;
    const Def* def = defs.find("Rules", "SiteDressRules");
    if (def == nullptr) {
        return out;
    }
    const std::string list = "kinds." + kind;
    for (size_t i = 0; i < def->count(list.c_str()); ++i) {
        const std::string at = list + "." + std::to_string(i) + ".";
        const auto path = [&](const char* name) { return at + name; };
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
                                        : DressWhere::Floor;
        r.chance = static_cast<float>(def->number(path("chance").c_str()));
        r.patch = static_cast<float>(def->number(path("patch").c_str()));
        r.scaleLo = static_cast<float>(def->numberAt(path("scale").c_str(), 0, 1.0));
        r.scaleHi = static_cast<float>(def->numberAt(path("scale").c_str(), 1, 1.0));
        r.heightLo = static_cast<float>(def->numberAt(path("height").c_str(), 0, 1.6));
        r.heightHi = static_cast<float>(def->numberAt(path("height").c_str(), 1, 1.6));
        r.under = def->flag(path("under").c_str());
        if (!r.pieces.empty()) {
            out.push_back(std::move(r));
        }
    }
    return out;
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
            return SiteDressCell::Taken;
        }
        // Only on a laid floor: outside it the land draws its own leaves and stones.
        return sim.floors().at(c).valid() ? SiteDressCell::Floor : SiteDressCell::Outside;
    };
    sight.thing = [&](int x, int y) {
        const Def* def = defAt(x, y);
        return def != nullptr ? def->defName() : std::string();
    };
    if (const Def* wall = sim.defs().find("Things", "Wall")) {
        sight.wallThickness = static_cast<float>(wall->number("visual.link.thickness", 0.25));
    }
    return dressSite(sim.defs(), site.kind, site.rect, site.seed, sight);
}

}  // namespace colony
