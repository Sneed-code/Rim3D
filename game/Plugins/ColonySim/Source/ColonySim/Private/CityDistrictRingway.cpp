// Dresses the commons inside a bend of the raised road (concept art "Rainlit Commons Beneath the Ringway"):
// a food market in the shade of the deck, wet open paving, palms wound with lamps, a guarded checkpoint, the hall.
#include <cmath>
#include <string>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

struct Yard {
    const Commons& c;
    const Input& in;
    Emit e;

    Vec2 local(double a, double r) const { return {a, c.inner * r}; }
    double turn(double yaw) const { return c.inner < 0.0 ? yaw : -yaw; }  // mirrored commons turn the other way
    Vec2 toLocal(double wx, double wy) const {
        const double dx = wx - c.x;
        const double dy = wy - c.y;
        const Frame& f = e.frame();
        return {dx * f.c + dy * f.s, c.inner * (-dx * f.s + dy * f.c)};
    }
    double edgeAt(double a) const {
        const Vec2 p = toLocal(c.edge[0].x, c.edge[0].y);
        const Vec2 q = toLocal(c.edge[1].x, c.edge[1].y);
        return p.y + (q.y - p.y) * std::clamp((a - p.x) / (q.x - p.x), 0.0, 1.0);
    }
    bool nearPier(double a, double r, double reach) const {
        const Vec2 w = e.frame().at(a, c.inner * r);
        for (const Vec2& p : in.piers) {
            if (std::hypot(p.x - w.x, p.y - w.y) < reach) {
                return true;
            }
        }
        return false;
    }
    bool covered(double a, double r, double slack) const {
        const Vec2 w = e.frame().at(a, c.inner * r);
        for (const DeckSpan& d : in.decks) {
            if (Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 0.5, d.width * 0.5 + slack).contains(w.x, w.y)) {
                return true;
            }
        }
        return false;
    }
    bool inHall(double a, double r) const { return a > c.hallAhead - 2.5 && std::fabs(r - c.hallAside) < 27.0; }

    Instance& piece(const std::string& mesh, double a, double r, double z, Rng& rng, double yaw = 0.0, double s = 1.0) {
        return e.piece(mesh, a, c.inner * r, z, rng, turn(yaw), s, s, s);
    }
    void light(const char* kind, double a, double r, double z, double kelvin, double watts) { e.light(kind, a, c.inner * r, z, kelvin, watts); }
};

// A row of stalls. `front` gives the counter line; the stalls stand behind it, on the outer or the inner side.
template <typename Line>
void stallRow(Yard& y, double from, double to, bool outer, Line front, double gaps, int first, Rng& rng) {
    int index = first;
    for (double a = from; a < to;) {
        const double w = 2.9 + 1.2 * rng.unit();
        const double mid = a + w * 0.5;
        const double r = front(mid);
        const double behind = r + (outer ? -1.3 : 1.3);
        if (y.nearPier(mid, behind, 4.0) || y.inHall(mid, r) || (!outer && r > y.edgeAt(mid) - 4.0)) {
            a += 1.2;
            continue;
        }
        const double slope = std::atan(front(mid + 0.5) - front(mid - 0.5)) * kDeg * y.c.inner;
        const Vec2 o = y.e.frame().at(mid, y.c.inner * r);
        const bool left = outer == (y.c.inner < 0.0);  // left of the way in: its counter looks right
        Emit st(y.e, Frame(o.x, o.y, y.c.yaw + slope + (left ? 0.0 : 180.0)));
        marketStall(st, w, 2.6, index++, rng);
        a += w + (chance(rng, gaps) ? 1.4 + rng.unit() : 0.15);
    }
}

