// How a city district breaks: what a hit, a blast or a wind does to its pieces (docs/design/city-breaking.md). The walls and floors
// of houses are in CityBreakFall.cpp.
#include <algorithm>
#include <cmath>
#include <limits>

#include "CityBreakTurn.h"

namespace colony::district {
namespace {

constexpr double kBreakSquare = 4.0;
constexpr double kBreakPlot = 16.0;

std::int64_t breakKey(double x, double y, double square) {
    const auto cx = static_cast<std::int64_t>(std::floor(x / square));
    const auto cy = static_cast<std::int64_t>(std::floor(y / square));
    return cx * 1000003 + cy;
}

double breakVolume(const Instance& i, const double lo[3], const double hi[3]) {
    return (hi[0] - lo[0]) * (hi[1] - lo[1]) * (hi[2] - lo[2]) * std::abs(static_cast<double>(i.sx * i.sy * i.sz));
}

}  // namespace

void Breaking::set(const Output& city, const PieceBook& book, const Rules& rules, const BreakRules& how) {
    *this = Breaking();
    how_ = how;
    book_ = book;
    boxes_ = rules.sense.boxes;
    rooms_ = city.rooms;
    // What stands where, before the pieces look for their house.
    for (const Lot& l : city.lots) {
        if (l.kind == LotKind::Far || l.w < 2 || l.d < 2) {
            continue;
        }
        House h;
        h.yaw = l.yaw;
        h.c = std::cos(l.yaw * kBreakRad);
        h.s = std::sin(l.yaw * kBreakRad);
        h.x = l.x + h.c * l.w * 0.5 - h.s * l.d * 0.5;
        h.y = l.y + h.s * l.w * 0.5 + h.c * l.d * 0.5;
        h.w = l.w;
        h.d = l.d;
        h.wide = !l.building.empty();
        h.ns = std::max(1, l.storeys);
        h.finish = "@" + std::to_string(l.finish);
        for (const std::string& name : how_.keep) {
            h.kept = h.kept || name == l.id || name == l.building;
        }
        houses_.push_back(h);
    }
    for (const Block& b : city.blocks) {
        House h;
        h.x = b.x;
        h.y = b.y;
        h.yaw = b.yaw;
        h.c = std::cos(b.yaw * kBreakRad);
        h.s = std::sin(b.yaw * kBreakRad);
        h.w = b.w;
        h.d = b.d;
        h.wide = true;
        houses_.push_back(h);
    }
    const std::size_t rows = houses_.size();
    const int plain = how_.kindOf("RD_");
    for (const auto& [name, list] : city.pieces) {
        const std::string base = name.substr(0, name.find('@'));
        int kind = how_.kindOf(base);
        kind = kind < 0 ? plain : kind;
        if (kind < 0 || how_.kinds[static_cast<std::size_t>(kind)].act == BreakAct::None) {
            continue;
        }
        const int mesh = static_cast<int>(meshes_.size());
        Mesh m;
        m.name = name;
        m.kind = kind;
        const auto known = book_.find(base);
        const auto lent = boxes_.find(base);
        const PieceInfo* const info = known != book_.end() ? &known->second : lent != boxes_.end() ? &lent->second : nullptr;
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(kind)];
        for (int c = 0; c < 3; ++c) {
            m.box[c] = info ? static_cast<double>(info->box[c]) : c < 2 ? -k.size[c] * 0.5 : 0.0;
            m.box[c + 3] = info ? static_cast<double>(info->box[c + 3]) : c < 2 ? k.size[c] * 0.5 : k.size[c];
        }
        m.glass = k.glass > 0.0f ? k.glass : k.act == BreakAct::Wall && rules.sense.glass.count(base) != 0 ? how_.pane : 0.0f;  // whoever measured the piece found panes in it
        m.solid = info != nullptr && !info->solids.empty();
        if (k.act == BreakAct::Topple) {  // a trunk or a post, not the air under its crown
            const double hx = std::min(k.size[0] * 0.5, (m.box[3] - m.box[0]) * 0.5);
            const double hy = std::min(k.size[1] * 0.5, (m.box[4] - m.box[1]) * 0.5);
            m.box[0] = -hx;
            m.box[3] = hx;
            m.box[1] = -hy;
            m.box[4] = hy;
        }
        meshes_.push_back(m);
        meshOf_[name] = mesh;
        for (const Instance& at : list) {
            Piece p;
            p.mesh = mesh;
            p.kind = kind;
            p.at = at;
            if (k.act == BreakAct::Whole) {
                House h;
                h.x = static_cast<double>(at.x);
                h.y = static_cast<double>(at.y);
                h.yaw = static_cast<double>(at.yaw);
                h.c = std::cos(h.yaw * kBreakRad);
                h.s = std::sin(h.yaw * kBreakRad);
                h.w = std::max(3.0, 2.0 * std::min(-m.box[0], m.box[3]) * static_cast<double>(at.sx));
                h.d = std::max(3.0, 2.0 * std::min(-m.box[1], m.box[4]) * static_cast<double>(at.sy));
                h.ns = std::max(1, static_cast<int>(std::floor((m.box[5] - 6.9) / 3.0 + 1.3)));
                h.first *= static_cast<double>(at.sz);
                h.storey *= static_cast<double>(at.sz);
                h.wide = h.w > 20.0;
                h.whole = static_cast<int>(pieces_.size());
                p.house = static_cast<int>(houses_.size());
                const std::size_t mark = name.find('@');
                h.finish = mark == std::string::npos ? std::string() : name.substr(mark);
                houses_.push_back(h);
            }
            pieces_.push_back(p);
        }
    }
    original_ = pieces_.size();
    for (std::size_t p = 0; p < pieces_.size(); ++p) {
        index(static_cast<int>(p));
    }
    for (std::size_t n = 0; n < houses_.size(); ++n) {
        House& h = houses_[n];
        const double reach = std::hypot(h.w, h.d) * 0.5;
        for (double x = std::floor((h.x - reach) / kBreakPlot) * kBreakPlot; x <= h.x + reach; x += kBreakPlot) {
            for (double y = std::floor((h.y - reach) / kBreakPlot) * kBreakPlot; y <= h.y + reach; y += kBreakPlot) {
                plots_[breakKey(x + 1.0, y + 1.0, kBreakPlot)].push_back(static_cast<int>(n));
            }
        }
        if (h.wide && n < rows) {  // as tall as its solid is, and of the wall it wears
            double top = 0.0;
            for (const int p : near(h.x, h.y, 2.0)) {
                const Piece& q = pieces_[static_cast<std::size_t>(p)];
                if (how_.kinds[static_cast<std::size_t>(q.kind)].act == BreakAct::Core) {
                    top = std::max(top, static_cast<double>(q.at.z + q.at.sz));
                    const std::string& name = meshes_[static_cast<std::size_t>(q.mesh)].name;
                    h.finish = name.find('@') == std::string::npos ? std::string() : name.substr(name.find('@'));
                }
            }
            h.first = h.storey = how_.wideStorey;
            h.ns = std::max(1, static_cast<int>(std::floor(top / h.storey + 0.5)));
        }
        const double cell = h.wide ? how_.wideCell : how_.cell;
        h.bay = h.wide || h.whole >= 0 ? 0.0 : cell;
        const double share = h.bay > 0.0 ? 0.02 : 0.5;
        h.nx = std::max(1, static_cast<int>(std::floor(h.w / cell + share)));
        h.ny = std::max(1, static_cast<int>(std::floor(h.d / cell + share)));
    }
}

