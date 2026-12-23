// The green a wet, warm city can't keep out: trees that people planted, weeds and moss where rain water ends up, creepers up the
// walls beside the downpipes, and now and then a plot whose house fell down and that nobody cleared. Every plant has a cause, all of
// it stands clear of doors, gates and walkways, and none of it changes what was placed before (own dice throughout).
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

// What already stands on the ground, so a planter never ends up in a parked car or a lamp post.
class GroundThings {
public:
    void add(double x, double y, double r) { cells_[{key(x), key(y)}].push_back({x, y, r}); }

    bool free(const Vec2& p, double r) const {
        for (int i = -1; i <= 1; ++i) {
            for (int j = -1; j <= 1; ++j) {
                const auto it = cells_.find({key(p.x) + i, key(p.y) + j});
                if (it == cells_.end()) {
                    continue;
                }
                for (const Thing& t : it->second) {
                    if (std::hypot(t.x - p.x, t.y - p.y) < t.r + r) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

private:
    struct Thing {
        double x, y, r;
    };
    static int key(double v) { return static_cast<int>(std::floor(v / 4.0)); }
    std::map<std::pair<int, int>, std::vector<Thing>> cells_;
};

// Ivy that climbs in front of a wall. yaw is the wall's: its leaves come out along local -Y.
void climber(Emit& e, double x, double y, double yaw, double high, Rng& rng) {
    const char* const kinds[] = {"SM_ClimbingMonstera_grown_0", "SM_ClimbingMonstera_grown_1", "SM_ClimbingPothos_grown_1", "SM_ClimbingPothos_grown_0"};
    const int first = pick(rng, 4);
    int step = 0;
    for (double z = 0.05; z < high - 1.0; z += 2.7) {
        const double grow = std::min(1.0, 0.35 + (high - z) / 6.0);  // thinner towards its tip
        const double wide = grow * (0.95 + 0.4 * rng.unit());
        e.piece(kinds[(first + (step++ % 2)) % 4], x - 0.15 + 0.3 * rng.unit(), y, z, rng, yaw + 180.0, wide, 0.7 * wide, 0.9 + 0.2 * rng.unit());
    }
}

// The foot of a wet wall: moss in the corner, ferns out of the joint. x runs along the wall, whose face is at y.
void wetFoot(Emit& e, double x, double y, double z, double yaw, Rng& rng) {
    e.piece("DX_Moss" + std::to_string(pick(rng, 3)), x, y, z, rng, yaw, 0.8 + 0.6 * rng.unit(), 0.8 + 0.5 * rng.unit(), 1.0);
    if (chance(rng, 0.55)) {
        const char* const ferns[] = {"SM_LadyFern_grown_2", "SM_SwordFern_grown_1", "SM_SwordFern_grown_0", "SM_BirdsNestFern_grown_0", "SM_Taro_grown_1"};
        const double size = 0.35 + 0.35 * rng.unit();
        const double out = 0.16;
        const double turn = yaw / kDeg;
        e.piece(ferns[pick(rng, 5)], x + std::sin(turn) * out, y - std::cos(turn) * out, z, rng, 360.0 * rng.unit(), size, size, size);
    }
}

void planter(Emit& e, double s, double y, double turn, Rng& rng) {
    e.piece("DX_PlanterBox", s, y, 0.12, rng, turn);
    const double soil = 0.12 + 0.6;
    const float roll = rng.unit();
    double size = 0.75 + 0.25 * rng.unit();
    if (roll < 0.34f) {
        e.piece(chance(rng, 0.5) ? "SM_FountainFanPalm_grown_0" : "SM_FountainFanPalm_grown_1", s, y, soil, rng, 360.0 * rng.unit(), size * 0.85, size * 0.85, size);
    } else if (roll < 0.52f) {
        size *= 0.8;
        e.piece("SM_TravellersPalm_grown_0", s, y, soil, rng, turn - 8.0 + 16.0 * rng.unit(), size, size, size);  // a flat fan, spread along the street
    } else if (roll < 0.80f) {
        e.piece(chance(rng, 0.5) ? "SM_UnderstoreySapling_grown_0" : "SM_UnderstoreySapling_grown_2", s, y, soil, rng, 360.0 * rng.unit(), 1.1 * size, 1.1 * size, 1.25 * size);
    } else {
        e.piece(chance(rng, 0.5) ? "SM_Banana_grown_0" : "SM_Banana_grown_1", s, y, soil, rng, 360.0 * rng.unit(), 0.62 * size, 0.62 * size, 0.85 * size);
    }
    const char* const low[] = {"SM_TiPlant_grown_1", "SM_TiPlant_grown_2", "SM_CannaLily_grown_0", "SM_CannaLily_grown_1", "SM_Taro_grown_1",
                               "SM_BirdsNestFern_grown_0", "SM_SwordFern_grown_0"};
    const int a = pick(rng, 7);
    for (const double off : {-0.78, 0.72}) {
        const double k = 0.5 + 0.25 * rng.unit();
        e.piece(low[(a + (off > 0 && chance(rng, 0.5) ? 1 : 0)) % 7], s + off + 0.1 * rng.unit(), y, soil, rng, 360.0 * rng.unit(), k, k, k);
    }
    if (chance(rng, 0.4)) {  // something trails over the edge
        e.piece("SM_VineCurtain_young_0", s - 0.6 + 1.2 * rng.unit(), y - 0.4 * std::cos(turn / kDeg), soil + 0.02, rng, turn, 0.8, 0.7, 0.45);
    }
}

// A low, narrow house in a row, away from the squares: the kind that gets given up.
bool givenUp(const Lot& l, const Input& in, const Rules& rules, const SlaveYard& yard, std::uint64_t seed) {
    if ((l.kind != LotKind::Frame && l.kind != LotKind::Walkup) || l.w > 11 || l.id.find(".back") != std::string::npos) {
        return false;
    }
    const Vec2 mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
    if (std::hypot(mid.x - rules.focus.x, mid.y - rules.focus.y) > rules.detailRadius - 15.0) {
        return false;
    }
    const Box box = Box::fromCentre(mid.x, mid.y, l.yaw, l.w * 0.5 + 8.0, l.d * 0.5 + 8.0);
    for (const Commons& c : in.commons) {  // a square keeps its walls
        if (!c.ringway && Box::fromCentre(c.x, c.y, c.yaw, c.halfLength, c.halfWidth).overlaps(box, 0.0)) {
            return false;
        }
        for (const Ground& g : c.ground) {
            if (Box::fromCentre(g.x, g.y, g.yaw, g.halfLength, g.halfWidth).overlaps(box, 0.0)) {
                return false;
            }
        }
    }
    if (yard.built && lotBox(yard.lot).overlaps(box, 0.0)) {
        return false;
    }
    Rng rng(seedFor(seed, l.id + ".fell"));
    return chance(rng, 0.07);
}

}  // namespace

void overgrowLots(const Input& in, const Rules& rules, Output& out, std::uint64_t seed) {
    std::vector<Lot> stay;
    for (const Lot& l : out.lots) {
        const bool near = std::any_of(out.gardens.begin(), out.gardens.end(), [&](const Lot& g) { return std::hypot(g.x - l.x, g.y - l.y) < 45.0; });
        (!near && givenUp(l, in, rules, out.slaveMarket, seed) ? out.gardens : stay).push_back(l);
    }
    out.lots = std::move(stay);
    for (const Lot& g : out.gardens) {  // the neighbours' sides stand free now
        const Frame f(g.x, g.y, g.yaw);
        const Vec2 right = f.at(g.w, 0.0);
        for (Lot& l : out.lots) {
            const Vec2 end = Frame(l.x, l.y, l.yaw).at(l.w, 0.0);
            if (std::hypot(l.x - right.x, l.y - right.y) < 0.1) {
                l.joinLeft = false;
            }
            if (std::hypot(end.x - g.x, end.y - g.y) < 0.1) {
                l.joinRight = false;
            }
        }
    }
}

void dressGarden(const Lot& lot, Output& out, std::uint64_t seed) {
    Rng rng(seedFor(seed, lot.id + ".garden"));
    Emit e(out, Frame(lot.x, lot.y, lot.yaw));
    const double w = lot.w;
    const double d = lot.d;
    e.piece("DX_LotSoil", w * 0.5, d * 0.5, 0.0, rng, 180.0 * pick(rng, 2), w, d, 1.0);
    e.piece("DX_LotWall", w * 0.5, 0.16, 0.0, rng, 180.0 * pick(rng, 2), w / 6.0, 1.0, 0.85 + 0.25 * rng.unit());
    e.piece("DX_LotRubble", w * (0.25 + 0.5 * rng.unit()), 1.9, 0.0, rng, 360.0 * rng.unit());
    e.piece("DX_LotRubble", w * (0.25 + 0.5 * rng.unit()), d - 1.9, 0.0, rng, 360.0 * rng.unit(), 1.1, 1.1, 1.3);
    // One tree has had time to grow, its crown over the wall.
    const char* const trees[] = {"SM_Cecropia_grown_0", "SM_FlameTree_grown_0", "SM_SeaHibiscus_grown_0", "SM_FlameTree_grown_1"};
    const int tree = pick(rng, 4);
    const double tall = tree == 0 ? 0.85 : tree == 2 ? 0.75 : 0.58;
    const double tx = w * (0.42 + 0.16 * rng.unit());
    const double ty = d * (0.5 + 0.1 * rng.unit());
    e.piece(trees[tree], tx, ty, 0.1, rng, 360.0 * rng.unit(), tall, tall, tall * (0.95 + 0.2 * rng.unit()));
    // Under it: big leaves in the middle, ferns and young growth round them, all of it self sown.
    const char* const big[] = {"SM_Banana_grown_0", "SM_GiantElephantEar_grown_0", "SM_GiantElephantEar_grown_1", "SM_Banana_grown_1", "SM_ShrubRoundleaf_grown_0",
                               "SM_UnderstoreySapling_grown_0", "SM_ShrubRoundleaf_grown_1"};
    const char* const low[] = {"SM_Taro_grown_1", "SM_Monstera_grown_0", "SM_SwordFern_grown_0", "SM_LadyFern_grown_2", "SM_CannaLily_grown_1", "SM_SwordFern_grown_1",
                               "SM_Taro_grown_1"};
    std::vector<Vec2> stand{{tx, ty}};
    const int many = static_cast<int>(w * d * 0.11);
    for (int i = 0; i < many * 4 && static_cast<int>(stand.size()) <= many; ++i) {
        const Vec2 p{1.1 + rng.unit() * (w - 2.2), 1.3 + rng.unit() * (d - 2.4)};
        if (std::all_of(stand.begin(), stand.end(), [&](const Vec2& q) { return std::hypot(p.x - q.x, p.y - q.y) > 1.5; })) {
            const double size = 0.7 + 0.45 * rng.unit();
            e.piece(big[pick(rng, 7)], p.x, p.y, 0.08, rng, 360.0 * rng.unit(), size * 0.8, size * 0.8, size);
            stand.push_back(p);
        }
    }
    for (int i = 0; i < static_cast<int>(w * d * 0.3); ++i) {
        const double size = 0.6 + 0.6 * rng.unit();
        e.piece(low[pick(rng, 7)], 0.5 + rng.unit() * (w - 1.0), 0.8 + rng.unit() * (d - 1.4), 0.06, rng, 360.0 * rng.unit(), size, size, size);
    }
    for (int i = 0; i < static_cast<int>(w * d * 0.12); ++i) {
        e.piece(chance(rng, 0.5) ? "SM_BrownLitter_dead_0" : "SM_BrownLitter_dead_1", 0.5 + rng.unit() * (w - 1.0), 0.5 + rng.unit() * (d - 1.0), 0.12, rng, 360.0 * rng.unit(), 1.4, 1.4, 1.2);
    }
    for (double x = 0.5; x < w; x += 1.1 + 0.8 * rng.unit()) {  // it comes over the wall and through the gap
        wetFoot(e, x, 0.03, 0.12, 0.0, rng);
    }
    // The blind sides of the houses next door: this is where creepers have the most to climb.
    const double wall = std::min(12.0, lot.height() + 2.0);
    for (const bool right : {false, true}) {
        for (double y = 1.6 + rng.unit(); y < d - 0.8; y += 1.5 + 1.6 * rng.unit()) {
            climber(e, right ? w - 0.05 : 0.05, y, right ? -90.0 : 90.0, wall * (0.45 + 0.55 * rng.unit()), rng);
        }
    }
}

void growGreen(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    const double reach = rules.detailRadius + 10.0;
    const auto near = [&](double x, double y, double limit) { return std::hypot(x - rules.focus.x, y - rules.focus.y) < limit; };
    GroundThings things;
    std::vector<Instance> pipes;
    for (const auto& [name, list] : out.pieces) {
        const bool pipe = name == "SR_Downpipe" || name == "DX_PipeBig" || name == "DX_PipeV";
        if (name.rfind("DX_Pavement", 0) == 0 || name.rfind("DX_Shell", 0) == 0 || name.rfind("DX_Drain", 0) == 0) {
            continue;
        }
        const double r = name == "covered_car" ? 2.6 : name == "SR_Scooter" ? 0.9 : name == "UR_Palm" ? 1.0 : 0.45;
        for (const Instance& i : list) {
            if (i.z < 0.5f && near(i.x, i.y, reach)) {
                things.add(i.x, i.y, r);
                if (pipe && i.sx > 0.9f) {
                    pipes.push_back(i);
                }
            }
        }
    }
    std::vector<Vec2> planted;
    for (const Street& street : in.streets) {
        if (street.kind == "Expressway" || street.kind == "Edge" || street.kind == "Market") {
            continue;
        }
        const int tag = static_cast<int>(&street - in.streets.data());
        const double kerb = street.width * 0.5;
        const double wall = kerb + rules.pavement;
        for (std::size_t k = 1; k < street.points.size(); ++k) {
            const Vec2 a = street.points[k - 1];
            const Vec2 b = street.points[k];
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (len < 8.0) {
                continue;
            }
            Emit e(out, Frame(a.x, a.y, std::atan2(b.y - a.y, b.x - a.x) * kDeg));
            Rng rng(seedFor(seed, street.id + ".green" + std::to_string(k)));
            const auto open = [&](double s, double y, double limit) {
                const Vec2 p = e.frame().at(s, y);
                return near(p.x, p.y, limit) && !packer.streets().covers(p.x, p.y, tag) && !packer.gates().covers(p.x, p.y, -1) && !packer.blocked().covers(p.x, p.y, -1);
            };
            for (const double side : {1.0, -1.0}) {
                const double turn = side > 0 ? 0.0 : 180.0;
                // Trees: somebody set these out, so they keep their distances.
                double next = 5.0 + 5.0 * rng.unit();
                for (double s = next; s < len - 4.0; s += 1.0) {
                    if (s < next) {
                        continue;
                    }
                    const double y = side * (kerb + 0.47);
                    if (open(s - 1.4, y, rules.detailRadius) && open(s + 1.4, y, rules.detailRadius) && things.free(e.frame().at(s - 0.8, y), 0.5) &&
                        things.free(e.frame().at(s, y), 0.5) && things.free(e.frame().at(s + 0.8, y), 0.5)) {
                        planter(e, s, y, turn, rng);
                        planted.push_back(e.frame().at(s, y));
                        next = s + 9.0 + 9.0 * rng.unit();
                    }
                }
                if (kerb >= 5.5) {  // room for a real tree at the edge of a wide road
                    const double y = side * (kerb - 1.2);
                    for (double s = 9.0 + 6.0 * rng.unit(); s < len - 7.0; s += 19.0 + 12.0 * rng.unit()) {
                        const Vec2 p = e.frame().at(s, y);
                        if (!open(s, y, rules.detailRadius) || !things.free(p, 1.3)) {
                            continue;
                        }
                        const char* const trees[] = {"SM_FlameTree_grown_0", "SM_FlameTree_grown_1", "SM_SeaHibiscus_grown_0", "SM_CoconutPalm_grown_1"};
                        const int tree = pick(rng, 4);
                        const double size = (tree == 2 ? 0.62 : tree == 3 ? 0.72 : 0.52) * (0.92 + 0.16 * rng.unit());
                        e.piece("DX_PlanterRing", s, y, 0.0, rng, 360.0 * rng.unit());
                        e.piece(trees[tree], s, y, 0.36, rng, 360.0 * rng.unit(), size, size, 1.1 * size);
                        for (int i = 0; i < 7; ++i) {
                            const double g = 6.283 * rng.unit();
                            const double r = 0.4 + 2.4 * rng.unit();
                            const bool inside = r < 0.75;
                            if (inside || r > 1.3) {
                                e.piece(chance(rng, 0.5) ? "SM_BrownLitter_dead_0" : "SM_BrownLitter_dead_1", s + r * std::cos(g), y - side * std::fabs(r * std::sin(g)), inside ? 0.38 : 0.01, rng,
                                        360.0 * rng.unit());
                            }
                        }
                        planted.push_back(p);
                        things.add(p.x, p.y, 1.1);
                    }
                }
                // Weeds: in the crack between kerb and road, and where the pavement meets the walls. They come in runs.
                double damp = rng.unit();
                for (double s = 0.6; s < len - 0.5; s += 0.45 + 0.9 * rng.unit()) {
                    if (rng.unit() < 0.14f) {
                        damp = rng.unit();
                    }
                    if (rng.unit() > static_cast<float>(damp * damp)) {
                        continue;
                    }
                    const bool foot = chance(rng, 0.45);
                    const double y = side * (foot ? wall - 0.1 - 0.08 * rng.unit() : kerb - 0.05);
                    const Vec2 p = e.frame().at(s, y);
                    if (!open(s, y, rules.detailRadius) || !things.free(p, 0.05)) {
                        continue;
                    }
                    const char* const weeds[] = {"SM_SeedGrass_grown_3", "SM_CreepingVine_grown_0", "SM_CreepingVine_grown_2", "SM_CreepingVine_grown_3", "SM_SeedGrass_grown_3", "SM_LadyFern_grown_2"};
                    const int kind = pick(rng, foot ? 6 : 5);
                    const double size = kind == 5 ? 0.3 + 0.25 * rng.unit() : 0.7 + 0.8 * rng.unit();
                    e.piece(weeds[kind], s, y, foot ? 0.12 : 0.01, rng, 360.0 * rng.unit(), size, size, size);
                }
            }
        }
    }
    // Where rain water comes down: moss and ferns at the foot of the pipe, and beside every third one a creeper that has climbed it.
    std::sort(pipes.begin(), pipes.end(), [](const Instance& p, const Instance& q) { return p.x != q.x ? p.x < q.x : p.y < q.y; });
    for (const Instance& pipe : pipes) {
        const Frame f(pipe.x, pipe.y, pipe.yaw);
        const Vec2 ahead = f.at(0.0, -0.4);
        if (packer.gates().covers(ahead.x, ahead.y, -1) || packer.blocked().covers(ahead.x, ahead.y, -1) || packer.taken().covers(ahead.x, ahead.y, -1)) {
            continue;  // that wall stands against another
        }
        Rng rng(seedFor(seed, "pipe" + std::to_string(static_cast<int>(pipe.x * 10.0f)) + "," + std::to_string(static_cast<int>(pipe.y * 10.0f))));
        Emit e(out, f);
        const double ground = packer.streets().covers(ahead.x, ahead.y, -1) ? 0.12 : 0.0;
        if (chance(rng, 0.8)) {
            wetFoot(e, 0.0, 0.0, ground, 0.0, rng);
        }
        if (chance(rng, 0.3)) {
            climber(e, 0.25, -0.02, 0.0, 2.6 + 6.5 * rng.unit(), rng);
        }
    }
    std::erase_if(out.people, [&](const Person& p) {  // nobody walks through a planter
        return p.z < 0.5f && std::any_of(planted.begin(), planted.end(), [&](const Vec2& q) { return std::hypot(p.x - q.x, p.y - q.y) < 1.35; });
    });
}

}  // namespace colony::district
