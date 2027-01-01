// A second floor for people on foot over the streets (docs/design/city-layers.md): squares of deck between the towers, with railings
// where they end, columns down to the street, stairs up from it, and what stands on it. The plan says where it goes; everything else
// follows from that.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr double kLayerEdge = 1.0;       // the railing's strip lies outside the squares, this wide
constexpr double kLayerRailway = 4.5;    // from the middle of the world railway's beam: the train and the walk beside it
constexpr double kLayerHead = 2.6;       // a column this near a road stands in the way of what drives there

enum class LayerSquare : std::uint8_t { Open, Deck, House };

struct LayerSide {                       // of a square: outwards, and the turn of a railing whose outside is its -Y
    int dx, dy;
    double yaw;
};
constexpr LayerSide kLayerSides[4] = {{0, -1, 0.0}, {1, 0, 90.0}, {0, 1, 180.0}, {-1, 0, 270.0}};

bool layerIn(const std::array<double, 4>& r, double x, double y) { return x > r[0] && x < r[2] && y > r[1] && y < r[3]; }

double layerSpan(const Vec2& a, const Vec2& b, const Vec2& p) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / std::max(0.01, dx * dx + dy * dy), 0.0, 1.0);
    return std::hypot(p.x - a.x - dx * t, p.y - a.y - dy * t);
}

}  // namespace

double raisedStairHeight(double along) {
    static constexpr std::array<std::array<double, 2>, 6> kSteps{{{0.0, 0.0}, {4.522, 3.054}, {5.422, 3.054}, {9.644, 5.946}, {10.544, 5.946}, {kRaisedStairLong, kRaisedZ}}};
    for (std::size_t i = 1; i < kSteps.size(); ++i) {
        if (along <= kSteps[i][0]) {
            const double t = std::clamp((along - kSteps[i - 1][0]) / (kSteps[i][0] - kSteps[i - 1][0]), 0.0, 1.0);
            return kSteps[i - 1][1] + (kSteps[i][1] - kSteps[i - 1][1]) * t;
        }
    }
    return kRaisedZ;
}

// The glow of the tower centre reaches into the older districts: signs on the fronts of their main streets, fewer round the corner,
// none a block further on. tidyDistrict takes away the ones that would hang over a window or in another thing.
void hangMainSigns(const Input& in, const Rules& rules, Output& out, std::uint64_t seed) {
    const MainSigns& how = rules.mainSigns;
    if (in.mainSigns <= 0.0 || how.rules.empty()) {
        return;
    }
    const auto away = [&](const Vec2& p) {
        double best = 1e9;
        for (const Street& s : in.streets) {
            if (std::find(how.streets.begin(), how.streets.end(), s.kind) == how.streets.end()) {
                continue;
            }
            for (std::size_t i = 1; i < s.points.size(); ++i) {
                best = std::min(best, layerSpan(s.points[i - 1], s.points[i], p) - s.width * 0.5);
            }
        }
        return best;
    };
    for (const Lot& lot : out.lots) {
        const Frame front(lot.x, lot.y, lot.yaw);
        const double far = away(front.at(lot.w * 0.5, -1.0));
        const double share = in.mainSigns * (far < 9.0 ? 1.0 : how.side * std::clamp(1.0 - far / how.fade, 0.0, 1.0));
        if (share <= 0.0 || std::hypot(lot.x - rules.focus.x, lot.y - rules.focus.y) > rules.detailRadius + rules.wholeTile) {
            continue;
        }
        Rng rng(seedFor(seed, lot.id + ".mainsigns"));
        Emit e(out, front);
        e.belongs(lot.story);
        const int bays = std::max(1, lot.w / 3);
        const double wide = static_cast<double>(lot.w) / bays;
        for (const SignRule& r : how.rules) {
            for (double up = 0.0; up < lot.height() - r.high - 1.0; up += r.each > 0.0 ? r.each : 1e9) {
                for (int b = r.edge ? 1 : 0; b < bays; ++b) {
                    const double foot = up + r.low + (r.high - r.low) * rng.unit();
                    if (!chance(rng, r.share * share)) {
                        continue;
                    }
                    const std::string what = choose(r.what, rng);
                    const double x = wide * (b + (r.edge ? 0.0 : 0.5));
                    e.piece(what, x, -r.out, foot, rng).style = static_cast<float>(pick(rng, 5));
                    if (!r.light.empty()) {
                        e.light(r.light, x, -r.out - 1.2, foot + 0.5, 3000.0 + 5000.0 * rng.unit(), r.watts);
                    }
                }
            }
        }
    }
}

