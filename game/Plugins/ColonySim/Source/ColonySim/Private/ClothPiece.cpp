#include "ColonySim/ClothPiece.h"

#include "ColonySim/ClothVec.h"
#include "ProcgenJson.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <tuple>
#include <utility>

namespace colony::cloth {

namespace {

constexpr float kPiecePi = 3.14159265f;
constexpr float kPieceHem = 0.024f;     // metres of doubled edge
constexpr int kPieceCols = 23;          // steps between the points that are simulated (ClothMotion.h, FilmShape)
constexpr int kPieceRows = 31;
constexpr float kPieceBar = 0.04f;      // how far an awning is lifted where it goes over its bar
constexpr float kPieceProud = 0.0022f;  // how far the doubled edge stands off the cloth

float pieceUnit(uint32_t seed, uint32_t n) {
    uint32_t x = seed * 0x9e3779b9U + n * 0x85ebca6bU + 31U;
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return static_cast<float>(x & 0xffffffU) / 16777216.0f;
}

// Does the name fit the pattern, where '*' is any text, whatever its case?
bool pieceFits(const char* pattern, const char* name) {
    if (*pattern == '\0') {
        return *name == '\0';
    }
    if (*pattern == '*') {
        return pieceFits(pattern + 1, name) || (*name != '\0' && pieceFits(pattern, name + 1));
    }
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return *name != '\0' && low(*pattern) == low(*name) && pieceFits(pattern + 1, name + 1);
}
bool pieceHas(const std::vector<std::string>& names, const std::string& name) {
    return std::any_of(names.begin(), names.end(), [&name](const std::string& one) {
        return one.find('*') == std::string::npos ? one == name : pieceFits(one.c_str(), name.c_str());
    });
}

// The loose part each point belongs to: points at one place are one, and so are the corners of a triangle.
std::vector<int> pieceParts(const ModelPart& part, int& count) {
    std::vector<int> root(part.points.size());
    std::iota(root.begin(), root.end(), 0);
    const auto top = [&root](int n) {
        while (root[static_cast<size_t>(n)] != n) {
            root[static_cast<size_t>(n)] = root[static_cast<size_t>(root[static_cast<size_t>(n)])];
            n = root[static_cast<size_t>(n)];
        }
        return n;
    };
    std::map<std::tuple<int, int, int>, int> at;
    for (size_t n = 0; n < part.points.size(); ++n) {
        const Vec& p = part.points[n].at;
        const auto key = std::make_tuple(static_cast<int>(std::lround(p.x * 2000.0f)), static_cast<int>(std::lround(p.y * 2000.0f)), static_cast<int>(std::lround(p.z * 2000.0f)));
        const auto put = at.emplace(key, static_cast<int>(n));
        root[static_cast<size_t>(top(static_cast<int>(n)))] = top(put.first->second);
    }
    for (size_t k = 0; k + 2 < part.corners.size(); k += 3) {
        const int a = top(part.corners[k]);
        root[static_cast<size_t>(top(part.corners[k + 1]))] = a;
        root[static_cast<size_t>(top(part.corners[k + 2]))] = top(a);
    }
    std::vector<int> out(part.points.size());
    std::map<int, int> names;
    for (size_t n = 0; n < out.size(); ++n) {
        out[n] = names.emplace(top(static_cast<int>(n)), static_cast<int>(names.size())).first->second;
    }
    count = static_cast<int>(names.size());
    return out;
}

// How a piece stands in its model.
struct PieceFrame {
    int hang = 0;
    Vec top;               // middle of the top edge (the pole's end for a flag's x)
    float cosine = 1.0f, sine = 0.0f, yaw = 0.0f;
    float width = 1.0f, height = 1.0f;
    float drop = 0.0f, valance = 0.0f;
    Lie lie = Lie::Down;