void Breaking::reset() {
    for (std::size_t p = 0; p < pieces_.size(); ++p) {
        if (p >= original_) {
            continue;
        }
        pieces_[p].gone = pieces_[p].fallen = false;
    }
    for (const auto& [piece, was] : built_) {
        pieces_[static_cast<std::size_t>(piece)].at = was;
    }
    built_.clear();
    for (auto& [key, list] : cells_) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](int p) { return static_cast<std::size_t>(p) >= original_; }), list.end());
    }
    pieces_.resize(original_);
    hurt_.clear();
    bites_.clear();
    ruins_.clear();
    ops_.clear();
    ground_.clear();
    falls_.clear();
    heaps_.clear();
    groups_ = 0;
    ++changes_;
    ++epoch_;
}

std::vector<BreakGround> Breaking::takeGround() {
    std::vector<BreakGround> out;
    out.swap(ground_);
    return out;
}

// ---- where things are ----

void Breaking::localBox(const Piece& p, double lo[3], double hi[3]) const {
    const Mesh& m = meshes_[static_cast<std::size_t>(p.mesh)];
    for (int c = 0; c < 3; ++c) {
        lo[c] = m.box[c];
        hi[c] = m.box[c + 3];
    }
}

Vec3 Breaking::toPiece(const Piece& p, const Vec3& at) const {
    const Vec3 q = BreakTurn::of(p.at).back({at.x - static_cast<double>(p.at.x), at.y - static_cast<double>(p.at.y), at.z - static_cast<double>(p.at.z)});
    const auto by = [](double v, float s) { return v / (std::abs(s) < 1.0e-4f ? 1.0e-4 : static_cast<double>(s)); };
    return {by(q.x, p.at.sx), by(q.y, p.at.sy), by(q.z, p.at.sz)};
}

