// Streets and open plots of a grand district: rows of trees in grates, lamps with cloth on them, stone beds, shelters, squares.
// Everything stands in a band along the kerb, so a clear walk is left at the houses (docs/design/city-estates.md).
#include <cmath>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr double kKerbBand = 1.55;  // from the kerb to the middle of what stands along it
constexpr double kStreetTop = 0.115;

void avenueTree(Emit& e, const std::vector<std::string>& trees, double x, double y, double z, Rng& rng) {
    e.piece("CC_TreeGrate", x, y, z, rng, 360.0 * rng.unit());
    if (!trees.empty()) {
        const double size = 0.85 + 0.35 * rng.unit();
        e.piece(trees[static_cast<std::size_t>(pick(rng, static_cast<int>(trees.size())))], x, y, z + 0.05, rng, 360.0 * rng.unit(), size, size, size * (0.92 + 0.16 * rng.unit()));
    }
    if (chance(rng, 0.5)) {
        e.piece("SM_SwordFern_grown_0", x + 0.3, y - 0.2, z + 0.05, rng, 360.0 * rng.unit(), 0.6, 0.6, 0.6);
    }
}

void avenueLamp(Emit& e, double x, double y, double z, double turn, bool banner, Rng& rng) {
    e.piece("CC_Lamp", x, y, z, rng, turn);
    if (banner) {
        e.piece("CC_Banner", x, y, z, rng, turn);
        e.piece("CC_Banner", x, y, z, rng, turn + 180.0);
    }
    const double away = turn == 0.0 ? -1.0 : 1.0;
    e.light("lamp", x, y + 1.9 * away, z + 8.0, 2900, 280);
    e.light("lamp", x, y - 1.1 * away, z + 5.4, 2700, 90);
}

}  // namespace