    Vec across() const { return {cosine, sine, 0.0f}; }
    Vec back() const { return {-sine, cosine, 0.0f}; }
    float reach() const {
        const float slope = height * (1.0f - valance);
        return std::sqrt(std::max(1e-4f, slope * slope - drop * drop));
    }
    Vec flat(float u, float v) const {
        const Vec side = across() * ((u - 0.5f) * width);
        if (lie == Lie::Out) {
            const float main = 1.0f - valance;
            const float s = std::min(v / main, 1.0f);
            return top + side - back() * (s * reach()) + Vec{0.0f, 0.0f, -s * drop - std::max(0.0f, v - main) * height};
        }
        if (lie == Lie::Over) {
            return top + side + back() * ((0.5f - v) * height);
        }
        return top + side + Vec{0.0f, 0.0f, -v * height};
    }
    // Out of the front of the flat cloth.
    Vec front(float v) const {
        if (lie == Lie::Out) {
            if (v > 1.0f - valance + 1e-4f) {
                return back() * -1.0f;
            }
            return unit(back() * (drop > 0.0f ? -drop : 0.0f) + Vec{0.0f, 0.0f, reach()});
        }
        return lie == Lie::Over ? Vec{0.0f, 0.0f, 1.0f} : back() * -1.0f;
    }
    // Where a point lies on it, and how far in front.
    void find(const Vec& at, float& u, float& v, float& ahead) const {
        const Vec off = at - top;
        u = dot(off, across()) / width + 0.5f;
        if (lie == Lie::Out) {
            const float out = -dot(off, back());
            const float main = 1.0f - valance;
            v = std::min(out / reach(), 1.0f) * main;
            const float under = -off.z - drop;
            if (valance > 0.0f && out > 0.97f * reach() && under > 0.0f) {
                v = main + under / height;
            }
        } else if (lie == Lie::Over) {
            v = 0.5f - dot(off, back()) / height;
        } else {
            v = -off.z / height;
        }
        u = std::clamp(u, 0.0f, 1.0f);
        v = std::clamp(v, 0.0f, 1.0f);
        ahead = dot(at - flat(u, v), front(v));
    }
};

PieceFrame pieceFit(const PieceRule& rule, const Hang& hang, int index, const std::vector<Vec>& points) {
    PieceFrame out;
    out.hang = index;
    out.lie = hang.lie;
    out.valance = hang.valance;
    Vec middle;
    for (const Vec& p : points) {
        middle = middle + p * (1.0f / static_cast<float>(points.size()));
    }
    float xx = 0.0f, xy = 0.0f, yy = 0.0f, xz = 0.0f, yz = 0.0f;
    for (const Vec& p : points) {
        const Vec d = p - middle;
        xx += d.x * d.x;
        xy += d.x * d.y;
        yy += d.y * d.y;
        xz += d.x * d.z;
        yz += d.y * d.z;
    }
    if (hang.lie == Lie::Out) {
        // The front is the way it falls, of the four ways a model can face.
        out.yaw = std::fabs(xz) > std::fabs(yz) ? (xz > 0.0f ? -0.5f * kPiecePi : 0.5f * kPiecePi) : (yz > 0.0f ? 0.0f : kPiecePi);
    } else {
        // Along the longer way it lies on the ground.
        out.yaw = 0.5f * std::atan2(2.0f * xy, xx - yy);
        if (out.yaw <= -0.5f * kPiecePi + 0.01f) {
            out.yaw += kPiecePi;
        }
        if (hang.swivel) {
            // From the pole outwards; the pole is nearer the model's own middle.
            const Vec way{std::cos(out.yaw), std::sin(out.yaw), 0.0f};
            if ((dot(middle, way) < 0.0f) != rule.backwards) {
                out.yaw += out.yaw > 0.0f ? -kPiecePi : kPiecePi;
            }
        }
    }
    out.cosine = std::cos(out.yaw);
    out.sine = std::sin(out.yaw);
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (const Vec& p : points) {
        const float x = dot(p, out.across()), y = dot(p, out.back());
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        y0 = std::min(y0, y);
        y1 = std::max(y1, y);
        z0 = std::min(z0, p.z);
        z1 = std::max(z1, p.z);
    }
    out.width = std::max(x1 - x0, 0.02f);
    const float cx = 0.5f * (x0 + x1);
    if (hang.lie == Lie::Out) {
        const float reach = std::max(y1 - y0, 0.02f), fall = z1 - z0;
        out.height = reach;
        for (int k = 0; k < 12; ++k) {
            out.drop = std::max(0.0f, fall - out.valance * out.height);
            out.height = std::sqrt(reach * reach + out.drop * out.drop) / (1.0f - out.valance);
        }
        out.top = out.across() * cx + out.back() * y1 + Vec{0.0f, 0.0f, z1};
    } else if (hang.lie == Lie::Over) {
        out.height = std::max(y1 - y0, 0.02f);
        out.top = out.across() * cx + out.back() * (0.5f * (y0 + y1)) + Vec{0.0f, 0.0f, z1};
    } else {
        out.height = std::max(z1 - z0, 0.02f);
        out.top = out.across() * cx + out.back() * (0.5f * (y0 + y1)) + Vec{0.0f, 0.0f, z1};
    }
    return out;
}

int pieceTurnOf(float yaw) {
    const int turn = static_cast<int>(std::lround(yaw / (2.0f * kPiecePi) * static_cast<float>(kPieceTurns)));
    return ((turn % kPieceTurns) + kPieceTurns) % kPieceTurns;
}

void pieceMark(ModelPoint& p, const PieceFrame& frame, float u, float v, float ahead, bool folded) {
    const int turn = pieceTurnOf(frame.yaw);
    p.cloth[0] = u;
    p.cloth[1] = v;
    p.cloth[2] = kPieceMark + static_cast<float>(frame.hang * kPieceTurns + turn);
    p.cloth[3] = folded ? kPieceFolded : std::clamp(ahead * 10.0f, -1.0f, 1.0f);
    p.cloth[4] = frame.width;
    p.cloth[5] = frame.height;
}

// The picture on the old sheet, as it runs across the cloth: the flat fit of its coordinates over (u, v).
struct PieceSkin {
    float u[3] = {}, v[3] = {};
    float colour[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};
PieceSkin pieceSkin(const PieceFrame& frame, const std::vector<const ModelPoint*>& points) {
    PieceSkin out;
    double m[3][5] = {};
    float tone[4] = {};
    for (const ModelPoint* p : points) {
        float u = 0.0f, v = 0.0f, ahead = 0.0f;
        frame.find(p->at, u, v, ahead);
        const double row[5] = {1.0, static_cast<double>(u), static_cast<double>(v), static_cast<double>(p->u), static_cast<double>(p->v)};
        for (int a = 0; a < 3; ++a) {
            for (int b = 0; b < 5; ++b) {
                m[a][b] += row[a] * row[b];
            }
        }
        for (int c = 0; c < 4; ++c) {
            tone[c] += p->colour[c] / static_cast<float>(points.size());
        }
    }
    for (int a = 0; a < 3; ++a) {
        m[a][a] += 1e-6;
    }
    for (int a = 0; a < 3; ++a) {
        for (int b = 0; b < 3; ++b) {
            if (a != b) {
                const double by = m[b][a] / m[a][a];
                for (int c = 0; c < 5; ++c) {
                    m[b][c] -= by * m[a][c];
                }
            }
        }
    }
    for (int a = 0; a < 3; ++a) {
        out.u[a] = static_cast<float>(m[a][3] / m[a][a]);
        out.v[a] = static_cast<float>(m[a][4] / m[a][a]);
    }
    std::copy(tone, tone + 4, out.colour);
    return out;
}

class PieceSheet {
public:
    PieceSheet(ModelPart& part, const PieceFrame& frame, const PieceSkin& skin, bool right) : part_(part), frame_(frame), skin_(skin), right_(right) {}