void palmTree(Yard& y, double a, double r, Rng& rng) {
    const double s = 0.50 + 0.12 * rng.unit();
    const std::string kind = std::to_string(pick(rng, 2));
    const double turn = 360.0 * rng.unit();
    y.piece("SM_CoconutPalm_grown_" + kind, a, r, 0.25, rng, turn, s);
    y.piece("DX_TrunkLamps" + kind, a, r, 0.25, rng, turn, s).lit = 1.0f;  // wound round that very trunk
    y.piece("DX_PlanterRing", a, r, 0.0, rng, 360.0 * rng.unit());
    for (int i = 0; i < 4; ++i) {
        const double g = (90.0 * i + 50.0 * rng.unit()) / kDeg;
        const char* const low[] = {"SM_SwordFern_grown_0", "SM_ShrubRoundleaf_grown_0", "anthurium_botany_01"};
        y.piece(low[pick(rng, 3)], a + 0.62 * std::cos(g), r + 0.62 * std::sin(g), 0.42, rng, 360.0 * rng.unit(), 0.42 + 0.2 * rng.unit());
    }
    y.light("lantern", a, r, 1.5, 2200, 26);
}

void checkpoint(Yard& y, Rng& rng) {
    // A guarded gate on the inner side of the way in: lit posts, heavy rails, a planter, two guards.
    const double post[][2] = {{5.5, 1.35}, {3.8, 1.95}, {6.6, 3.6}, {8.0, 5.8}};
    const int run[][2] = {{0, 1}, {0, 2}, {2, 3}};
    for (const auto& p : post) {
        y.piece("DX_LanternPost", p[0], p[1], 0.0, rng, 12.0).lit = 1.0f;
    }
    for (const auto& k : run) {
        const double da = post[k[1]][0] - post[k[0]][0];
        const double dr = post[k[1]][1] - post[k[0]][1];
        Instance& rail = y.piece("DX_RailRun", post[k[0]][0] + 0.5 * da, post[k[0]][1] + 0.5 * dr, 0.0, rng, std::atan2(dr, da) * kDeg);
        rail.sx = static_cast<float>((std::hypot(da, dr) - 0.4) / 2.04);
    }
    y.piece("DX_PlanterBox", 3.5, 3.2, 0.0, rng, 90.0);
    for (int i = 0; i < 9; ++i) {
        const char* const green[] = {"anthurium_botany_01", "SM_SwordFern_grown_0", "calathea_orbifolia_01", "anthurium_botany_01"};
        y.piece(green[pick(rng, 4)], 3.5 - 0.15 + 0.3 * rng.unit(), 2.25 + 0.24 * i, 0.62, rng, 360.0 * rng.unit(), 0.5 + 0.35 * rng.unit());
    }
    y.e.person("guard", 6.4, y.c.inner * 2.3, 0.0, 196.0, rng);
    y.e.person("guard", 8.3, y.c.inner * 4.0, 0.0, 190.0, rng);
}

void crowd(Yard& y, Rng& rng) {
    const double end = y.c.hallAhead - 4.0;
    const double strollers[][3] = {{11.2, -1.75, -95.0}, {11.4, -1.0, -88.0}, {12.6, 1.35, 88.0}, {13.0, 2.0, 94.0}, {15.5, 0.2, -92.0}, {17.0, -3.0, -80.0}};
    for (const auto& s : strollers) {
        y.e.person("walk", s[0], y.c.inner * s[1], 0.0, s[2], rng);
    }
    for (int i = 0; i < 420; ++i) {
        const double a = 15.0 + (end - 15.0) * std::sqrt(rng.unit());  // thin near the way in, thick towards the hall
        const double r = -9.0 - 0.10 * a + rng.unit() * (y.edgeAt(a) - 9.0 + 9.0 + 0.10 * a);
        if (y.nearPier(a, r, 2.6)) {
            continue;
        }
        const double way = (chance(rng, 0.6) ? 90.0 : chance(rng, 0.6) ? -90.0 : 360.0 * rng.unit()) - 25.0 + 50.0 * rng.unit();
        y.e.person("walk", a, y.c.inner * r, 0.0, way, rng);
        if (chance(rng, 0.45)) {
            y.e.person("walk", a + 0.1, y.c.inner * (r + 0.72), 0.0, way + 8.0 * rng.unit(), rng);
        }
    }
}

}  // namespace