void dressAvenue(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    const int tag = static_cast<int>(&street - in.streets.data());
    const double kerb = street.width * 0.5;
    const bool wide = street.width >= 18.0;
    for (std::size_t k = 1; k < street.points.size(); ++k) {
        const Vec2 a = street.points[k - 1];
        const Vec2 b = street.points[k];
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        if (len < 4.0) {
            continue;
        }
        const double yaw = std::atan2(b.y - a.y, b.x - a.x) * kDeg;
        Emit e(out, Frame(a.x, a.y, yaw));
        Rng rng(seedFor(seed, street.id + ".avenue" + std::to_string(k)));
        const auto near = [&](double s, double limit) {
            const Vec2 p = e.frame().at(s, 0.0);
            return std::hypot(p.x - rules.focus.x, p.y - rules.focus.y) < limit;
        };
        const auto open = [&](double s, double y) {
            const Vec2 p = e.frame().at(s, y);
            return !packer.streets().covers(p.x, p.y, tag);
        };
        // Room for something `half` metres either way: no corner, no other street, no gate.
        const auto clear = [&](double s, double y, double half) {
            const Vec2 p = e.frame().at(s, y);
            return s > half + 1.0 && s < len - half - 1.0 && open(s - half - 1.5, y) && open(s + half + 1.5, y) && !packer.gates().covers(p.x, p.y, -1);
        };
        for (const double side : {1.0, -1.0}) {
            const double turn = side > 0 ? 0.0 : 180.0;
            const double band = side * (kerb + kKerbBand);
            for (double s = 0.0; s < len;) {  // whole flags of up to 6 m, down to 1 m at a corner
                double run = 0.0;
                while (run < 6.0 && s + run < len && near(s + run, rules.detailRadius * 2.2) && open(s + run + 0.5, side * (kerb + 1.2))) {
                    run += 1.0;
                }
                if (run > 0.0) {
                    e.piece("DX_Pavement", s + run * 0.5, side * kerb, 0.0, rng, turn, run, rules.pavement / 2.5);
                }
                s += std::max(run, 1.0);
            }
            // The band along the kerb repeats every 9 m: a tree, then something to use. A lamp takes every third gap.
            int beat = pick(rng, 3);
            for (double s = 5.0 + 3.0 * rng.unit(); s < len - 3.0; s += 9.0, ++beat) {
                if (!near(s, rules.detailRadius * 1.5)) {
                    continue;
                }
                if (clear(s, band, 1.4)) {
                    avenueTree(e, rules.character.trees, s, band, kStreetTop, rng);
                }
                const double mid = s + 4.5;
                if (beat % 3 == 0) {
                    if (clear(mid, side * (kerb + 0.6), 0.4)) {
                        avenueLamp(e, mid, side * (kerb + 0.6), kStreetTop, turn, wide || chance(rng, 0.4), rng);
                    }
                    continue;
                }
                if (!near(s, rules.detailRadius) || !clear(mid, band, 2.8)) {
                    continue;
                }
                const double roll = rng.unit();
                if (roll < 0.55) {
                    const bool seat = chance(rng, 0.6);
                    e.piece(seat ? "CC_Tub0" : "CC_Tub1", mid, band, kStreetTop, rng, turn + 180.0);
                    if (seat && chance(rng, 0.6)) {
                        e.person("sit", mid - 0.7 + 1.4 * rng.unit(), band + side * 0.95, kStreetTop, turn + 180.0, rng);
                    }
                } else if (roll < 0.67) {
                    e.piece("CC_Totem", mid, band, kStreetTop, rng, turn + 90.0).lit = 1.0f;
                } else if (roll < 0.77 && wide) {
                    e.piece("CC_Shelter", mid, band, kStreetTop, rng, turn);
                    e.light("tube", mid, band, 2.6, 3000, 30);
                    e.person("stand", mid + 0.6, band - side * 0.2, kStreetTop, turn, rng);
                    e.person(chance(rng, 0.5) ? "sit" : "chat", mid - 0.9, band + side * 0.4, kStreetTop, turn, rng);
                } else if (roll < 0.84) {
                    e.piece("CC_Kiosk", mid, side * (kerb + 2.3), kStreetTop, rng, 360.0 * rng.unit());
                    e.light("bulb", mid, side * (kerb + 2.3), 2.5, 2700, 40);
                    e.person("vendor", mid + 0.3, side * (kerb + 2.3), kStreetTop, turn, rng);
                    e.person("browse", mid - 1.8, side * (kerb + 3.4), kStreetTop, turn + 60.0, rng);
                }
            }
            for (double s = 2.0; s < len - 2.0; s += 1.2 + 3.2 * rng.unit()) {  // people on the free walk at the houses
                if (near(s, rules.detailRadius) && open(s, side * (kerb + 1.2))) {
                    const double way = chance(rng, 0.5) ? 90.0 : -90.0;
                    const double y = side * (kerb + rules.pavement - 0.5 - 1.0 * rng.unit());
                    e.person(chance(rng, 0.86) ? "walk" : "browse", s, y, kStreetTop, way, rng);
                    if (chance(rng, 0.35)) {
                        e.person("walk", s + 0.2, y - side * 0.75, kStreetTop, way, rng);
                    }
                }
            }
            if (street.width >= 11.5) {
                for (double s = 10.0 + 9.0 * rng.unit(); s < len - 8.0; s += 9.0 + 30.0 * rng.unit()) {
                    if (near(s, rules.detailRadius) && clear(s, side * (kerb - 1.0), 2.4)) {
                        e.piece("covered_car", s, side * (kerb - 1.15), 0.02, rng, 90.0 + 180.0 * pick(rng, 2)).style = static_cast<float>(pick(rng, 5));
                    }
                }
            }
            for (const double s : {1.2, 2.7, len - 2.7, len - 1.2}) {  // posts keep wheels off the corners
                if (near(s, rules.detailRadius) && open(s, side * (kerb + 0.6))) {
                    e.piece("CC_Bollard", s, side * (kerb + 0.55), kStreetTop, rng);
                }
            }
        }
        for (double s = 9.0; s < len; s += 31.0) {
            if (near(s, rules.detailRadius)) {
                e.piece("water_manhole_cover", s, 1.1, 0.012, rng, yaw);
            }
        }
    }
}

