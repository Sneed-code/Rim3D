// The city beyond the finished streets: whole houses and tenement slabs whose walls are photographs of the district's own
// (tools/citygen/district/far_kit.py). One instance a building, on every side of every place, so nothing ends in open ground.
#include <algorithm>
#include <array>
#include <cmath>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

// The sizes far_kit.py makes; a test holds the two together through data/city/district_pieces.json.
constexpr std::array<int, 5> kFarBays = {2, 3, 4, 5, 6};
constexpr std::array<int, 9> kFarStoreys = {2, 3, 4, 6, 8, 11, 15, 21, 29};
constexpr std::array<std::array<int, 2>, 2> kSlabs = {{{7, 6}, {8, 8}}};
constexpr std::array<int, 5> kSlabStoreys = {8, 14, 21, 30, 42};
constexpr double kFarBay = 3.0;
constexpr double kFarDeep = 12.0;

double farHeight(int storeys) { return kGroundStorey + kStorey * (storeys - 1); }

template <std::size_t N>
int nearestSize(const std::array<int, N>& sizes, double wanted, double (*measure)(int)) {
    int best = sizes[0];
    double off = 1e9;
    for (const int s : sizes) {
        const double d = std::fabs(std::log(measure(s) / wanted));
        if (d < off) {
            off = d;
            best = s;
        }
    }
    return best;
}

// A house `w` by `d` metres round the middle of the emitter's frame.
void farHouse(Emit& e, double x, double y, double w, double d, int storeys, int finish, double turn, Rng& rng) {
    const double high = farHeight(storeys);
    const int bays = nearestSize(kFarBays, w, [](int b) { return kFarBay * b; });
    const int tall = nearestSize(kFarStoreys, high, farHeight);
    e.piece("DX_House" + std::to_string(bays) + "x" + std::to_string(tall), x, y, 0.0, rng, turn, w / (kFarBay * bays), d / kFarDeep,
            high / farHeight(tall))
        .style = static_cast<float>(finish);
}

}  // namespace

void farLot(const Lot& lot, Emit& e, Rng& rng) {
    farHouse(e, lot.w * 0.5, lot.d * 0.5, lot.w, lot.d, lot.storeys, lot.finish, 0.0, rng);
}

void farPlot(const Plot& plot, int storeys, Output& out, std::uint64_t seed) {
    Rng rng(seedFor(seed, plot.id + ".far"));
    Emit e(out, Frame(plot.x, plot.y, plot.yaw));
    const int nx = std::max(1, static_cast<int>(std::lround(plot.w / 32.0)));  // a big plot holds a whole estate
    const int ny = std::max(1, static_cast<int>(std::lround(plot.d / 32.0)));
    for (int i = 0; i < nx; ++i) {
        for (int j = 0; j < ny; ++j) {
            const double cx = plot.w * ((i + 0.5) / nx - 0.5);
            const double cy = plot.d * ((j + 0.5) / ny - 0.5);
            const double w = std::min(plot.w / nx * 0.94, 29.0);
            const double d = std::min(plot.d / ny * 0.94, 29.0);
            const int finish = pick(rng, kFinishes);
            const double turn = chance(rng, 0.5) ? 180.0 : 0.0;
            const int tall = std::max(2, static_cast<int>(storeys * (nx * ny > 1 ? 0.7 + 0.4 * rng.unit() : 1.0)));
            if (tall < 8 || std::min(w, d) < 14.0) {
                farHouse(e, cx, cy, std::min(w, 18.0), std::min(d, 14.0), std::min(tall, 29), finish, turn, rng);
                continue;
            }
            const double high = farHeight(tall);
            const std::array<int, 2>& slab = kSlabs[w * d > 510.0 ? 1 : 0];
            const int step = nearestSize(kSlabStoreys, high, farHeight);
            e.piece("DX_Slab" + std::to_string(slab[0]) + "x" + std::to_string(slab[1]) + "x" + std::to_string(step), cx, cy, 0.0, rng, turn,
                    w / (kFarBay * slab[0]), d / (kFarBay * slab[1]), high / farHeight(step))
                .style = static_cast<float>(finish);
        }
    }
}

// Past the packed streets the city still goes on, in bigger houses with gaps between them and nothing behind.
void Packer::ring(std::vector<Lot>& lots) {
    for (std::size_t i = 0; i < in_.streets.size(); ++i) {
        const Street& s = in_.streets[i];
        if (s.kind == "Expressway" || s.kind == "Edge") {
            continue;
        }
        const double half = halfRoad(s);
        for (std::size_t k = 1; k < s.points.size(); ++k) {
            const Vec2 a = s.points[k - 1];
            const Vec2 b = s.points[k];
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (len < 12.0) {
                continue;
            }
            const double ux = (b.x - a.x) / len;
            const double uy = (b.y - a.y) / len;
            for (const bool right : {false, true}) {
                const std::string side = s.id + (right ? ".ringR" : ".ringL") + std::to_string(k);
                Rng rng(seedFor(seed_, side));
                int order = 0;
                for (double pos = 0.0; pos + 9.0 <= len;) {
                    const double away = std::hypot(a.x + ux * pos - rules_.focus.x, a.y + uy * pos - rules_.focus.y);
                    if (away <= rules_.packRadius || away > rules_.ringRadius) {
                        pos += 10.0;
                        continue;
                    }
                    Lot l;
                    l.w = 12 + 3 * static_cast<int>(rng.below(3));
                    l.d = 12;
                    l.yaw = std::atan2(right ? -uy : uy, right ? -ux : ux) * kDeg;
                    const double corner = right ? pos + l.w : pos;
                    l.x = a.x + ux * corner + (right ? uy : -uy) * half;
                    l.y = a.y + uy * corner + (right ? -ux : ux) * half;
                    if (pos + l.w > len || !fits(l, static_cast<int>(i))) {
                        pos += 4.0;
                        continue;
                    }
                    const Vec2 mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
                    l.id = side + "." + std::to_string(order);
                    l.street = s.id;
                    l.order = order++;
                    l.kind = LotKind::Far;
                    l.storeys = std::min(storeysNear(mid.x, mid.y, rng) + static_cast<int>(rng.below(4)), sightCap(mid.x, mid.y));
                    l.finish = static_cast<int>(rng.below(kFinishes));
                    taken_.add(lotBox(l), static_cast<int>(lots.size()));
                    lots.push_back(l);
                    pos += l.w + (rng.unit() < 0.25f ? 3.0 + 8.0 * rng.unit() : 0.0);
                }
            }
        }
    }
}

}  // namespace colony::district