void dressRingway(const Commons& c, const Input& in, const Rules& rules, Output& out, std::uint64_t seed) {
    Yard y{c, in, Emit(out, Frame(c.x, c.y, c.yaw))};
    Rng rng(seedFor(seed, c.id));
    const double end = c.hallAhead;
    // The hall and its floodlights, hidden behind the steps and on the roof of its middle part.
    y.piece("DX_MarketHall", end, c.hallAside, 0.0, rng, -90.0).lit = 1.0f;
    for (int i = -4; i <= 4; ++i) {
        y.light("flood", end - 6.5, c.hallAside + i * 5.6, 0.6, 3300, i == 0 ? 200 : 105);
    }
    for (const double s : {-5.6, 5.6}) {
        y.light("flood", end - 2.6, c.hallAside + s, 12.6, 3300, 150);
        y.light("flood", end - 2.8, c.hallAside + s * 0.5, 17.8, 3300, 115);
    }
    for (int i = 0; i < 10; ++i) {
        y.light("lantern", end + 1.8, c.hallAside - 21.6 + 4.8 * i, 3.8, 2350, 40);
        y.light("lantern", end + 1.8, c.hallAside - 21.6 + 4.8 * i, 9.5, 2350, 40);
    }
    // Food stalls in the shade of the road and a second row behind them; more under the buildings opposite.
    const auto outer = [](double a) { return -3.3 - 0.085 * a; };
    const auto outer2 = [](double a) { return -9.8 - 0.11 * a; };
    const auto facing = [&](double a) { return std::min(9.3 + 0.16 * (a - 12.0), y.edgeAt(a) - 9.0); };
    const auto facing2 = [&](double a) { return y.edgeAt(a) - 4.6; };
    stallRow(y, 8.8, 74.0, true, outer, 0.12, 2, rng);
    stallRow(y, 6.0, 80.0, true, outer2, 0.2, 5, rng);
    stallRow(y, 13.0, 52.0, false, facing, 0.16, 1, rng);
    stallRow(y, 12.0, end - 18.0, false, facing2, 0.25, 3, rng);
    // The cook at the first stall works over an open fire, where everybody walks past.
    {
        const Vec2 o = y.e.frame().at(6.4, c.inner * -1.95);
        Emit cook(y.e, Frame(o.x, o.y, c.yaw + (c.inner < 0.0 ? 0.0 : 180.0)));
        cook.piece("DX_StallFrame", 0.0, 0.0, 0.0, rng, 0.0, 1.3, 1.1, 1.0);
        cook.piece("DX_Tarp1", 0.0, 0.0, 2.4, rng, 0.0, 1.42, 1.1, 1.0).style = 2.0f;
        cook.piece("DX_WokRange", 0.0, 0.42, 0.0, rng, 0.0).lit = 1.0f;
        cook.piece("DX_HangingMeat", 0.55, 0.95, 2.34, rng, 0.0);
        cook.piece("DX_CageLantern", c.inner < 0.0 ? -1.15 : 1.15, 0.1, 2.36, rng, 0.0).lit = 1.0f;
        cook.light("lantern", c.inner < 0.0 ? -1.15 : 1.15, 0.1, 1.8, 2250, 17);
        cook.light("bulb", 0.6, 1.3, 2.1, 2500, 34);
        cook.person("cook", -0.05, 1.12, 0.0, c.inner < 0.0 ? -28.0 : 28.0, rng);
        cook.person("vendor", 1.1, 1.5, 0.0, c.inner < 0.0 ? 20.0 : -20.0, rng);
        cook.piece("DX_Steam", -0.35, 0.45, 1.1, rng, 0.0, 0.9);
        cook.light("fire", -0.4, 0.1, 0.98, 1950, 13);
    }
    const char* const baskets[] = {"DX_BasketBananas", "DX_BasketPineapple", "DX_BasketMango", "DX_BasketBananas", "DX_BasketMango"};
    for (int i = 0; i < 5; ++i) {
        y.piece(baskets[i], 5.3 + 0.55 * i, -1.66 - 0.18 * (i % 2) - 0.05 * i, 0.0, rng, 360.0 * rng.unit(), 0.95 + 0.2 * rng.unit());
    }
    // Palms in two loose rows; nothing with a crown stands under the road.
    for (const Vec2& p : {Vec2{20.5, 0.6}, Vec2{24.5, 2.2}, Vec2{33.0, -2.4}}) {  // the first ones stand in the open square, their lamps low over the wet stones
        if (!y.covered(p.x, p.y, 2.0)) {
            palmTree(y, p.x, p.y, rng);
        }
    }
    for (double a = 27.0; a < end - 12.0; a += 9.0 + 4.0 * rng.unit()) {
        for (const double r : {0.8 - 0.09 * (a - 22.0) + 1.2 * rng.unit(), 11.0 + 0.24 * (a - 22.0) + 1.5 * rng.unit()}) {
            if (!y.covered(a, r, 3.5) && r < y.edgeAt(a) - 8.5) {
                palmTree(y, a, r, rng);
            }
        }
    }
    // Tall light panels: slow moving light, no adverts.
    const double panels[][2] = {{58.0, -1.8}, {44.0, 17.0}, {end - 22.0, 9.0}};
    for (const auto& p : panels) {
        y.piece("DX_LightPanel", p[0], p[1], 0.0, rng, -90.0, 0.75).lit = 1.0f;
        y.light("sign", p[0] - 1.2, p[1], 3.6, 3400, 60);
    }
    // Lamp posts along the open side, strings of bulbs from post to palm.
    double lastA = 0.0;
    double lastR = 0.0;
    for (double a = 17.0; a < end - 8.0; a += 14.0) {
        const double r = y.edgeAt(a) - 6.6;
        y.piece("DX_StreetLamp", a, r, 0.0, rng, 180.0);
        y.light("lamp", a, r - 1.8, 6.3, 2500, 240);
        if (lastA > 0.0) {
            y.e.cable(lastA, c.inner * lastR, 6.2, a, c.inner * r, 6.2, 0.8, 0.008);
            for (int i = 1; i < 18; ++i) {
                const double t = i / 18.0;
                y.piece("DX_StringBulb", lastA + (a - lastA) * t, lastR + (r - lastR) * t, 6.2 - 3.2 * t * (1.0 - t), rng).lit = 1.0f;
            }
        }
        lastA = a;
        lastR = r;
    }
    for (double a = 36.0; a < 72.0; a += 9.0) {  // bulbs strung from the road's edge over to the second palm row
        const double r0 = outer(a) + 1.2;
        const double r1 = std::min(8.5 + 0.1 * a, y.edgeAt(a) - 9.0);
        y.e.cable(a, c.inner * r0, 4.6, a + 3.0, c.inner * r1, 5.2, 0.7, 0.008);
        for (int i = 0; i < 14; ++i) {
            const double t = (i + 0.5) / 14.0;
            y.piece("DX_StringBulb", a + 3.0 * t, r0 + (r1 - r0) * t, 4.6 + 0.6 * t - 2.8 * t * (1.0 - t), rng).lit = 1.0f;
        }
    }
    // Under the deck: big caged lanterns between the beams. Along its edges: vines, a lamp every thirty metres.
    int span = 0;
    for (const DeckSpan& d : in.decks) {
        const Vec2 p = y.toLocal(d.x, d.y);
        if (d.ramp || std::hypot(p.x - 60.0, p.y) > 190.0) {
            continue;
        }
        ++span;
        y.piece("DX_DeckRibs", p.x, p.y, d.z, rng).yaw = static_cast<float>(d.yaw);
        const Emit road(y.e, Frame(d.x, d.y, d.yaw));
        Emit on(road);
        const double half = d.width * 0.5;
        if (span % 2 == 0) {
            for (const double off : {-5.4, 0.0, 5.4}) {
                on.piece("DX_DeckLantern", 0.0, off, d.z - 1.9, rng, 90.0 * pick(rng, 4)).lit = 1.0f;
                on.light("under", 0.0, off, d.z - 3.4, 2250, 75);
            }
        }
        if (span % 4 == 0) {
            for (const double side : {-1.0, 1.0}) {
                on.piece("DX_StreetLamp", 0.0, side * (half - 0.4), d.z + 0.1, rng, side > 0.0 ? 0.0 : 180.0);
                on.light("lamp", 0.0, side * (half - 2.4), d.z + 6.4, 2600, 200);
            }
        }
        for (const double side : {-1.0, 1.0}) {
            for (double x = -d.length * 0.5 + 0.5; x < d.length * 0.5; x += 1.4) {
                if (chance(rng, 0.42)) {
                    hangingPlant(on, x + rng.unit(), side * (half + 0.12), d.z + 0.75, side > 0.0 ? 180.0 : 0.0,
                                 1.2 + 5.5 * rng.unit() * rng.unit(), rng);
                }
            }
        }
    }
    for (const Vec2& p : in.piers) {  // climbers and service pipes on the piers
        const Vec2 q = y.toLocal(p.x, p.y);
        if (q.x < -40.0 || q.x > 170.0 || std::fabs(q.y) > 110.0) {
            continue;
        }
        double yaw = 0.0;
        double near = 9.0;
        for (const DeckSpan& d : in.decks) {
            const double off = std::hypot(d.x - p.x, d.y - p.y);
            if (off < near && !d.ramp) {
                near = off;
                yaw = d.yaw;
            }
        }
        if (near > 4.5) {
            continue;
        }
        Emit pier(y.e, Frame(p.x, p.y, yaw));
        pier.piece("DX_RingPier", 0.0, 0.0, 0.0, rng, chance(rng, 0.5) ? 180.0 : 0.0);
        for (int i = 0; i < 3; ++i) {  // and what hangs from the flare
            const double at = -3.4 + 6.8 * rng.unit();
            const double side = chance(rng, 0.5) ? 1.0 : -1.0;
            hangingPlant(pier, side * 1.72, at, 11.6 - 0.5 * std::fabs(at), side > 0.0 ? 90.0 : -90.0, 1.2 + 3.0 * rng.unit(), rng);
        }
        y.light("under", q.x - 5.0, q.y + 3.0, 7.5, 2500, 70);
        for (int i = 0; i < 4; ++i) {
            const double g = (90.0 * i + 40.0 * rng.unit()) / kDeg;
            for (double z = 0.0; z < 9.0; z += 2.6) {
                if (chance(rng, 0.55)) {
                    pier.piece("SM_ClimbingPothos_grown_0", 1.5 * std::cos(g), 2.15 * std::sin(g), z, rng, g * kDeg + 90.0);
                }
            }
        }
    }
    // Drains, covers, and steam coming up through some of them.
    for (int i = 0; i < 16; ++i) {
        const double a = 11.0 + (end - 20.0) * rng.unit();
        const double r = outer(a) + 2.2 + rng.unit() * (y.edgeAt(a) - 12.0 - outer(a));
        y.piece(i % 3 == 0 ? "water_manhole_cover" : "DX_Drain", a, r, 0.034, rng, 90.0 * pick(rng, 4));
        if (i % 3 == 1) {
            y.piece("DX_VentSteam", a, r, 0.05, rng, 360.0 * rng.unit(), 0.8 + 0.7 * rng.unit());
        }
    }
    // Mist that hangs over the roofs between here and the spires.
    for (int i = 0; i < 9; ++i) {
        const double a = end + 90.0 + 75.0 * i;
        y.piece("DX_MistBank", a, a * (-0.55 + 1.1 * rng.unit()), 6.0 + 26.0 * rng.unit(), rng, -90.0, 0.8 + 0.5 * rng.unit());
    }
    checkpoint(y, rng);
    crowd(y, rng);
    (void)rules;
}

}  // namespace colony::district