void dressSquare(const Plot& plot, const std::string& kind, const Rules& rules, Output& out, std::uint64_t seed, int& order) {
    Rng rng(seedFor(seed, plot.id + ".square"));
    const Frame f(plot.x, plot.y, plot.yaw);
    Emit e(out, f);
    const double hw = plot.w * 0.5;
    const double hd = plot.d * 0.5;
    out.ribbons.push_back({"commons", static_cast<float>(plot.d), order++, {f.at(-hw, 0.0), f.at(hw, 0.0)}});
    const bool great = kind == "commons";
    double back = hd;  // the free ground ends here
    if (great) {
        e.piece("DX_MarketHall", 0.0, hd - 16.0, 0.0, rng, 0.0).lit = 1.0f;
        e.light("lamp", 0.0, hd - 20.0, 9.0, 2700, 300);
        back = hd - 19.5;
        e.piece("VN_GA_Star", 0.0, (back - hd) * 0.5, 0.04, rng, 0.0);
        for (const double s : {-1.0, 1.0}) {
            for (double x = 9.0; x < hw - 2.0; x += 8.0) {
                avenueTree(e, rules.character.trees, s * x, back - 2.5, 0.03, rng);
                if (x < hw - 6.0) {
                    avenueLamp(e, s * (x + 4.0), back - 2.6, 0.03, 0.0, true, rng);
                }
            }
        }
    }
    // Round the edge: trees in turn with beds one sits on. The middle stays free to cross.
    const auto rim = [&](double x, double y, double turn, int n) {
        if (n % 2 == 0) {
            avenueTree(e, rules.character.trees, x, y, 0.03, rng);
            return;
        }
        const bool seat = chance(rng, 0.7);
        e.piece(seat ? "CC_Tub0" : "CC_Tub1", x, y, 0.03, rng, turn);
        if (seat) {
            const Vec2 in{std::sin(turn / kDeg) * 0.95, -std::cos(turn / kDeg) * 0.95};
            e.person("sit", x + in.x, y + in.y, 0.03, turn, rng);
        }
    };
    int n = 0;
    for (double x = -hw + 3.0; x <= hw - 2.9; x += (2.0 * hw - 6.0) / std::max(2.0, std::floor((2.0 * hw - 6.0) / 4.6)), ++n) {
        rim(x, -hd + 2.2, 180.0, n);
        if (!great) {
            rim(x, hd - 2.2, 0.0, n);
        }
    }
    n = 1;
    for (double y = -hd + 7.0; y <= back - 6.5; y += 4.8, ++n) {
        rim(-hw + 2.2, y, 90.0, n);
        rim(hw - 2.2, y, -90.0, n);
    }
    if (!great && std::min(hw, hd) > 8.0) {
        e.piece("CC_Kiosk", 0.0, 0.0, 0.03, rng, 360.0 * rng.unit());
        e.light("bulb", 0.0, 0.0, 2.5, 2700, 50);
        e.person("vendor", 0.2, 0.3, 0.05, 0.0, rng);
        avenueLamp(e, hw * 0.45, hd * 0.4, 0.03, 0.0, false, rng);
        avenueLamp(e, -hw * 0.45, -hd * 0.4, 0.03, 0.0, false, rng);
    }
    const int folk = static_cast<int>(plot.w * (back + hd) / (great ? 26.0 : 45.0));
    for (int i = 0; i < folk; ++i) {
        const double x = (rng.unit() * 2.0 - 1.0) * (hw - 5.0);
        const double y = -hd + 4.5 + rng.unit() * (back + hd - 9.0);
        const double way = 360.0 * rng.unit();
        const char* const what = chance(rng, 0.62) ? "walk" : chance(rng, 0.6) ? "chat" : "stand";
        e.person(what, x, y, 0.03, way, rng);
        if (chance(rng, 0.5)) {
            e.person(what, x + 0.75, y + 0.1, 0.03, what[0] == 'w' ? way : way + 180.0, rng);
        }
    }
}

}  // namespace colony::district