    int point(float u, float v, float ahead, float shade) {
        ModelPoint p;
        const Vec front = frame_.front(v);
        p.at = frame_.flat(u, v) + front * ahead;
        p.normal = front;
        p.u = skin_.u[0] + skin_.u[1] * u + skin_.u[2] * v;
        p.v = skin_.v[0] + skin_.v[1] * u + skin_.v[2] * v;
        for (int c = 0; c < 4; ++c) {
            p.colour[c] = skin_.colour[c] * (c < 3 ? shade : 1.0f);
        }
        pieceMark(p, frame_, u, v, ahead, false);
        part_.points.push_back(p);
        return static_cast<int>(part_.points.size()) - 1;
    }
    void face(int a, int b, int c) {
        // Wound so that it looks the way its normal does.
        const Vec n = cross(part_.points[static_cast<size_t>(b)].at - part_.points[static_cast<size_t>(a)].at, part_.points[static_cast<size_t>(c)].at - part_.points[static_cast<size_t>(a)].at);
        const bool bFront = (dot(n, part_.points[static_cast<size_t>(a)].normal) >= 0.0f) == right_;
        part_.corners.insert(part_.corners.end(), {a, bFront ? b : c, bFront ? c : b});
    }
    void quad(int a, int b, int c, int d) {  // a b over c d
        face(a, c, b);
        face(b, c, d);
    }

private:
    ModelPart& part_;
    const PieceFrame& frame_;
    const PieceSkin& skin_;
    bool right_;
};

void pieceBuild(ModelPart& part, const PieceFrame& frame, const Hang& hang, const PieceSkin& skin, bool right, int detail) {
    PieceSheet out(part, frame, skin, right);
    // The points that are simulated and no others: what lies on it is cut along the same lines (pieceCut).
    const int cols = (kPieceCols >> std::max(detail - 1, 0)) + 1;
    const int rows = (kPieceRows >> std::max(detail - 1, 0)) + 1;
    // A rip is a line of the grid with a point for either side; they part a little towards the edge it came in from.
    std::vector<int> grid(static_cast<size_t>(cols * rows) * 4U, -1);
    const auto spot = [&](int i, int j, int side) -> int& { return grid[static_cast<size_t>((j * cols + i) * 4 + side)]; };
    const uint32_t seed = static_cast<uint32_t>(std::lround(frame.width * 1000.0f)) * 31U + static_cast<uint32_t>(std::lround(frame.height * 1000.0f));
    const auto ripAt = [&](int i, int j, bool down, float& open) {
        for (const Rip& rip : hang.rips) {
            if (rip.down != down) {
                continue;
            }
            const int line = std::clamp(static_cast<int>(std::lround(rip.at * static_cast<float>((down ? cols : rows) - 1))), 1, (down ? cols : rows) - 2);
            const float along = static_cast<float>(down ? j : i) / static_cast<float>((down ? rows : cols) - 1);
            if ((down ? i : j) == line && along > rip.from + 1e-4f && along < rip.to - 1e-4f + (rip.to > 0.999f ? 1.0f : 0.0f)) {
                // Widest at the free edge, ragged on the way.
                const float in = rip.from > 0.001f ? (along - rip.from) / std::max(rip.to - rip.from, 1e-3f) : (rip.to - along) / std::max(rip.to, 1e-3f);
                open = 0.004f + 0.014f * in * (0.6f + 0.8f * pieceUnit(seed, static_cast<uint32_t>(i * 131 + j)));
                return true;
            }
        }
        return false;
    };
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(cols - 1), v = static_cast<float>(j) / static_cast<float>(rows - 1);
            float across = 0.0f, along = 0.0f;
            const bool bDown = ripAt(i, j, true, across), bSide = ripAt(i, j, false, along);
            for (int side = 0; side < 4; ++side) {
                const bool bRight = (side & 1) != 0, bLow = (side & 2) != 0;
                if ((bRight && !bDown) || (bLow && !bSide)) {
                    spot(i, j, side) = spot(i, j, (bRight && !bDown ? 0 : side & 1) + (bLow && !bSide ? 0 : side & 2));
                    continue;
                }
                const float du = bDown ? (bRight ? 0.5f : -0.5f) * across / frame.width : 0.0f;
                const float dv = bSide ? (bLow ? 0.5f : -0.5f) * along / frame.height : 0.0f;
                spot(i, j, side) = out.point(std::clamp(u + du, 0.0f, 1.0f), std::clamp(v + dv, 0.0f, 1.0f), 0.0f, 1.0f);
            }
        }
    }
    for (int j = 0; j + 1 < rows; ++j) {
        for (int i = 0; i + 1 < cols; ++i) {
            // The face right of and below (i, j): each corner's side that looks into it.
            out.quad(spot(i, j, 3), spot(i + 1, j, 2), spot(i, j + 1, 1), spot(i + 1, j + 1, 0));
        }
    }
    if (detail > 1) {
        return;
    }
    // The hem: the edge folded over and sewn down, a little thicker than the cloth on both faces.
    const float hemU = std::min(kPieceHem / frame.width, 0.12f), hemV = std::min(kPieceHem / frame.height, 0.12f);
    const float in[7] = {1.0f, 0.93f, 0.12f, 0.0f, 0.12f, 0.93f, 1.0f};
    const float off[7] = {0.0f, -0.8f, -1.0f, 0.0f, 1.0f, 0.8f, 0.0f};
    for (int side = 0; side < 4; ++side) {
        const bool bFlat = side < 2;  // the top and bottom edges
        const int many = (bFlat ? cols : rows) - 1;
        std::vector<int> before(7, -1);
        for (int k = 0; k <= many; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(many);
            // It pulls in a little at every stitch, unevenly.
            const float pinch = 0.85f + 0.3f * pieceUnit(seed + static_cast<uint32_t>(side), static_cast<uint32_t>(k));
            std::vector<int> now(7);
            for (size_t n = 0; n < 7; ++n) {
                const float deep = in[n] * pinch;
                const float u = bFlat ? t : (side == 2 ? deep * hemU : 1.0f - deep * hemU);
                const float v = bFlat ? (side == 0 ? deep * hemV : 1.0f - deep * hemV) : t;
                now[n] = out.point(u, v, off[n] * -kPieceProud, off[n] == 0.0f && in[n] > 0.5f ? 0.62f : 0.94f);
            }
            if (k > 0) {
                for (size_t n = 0; n + 1 < 7; ++n) {
                    out.quad(before[n], before[n + 1], now[n], now[n + 1]);
                }
            }
            before = now;
        }
    }
    // Eyelets where it is tied: a ring sewn round a hole.
    if (detail > 0) {
        return;
    }
    for (const Hold& hold : hang.holds) {
        if (hold.every <= 0.0f) {
            continue;
        }
        const bool bUpright = hold.side == Side::Left || hold.side == Side::Right;
        const float real = bUpright ? frame.height / hang.height : frame.width / hang.width;
        const float span = (hold.to - hold.from) * (bUpright ? frame.height : frame.width);
        const int gaps = std::max(1, static_cast<int>(std::lround(span / (hold.every * real))));
        for (int k = 0; k <= gaps; ++k) {
            const float t = hold.from + (hold.to - hold.from) * static_cast<float>(k) / static_cast<float>(gaps);
            const float inU = 0.03f / frame.width, inV = 0.03f / frame.height;
            const float u = std::clamp(hold.side == Side::Left ? 0.0f : hold.side == Side::Right ? 1.0f : t, inU, 1.0f - inU);
            const float v = std::clamp(hold.side == Side::Top ? 0.0f : hold.side == Side::Bottom ? 1.0f : hold.side == Side::Line ? hold.at : t, inV, 1.0f - inV);
            const float ring[6] = {0.0f, 0.0065f, 0.007f, 0.0105f, 0.0145f, 0.016f}, up[6] = {0.0026f, 0.0026f, 0.0045f, 0.0062f, 0.0045f, 0.002f};
            const float tone[6] = {0.03f, 0.03f, 0.12f, 0.42f, 0.36f, 0.2f};
            for (const float face : {1.0f, -1.0f}) {
                std::vector<int> last;
                for (int a = 0; a <= 14; ++a) {
                    const float c = std::cos(static_cast<float>(a) * kPiecePi / 7.0f), s = std::sin(static_cast<float>(a) * kPiecePi / 7.0f);
                    std::vector<int> now(6);
                    for (size_t n = 0; n < 6; ++n) {
                        now[n] = out.point(u + c * ring[n] / frame.width, v + s * ring[n] / frame.height, face * up[n], tone[n]);
                    }
                    for (size_t n = 0; a > 0 && n + 1 < 6; ++n) {
                        out.quad(last[n], last[n + 1], now[n], now[n + 1]);
                    }
                    last = now;
                }
            }
        }
    }
}

// How long a triangle's edge on a moving cloth may be, metres: short enough to bend with it, or a patch lying on it would cut through it.
float pieceEdge(const PieceFrame& frame, int detail) {
    return std::clamp(std::min(frame.width, frame.height) / 14.0f, 0.02f, 0.05f) * static_cast<float>(1 << std::min(detail, 3));
}
// Halves every longer edge of the loose parts that have a limit (`longest`, 0: leave alone). Both sides of a seam split alike, so none opens.
void pieceRefine(ModelPart& part, std::vector<int>& loose, const std::vector<float>& longest) {
    for (int pass = 0; pass < 5; ++pass) {
        std::map<std::pair<int, int>, int> middles;
        std::vector<int> corners;
        corners.reserve(part.corners.size());
        for (size_t k = 0; k + 2 < part.corners.size(); k += 3) {
            const int c[3] = {part.corners[k], part.corners[k + 1], part.corners[k + 2]};
            const float limit = longest[static_cast<size_t>(loose[static_cast<size_t>(c[0])])];
            int mid[3] = {-1, -1, -1};  // of the edge from corner n to the next
            int many = 0;
            for (int n = 0; n < 3 && limit > 0.0f; ++n) {
                const int a = c[n], b = c[(n + 1) % 3];
                if (distance(part.points[static_cast<size_t>(a)].at, part.points[static_cast<size_t>(b)].at) <= limit) {
                    continue;
                }
                const auto [it, bNew] = middles.try_emplace({std::min(a, b), std::max(a, b)}, static_cast<int>(part.points.size()));
                if (bNew) {
                    const ModelPoint one = part.points[static_cast<size_t>(a)], two = part.points[static_cast<size_t>(b)];
                    ModelPoint p;
                    p.at = (one.at + two.at) * 0.5f;
                    p.normal = unit(one.normal + two.normal);
                    p.u = (one.u + two.u) * 0.5f;
                    p.v = (one.v + two.v) * 0.5f;
                    for (int m = 0; m < 4; ++m) {
                        p.colour[m] = (one.colour[m] + two.colour[m]) * 0.5f;
                    }
                    part.points.push_back(p);
                    loose.push_back(loose[static_cast<size_t>(a)]);
                }
                mid[n] = it->second;
                ++many;
            }
            if (many == 0) {
                corners.insert(corners.end(), {c[0], c[1], c[2]});
            } else if (many == 3) {
                corners.insert(corners.end(), {c[0], mid[0], mid[2], mid[0], c[1], mid[1], mid[2], mid[1], c[2], mid[0], mid[1], mid[2]});
            } else {
                // Turned so that the first edge is split, and with two, the third is not.
                int turn = 0;
                while (mid[turn] < 0 || (many == 2 && mid[(turn + 2) % 3] >= 0)) {
                    ++turn;
                }
                const int a = c[turn], b = c[(turn + 1) % 3], d = c[(turn + 2) % 3], ab = mid[turn], bd = mid[(turn + 1) % 3];
                if (many == 1) {
                    corners.insert(corners.end(), {a, ab, d, ab, b, d});
                } else {
                    corners.insert(corners.end(), {ab, b, bd, a, ab, bd, a, bd, d});
                }
            }
        }
        part.corners = std::move(corners);
        if (middles.empty()) {
            return;
        }
    }
}

// Cuts loose parts along the lines of the points that are simulated: between two lines everything on a cloth bends alike, so what lies
// on it, however it was modelled, neither floats off nor cuts through. `on`: the frame of each loose part, -1 leaves it alone.
void pieceCut(ModelPart& part, std::vector<int>& loose, const std::vector<int>& on, const std::vector<PieceFrame>& frames) {
    constexpr float kNear = 0.02f;  // of a line's distance to the next: closer than this is on it
    for (const bool bDown : {false, true}) {
        std::vector<float> across(part.points.size(), 0.0f);
        for (size_t n = 0; n < part.points.size(); ++n) {
            const int f = on[static_cast<size_t>(loose[n])];
            if (f >= 0) {
                float u = 0.0f, v = 0.0f, ahead = 0.0f;
                frames[static_cast<size_t>(f)].find(part.points[n].at, u, v, ahead);
                across[n] = bDown ? v * static_cast<float>(kPieceRows) : u * static_cast<float>(kPieceCols);
            }
        }
        std::map<std::tuple<int, int, int>, int> cuts;
        const auto cut = [&](int a, int b, int line) {
            const auto [it, bNew] = cuts.try_emplace({std::min(a, b), std::max(a, b), line}, static_cast<int>(part.points.size()));
            if (bNew) {
                const bool bLow = across[static_cast<size_t>(a)] < across[static_cast<size_t>(b)];
                const size_t from = static_cast<size_t>(bLow ? a : b), to = static_cast<size_t>(bLow ? b : a);
                const float t = (static_cast<float>(line) - across[from]) / (across[to] - across[from]);
                const ModelPoint one = part.points[from], two = part.points[to];
                const auto mix = [t](float x, float y) { return x + (y - x) * t; };
                ModelPoint p;
                p.at = one.at + (two.at - one.at) * t;
                p.normal = unit(one.normal + (two.normal - one.normal) * t);
                p.u = mix(one.u, two.u);
                p.v = mix(one.v, two.v);
                for (int m = 0; m < 4; ++m) {
                    p.colour[m] = mix(one.colour[m], two.colour[m]);
                }
                part.points.push_back(p);
                loose.push_back(loose[from]);
                across.push_back(static_cast<float>(line));
            }
            return it->second;
        };
        std::vector<int> done, todo;
        for (size_t k = 0; k + 2 < part.corners.size(); k += 3) {
            todo.assign(part.corners.begin() + static_cast<std::ptrdiff_t>(k), part.corners.begin() + static_cast<std::ptrdiff_t>(k + 3));
            const bool bLeave = on[static_cast<size_t>(loose[static_cast<size_t>(todo[0])])] < 0;
            while (!todo.empty()) {
                int c[3];
                for (int n = 2; n >= 0; --n) {
                    c[n] = todo.back();
                    todo.pop_back();
                }
                const float g[3] = {across[static_cast<size_t>(c[0])], across[static_cast<size_t>(c[1])], across[static_cast<size_t>(c[2])]};
                const float least = std::min({g[0], g[1], g[2]}), most = std::max({g[0], g[1], g[2]});
                const int line = static_cast<int>(std::floor(least + kNear)) + 1;
                if (bLeave || static_cast<float>(line) >= most - kNear) {
                    done.insert(done.end(), {c[0], c[1], c[2]});
                    continue;
                }
                int side[3];
                for (int n = 0; n < 3; ++n) {
                    const float off = g[n] - static_cast<float>(line);
                    side[n] = off > kNear ? 1 : off < -kNear ? -1 : 0;
                }
                int first = 0;  // the corner on the line, or else the one alone on its side of it
                while (first < 2 && side[first] != 0) {
                    ++first;
                }
                if (side[first] == 0) {
                    const int a = c[first], b = c[(first + 1) % 3], d = c[(first + 2) % 3], m = cut(b, d, line);
                    todo.insert(todo.end(), {a, b, m, a, m, d});
                    continue;
                }
                first = side[0] == side[1] ? 2 : side[0] == side[2] ? 1 : 0;
                const int a = c[first], b = c[(first + 1) % 3], d = c[(first + 2) % 3], ab = cut(a, b, line), ad = cut(a, d, line);
                todo.insert(todo.end(), {a, ab, ad, ab, b, d, ab, d, ad});
            }
        }
        part.corners = std::move(done);
    }
}

// An awning modelled as a roof and a strip, each nailed to its own side of the bar, is one cloth once it moves: the roof is drawn out
// over the bar to where the strip begins, or the gap would open.
void pieceJoin(ModelPart& part, const std::vector<int>& loose, int count, const PieceFrame& frame) {
    std::vector<float> least(static_cast<size_t>(count), 1e9f), most(static_cast<size_t>(count), -1e9f), edge(static_cast<size_t>(count), 0.0f);
    const auto outward = [&frame](const ModelPoint& p) { return -dot(p.at - frame.top, frame.back()); };
    for (size_t n = 0; n < loose.size(); ++n) {
        const size_t k = static_cast<size_t>(loose[n]);
        const float out = outward(part.points[n]);
        least[k] = std::min(least[k], out);
        if (out > most[k]) {
            most[k] = out;
            edge[k] = part.points[n].at.z;
        }
    }
    const float reach = frame.reach(), low = frame.top.z - frame.drop;
    for (size_t n = 0; n < loose.size(); ++n) {
        const size_t k = static_cast<size_t>(loose[n]);
        if (most[k] - least[k] < 0.5f * reach || most[k] < 0.85f * reach || std::fabs(edge[k] - low) > 0.15f) {
            continue;  // not the roof, or one that already hangs over the front
        }
        const float t = std::clamp((outward(part.points[n]) / most[k] - 0.6f) / 0.4f, 0.0f, 1.0f);
        const float move = t * t;
        part.points[n].at = part.points[n].at - frame.back() * (move * (reach - most[k])) + Vec{0.0f, 0.0f, move * (low - edge[k])};
    }
}

std::vector<std::string> pieceNames(const nlohmann::json& at, const char* name) {
    std::vector<std::string> out;
    const auto it = at.find(name);
    if (it != at.end() && it->is_array()) {
        for (const nlohmann::json& one : *it) {
            if (one.is_string()) {
                out.push_back(one.get<std::string>());
            }
        }
    }
    return out;
}
bool pieceYes(const nlohmann::json& at, const char* name, bool otherwise) {
    const auto it = at.find(name);
    return it != at.end() && it->is_boolean() ? it->get<bool>() : otherwise;
}

}  // namespace

