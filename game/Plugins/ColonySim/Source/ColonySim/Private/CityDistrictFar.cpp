// The city beyond the finished streets: whole houses and tenement slabs whose walls are photographs of the district's own
// (tools/citygen/district/far_kit.py). One instance a building, on every side of every place, so nothing ends in open ground.
#include <algorithm>
#include <array>
#include <cmath>

#include <nlohmann/json.hpp>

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

// The estates' far models: rows of 6 m bays with courses of 12 m over a 6 m walk, and high-rises 30 m wide with courses over 18 m.
constexpr std::array<int, 4> kEstateBays = {2, 3, 4, 5};
constexpr std::array<int, 3> kEstateCourses = {1, 2, 3};
constexpr std::array<int, 6> kEstateTall = {2, 4, 7, 11, 16, 24};
constexpr double kEstateFoot = 30.0;
constexpr double kEstateFarStorey = 4.0;

double estateRowHeight(int courses) { return 6.0 + 12.0 * courses; }
double estateTowerHeight(int courses) { return 18.0 + 12.0 * courses; }

// The part of the city a street or plot belongs to is in its name: "CC.X0@1292,2304" or "B3.CC.spire2".
const FarLook* farLookOf(const std::string& id, const Rules& rules) {
    for (std::size_t from = 0; from < id.size();) {
        const std::size_t to = std::min(id.find('.', from), id.size());
        if (const auto it = rules.looks.find(id.substr(from, to - from)); it != rules.looks.end()) {
            return &it->second;
        }
        from = to + 1;
    }
    return nullptr;
}

void estateFarRow(Emit& e, const FarLook& look, double x, double y, double w, double d, int storeys, int finish, double turn, Rng& rng) {
    const double high = kEstateFarStorey * storeys;
    const int bays = nearestSize(kEstateBays, w, [](int b) { return 6.0 * b; });
    const int courses = nearestSize(kEstateCourses, high, estateRowHeight);
    e.piece("CC_FarRow" + std::to_string(bays) + "x" + std::to_string(courses), x, y, 0.0, rng, turn, w / (6.0 * bays), d / kFarDeep,
            high / estateRowHeight(courses))
        .style = static_cast<float>(look.square[static_cast<std::size_t>(finish) % look.square.size()]);
}

}  // namespace

void farLot(const Lot& lot, const Rules& rules, Emit& e, Rng& rng) {
    if (const FarLook* const look = farLookOf(lot.id, rules)) {
        estateFarRow(e, *look, lot.w * 0.5, lot.d * 0.5, lot.w, lot.d, std::clamp(lot.storeys, 4, 12), lot.finish, 0.0, rng);
        return;
    }
    farHouse(e, lot.w * 0.5, lot.d * 0.5, lot.w, lot.d, lot.storeys, lot.finish, 0.0, rng);
}

void farPlot(const Plot& plot, int storeys, const Rules& rules, Output& out, std::uint64_t seed) {
    const FarLook* const look = farLookOf(plot.id, rules);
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
            if (look != nullptr) {
                if (tall < 9 || std::min(w, d) < 14.0) {
                    estateFarRow(e, *look, cx, cy, std::min(w, 30.0), std::min(d, 14.0), std::clamp(tall, 4, 12), finish, turn, rng);
                    continue;
                }
                const bool curved = !look->round.empty() && chance(rng, look->roundChance);
                const std::vector<int>& rows = curved ? look->round : look->square;
                const double top = kEstateFarStorey * tall;
                const int step = nearestSize(kEstateTall, top, estateTowerHeight);
                const auto index = std::find(kEstateTall.begin(), kEstateTall.end(), step) - kEstateTall.begin();
                e.piece((curved ? "CC_FarRound" : "CC_FarTower") + std::to_string(index), cx, cy, 0.0, rng, turn, w / kEstateFoot, d / kEstateFoot,
                        top / estateTowerHeight(step))
                    .style = static_cast<float>(rows[static_cast<std::size_t>(finish) % rows.size()]);
                continue;
            }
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

bool addSkyline(const std::string& text, const LinkAsk::Next& next, Vec2 focus, Output& theirs) {
    const nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
    if (!root.is_object() || !root.contains("towers") || !root["towers"].is_array() || !root.contains("pieces") || !root["pieces"].is_object()) {
        return false;
    }
    struct Tower {
        double x, y, w, d, high;
    };
    std::vector<Tower> towers;
    const double x0 = focus.x + next.x;
    const double y0 = focus.y + next.y;
    for (const nlohmann::json& t : root["towers"]) {  // [x, y, w, d, height], from the district's middle
        if (!t.is_array() || t.size() != 5) {
            return false;
        }
        towers.push_back({x0 + t[0].get<double>(), y0 + t[1].get<double>(), t[2].get<double>(), t[3].get<double>(), t[4].get<double>()});
    }
    for (auto& [mesh, list] : theirs.pieces) {
        if (mesh.rfind("DX_House", 0) != 0 && mesh.rfind("DX_Slab", 0) != 0 && mesh.rfind("CC_Far", 0) != 0) {
            continue;
        }
        std::erase_if(list, [&](const Instance& i) {
            return std::any_of(towers.begin(), towers.end(), [&](const Tower& t) {
                return std::fabs(static_cast<double>(i.x) - t.x) < t.w * 0.5 + 16.0 && std::fabs(static_cast<double>(i.y) - t.y) < t.d * 0.5 + 16.0;
            });
        });
    }
    std::erase_if(theirs.pieces, [](const auto& entry) { return entry.second.empty(); });
    Rng rng(seedFor(static_cast<std::uint64_t>(towers.size()), "skyline"));
    Emit e(theirs, Frame(x0, y0, 0.0));
    for (const Tower& t : towers) {
        const int step = nearestSize(kEstateTall, t.high, estateTowerHeight);
        const auto index = std::find(kEstateTall.begin(), kEstateTall.end(), step) - kEstateTall.begin();
        e.piece("CC_FarTower" + std::to_string(index), t.x - x0, t.y - y0, 0.0, rng, 0.0, t.w / kEstateFoot, t.d / kEstateFoot, t.high / estateTowerHeight(step)).style =
            static_cast<float>(rng.below(4));  // the walls of the Core
    }
    for (const auto& [mesh, rows] : root["pieces"].items()) {  // [x, y, z, yaw, seed, style]
        for (const nlohmann::json& r : rows) {
            if (!r.is_array() || r.size() != 6) {
                return false;
            }
            Instance& i = e.piece(mesh, r[0].get<double>(), r[1].get<double>(), r[2].get<double>(), r[3].get<double>());
            i.seed = r[4].get<float>();
            i.style = r[5].get<float>();
        }
    }
    return true;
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