void Breaking::index(int piece) {
    const Piece& p = pieces_[static_cast<std::size_t>(piece)];
    double lo[3], hi[3];
    localBox(p, lo, hi);
    const BreakTurn turn = BreakTurn::of(p.at);
    double x0 = 1.0e18, x1 = -1.0e18, y0 = 1.0e18, y1 = -1.0e18;
    for (int c = 0; c < 8; ++c) {
        const Vec3 q = turn.turn({((c & 1) != 0 ? hi[0] : lo[0]) * static_cast<double>(p.at.sx), ((c & 2) != 0 ? hi[1] : lo[1]) * static_cast<double>(p.at.sy),
                                  ((c & 4) != 0 ? hi[2] : lo[2]) * static_cast<double>(p.at.sz)});
        x0 = std::min(x0, q.x);
        x1 = std::max(x1, q.x);
        y0 = std::min(y0, q.y);
        y1 = std::max(y1, q.y);
    }
    const auto at = [](double v) { return std::floor(v / kBreakSquare); };
    const double px = static_cast<double>(p.at.x), py = static_cast<double>(p.at.y);
    for (double x = at(px + x0); x <= at(px + x1); x += 1.0) {
        for (double y = at(py + y0); y <= at(py + y1); y += 1.0) {
            cells_[breakKey((x + 0.5) * kBreakSquare, (y + 0.5) * kBreakSquare, kBreakSquare)].push_back(piece);
        }
    }
}