bool readPieceRules(const std::string& json, std::vector<PieceRule>& out, std::string& error) {
    out.clear();
    const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
    const auto pieces = root.is_object() ? root.find("pieces") : root.end();
    if (!root.is_object() || pieces == root.end() || !pieces->is_array()) {
        error = "no list of pieces";
        return false;
    }
    for (const nlohmann::json& one : *pieces) {
        PieceRule rule;
        const auto hang = one.find("hang");
        rule.hang = hang != one.end() && hang->is_string() ? hang->get<std::string>() : std::string();
        rule.slots = pieceNames(one, "slots");
        rule.along = pieceNames(one, "along");
        rule.trim = pieceNames(one, "trim");
        rule.fresh = pieceYes(one, "fresh", false);
        rule.split = pieceYes(one, "split", true);
        rule.backwards = pieceYes(one, "backwards", false);
        rule.any = pieceYes(one, "any", false);
        const auto least = one.find("smallest");
        rule.smallest = least != one.end() && least->is_number() ? least->get<float>() : rule.smallest;
        const std::vector<std::string> meshes = pieceNames(one, "meshes");
        if (meshes.empty() || rule.slots.empty() || rule.hang.empty()) {
            error = "a piece needs meshes, slots and a hang" + (meshes.empty() ? std::string() : " (" + meshes[0] + ")");
            return false;
        }
        for (const std::string& mesh : meshes) {
            rule.mesh = mesh;
            out.push_back(rule);
        }
    }
    return true;
}