void layRaisedFloor(const Input& in, const Rules& rules, Output& out, std::uint64_t seed) {
    const RaisedPlan& plan = in.raised;
    const RaisedRule& how = rules.character.raised;
    if (plan.floors.empty() || how.slabs.empty()) {
        return;
    }
    using Key = std::pair<int, int>;
    std::map<Key, LayerSquare> squares;
    const auto keyOf = [](double v) { return static_cast<int>(std::floor(v / kRaisedTile)); };
    const auto middle = [](const Key& k) { return Vec2{(k.first + 0.5) * kRaisedTile, (k.second + 0.5) * kRaisedTile}; };
    const auto at = [&](int x, int y) {
        const auto it = squares.find({x, y});
        return it == squares.end() ? LayerSquare::Open : it->second;
    };

    // ---- Which squares there are -----------------------------------------------------------------------------------------
    for (const std::array<double, 4>& r : plan.floors) {
        for (int y = keyOf(r[1] + 0.1); y <= keyOf(r[3] - 0.1); ++y) {
            for (int x = keyOf(r[0] + 0.1); x <= keyOf(r[2] - 0.1); ++x) {
                squares[{x, y}] = LayerSquare::Deck;
            }
        }
    }
    for (auto& [k, what] : squares) {
        const Vec2 m = middle(k);
        const Box box = Box::fromCentre(m.x, m.y, 0.0, kRaisedTile * 0.5, kRaisedTile * 0.5);
        if (std::any_of(plan.holes.begin(), plan.holes.end(), [&](const std::array<double, 4>& r) { return layerIn(r, m.x, m.y); }) ||
            std::any_of(in.tracks.begin(), in.tracks.end(), [&](const DeckSpan& d) {
                return box.overlaps(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5, kLayerRailway), 0.0);
            }) ||
            std::any_of(in.decks.begin(), in.decks.end(), [&](const DeckSpan& d) {
                return d.z < 15.0 && box.overlaps(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5, d.width * 0.5 + 1.0), 0.0);
            })) {
            what = LayerSquare::Open;
        }
    }
    for (const Block& b : out.blocks) {
        if (b.high <= kRaisedZ + 0.05) {
            continue;  // the floor lies on its roof
        }
        const Box box = Box::fromCentre(b.x, b.y, b.yaw, b.w * 0.5, b.d * 0.5);
        const double reach = std::hypot(b.w, b.d) * 0.5;
        for (int y = keyOf(b.y - reach); y <= keyOf(b.y + reach); ++y) {
            for (int x = keyOf(b.x - reach); x <= keyOf(b.x + reach); ++x) {
                const Vec2 m = middle({x, y});
                if (box.overlaps(Box::fromCentre(m.x, m.y, 0.0, kRaisedTile * 0.5, kRaisedTile * 0.5), 0.2)) {
                    squares[{x, y}] = LayerSquare::House;
                }
            }
        }
    }
    const auto isDeck = [&](int x, int y) { return at(x, y) == LayerSquare::Deck; };

    // ---- The stairs, each only if there is a floor at its top -----------------------------------------------------------------
    Rng rng(seedFor(seed, "raised"));
    Emit e(out, Frame(0.0, 0.0, 0.0));
    BoxField keep;  // where nothing may stand on the floor
    for (const RaisedStair& s : plan.stairs) {
        const Frame f(s.x, s.y, s.yaw);
        const Vec2 top = f.at(0.0, kRaisedStairLong * 0.5 + 1.0);
        if (!isDeck(keyOf(top.x), keyOf(top.y))) {
            continue;
        }
        Emit q(out, f);
        q.piece(s.piece, 0.0, 0.0, kRaisedZ, rng);
        // What one sees of its back from the street under the floor: a wall, so that nobody walks in under the last steps.
        q.piece("DX_Shell@8", 0.0, kRaisedStairLong * 0.5 - 1.3, 0.0, rng, 0.0, 2.7, 2.2, kRaisedZ - 2.4);
        out.stairs.push_back(s);
        const Vec2 landing = f.at(0.0, kRaisedStairLong * 0.5 + 2.0);
        keep.add(Box::fromCentre(landing.x, landing.y, s.yaw, 1.8, 2.4), 0);
    }
    // Metres of a square's side, from its left end seen from outside, that a stair comes up through.
    const auto openings = [&](const Vec2& a, const LayerSide& side) {
        std::vector<std::array<double, 2>> gaps;
        for (const RaisedStair& s : out.stairs) {
            const Vec2 end = Frame(s.x, s.y, s.yaw).at(0.0, kRaisedStairLong * 0.5);
            const Frame f(a.x, a.y, side.yaw);
            const double along = (end.x - a.x) * f.c + (end.y - a.y) * f.s;
            const double off = -(end.x - a.x) * f.s + (end.y - a.y) * f.c;
            if (std::fabs(off) < 0.3 && along > -1.4 && along < kRaisedTile + 1.4) {
                gaps.push_back({along - 1.5, along + 1.5});
            }
        }
        std::sort(gaps.begin(), gaps.end());
        return gaps;
    };

    // ---- Squares, and a railing wherever they end ----------------------------------------------------------------------------
    std::vector<std::array<double, 3>> rims;  // the middle of a railing, and its turn
    int count = 0;
    for (const auto& [k, what] : squares) {
        if (what != LayerSquare::Deck) {
            continue;
        }
        const Vec2 m = middle(k);
        out.raised.push_back(m);
        std::string slab = choose(how.slabs, rng);
        const bool open = slab.find("Tree") != std::string::npos || slab.find("Hatch") != std::string::npos;  // something comes up through it
        const bool edge = std::any_of(std::begin(kLayerSides), std::end(kLayerSides), [&](const LayerSide& s) { return !isDeck(k.first + s.dx, k.second + s.dy); });
        if (open && (edge || keep.hits(Box::fromCentre(m.x, m.y, 0.0, 2.0, 2.0), -1, 0.0))) {
            slab = how.slabs.front().name;  // the middle of a square is no place for a tree where people come up, or beside a wall
        }
        Instance& laid = e.piece(slab, m.x, m.y, kRaisedZ, rng, 90.0 * pick(rng, 2));
        laid.lit = 1.0f;
        if (slab.find("Hatch") != std::string::npos) {
            keep.add(Box::fromCentre(m.x, m.y, 0.0, 1.1, 1.1), 0);
        }
        if (slab.find("Tree") != std::string::npos) {
            keep.add(Box::fromCentre(m.x, m.y, 0.0, 1.9, 1.9), 0);
            if (!rules.character.trees.empty()) {
                e.piece(rules.character.trees[static_cast<std::size_t>(pick(rng, static_cast<int>(rules.character.trees.size())))], m.x, m.y, kRaisedZ + 0.7, rng, 360.0 * rng.unit(), 0.62, 0.62, 0.62);
            }
        }
        if (++count % 3 == 0) {
            e.light("tube", m.x, m.y, kRaisedZ - 1.7, 4200.0, 60.0);
        }
        for (const LayerSide& s : kLayerSides) {
            if (at(k.first + s.dx, k.second + s.dy) != LayerSquare::Open) {
                continue;
            }
            // Its left end seen from outside. Where the floor goes on round a corner to the left, that side's railing takes the corner.
            const Frame f(m.x, m.y, s.yaw);
            const Vec2 a = f.at(-kRaisedTile * 0.5, -kRaisedTile * 0.5);
            const LayerSide& left = kLayerSides[(static_cast<std::size_t>(&s - kLayerSides) + 3) % 4];
            const LayerSide& right = kLayerSides[(static_cast<std::size_t>(&s - kLayerSides) + 1) % 4];
            double from = isDeck(k.first + s.dx + left.dx, k.second + s.dy + left.dy) ? kLayerEdge : 0.0;
            std::vector<std::array<double, 2>> runs;
            for (const std::array<double, 2>& gap : openings(a, s)) {
                if (gap[0] - from > 0.2) {
                    runs.push_back({from, gap[0]});
                }
                from = std::max(from, gap[1]);
            }
            if (kRaisedTile - from > 0.2) {
                runs.push_back({from, kRaisedTile});
            }
            const std::string rail = choose(how.rails, rng);
            for (const std::array<double, 2>& run : runs) {
                const double wide = run[1] - run[0];
                const Vec2 p = f.at((run[0] + run[1]) * 0.5 - kRaisedTile * 0.5, -kRaisedTile * 0.5 - kLayerEdge * 0.5);
                e.piece(wide > 5.9 ? rail : how.rails.front().name, p.x, p.y, kRaisedZ, rng, s.yaw, wide / kRaisedTile).lit = 1.0f;
                if (wide > 5.9) {
                    rims.push_back({p.x, p.y, s.yaw});
                }
            }
            // The outer corner to the right, once for both its sides.
            if (!how.corner.empty() && at(k.first + right.dx, k.second + right.dy) == LayerSquare::Open &&
                at(k.first + s.dx + right.dx, k.second + s.dy + right.dy) == LayerSquare::Open) {
                const Vec2 p = f.at(kRaisedTile * 0.5 + kLayerEdge * 0.5, -kRaisedTile * 0.5 - kLayerEdge * 0.5);
                e.piece(how.corner, p.x, p.y, kRaisedZ, rng, s.yaw + 90.0).lit = 1.0f;
            }
        }
    }

    // ---- Columns: every other corner of the squares, but not in a road, a house or a stair ----------------------------------------
    std::set<Key> corners;
    for (const auto& [k, what] : squares) {
        if (what == LayerSquare::Deck) {
            corners.insert({{k.first, k.second}, {k.first + 1, k.second}, {k.first, k.second + 1}, {k.first + 1, k.second + 1}});
        }
    }
    for (const Key& k : corners) {
        if (how.columns.empty() || (k.first + k.second) % 2 != 0) {
            continue;
        }
        double inX = 0.0;
        double inY = 0.0;
        for (const Key& q : {Key{k.first, k.second}, Key{k.first - 1, k.second}, Key{k.first, k.second - 1}, Key{k.first - 1, k.second - 1}}) {
            if (isDeck(q.first, q.second)) {
                inX += q.first == k.first ? 1.0 : -1.0;
                inY += q.second == k.second ? 1.0 : -1.0;
            }
        }
        const Vec2 p{k.first * kRaisedTile + std::clamp(inX, -1.0, 1.0), k.second * kRaisedTile + std::clamp(inY, -1.0, 1.0)};  // off the edge by a metre
        const Box foot = Box::fromCentre(p.x, p.y, 0.0, 0.95, 0.95);
        const bool road = std::any_of(in.streets.begin(), in.streets.end(), [&](const Street& s) {
            for (std::size_t i = 1; s.kind != "Expressway" && i < s.points.size(); ++i) {
                if (layerSpan(s.points[i - 1], s.points[i], p) < s.width * 0.5 + (s.width > 7.0 ? kLayerHead * 0.5 : 0.95)) {
                    return true;
                }
            }
            return false;
        });
        const bool house = std::any_of(out.blocks.begin(), out.blocks.end(), [&](const Block& b) { return foot.overlaps(Box::fromCentre(b.x, b.y, b.yaw, b.w * 0.5, b.d * 0.5), 0.0); });
        const bool stair = std::any_of(out.stairs.begin(), out.stairs.end(), [&](const RaisedStair& s) {
            return foot.overlaps(Box::fromCentre(s.x, s.y, s.yaw, 1.5, kRaisedStairLong * 0.5 + 2.5), 0.0);
        });
        if (!road && !house && !stair) {
            e.piece(choose(how.columns, rng), p.x, p.y, kRaisedZ, rng, 90.0 * pick(rng, 4));
        }
    }

    for (const Vec2& m : out.raised) {  // signs and lanterns on cables under it
        if (!how.hung.empty() && chance(rng, how.hungShare)) {
            const bool stair = std::any_of(out.stairs.begin(), out.stairs.end(), [&](const RaisedStair& s) { return std::hypot(s.x - m.x, s.y - m.y) < 13.0; });
            const bool house = std::any_of(out.blocks.begin(), out.blocks.end(), [&](const Block& b) { return Box::fromCentre(m.x, m.y, 0.0, 4.2, 4.2).overlaps(Box::fromCentre(b.x, b.y, b.yaw, b.w * 0.5, b.d * 0.5), 0.0); });
            if (!stair && !house) {
                e.piece(choose(how.hung, rng), m.x, m.y, 6.9, rng, 90.0 * pick(rng, 2)).lit = 1.0f;
            }
        }
    }

    // ---- What stood in the street and would come up through the floor -----------------------------------------------------------
    static const std::array<const char*, 9> kTall{"SM_", "CC_Lamp", "CC_TreeGrate", "NC_StreetLamp", "RD_StreetLight", "RD_Signal", "RD_Pole", "ST_Lamp", "PA_Flag"};
    const auto under = [&](double x, double y) {
        for (const double ox : {-1.6, 1.6}) {
            for (const double oy : {-1.6, 1.6}) {
                if (isDeck(keyOf(x + ox), keyOf(y + oy))) {
                    return true;
                }
            }
        }
        return false;
    };
    for (auto& [name, list] : out.pieces) {
        if (std::any_of(kTall.begin(), kTall.end(), [&](const char* tall) { return name.rfind(tall, 0) == 0; })) {
            std::erase_if(list, [&](const Instance& i) { return i.z < kRaisedZ - 1.5 && under(i.x, i.y); });
        }
    }
    std::erase_if(out.lights, [&](const Light& l) { return l.kind == "lamp" && l.z < kRaisedZ + 1.0 && under(l.x, l.y); });
    // And everything a stair comes down on.
    for (const RaisedStair& s : out.stairs) {
        const Box box = Box::fromCentre(s.x, s.y, s.yaw, 1.7, kRaisedStairLong * 0.5 + 1.2);
        for (auto& [name, list] : out.pieces) {
            if (name != s.piece && name.rfind("NC_Deck", 0) != 0 && name.rfind("DX_Shell", 0) != 0) {
                std::erase_if(list, [&](const Instance& i) { return i.z < 6.0f && box.contains(i.x, i.y); });
            }
        }
        std::erase_if(out.people, [&](const Person& p) { return p.z < 1.0f && box.contains(p.x, p.y); });
    }

    // ---- Life on it ----------------------------------------------------------------------------------------------------------
    const auto stands = [&](const Vec2& p, double room) {
        for (const double ox : {-room, 0.0, room}) {
            for (const double oy : {-room, 0.0, room}) {
                if (!isDeck(keyOf(p.x + ox), keyOf(p.y + oy))) {
                    return false;
                }
            }
        }
        return !keep.hits(Box::fromCentre(p.x, p.y, 0.0, room, room), -1, 0.0);
    };
    // What lies in the floor is in nobody's way, but nothing else is set down on it.
    BoxField lain;
    const auto settle = [&](const Dressing& t, const Vec2& p, double turn) {
        const Box ground = Box::fromCentre(p.x, p.y, turn, std::max(t.along, t.room), t.room);
        if (lain.hits(ground, -1, 0.0)) {
            return false;
        }
        dressPut(e, t, p.x, p.y, kRaisedZ, turn, rng, rules);
        if (t.tree > 0.0 && !rules.character.trees.empty()) {
            e.piece(rules.character.trees[static_cast<std::size_t>(pick(rng, static_cast<int>(rules.character.trees.size())))], p.x, p.y, kRaisedZ + t.tree, rng, 360.0 * rng.unit(), 0.8, 0.8, 0.8);
        }
        if (!t.planted.empty()) {
            e.piece(t.planted, p.x, p.y, kRaisedZ + t.soil, rng, turn + t.turn, t.plantedSize[0], t.plantedSize[1], t.plantedSize[2]);
        }
        (t.flat ? lain : keep).add(ground, 0);
        return true;
    };
    // Beside what it belongs to: a mended place at the roots of a tree, a cable under its cover to a stall, a trader's things behind it.
    const auto beside = [&](const Dressing& t) {
        std::vector<Frame> causes;
        for (const auto& [name, list] : out.pieces) {
            if (std::any_of(t.by.begin(), t.by.end(), [&](const std::string& b) { return name.rfind(b, 0) == 0; })) {
                for (const Instance& i : list) {
                    if (std::fabs(i.z - kRaisedZ) < 0.5) {
                        causes.push_back(Frame(i.x, i.y, i.yaw));
                    }
                }
            }
        }
        for (const Frame& c : causes) {
            if (!chance(rng, t.share)) {
                continue;
            }
            if (t.before) {
                const Vec2 p = c.at(t.side, -t.at);
                if (stands(p, t.room)) {
                    settle(t, p, c.yaw);
                }
                continue;
            }
            const int first = pick(rng, 4);
            for (int again = 0; again < 4; ++again) {
                const double way = 90.0 * ((first + again) % 4);  // its back to what it stands beside
                const Vec2 p{c.x + std::sin(way / kDeg) * t.at, c.y - std::cos(way / kDeg) * t.at};
                if (stands(p, t.room) && settle(t, p, way)) {
                    break;
                }
            }
        }
    };
    for (const Dressing& t : how.rim) {
        for (const std::array<double, 3>& r : rims) {
            if (!chance(rng, t.share)) {
                continue;
            }
            const Vec2 p = Frame(r[0], r[1], r[2]).at(t.flat ? 0.0 : (rng.unit() - 0.5) * 2.0, kLayerEdge * 0.5 + t.at);
            if (stands(p, t.room)) {
                settle(t, p, r[2] + 180.0);
            }
        }
    }
    for (const Dressing& t : how.fill) {
        if (!t.by.empty()) {
            beside(t);
            continue;
        }
        // One place in every square of `least` metres, somewhere in it; whatever it is leaves a way of two metres round itself.
        std::set<Key> done;
        for (const Vec2& m : out.raised) {
            const Key big{static_cast<int>(std::floor(m.x / t.least)), static_cast<int>(std::floor(m.y / t.least))};
            if (!done.insert(big).second || !chance(rng, t.share)) {
                continue;
            }
            for (int again = 0; again < 6; ++again) {
                const Vec2 p{(big.first + rng.unit()) * t.least, (big.second + rng.unit()) * t.least};
                if (stands(p, t.room + (t.flat ? 0.0 : 1.0)) && settle(t, p, 90.0 * pick(rng, 4))) {
                    break;
                }
            }
        }
    }
    static const std::array<const char*, 6> kDo{"walk", "walk", "browse", "chat", "lean", "stand"};
    const int people = static_cast<int>(static_cast<double>(out.raised.size()) * kRaisedTile * kRaisedTile * 0.01 * how.folk);
    for (int i = 0; i < people; ++i) {
        const Vec2 m = out.raised[static_cast<std::size_t>(pick(rng, static_cast<int>(out.raised.size())))];
        const Vec2 p{m.x + (rng.unit() - 0.5) * 5.0, m.y + (rng.unit() - 0.5) * 5.0};
        if (stands(p, 0.4)) {
            e.person(kDo[static_cast<std::size_t>(pick(rng, static_cast<int>(kDo.size())))], p.x, p.y, kRaisedZ, 360.0 * rng.unit(), rng);
        }
    }
}

}  // namespace colony::district