std::vector<int> Breaking::near(double x, double y, double radius, bool gone) const {
    std::vector<int> out;
    const auto at = [](double v) { return std::floor(v / kBreakSquare); };
    for (double cx = at(x - radius); cx <= at(x + radius); cx += 1.0) {
        for (double cy = at(y - radius); cy <= at(y + radius); cy += 1.0) {
            const auto found = cells_.find(breakKey((cx + 0.5) * kBreakSquare, (cy + 0.5) * kBreakSquare, kBreakSquare));
            if (found != cells_.end()) {
                for (const int p : found->second) {
                    if (gone || !pieces_[static_cast<std::size_t>(p)].gone) {
                        out.push_back(p);
                    }
                }
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::vector<int> Breaking::housesNear(double x, double y, double radius) const {
    std::vector<int> out;
    const auto at = [](double v) { return std::floor(v / kBreakPlot); };
    for (double cx = at(x - radius); cx <= at(x + radius); cx += 1.0) {
        for (double cy = at(y - radius); cy <= at(y + radius); cy += 1.0) {
            const auto found = plots_.find(breakKey((cx + 0.5) * kBreakPlot, (cy + 0.5) * kBreakPlot, kBreakPlot));
            if (found != plots_.end()) {
                out.insert(out.end(), found->second.begin(), found->second.end());
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    out.erase(std::remove_if(out.begin(), out.end(),
                             [&](int n) {
                                 const House& h = houses_[static_cast<std::size_t>(n)];
                                 const Vec3 q = toHouse(h, {x, y, 0.0});
                                 return std::hypot(std::max(0.0, std::abs(q.x) - h.w * 0.5), std::max(0.0, std::abs(q.y) - h.d * 0.5)) > radius;
                             }),
              out.end());
    return out;
}

int Breaking::houseAt(double x, double y) const {
    const std::vector<int> there = housesNear(x, y, 0.0);
    return there.empty() ? -1 : there.front();
}

int Breaking::seat(const Piece& p) const {
    int best = -1;
    double least = 1.7;  // a balcony, a hood, a sign on its bracket
    const double x = static_cast<double>(p.at.x), y = static_cast<double>(p.at.y);
    for (const int n : housesNear(x, y, least)) {
        const House& h = houses_[static_cast<std::size_t>(n)];
        const Vec3 q = toHouse(h, {x, y, 0.0});
        const double ox = std::abs(q.x) - h.w * 0.5, oy = std::abs(q.y) - h.d * 0.5;
        double away = std::hypot(std::max(0.0, ox), std::max(0.0, oy));
        if (away <= 0.0) {
            away = 0.001 * std::max(ox, oy);  // inside: the one it is deepest in
        } else if (std::cos((static_cast<double>(p.at.yaw) - h.yaw) * 2.0 * kBreakRad) < 0.5) {
            away += 0.4;  // two houses that touch: rather the one it stands square to
        }
        if (away < least) {
            least = away;
            best = n;
        }
    }
    return best;
}

bool Breaking::rayPiece(const Piece& p, const Vec3& a, const Vec3& b, double slack, double& t) const {
    double lo[3], hi[3];
    localBox(p, lo, hi);
    const Vec3 from = toPiece(p, a), to = toPiece(p, b);
    const double f[3] = {from.x, from.y, from.z}, d[3] = {to.x - from.x, to.y - from.y, to.z - from.z};
    const float scale[3] = {p.at.sx, p.at.sy, p.at.sz};
    double in = 0.0, out = 1.0;
    for (int c = 0; c < 3; ++c) {
        const double more = slack / std::max(0.05, static_cast<double>(std::abs(scale[c])));
        const double l = lo[c] - more, h = hi[c] + more;
        if (std::abs(d[c]) < 1.0e-9) {
            if (f[c] < l || f[c] > h) {
                return false;
            }
            continue;
        }
        double t0 = (l - f[c]) / d[c], t1 = (h - f[c]) / d[c];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        in = std::max(in, t0);
        out = std::min(out, t1);
        if (in > out) {
            return false;
        }
    }
    t = in;
    return true;
}

bool Breaking::inHole(const Piece& p, const Vec3& at) const {
    const auto found = bites_.find(static_cast<int>(&p - pieces_.data()));
    if (found == bites_.end()) {
        return false;
    }
    const Vec3 q = toPiece(p, at);
    for (const Bite& b : found->second) {
        const double x = (q.x - static_cast<double>(b.x)) / static_cast<double>(b.rx), y = (q.y - static_cast<double>(b.y)) / static_cast<double>(b.ry),
                     z = (q.z - static_cast<double>(b.z)) / static_cast<double>(b.rz);
        if (b.round ? x * x + y * y + z * z < 0.92 : std::abs(x) < 1.0 && std::abs(y) < 1.0 && std::abs(z) < 1.0) {
            return true;
        }
    }
    return false;
}

bool Breaking::cross(const Vec3& a, const Vec3& b, double& t, int& piece) const {
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    const int steps = std::max(1, static_cast<int>(std::ceil(len / (kBreakSquare * 0.5))));
    double best = 2.0;
    std::vector<int> seen;
    for (int s = 0; s <= steps; ++s) {
        const double f = static_cast<double>(s) / steps;
        if (best < f - 1.5 / steps) {
            break;  // nothing further on can be nearer
        }
        for (const int p : near(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, 1.0)) {
            if (std::find(seen.begin(), seen.end(), p) != seen.end()) {
                continue;
            }
            seen.push_back(p);
            const Piece& q = pieces_[static_cast<std::size_t>(p)];
            if (how_.kinds[static_cast<std::size_t>(q.kind)].thin) {
                continue;
            }
            double at = 0.0;
            if (rayPiece(q, a, b, 0.0, at) && at < best) {
                const Vec3 where{a.x + (b.x - a.x) * at, a.y + (b.y - a.y) * at, a.z + (b.z - a.z) * at};
                if (!inHole(q, where)) {
                    best = at;
                    piece = p;
                }
            }
        }
    }
    t = best;
    return best <= 1.0;
}

bool Breaking::ray(const Vec3& a, const Vec3& b, double& t) const {
    int piece = -1;
    return cross(a, b, t, piece);
}

bool Breaking::over(double x, double y) const {
    double t = 0.0;
    int piece = -1;
    return houseAt(x, y) >= 0 || cross({x, y, 2.4}, {x, y, 0.3}, t, piece);
}

bool Breaking::hidden(const Vec3& from, const Vec3& to) const {
    const double len = breakLength({to.x - from.x, to.y - from.y, to.z - from.z});
    if (len < 0.8) {
        return false;
    }
    const double most = 1.0 - 0.6 / len, least = std::min(0.5, 0.35 / len);
    const auto on = [&](double f) { return Vec3{from.x + (to.x - from.x) * f, from.y + (to.y - from.y) * f, from.z + (to.z - from.z) * f}; };
    double t = 0.0;
    int piece = -1;
    if (!cross(on(least), on(most), t, piece)) {
        return false;
    }
    const BreakAct act = how_.kinds[static_cast<std::size_t>(pieces_[static_cast<std::size_t>(piece)].kind)].act;
    return act != BreakAct::Part && act != BreakAct::Topple;
}

// ---- hits ----

float Breaking::hit(const Vec3& at, const Vec3& dir, float amount) {
    const double len = breakLength(dir);
    const Vec3 d = len > 1.0e-6 ? Vec3{dir.x / len, dir.y / len, dir.z / len} : Vec3{0.0, 0.0, 0.0};
    for (double s = 0.0; s <= 2.2; s += 0.2) {
        const Vec3 p{at.x + d.x * s, at.y + d.y * s, at.z + d.z * s};
        int best = -1;
        double least = std::numeric_limits<double>::max();
        for (const int n : near(p.x, p.y, 0.3)) {
            const Piece& q = pieces_[static_cast<std::size_t>(n)];
            double t = 0.0;
            if (rayPiece(q, p, p, 0.2, t) && !inHole(q, p)) {
                double lo[3], hi[3];
                localBox(q, lo, hi);
                const double v = breakVolume(q.at, lo, hi);
                if (v < least) {
                    least = v;
                    best = n;
                }
            }
        }
        if (best >= 0) {
            return hurt(best, p, d, amount);
        }
        if (len <= 1.0e-6) {
            break;
        }
    }
    return 0.0f;
}

float Breaking::hurt(int piece, const Vec3& at, const Vec3& dir, float amount) {
    const Piece& p = pieces_[static_cast<std::size_t>(piece)];
    const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
    if (k.act == BreakAct::Core || k.act == BreakAct::Wall || k.act == BreakAct::Whole) {
        const int house = p.house >= 0 ? p.house : k.house ? seat(p) : -1;
        if (house >= 0) {
            const Spot s = spotOf(house, at, dir);
            return s.cell < 0 ? 0.0f : hurtWall(house, s, at, dir, amount / std::max(0.05f, k.tough));
        }
    }
    return hurtPiece(piece, at, dir, amount);
}

float Breaking::hurtPiece(int piece, const Vec3& at, const Vec3& dir, float amount) {
    Piece& p = pieces_[static_cast<std::size_t>(piece)];
    const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
    auto& [taken, day] = hurt_[piece];
    const float before = taken;
    taken += amount;
    day = day_;
    ++changes_;
    if (glassOf(p) > 0.0f && before < glassOf(p) && taken >= glassOf(p)) {
        built_.emplace(piece, p.at);
        p.at.lit = -1.0f;
        redraw(piece);
        burst(at, dir, 1.0, "glass");
    }
    switch (k.act) {
    case BreakAct::Part:
        if (taken >= k.hp) {
            breakPiece(piece, dir);
        }
        break;
    case BreakAct::Topple:
        if (p.fallen ? taken >= k.hp * 2.0f : taken >= k.hp) {
            if (p.fallen) {
                breakPiece(piece, dir);
            } else {
                topple(piece, dir, 0.0f);
            }
        }
        break;
    case BreakAct::Wall:
        if (taken >= how_.wallGone * k.tough) {
            breakPiece(piece, dir);
            break;
        }
        [[fallthrough]];
    default: {  // holes; a landmark stays up
        const float each = how_.wallHole * k.tough;
        const int had = static_cast<int>(before / each), now = static_cast<int>(taken / each);
        if (now > had) {
            const double r = std::clamp(how_.holeLeast * std::sqrt(static_cast<double>(std::max(1.0f, amount / each))), how_.holeLeast, how_.holeMost);
            const Vec3 q = toPiece(p, at);
            Bite b;
            b.x = static_cast<float>(q.x);
            b.y = static_cast<float>(q.y);
            b.z = static_cast<float>(q.z);
            b.rx = static_cast<float>(r / std::max(0.05, static_cast<double>(std::abs(p.at.sx))));
            b.ry = static_cast<float>(r / std::max(0.05, static_cast<double>(std::abs(p.at.sy))));
            b.rz = static_cast<float>(r / std::max(0.05, static_cast<double>(std::abs(p.at.sz))));
            bitePiece(piece, b);
            burst(at, {-dir.x, -dir.y, -dir.z}, r, k.made);
        }
        break;
    }
    }
    return amount;
}

void Breaking::blast(const Vec3& at, double radius, float onWalls, float onThings, float edge) {
    if (radius <= 0.0) {
        return;
    }
    const double wide = radius * how_.glassReach;
    const auto share = [&](double away) { return away >= radius ? 0.0f : 1.0f + (edge - 1.0f) * static_cast<float>(away / radius); };
    struct Struck {
        int piece = -1;
        double away = 0.0;
        Vec3 middle;
    };
    std::vector<Struck> struck;
    for (const int n : near(at.x, at.y, wide)) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        if (k.act == BreakAct::Core || k.act == BreakAct::Whole) {
            continue;
        }
        double lo[3], hi[3];
        localBox(p, lo, hi);
        const Vec3 q = toPiece(p, at);
        const double sx = static_cast<double>(p.at.sx), sy = static_cast<double>(p.at.sy), sz = static_cast<double>(p.at.sz);
        const Vec3 nearest{std::clamp(q.x, lo[0], hi[0]) * sx, std::clamp(q.y, lo[1], hi[1]) * sy, std::clamp(q.z, lo[2], hi[2]) * sz};
        const Vec3 off = BreakTurn::of(p.at).turn(nearest);
        const Vec3 there{static_cast<double>(p.at.x) + off.x, static_cast<double>(p.at.y) + off.y, static_cast<double>(p.at.z) + off.z};
        const double away = breakLength({there.x - at.x, there.y - at.y, there.z - at.z});
        const bool panes = glassOf(p) > 0.0f || k.made == "glass";
        if (away < (panes ? wide : radius)) {
            struck.push_back({n, away, there});
        }
    }
    std::sort(struck.begin(), struck.end(), [](const Struck& a, const Struck& b) { return a.away != b.away ? a.away < b.away : a.piece < b.piece; });
    // Everything is judged as it stood when the blast went off, then it all happens.
    struck.erase(std::remove_if(struck.begin(), struck.end(), [&](const Struck& s) { return hidden(at, s.middle); }), struck.end());
    struct Wall {
        int house = -1;
        Spot spot;
        Vec3 at;
        float amount = 0.0f;
    };
    std::vector<Wall> walls;
    if (onWalls > 0.0f) {
        for (const int n : housesNear(at.x, at.y, radius)) {
            Ruin& r = ruin(n);
            const House& h = houses_[static_cast<std::size_t>(n)];
            for (std::size_t c = 0; c < r.state.size(); ++c) {
                if ((r.state[c] & kBreakStands) == 0) {
                    continue;
                }
                int i = 0, j = 0, k = 0;
                cellOf(h, static_cast<int>(c), i, j, k);
                for (int side = 0; side < 4; ++side) {
                    if (stands(n, i + kBreakSideX[side], j + kBreakSideY[side], k)) {
                        continue;
                    }
                    const Spot s{static_cast<int>(c), side};
                    const Vec3 mid = faceAt(n, s);
                    double lo[3], hi[3];
                    cellBox(h, i, j, k, lo, hi);
                    const Vec3 q = toHouse(h, at);
                    const Vec3 on{kBreakSideX[side] != 0 ? mid.x : std::clamp(q.x, lo[0], hi[0]), kBreakSideY[side] != 0 ? mid.y : std::clamp(q.y, lo[1], hi[1]),
                                  std::clamp(q.z, lo[2] + 0.3, hi[2] - 0.3)};
                    const float f = share(breakLength({on.x - q.x, on.y - q.y, on.z - q.z}));
                    const Vec3 there = fromHouse(h, {on.x + 0.2 * kBreakSideX[side], on.y + 0.2 * kBreakSideY[side], on.z});
                    if (f > 0.0f && !hidden(at, there)) {
                        walls.push_back({n, s, fromHouse(h, on), onWalls * f});
                    }
                }
            }
        }
    }
    const auto away = [&](const Vec3& p) {
        const Vec3 d{p.x - at.x, p.y - at.y, p.z - at.z};
        const double len = std::max(0.05, breakLength(d));
        return Vec3{d.x / len, d.y / len, d.z / len};
    };
    for (const Struck& s : struck) {
        const Piece& p = pieces_[static_cast<std::size_t>(s.piece)];
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        if (p.gone) {
            continue;
        }
        const bool wall = k.act == BreakAct::Wall && (p.house >= 0 || (k.house && seat(p) >= 0));
        if (wall) {
            if (glassOf(p) > 0.0f && p.at.lit >= 0.0f && (s.away < radius || breakHash(s.middle.x, s.middle.y, s.middle.z) % 100u < static_cast<std::uint32_t>(130.0 * (1.0 - s.away / wide)))) {
                const int house = seat(p);
                double lo[3], hi[3];
                localBox(p, lo, hi);
                const Vec3 mid = BreakTurn::of(p.at).turn({0.0, 0.0, (lo[2] + hi[2]) * 0.5 * static_cast<double>(p.at.sz)});
                const Vec3 centre{static_cast<double>(p.at.x) + mid.x, static_cast<double>(p.at.y) + mid.y, static_cast<double>(p.at.z) + mid.z};
                const Spot spot = spotOf(house, centre, away(centre));
                if (spot.cell >= 0) {
                    hurtWall(house, spot, centre, away(centre), glassOf(p));
                }
            }
            continue;
        }
        const float amount = std::max((k.act == BreakAct::Wall || k.act == BreakAct::Holes ? onWalls : onThings) * share(s.away),
                                      (glassOf(p) > 0.0f || k.made == "glass") && s.away >= radius ? std::max(glassOf(p), k.hp) : 0.0f);
        if (amount > 0.0f) {
            hurtPiece(s.piece, s.middle, away(s.middle), amount);
        }
    }
    for (const Wall& w : walls) {
        hurtWall(w.house, w.spot, w.at, away(w.at), w.amount);
    }
}

int Breaking::press(Vec2 at, double radius, double pascals, Vec2 dir, double low, double high, int most) {
    struct Weak {
        float bears = 0.0f;
        int piece = -1;
    };
    std::vector<Weak> weak;
    for (const int n : near(at.x, at.y, radius)) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        const double z = static_cast<double>(p.at.z);
        const auto made = how_.made.find(k.made);
        if (p.fallen || k.act == BreakAct::Holes || k.act == BreakAct::Core || made == how_.made.end() || z > high ||
            z + meshes_[static_cast<std::size_t>(p.mesh)].box[5] * static_cast<double>(p.at.sz) < low ||
            std::hypot(static_cast<double>(p.at.x) - at.x, static_cast<double>(p.at.y) - at.y) > radius) {
            continue;
        }
        const bool panes = glassOf(p) > 0.0f && p.at.lit >= 0.0f;
        const float bears = (panes ? how_.made["glass"].bearsPa : made->second.bearsPa * k.tough) * (0.8f + 0.4f * p.at.seed);
        if (static_cast<double>(bears) < pascals) {
            weak.push_back({bears, n});
        }
    }
    std::sort(weak.begin(), weak.end(), [](const Weak& a, const Weak& b) { return a.bears != b.bears ? a.bears < b.bears : a.piece < b.piece; });
    const Vec3 way{dir.x, dir.y, 0.0};
    int broke = 0;
    for (const Weak& w : weak) {
        if (broke >= most) {
            break;
        }
        const Piece& p = pieces_[static_cast<std::size_t>(w.piece)];
        if (p.gone) {
            continue;
        }
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        const Vec3 mid{static_cast<double>(p.at.x), static_cast<double>(p.at.y), static_cast<double>(p.at.z) + 1.0};
        hurt(w.piece, mid, way, glassOf(p) > 0.0f && p.at.lit >= 0.0f ? glassOf(p) : k.act == BreakAct::Wall || k.act == BreakAct::Whole ? how_.wallHole * k.tough : k.hp);
        ++broke;
    }
    return broke;
}

// ---- one piece ----

void Breaking::burst(const Vec3& at, const Vec3& dir, double power, const std::string& made) {
    if (quiet_) {
        return;
    }
    BreakOp op;
    op.what = BreakOp::What::Burst;
    op.at.x = static_cast<float>(at.x);
    op.at.y = static_cast<float>(at.y);
    op.at.z = static_cast<float>(at.z);
    op.dir = dir;
    op.power = static_cast<float>(power);
    op.made = made;
    ops_.push_back(std::move(op));
}

void Breaking::remove(int piece, int group) {
    Piece& p = pieces_[static_cast<std::size_t>(piece)];
    if (p.gone) {
        return;
    }
    p.gone = true;
    BreakOp op;
    op.what = BreakOp::What::Remove;
    op.mesh = meshes_[static_cast<std::size_t>(p.mesh)].name;
    op.at = p.at;
    op.group = group;
    op.quiet = quiet_;
    ops_.push_back(op);
    if (meshes_[static_cast<std::size_t>(p.mesh)].solid || how_.kinds[static_cast<std::size_t>(p.kind)].act == BreakAct::Topple) {
        BreakGround g;
        g.mesh = op.mesh;
        g.at = p.at;
        g.house = p.house;
        ground_.push_back(std::move(g));
    }
    if (how_.kinds[static_cast<std::size_t>(p.kind)].lamp) {
        op.what = BreakOp::What::Dark;
        op.power = 1.6f;
        ops_.push_back(std::move(op));
    }
}

int Breaking::add(const std::string& mesh, const Instance& at, int house, const std::vector<Bite>& bites) {
    auto found = meshOf_.find(mesh);
    if (found == meshOf_.end()) {
        const std::string base = mesh.substr(0, mesh.find('@'));
        Mesh m;
        m.name = mesh;
        m.kind = std::max(0, how_.kindOf(base));
        const auto known = book_.find(base);
        for (int c = 0; c < 6; ++c) {
            m.box[c] = known != book_.end() ? static_cast<double>(known->second.box[c]) : c < 2 ? -0.5 : c == 2 ? 0.0 : c < 5 ? 0.5 : 1.0;
        }
        found = meshOf_.emplace(mesh, static_cast<int>(meshes_.size())).first;
        meshes_.push_back(std::move(m));
    }
    const int id = static_cast<int>(pieces_.size());
    Piece p;
    p.mesh = found->second;
    p.kind = meshes_[static_cast<std::size_t>(p.mesh)].kind;
    p.house = house;
    p.at = at;
    pieces_.push_back(p);
    if (how_.kinds[static_cast<std::size_t>(p.kind)].act != BreakAct::None) {
        index(id);
    }
    if (house >= 0) {
        ruin(house).own.push_back(id);
    }
    if (!bites.empty()) {
        bites_[id] = bites;
    }
    BreakOp op;
    op.what = BreakOp::What::Add;
    op.mesh = mesh;
    op.at = at;
    op.bites = bites;
    op.quiet = quiet_;
    ops_.push_back(std::move(op));
    return id;
}

void Breaking::redraw(int piece) {
    const Piece& p = pieces_[static_cast<std::size_t>(piece)];
    BreakOp op;
    op.what = BreakOp::What::Remove;
    op.mesh = meshes_[static_cast<std::size_t>(p.mesh)].name;
    op.at = p.at;
    op.quiet = true;
    ops_.push_back(op);
    op.what = BreakOp::What::Add;
    const auto found = bites_.find(piece);
    if (found != bites_.end()) {
        op.bites = found->second;
    }
    ops_.push_back(std::move(op));
}

void Breaking::bitePiece(int piece, const Bite& bite) {
    std::vector<Bite>& list = bites_[piece];
    if (list.size() >= static_cast<std::size_t>(kMostBites)) {  // the nearest one grows instead
        std::size_t best = 0;
        float least = 1.0e18f;
        for (std::size_t n = 0; n < list.size(); ++n) {
            const float away = std::hypot(list[n].x - bite.x, list[n].y - bite.y, list[n].z - bite.z);
            if (list[n].round == bite.round && away < least) {
                least = away;
                best = n;
            }
        }
        Bite& b = list[best];
        const auto grow = [](float& at, float& half, float other, float otherHalf) {
            const float lo = std::min(at - half, other - otherHalf), hi = std::max(at + half, other + otherHalf);
            at = (lo + hi) * 0.5f;
            half = (hi - lo) * 0.5f;
        };
        grow(b.x, b.rx, bite.x, bite.rx);
        grow(b.y, b.ry, bite.y, bite.ry);
        grow(b.z, b.rz, bite.z, bite.rz);
    } else {
        list.push_back(bite);
    }
    redraw(piece);
}

void Breaking::breakPiece(int piece, const Vec3& dir) {
    const Piece p = pieces_[static_cast<std::size_t>(piece)];
    if (p.gone) {
        return;
    }
    double lo[3], hi[3];
    localBox(p, lo, hi);
    const Vec3 mid = BreakTurn::of(p.at).turn({(lo[0] + hi[0]) * 0.5 * static_cast<double>(p.at.sx), (lo[1] + hi[1]) * 0.5 * static_cast<double>(p.at.sy),
                                               (lo[2] + hi[2]) * 0.5 * static_cast<double>(p.at.sz)});
    const double wide = std::cbrt(std::max(0.001, breakVolume(p.at, lo, hi)));
    remove(piece, 0);
    burst({static_cast<double>(p.at.x) + mid.x, static_cast<double>(p.at.y) + mid.y, static_cast<double>(p.at.z) + mid.z}, dir, std::clamp(wide * 0.6, 0.2, 3.0),
          how_.kinds[static_cast<std::size_t>(p.kind)].made);
}

void Breaking::topple(int piece, const Vec3& dir, float tilt) {
    Piece& p = pieces_[static_cast<std::size_t>(piece)];
    const double px = static_cast<double>(p.at.x), py = static_cast<double>(p.at.y), pz = static_cast<double>(p.at.z);
    double flat = std::hypot(dir.x, dir.y);
    double dx = dir.x, dy = dir.y;
    if (flat < 0.05) {
        const double a = static_cast<double>(breakHash(px, py, pz) % 360u) * kBreakRad;
        dx = std::cos(a);
        dy = std::sin(a);
        flat = 1.0;
    }
    dx /= flat;
    dy /= flat;
    const double tall = meshes_[static_cast<std::size_t>(p.mesh)].box[5] * static_cast<double>(p.at.sz);
    if (tilt <= 0.0f) {  // until it lies, or leans on a house
        double most = 84.0;
        for (double s = 0.8; s < tall; s += 0.4) {
            const int n = houseAt(px + dx * s, py + dy * s);
            if (n >= 0 && standing(n) > 0.0 && houses_[static_cast<std::size_t>(n)].top() > std::sqrt(tall * tall - s * s)) {
                most = std::min(most, std::max(6.0, std::asin(std::clamp((s - 0.3) / tall, 0.0, 1.0)) / kBreakRad));
                break;
            }
        }
        tilt = static_cast<float>(most);
    }
    built_.emplace(piece, p.at);
    BreakOp op;
    op.what = BreakOp::What::Topple;
    op.mesh = meshes_[static_cast<std::size_t>(p.mesh)].name;
    op.at = p.at;
    op.dir = {dx, dy, 0.0};
    op.tilt = tilt;
    op.power = static_cast<float>(tall);
    op.made = how_.kinds[static_cast<std::size_t>(p.kind)].made;
    op.quiet = quiet_;
    BreakGround g;
    g.mesh = op.mesh;
    g.at = p.at;
    ground_.push_back(std::move(g));
    BreakTurn::tip(dx, dy, static_cast<double>(tilt)).after(BreakTurn::of(p.at)).into(p.at);
    p.fallen = true;
    ops_.push_back(op);  // the drawer takes it from standing at `at` to lying
    if (how_.kinds[static_cast<std::size_t>(p.kind)].lamp) {
        op.what = BreakOp::What::Dark;
        op.power = 1.6f;
        ops_.push_back(std::move(op));
    }
    index(piece);
}

void Breaking::apply(Output& city, std::map<std::string, std::vector<std::vector<Bite>>>* bites) const {
    for (const Mesh& m : meshes_) {
        city.pieces[m.name].clear();
    }
    for (std::size_t n = 0; n < pieces_.size(); ++n) {
        const Piece& p = pieces_[n];
        if (p.gone) {
            continue;
        }
        const std::string& name = meshes_[static_cast<std::size_t>(p.mesh)].name;
        std::vector<Instance>& list = city.pieces[name];
        list.push_back(p.at);
        const auto found = bites_.find(static_cast<int>(n));
        if (bites && found != bites_.end()) {
            std::vector<std::vector<Bite>>& all = (*bites)[name];
            all.resize(list.size());
            all.back() = found->second;
        }
    }
}

}  // namespace colony::district