const PieceRule* pieceRuleFor(const std::vector<PieceRule>& rules, const std::string& mesh, size_t& from) {
    const auto fits = [&mesh](const PieceRule& rule) {
        return rule.mesh.find('*') == std::string::npos ? rule.mesh == mesh : pieceFits(rule.mesh.c_str(), mesh.c_str());
    };
    for (; from < rules.size(); ++from) {
        const PieceRule& rule = rules[from];
        if (!fits(rule)) {
            continue;
        }
        // The general rules at the end are for what nothing above names; the first that fits is enough.
        if (rule.any && std::any_of(rules.begin(), rules.begin() + static_cast<std::ptrdiff_t>(from), fits)) {
            continue;
        }
        return &rules[from++];
    }
    return nullptr;
}

std::vector<PieceFound> dressModel(const PieceRule& rule, const Rules& rules, std::vector<ModelPart>& parts, int detail) {
    std::vector<PieceFound> found;
    const int index = rules.hang(rule.hang);
    if (index < 0) {
        return found;
    }
    const Hang& hang = rules.hangs[static_cast<size_t>(index)];
    std::vector<PieceFrame> frames;
    std::vector<std::vector<Vec>> olds;  // the sheets that fresh ones replace: across and down in metres, and how far out of the flat
    for (ModelPart& part : parts) {
        if (!pieceHas(rule.slots, part.slot) || part.points.empty()) {
            continue;
        }
        int count = 0;
        std::vector<int> loose = pieceParts(part, count);
        if (!rule.fresh && !rule.split && hang.lie == Lie::Out && hang.valance > 0.0f && count > 1) {
            std::vector<Vec> all;
            for (const ModelPoint& p : part.points) {
                all.push_back(p.at);
            }
            pieceJoin(part, loose, count, pieceFit(rule, hang, index, all));
        }
        if (!rule.split) {
            std::fill(loose.begin(), loose.end(), 0);
            count = 1;
        }
        if (!rule.fresh) {
            std::vector<std::vector<Vec>> spots(static_cast<size_t>(count));
            for (size_t n = 0; n < loose.size(); ++n) {
                spots[static_cast<size_t>(loose[n])].push_back(part.points[n].at);
            }
            std::vector<float> longest;
            for (const std::vector<Vec>& all : spots) {
                longest.push_back(pieceEdge(pieceFit(rule, hang, index, all), detail));
            }
            pieceRefine(part, loose, longest);
        }
        const std::vector<int> corners = part.corners;
        // Which way round this model winds its triangles: engines differ.
        float round = 0.0f;
        for (size_t k = 0; k + 2 < corners.size(); k += 3) {
            const ModelPoint& a = part.points[static_cast<size_t>(corners[k])];
            const Vec n = cross(part.points[static_cast<size_t>(corners[k + 1])].at - a.at, part.points[static_cast<size_t>(corners[k + 2])].at - a.at);
            round += dot(n, a.normal);
        }
        const bool bRight = round >= 0.0f;
        std::vector<int> kept;
        ModelPart fresh;
        fresh.slot = part.slot;
        std::vector<char> gone(static_cast<size_t>(count), 0);
        // The largest first: the back face of a thick cloth, a patch and a loose fringe belong to the piece they lie on.
        std::vector<std::vector<Vec>> places(static_cast<size_t>(count));
        std::vector<std::vector<const ModelPoint*>> members(static_cast<size_t>(count));
        for (size_t n = 0; n < loose.size(); ++n) {
            places[static_cast<size_t>(loose[n])].push_back(part.points[n].at);
            members[static_cast<size_t>(loose[n])].push_back(&part.points[n]);
        }
        std::vector<PieceFrame> fits;
        std::vector<int> order;
        for (int k = 0; k < count; ++k) {
            fits.push_back(pieceFit(rule, hang, index, places[static_cast<size_t>(k)]));
            order.push_back(k);
        }
        std::stable_sort(order.begin(), order.end(), [&fits](int a, int b) {
            const PieceFrame& one = fits[static_cast<size_t>(a)];
            const PieceFrame& two = fits[static_cast<size_t>(b)];
            return one.width * one.height > two.width * two.height;
        });
        const size_t earlier = frames.size();
        const auto replaced = [&](size_t f, int k) {
            olds.resize(std::max(olds.size(), f + 1));
            for (const Vec& p : places[static_cast<size_t>(k)]) {
                float u = 0.0f, v = 0.0f, ahead = 0.0f;
                frames[f].find(p, u, v, ahead);
                olds[f].push_back({u * frames[f].width, v * frames[f].height, ahead});
            }
        };
        for (const int k : order) {
            const std::vector<const ModelPoint*>& all = members[static_cast<size_t>(k)];
            PieceFrame frame = fits[static_cast<size_t>(k)];
            int onto = -1;
            for (size_t f = earlier; f < frames.size() && onto < 0; ++f) {
                size_t near = 0;
                for (const Vec& p : places[static_cast<size_t>(k)]) {
                    float u = 0.0f, v = 0.0f, ahead = 0.0f;
                    frames[f].find(p, u, v, ahead);
                    near += distance(p, frames[f].flat(u, v)) < 0.07f + 0.1f * frames[f].width ? 1U : 0U;
                }
                onto = near * 10 > places[static_cast<size_t>(k)].size() * 9 ? static_cast<int>(f) : -1;
            }
            if (onto >= 0) {
                if (rule.fresh) {
                    gone[static_cast<size_t>(k)] = 1;
                    replaced(static_cast<size_t>(onto), k);
                    continue;
                }
                for (size_t n = 0; n < loose.size(); ++n) {
                    if (loose[n] == k) {
                        float u = 0.0f, v = 0.0f, ahead = 0.0f;
                        frames[static_cast<size_t>(onto)].find(part.points[n].at, u, v, ahead);
                        pieceMark(part.points[n], frames[static_cast<size_t>(onto)], u, v, ahead, true);
                    }
                }
                continue;
            }
            if (std::max(frame.width, frame.height) < rule.smallest) {
                continue;
            }
            // Steps that half precision keeps, and no two of a model alike: how the shader and the live slots tell them apart.
            frame.width = std::max(1.0f, std::round(frame.width * 128.0f)) / 128.0f;
            frame.height = std::max(1.0f, std::round(frame.height * 128.0f)) / 128.0f;
            while (std::any_of(frames.begin(), frames.end(), [&frame](const PieceFrame& other) { return other.width == frame.width && other.height == frame.height; })) {
                frame.width += 1.0f / 128.0f;
            }
            frames.push_back(frame);
            found.push_back({index, frame.width, frame.height, frame.yaw, frame.top, rule.fresh});
            if (rule.fresh) {
                gone[static_cast<size_t>(k)] = 1;
                replaced(frames.size() - 1, k);
                pieceBuild(fresh, frame, hang, pieceSkin(frame, all), bRight, detail);
            } else {
                for (size_t n = 0; n < loose.size(); ++n) {
                    if (loose[n] == k) {
                        float u = 0.0f, v = 0.0f, ahead = 0.0f;
                        frame.find(part.points[n].at, u, v, ahead);
                        if (hang.lie == Lie::Out && hang.valance > 0.0f) {
                            // An awning lies over its bar, not round the middle of it: whichever way the cloth beside it dips, the bar stays under.
                            const float near = std::max(0.0f, 1.0f - std::fabs(v - 1.0f + hang.valance) * frame.height / 0.24f);
                            const float lift = near * near * (3.0f - 2.0f * near);
                            part.points[n].at = part.points[n].at + Vec{0.0f, 0.0f, kPieceBar * lift} - frame.back() * (0.6f * kPieceBar * lift);
                        }
                        pieceMark(part.points[n], frame, u, v, ahead, true);
                    }
                }
            }
        }
        if (!fresh.points.empty()) {
            for (size_t k = 0; k + 2 < corners.size(); k += 3) {
                if (!gone[static_cast<size_t>(loose[static_cast<size_t>(corners[k])])]) {
                    kept.insert(kept.end(), corners.begin() + static_cast<std::ptrdiff_t>(k), corners.begin() + static_cast<std::ptrdiff_t>(k + 3));
                }
            }
            const int base = static_cast<int>(part.points.size());
            part.corners = kept;
            part.points.insert(part.points.end(), fresh.points.begin(), fresh.points.end());
            for (const int corner : fresh.corners) {
                part.corners.push_back(base + corner);
            }
            // The points nothing uses any more.
            std::vector<int> now(part.points.size(), -1);
            std::vector<ModelPoint> used;
            for (int& corner : part.corners) {
                int& to = now[static_cast<size_t>(corner)];
                if (to < 0) {
                    to = static_cast<int>(used.size());
                    used.push_back(part.points[static_cast<size_t>(corner)]);
                }
                corner = to;
            }
            part.points = std::move(used);
        }
    }
    // What is sewn on goes with the piece it lies on.
    for (ModelPart& part : parts) {
        const bool bTrim = pieceHas(rule.trim, part.slot);
        if ((!bTrim && !pieceHas(rule.along, part.slot)) || part.points.empty() || frames.empty()) {
            continue;
        }
        int count = 0;
        std::vector<int> loose = pieceParts(part, count);
        std::vector<Vec> middle(static_cast<size_t>(count));
        std::vector<int> many(static_cast<size_t>(count), 0);
        for (size_t n = 0; n < loose.size(); ++n) {
            Vec& m = middle[static_cast<size_t>(loose[n])];
            m = m + part.points[n].at;
            ++many[static_cast<size_t>(loose[n])];
        }
        std::vector<int> on(static_cast<size_t>(count), -1);
        for (size_t k = 0; k < on.size(); ++k) {
            const Vec at = middle[k] * (1.0f / static_cast<float>(many[k]));
            float best = 0.3f;
            for (size_t f = 0; f < frames.size(); ++f) {
                float u = 0.0f, v = 0.0f, ahead = 0.0f;
                frames[f].find(at, u, v, ahead);
                const float far = distance(at, frames[f].flat(u, v));
                if (far < best) {
                    best = far;
                    on[k] = static_cast<int>(f);
                }
            }
        }
        if (bTrim) {
            // A border lies against its cloth all over and runs along most of it; a pole or a rod does not.
            std::vector<float> high(on.size(), 1.0f), low(on.size(), 0.0f);
            for (size_t n = 0; n < loose.size(); ++n) {
                const size_t k = static_cast<size_t>(loose[n]);
                if (on[k] >= 0) {
                    const PieceFrame& frame = frames[static_cast<size_t>(on[k])];
                    float u = 0.0f, v = 0.0f, ahead = 0.0f;
                    frame.find(part.points[n].at, u, v, ahead);
                    high[k] = std::min(high[k], v);
                    low[k] = std::max(low[k], v);
                    if (distance(part.points[n].at, frame.flat(u, v)) > 0.08f) {
                        on[k] = -1;
                    }
                }
            }
            for (size_t k = 0; k < on.size(); ++k) {
                on[k] = low[k] - high[k] > 0.5f ? on[k] : -1;
            }
        }
        if (rule.fresh) {
            pieceCut(part, loose, on, frames);
        } else {
            std::vector<float> longest(on.size(), 0.0f);
            for (size_t k = 0; k < on.size(); ++k) {
                longest[k] = on[k] >= 0 ? pieceEdge(frames[static_cast<size_t>(on[k])], detail) : 0.0f;
            }
            pieceRefine(part, loose, longest);
        }
        // How far each point lies in front of the cloth. A sheet that is replaced had its own folds, and what was sewn on followed them:
        // it is measured from the old sheet there, not from the flat.
        std::vector<Vec> lies(loose.size());
        std::vector<int> ahead(on.size(), 0), behind(on.size(), 0);
        for (size_t n = 0; n < loose.size(); ++n) {
            const int f = on[static_cast<size_t>(loose[n])];
            if (f < 0) {
                continue;
            }
            const PieceFrame& frame = frames[static_cast<size_t>(f)];
            Vec& lie = lies[n];
            frame.find(part.points[n].at, lie.x, lie.y, lie.z);
            if (static_cast<size_t>(f) < olds.size()) {
                float sum = 0.0f, weight = 0.0f, nearest = 1e9f, there = 0.0f;
                for (const Vec& old : olds[static_cast<size_t>(f)]) {
                    const float du = old.x - lie.x * frame.width, dv = old.y - lie.y * frame.height, far = du * du + dv * dv;
                    if (far < 0.06f * 0.06f) {
                        const float w = 1.0f / (far + 1e-4f);
                        sum += old.z * w;
                        weight += w;
                    }
                    if (far < nearest) {
                        nearest = far;
                        there = old.z;
                    }
                }
                lie.z -= weight > 0.0f ? sum / weight : there;
            }
            ++(lie.z >= 0.0f ? ahead : behind)[static_cast<size_t>(loose[n])];
        }
        for (size_t n = 0; n < loose.size(); ++n) {
            const size_t k = static_cast<size_t>(loose[n]);
            if (on[k] < 0) {
                continue;
            }
            // A patch on one face stays clear of the cloth; a rope through it goes on passing through.
            const float least = detail < 2 ? kPieceProud + 0.0015f : 0.01f;
            float out = lies[n].z;
            // Which face is said by the whole part; one that has both (two borders sewn back to back) by each point's own.
            const PieceFrame& frame = frames[static_cast<size_t>(on[k])];
            const int most = ahead[k] > 4 * behind[k] ? 1 : behind[k] > 4 * ahead[k] ? -1 : 0;
            const float face = most != 0 ? static_cast<float>(most) : dot(part.points[n].normal, frame.front(lies[n].y));
            if (rule.fresh && face > 0.5f) {
                out = std::max(out, least);
            } else if (rule.fresh && face < -0.5f) {
                out = std::min(out, -least);
            }
            if (rule.fresh) {
                // From where it lay on the old folds to the same place on the flat sheet, which is what moves from now on.
                const Vec front = frame.front(lies[n].y);
                part.points[n].at = part.points[n].at + front * (out - dot(part.points[n].at - frame.flat(lies[n].x, lies[n].y), front));
            }
            pieceMark(part.points[n], frame, lies[n].x, lies[n].y, out, !rule.fresh);
        }
    }
    return found;
}

void samePieces(const std::vector<PieceFound>& finest, const std::vector<PieceFound>& here, std::vector<ModelPart>& parts) {
    std::vector<const PieceFound*> own(here.size(), nullptr);
    for (size_t n = 0; n < here.size(); ++n) {
        float best = 0.5f;  // metres its top may have moved
        for (const PieceFound& fine : finest) {
            const float far = distance(fine.top, here[n].top) + std::fabs(fine.width - here[n].width) + std::fabs(fine.height - here[n].height);
            if (fine.hang == here[n].hang && far < best) {
                best = far;
                own[n] = &fine;
            }
        }
    }
    for (ModelPart& part : parts) {
        for (ModelPoint& point : part.points) {
            if (point.cloth[2] < kPieceMark - 0.5f) {
                continue;
            }
            for (size_t n = 0; n < here.size(); ++n) {
                if (own[n] && point.cloth[4] == here[n].width && point.cloth[5] == here[n].height) {
                    const int code = own[n]->hang * kPieceTurns + pieceTurnOf(own[n]->yaw);
                    point.cloth[2] = kPieceMark + static_cast<float>(code);
                    point.cloth[4] = own[n]->width;
                    point.cloth[5] = own[n]->height;
                    break;
                }
            }
        }
    }
}

Piece pieceOf(const ModelPoint& point, const Standing& model, float& ahead, bool& folded) {
    Piece out;
    const int code = static_cast<int>(std::lround(point.cloth[2] - kPieceMark));
    const float turn = 2.0f * kPiecePi * static_cast<float>(code % kPieceTurns) / static_cast<float>(kPieceTurns);
    out.hang = code / kPieceTurns;
    out.width = point.cloth[4];
    out.height = point.cloth[5];
    out.scale = model.scale;
    out.pivot = model.at;
    out.origin = model.at;
    out.yaw = model.yaw + turn;
    out.open = model.open;
    out.seed = pieceSeed(out.width, out.height);
    folded = point.cloth[3] > 1.5f;
    ahead = folded ? 0.0f : 0.1f * point.cloth[3];
    return out;
}

Vec drape(const Rules& rules, const Motion& motion, const WeatherNow& weather, const Live::Slot* near, const Standing& model, const ModelPoint& point, Vec& normal) {
    const float mc = std::cos(model.yaw), ms = std::sin(model.yaw);
    const auto stand = [mc, ms](const Vec& p) { return Vec{p.x * mc - p.y * ms, p.x * ms + p.y * mc, p.z}; };
    normal = stand(point.normal);
    const Vec at = model.at + stand(point.at) * model.scale;
    if (point.cloth[2] < kPieceMark - 0.5f) {
        return at;
    }
    float ahead = 0.0f;
    bool bFolded = false;
    const Piece piece = pieceOf(point, model, ahead, bFolded);
    const Hang& hang = rules.hangs[static_cast<size_t>(piece.hang)];
    Hang own = hang;
    own.drop *= piece.height / hang.height;
    own.width = piece.width;
    own.height = piece.height;
    const float real = piece.scale;
    const auto off = [&](float u, float v) {
        Vec out = pose(rules, motion, piece, weather, u, v);
        if (near) {
            const float x = u * static_cast<float>(motion.shape.cols - 1), y = v * static_cast<float>(motion.shape.rows - 1);
            const int i = std::min(static_cast<int>(x), motion.shape.cols - 2), j = std::min(static_cast<int>(y), motion.shape.rows - 2);
            const float fx = x - static_cast<float>(i), fy = y - static_cast<float>(j);
            const size_t n = static_cast<size_t>(j * motion.shape.cols + i), down = static_cast<size_t>(motion.shape.cols);
            const Vec live = mix(mix(near->off[n], near->off[n + 1], fx), mix(near->off[n + down], near->off[n + down + 1], fx), fy);
            out = mix(out, live, near->share);
        }
        return out;
    };
    const auto still = [&](float u, float v) { return bFolded ? restOf(rules, motion, piece, u, v) : Vec{}; };
    const float u = point.cloth[0], v = point.cloth[1];
    const float du = 1.0f / static_cast<float>(motion.shape.cols - 1), dv = 1.0f / static_cast<float>(motion.shape.rows - 1);
    const float u0 = std::max(u - du, 0.0f), u1 = std::min(u + du, 1.0f), v0 = std::max(v - dv, 0.0f), v1 = std::min(v + dv, 1.0f);
    const auto facing = [&](bool moving) {
        const auto place = [&](float a, float b) { return flatOf(own, a, b) + (moving ? off(a, b) : still(a, b)); };
        return unit(cross(place(u1, v) - place(u0, v), place(u, v0) - place(u, v1)));
    };
    // The cloth's own frame, y to its back: across x up looks out of the front.
    const Vec now = facing(true), was = facing(false);
    const Vec move = off(u, v) - still(u, v) + (now - was) * ahead;
    const float c = std::cos(piece.yaw), s = std::sin(piece.yaw);
    const auto world = [c, s](const Vec& p) { return Vec{p.x * c - p.y * s, p.x * s + p.y * c, p.z}; };
    normal = unit(normal + world(now - was) * (dot(normal, world(was)) < 0.0f ? -1.0f : 1.0f));
    return at + world(move) * real;
}

std::vector<float> creaseTile(int size, uint32_t seed) {
    // Crumpled cloth: many soft folds, each a ridge that runs a little way and dies, over a gentle unevenness. Everything wraps round.
    std::vector<float> out(static_cast<size_t>(size) * static_cast<size_t>(size), 0.0f);
    const float n = static_cast<float>(size);
    for (uint32_t k = 0; k < 170; ++k) {
        const float cx = pieceUnit(seed, k * 7U) * n, cy = pieceUnit(seed, k * 7U + 1U) * n;
        const float turn = pieceUnit(seed, k * 7U + 2U) * kPiecePi;
        const float big = pieceUnit(seed, k * 7U + 3U);
        const float along = n * (0.05f + 0.22f * big * big), wide = n * (0.004f + 0.022f * pieceUnit(seed, k * 7U + 4U) * (0.4f + big));
        const float high = (0.25f + 0.75f * big) * (pieceUnit(seed, k * 7U + 5U) > 0.35f ? 1.0f : -0.8f);
        const float curl = (pieceUnit(seed, k * 7U + 6U) - 0.5f) * 1.6f / along;
        const float c = std::cos(turn), s = std::sin(turn);
        const int reach = std::min(static_cast<int>(along * 1.8f), size / 2);
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                const float x = static_cast<float>(dx) * c + static_cast<float>(dy) * s;
                const float y = -static_cast<float>(dx) * s + static_cast<float>(dy) * c + curl * x * x;
                const float fade = x * x / (along * along);
                const float side = std::fabs(y) / wide;
                if (fade > 3.0f || side > 6.0f) {
                    continue;
                }
                // A crease: sharp on top, falling away slowly.
                const float ridge = std::exp(-fade) * std::exp(-side) * high;
                const int px = ((static_cast<int>(cx) + dx) % size + size) % size, py = ((static_cast<int>(cy) + dy) % size + size) % size;
                out[static_cast<size_t>(py) * static_cast<size_t>(size) + static_cast<size_t>(px)] += ridge;
            }
        }
    }
    const auto range = std::minmax_element(out.begin(), out.end());
    const float low = *range.first, span = std::max(*range.second - low, 1e-6f);
    for (float& h : out) {
        h = (h - low) / span;
    }
    return out;
}

}  // namespace colony::cloth
