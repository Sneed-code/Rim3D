// Photoreal wall kits: lays a wall cell out piece by piece (WallKit.h, docs/design/wall-kits.md).

#include "ColonySim/WallKit.h"

#include "ColonySim/BuildStages.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace colony {
namespace wallkit {

namespace {

constexpr float kWkPi = 3.14159265358979f;
constexpr float kWkEps = 1.0e-4f;

// Sides: north 0, east 1, south 2, west 3. Axis 0 runs east-west (u = x), axis 1 north-south (u = y).
constexpr int kWkNeg[2] = {3, 2};
constexpr int kWkPos[2] = {1, 0};

uint32_t wkMix(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352dU;
    h ^= h >> 15;
    h *= 0x846ca68bU;
    h ^= h >> 16;
    return h;
}

uint32_t wkHash(int a, int b, int c, int d) {
    uint32_t h = wkMix(static_cast<uint32_t>(a) * 0x9E3779B1U + 0x51ED27U);
    h = wkMix(h ^ (static_cast<uint32_t>(b) * 0x85EBCA6BU));
    h = wkMix(h ^ (static_cast<uint32_t>(c) * 0xC2B2AE35U));
    return wkMix(h ^ (static_cast<uint32_t>(d) * 0x27D4EB2FU));
}

bool wkArm(const CellSides& c, int side) { return c.side[side] != Side::Open; }

bool wkHasAxis(const CellSides& c, int axis) {
    if (wkArm(c, kWkNeg[axis]) || wkArm(c, kWkPos[axis])) {
        return true;
    }
    // A lone wall runs east-west.
    return axis == 0 && !wkArm(c, 0) && !wkArm(c, 1) && !wkArm(c, 2) && !wkArm(c, 3);
}

// How a stretch of wall ends.
enum class WkEnd : uint8_t {
    Continue = 0,  // into the next cell's wall
    Flush = 1,     // at the cell's edge, against a door, rock or a plain wall
    Abut = 2,      // against the other wall of a corner or T (or a window's jamb)
    Corner = 3,    // the outside of a corner (a face turning the corner; logs run on past it)
    Free = 4,      // the end of a wall standing free
};

// One stretch of wall in a cell along an axis, u in the cell's own metres (-0.5 to 0.5).
struct WkSpan {
    float a = 0.0f;
    float b = 0.0f;
    WkEnd endA = WkEnd::Free;
    WkEnd endB = WkEnd::Free;
};

WkEnd wkEndAt(const CellSides& c, int axis, int sideIndex) {
    const Side s = c.side[sideIndex];
    if (s == Side::Kit) {
        return WkEnd::Continue;
    }
    if (s == Side::Other) {
        return WkEnd::Flush;
    }
    return (wkArm(c, kWkNeg[1 - axis]) || wkArm(c, kWkPos[1 - axis])) ? WkEnd::Corner : WkEnd::Free;
}

// The window's axis in a cell: east-west if it has an arm that way (or none at all), else north-south.
int wkWindowAxis(const CellSides& c) { return (wkArm(c, 1) || wkArm(c, 3) || (!wkArm(c, 0) && !wkArm(c, 2))) ? 0 : 1; }

// The cell's stretches along `axis` for a course from z0 to z1.
//   mode 0 (masonry): the post square of a corner, T or crossing belongs to this axis when `ownsPost`; else this axis stops
//     at the other wall's faces.
//   mode 1 (frame, log): the axis runs through the post square; a corner end stops at the post's far face, plus `pastCorner`.
//   mode 2 + face (cladding, sheets): the face at v = face * h is cut by a wall coming off that face.
std::vector<WkSpan> wkSpans(const Spec& spec, const CellSides& c, int axis, int mode, bool ownsPost, int face, float pastCorner, float z0, float z1) {
    std::vector<WkSpan> out;
    if (!c.kit || !wkHasAxis(c, axis)) {
        return out;
    }
    const float h = spec.thickness * 0.5f;
    const int neg = kWkNeg[axis], pos = kWkPos[axis];
    const bool perp = wkArm(c, kWkNeg[1 - axis]) || wkArm(c, kWkPos[1 - axis]);
    WkSpan s;
    s.endA = wkEndAt(c, axis, neg);
    s.endB = wkEndAt(c, axis, pos);
    s.a = s.endA == WkEnd::Corner ? -h - pastCorner : -0.5f;
    s.b = s.endB == WkEnd::Corner ? h + pastCorner : 0.5f;
    bool cut = false;
    if (perp) {
        if (mode == 0) {
            cut = !ownsPost;
        } else if (mode == 2) {
            // A wall off this face's side cuts the face at the post.
            const int faceSide = axis == 0 ? (face > 0 ? 0 : 2) : (face > 0 ? 1 : 3);
            cut = wkArm(c, faceSide);
        }
    }
    if (cut) {
        if (wkArm(c, neg)) {
            out.push_back(WkSpan{-0.5f, -h, s.endA, WkEnd::Abut});
        }
        if (wkArm(c, pos)) {
            out.push_back(WkSpan{h, 0.5f, WkEnd::Abut, s.endB});
        }
    } else {
        out.push_back(s);
    }
    // A window in this wall: the opening comes out of every course it reaches.
    if (c.window.on && wkWindowAxis(c) == axis && z1 > c.window.sill + kWkEps && z0 < c.window.lintel - kWkEps) {
        const float w = c.window.halfWidth;
        std::vector<WkSpan> split;
        for (const WkSpan& sp : out) {
            if (sp.a < -w) {
                split.push_back(WkSpan{sp.a, std::min(sp.b, -w), sp.endA, sp.b > -w ? WkEnd::Abut : sp.endB});
            }
            if (sp.b > w) {
                split.push_back(WkSpan{std::max(sp.a, w), sp.b, sp.a < w ? WkEnd::Abut : sp.endA, sp.endB});
            }
        }
        out = split;
    }
    return out;
}

// Which way a piece along `axis` faces when it shows on face `face` (local -y outward): see WallKit.h.
float wkFaceYaw(int axis, int face) {
    if (axis == 0) {
        return face > 0 ? kWkPi : 0.0f;
    }
    return face > 0 ? kWkPi * 0.5f : -kWkPi * 0.5f;
}

struct WkOut {
    const Spec& spec;
    std::vector<Piece>& pieces;

    int variants(Kind k) const { return spec.variants[static_cast<int>(k)]; }

    // Adds a piece: `axis` the way its length runs, u0..u1 along it, v its middle across, z0..z1, depth through.
    void add(Kind kind, uint32_t hash, int axis, float u0, float u1, float v, float depth, float z0, float z1, float yaw) {
        if (u1 - u0 < 0.01f || z1 - z0 < 0.01f || depth <= 0.0f) {
            return;
        }
        // A kind the kit lacks borrows its nearest.
        Kind use = kind;
        if (variants(use) <= 0) {
            switch (kind) {
                case Kind::Half:
                case Kind::Lintel: use = Kind::Block; break;
                case Kind::HalfLog: use = Kind::Log; break;
                case Kind::Sheet2:
                case Kind::Sheet3: use = variants(Kind::Sheet2) > 0 ? Kind::Sheet2 : Kind::Sheet1; break;
                case Kind::EndBoard: use = Kind::CornerBoard; break;
                default: break;
            }
        }
        const int n = std::max(1, variants(use));
        Piece p;
        p.kind = use;
        p.variant = static_cast<uint8_t>((hash >> 8) % static_cast<uint32_t>(n));
        const float uMid = (u0 + u1) * 0.5f;
        p.box.centre = axis == 0 ? wallfx::V3{uMid, v, (z0 + z1) * 0.5f} : wallfx::V3{v, uMid, (z0 + z1) * 0.5f};
        p.box.half = wallfx::V3{(u1 - u0) * 0.5f, depth * 0.5f, (z1 - z0) * 0.5f};
        p.box.yaw = yaw;
        pieces.push_back(p);
        // Masonry and logs: the mortar or chinking behind this piece's joints goes with it (so a hole through it is open).
        const bool filled = (spec.style == Style::Masonry || spec.style == Style::Log) &&
                            (use == Kind::Block || use == Kind::Half || use == Kind::Lintel || use == Kind::Log || use == Kind::HalfLog);
        if (filled && variants(Kind::Fill) > 0) {
            Piece f;
            f.kind = Kind::Fill;
            f.attach = static_cast<int16_t>(pieces.size() - 1);
            f.box = p.box;
            f.box.half.y = std::max(0.01f, spec.thickness * 0.5f - spec.fillRecess);
            pieces.push_back(f);
        }
    }
};

// The whole stretch a cell's span belongs to, walking the cells beside it while the wall goes on: its ends in absolute
// metres along the axis (the cell's own u plus `base`) and how they end.
struct WkRun {
    float s = 0.0f;
    float e = 0.0f;
    WkEnd endS = WkEnd::Free;
    WkEnd endE = WkEnd::Free;
};

template <typename SpansOf>
WkRun wkWalk(const WkSpan& span, int axis, int cx, int cy, const Query& query, const SpansOf& spansOf) {
    const int base = axis == 0 ? cx : cy;
    WkRun run;
    run.s = static_cast<float>(base) + 0.5f + span.a;
    run.e = static_cast<float>(base) + 0.5f + span.b;
    run.endS = span.endA;
    run.endE = span.endB;
    // Backwards.
    WkEnd end = span.endA;
    for (int step = 1; end == WkEnd::Continue && step < kRunReach; ++step) {
        const int x = axis == 0 ? cx - step : cx;
        const int y = axis == 0 ? cy : cy - step;
        const std::vector<WkSpan> spans = spansOf(query(x, y));
        const WkSpan* found = nullptr;
        for (const WkSpan& s : spans) {
            if (s.b > 0.5f - kWkEps && s.endB == WkEnd::Continue) {
                found = &s;
            }
        }
        if (!found) {
            end = WkEnd::Flush;
            break;
        }
        run.s = static_cast<float>(base - step) + 0.5f + found->a;
        end = found->endA;
    }
    run.endS = end;
    end = span.endB;
    for (int step = 1; end == WkEnd::Continue && step < kRunReach; ++step) {
        const int x = axis == 0 ? cx + step : cx;
        const int y = axis == 0 ? cy : cy + step;
        const std::vector<WkSpan> spans = spansOf(query(x, y));
        const WkSpan* found = nullptr;
        for (const WkSpan& s : spans) {
            if (s.a < -0.5f + kWkEps && s.endA == WkEnd::Continue && !found) {
                found = &s;
            }
        }
        if (!found) {
            end = WkEnd::Flush;
            break;
        }
        run.e = static_cast<float>(base + step) + 0.5f + found->b;
        end = found->endB;
    }
    run.endE = end;
    return run;
}

// Cuts [s, e] at the given lines (absolute metres), dropping cuts that leave a piece shorter than `minLen` (the piece
// before it runs on). The same run always gives the same cuts, whichever cell asks.
std::vector<float> wkCuts(float s, float e, const std::vector<float>& lines, float minLen) {
    std::vector<float> cuts{s};
    for (float g : lines) {
        if (g <= s + kWkEps || g >= e - kWkEps) {
            continue;
        }
        if (g - cuts.back() < minLen || e - g < minLen) {
            continue;
        }
        cuts.push_back(g);
    }
    cuts.push_back(e);
    return cuts;
}

// Lines every `step` metres from `offset` within [s, e], those whose index passes `keep`.
template <typename Keep>
std::vector<float> wkLines(float s, float e, float step, float offset, const Keep& keep) {
    std::vector<float> out;
    const int k0 = static_cast<int>(std::floor((s - offset) / step)) - 1;
    const int k1 = static_cast<int>(std::ceil((e - offset) / step)) + 1;
    for (int k = k0; k <= k1; ++k) {
        if (keep(k)) {
            out.push_back(offset + static_cast<float>(k) * step);
        }
    }
    return out;
}

// The pieces of a run that start inside this cell's span (absolute starts; u0Abs is the span's start, u1Abs its end).
template <typename Each>
void wkOwned(const std::vector<float>& cuts, float u0Abs, float u1Abs, bool spanContinuesAtEnd, const Each& each) {
    for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
        const float a = cuts[i];
        const bool inside = a >= u0Abs - kWkEps && (spanContinuesAtEnd ? a < u1Abs - kWkEps : a < u1Abs - kWkEps);
        if (inside) {
            each(a, cuts[i + 1], i == 0, i + 2 == cuts.size());
        }
    }
}

// ---- Masonry -------------------------------------------------------------------------------------------------------

void wkMasonry(const Spec& spec, const Cell& cell, const CellSides& me, const Query& query, WkOut& out) {
    const int courses = std::max(1, static_cast<int>(std::lround(spec.height / spec.course)));
    const float ch = spec.height / static_cast<float>(courses);
    const float len = spec.blockLength;
    for (int c = 0; c < courses; ++c) {
        const int abs = cell.storey * courses + c;
        const float z0 = ch * static_cast<float>(c);
        const float z1 = z0 + ch;
        for (int axis = 0; axis < 2; ++axis) {
            const bool owns = (axis == 0) == (abs % 2 == 0);
            const auto spansOf = [&](const CellSides& s) { return wkSpans(spec, s, axis, 0, owns, 0, 0.0f, z0, z1); };
            const int base = axis == 0 ? cell.x : cell.y;
            for (const WkSpan& span : spansOf(me)) {
                WkRun run = wkWalk(span, axis, cell.x, cell.y, query, spansOf);
                // A free end is toothed: every other course stops short.
                const bool toothed = (abs % 2) == 1;
                if (run.endS == WkEnd::Free && toothed) {
                    run.s += spec.tooth;
                }
                if (run.endE == WkEnd::Free && toothed) {
                    run.e -= spec.tooth;
                }
                if (run.e - run.s < 0.05f) {
                    continue;
                }
                const float offset = (abs % 2 == 1 ? len * 0.5f : 0.0f) + (axis == 1 ? len * 0.25f : 0.0f);
                const std::vector<float> lines = wkLines(run.s, run.e, len, offset, [](int) { return true; });
                const std::vector<float> cuts = wkCuts(run.s, run.e, lines, len * 0.3f);
                const float spanA = static_cast<float>(base) + 0.5f + span.a;
                const float spanB = static_cast<float>(base) + 0.5f + span.b;
                wkOwned(cuts, std::max(spanA, run.s), spanB, span.endB == WkEnd::Continue, [&](float a, float b, bool, bool) {
                    const float pieceLen = b - a;
                    const Kind kind = pieceLen < len * 0.75f ? Kind::Half : Kind::Block;
                    const uint32_t hh = wkHash(static_cast<int>(std::lround(a * 8.0f)), abs, axis, 0x51);
                    // Blocks show both faces: half of them turned round for variety.
                    const float yaw = (axis == 0 ? 0.0f : kWkPi * 0.5f) + ((hh & 1U) ? kWkPi : 0.0f);
                    out.add(kind, hh, axis, a - static_cast<float>(base) - 0.5f, b - static_cast<float>(base) - 0.5f, 0.0f, spec.thickness, z0, z1, yaw);
                });
            }
        }
    }
}

// Under and over a window, the part of a course the opening only partly reaches (masonry, logs, planks): one piece
// across the opening, cut to what lies outside it.
void wkWindowFillers(const Spec& spec, const CellSides& me, Kind kind, float z0, float z1, float v, float depth, float yaw, uint32_t hash, WkOut& out) {
    if (!me.window.on) {
        return;
    }
    const int axis = wkWindowAxis(me);
    const float w = me.window.halfWidth;
    if (z1 <= me.window.sill + kWkEps || z0 >= me.window.lintel - kWkEps) {
        return;
    }
    if (z0 < me.window.sill) {
        out.add(kind, hash, axis, -w, w, v, depth, z0, me.window.sill, yaw);
    }
    if (z1 > me.window.lintel) {
        out.add(kind, hash ^ 0x77U, axis, -w, w, v, depth, me.window.lintel, z1, yaw);
    }
    (void)spec;
}

// ---- Logs ----------------------------------------------------------------------------------------------------------

void wkLogs(const Spec& spec, const Cell& cell, const CellSides& me, const Query& query, WkOut& out) {
    const int courses = std::max(1, static_cast<int>(std::lround(spec.height / spec.course)));
    const float ch = spec.height / static_cast<float>(courses);
    for (int axis = 0; axis < 2; ++axis) {
        // The north-south walls sit half a log higher: a half log at the foot, logs, and a half log at the top.
        const int rows = axis == 0 ? courses : courses + 1;
        for (int r = 0; r < rows; ++r) {
            float z0 = 0.0f, z1 = 0.0f;
            Kind kind = Kind::Log;
            if (axis == 0) {
                z0 = ch * static_cast<float>(r);
                z1 = z0 + ch;
            } else if (r == 0) {
                z1 = ch * 0.5f;
                kind = Kind::HalfLog;
            } else {
                z0 = ch * (static_cast<float>(r) - 0.5f);
                z1 = std::min(spec.height, z0 + ch);
                if (z1 - z0 < ch * 0.75f) {
                    kind = Kind::HalfLog;
                }
            }
            const int abs = cell.storey * rows + r;
            const auto spansOf = [&](const CellSides& s) { return wkSpans(spec, s, axis, 1, true, 0, spec.overhang, z0, z1); };
            const int base = axis == 0 ? cell.x : cell.y;
            for (const WkSpan& span : spansOf(me)) {
                const WkRun run = wkWalk(span, axis, cell.x, cell.y, query, spansOf);
                if (run.e - run.s < 0.05f) {
                    continue;
                }
                // Logs up to 4 m, joints staggered course to course.
                const std::vector<float> lines = wkLines(run.s, run.e, 1.0f, 0.0f, [&](int k) { return ((k + 2 * abs + axis) % 4 + 4) % 4 == 0; });
                const std::vector<float> cuts = wkCuts(run.s, run.e, lines, 0.6f);
                const float spanA = static_cast<float>(base) + 0.5f + span.a;
                const float spanB = static_cast<float>(base) + 0.5f + span.b;
                wkOwned(cuts, std::max(spanA, run.s), spanB, span.endB == WkEnd::Continue, [&](float a, float b, bool, bool) {
                    const uint32_t hh = wkHash(static_cast<int>(std::lround(a * 8.0f)), abs, axis, 0x10C);
                    const float yaw = (axis == 0 ? 0.0f : kWkPi * 0.5f) + ((hh & 1U) ? kWkPi : 0.0f);
                    out.add(kind, hh, axis, a - static_cast<float>(base) - 0.5f, b - static_cast<float>(base) - 0.5f, 0.0f, spec.thickness, z0, z1, yaw);
                });
            }
            if (wkWindowAxis(me) == axis) {
                const float yaw = axis == 0 ? 0.0f : kWkPi * 0.5f;
                wkWindowFillers(spec, me, kind, z0, z1, 0.0f, spec.thickness, yaw, wkHash(cell.x, cell.y, abs, 0x10D), out);
            }
        }
    }
}

// ---- Planks --------------------------------------------------------------------------------------------------------

void wkPlanks(const Spec& spec, const Cell& cell, const CellSides& me, const Query& query, WkOut& out) {
    const float h = spec.thickness * 0.5f;
    const float board = spec.board;
    const float inner = spec.thickness - 2.0f * board;
    const int courses = std::max(1, static_cast<int>(std::lround(spec.height / spec.course)));
    const float ch = spec.height / static_cast<float>(courses);
    for (int axis = 0; axis < 2; ++axis) {
        const int base = axis == 0 ? cell.x : cell.y;
        // Cladding on both faces.
        for (int face = -1; face <= 1; face += 2) {
            const float v = static_cast<float>(face) * (h - board * 0.5f);
            const float yaw = wkFaceYaw(axis, face);
            for (int c = 0; c < courses; ++c) {
                const int abs = cell.storey * courses + c;
                const float z0 = ch * static_cast<float>(c);
                const float z1 = z0 + ch;
                const auto spansOf = [&](const CellSides& s) { return wkSpans(spec, s, axis, 2, true, face, 0.0f, z0, z1); };
                for (const WkSpan& span : spansOf(me)) {
                    const WkRun run = wkWalk(span, axis, cell.x, cell.y, query, spansOf);
                    // Joints on stud lines, every 2 m, staggered course to course and face to face.
                    const std::vector<float> lines = wkLines(run.s, run.e, spec.studSpacing, 0.0f,
                        [&](int k) { return ((k + 3 * abs + (face > 0 ? 1 : 0)) % 4 + 4) % 4 == 0; });
                    const std::vector<float> cuts = wkCuts(run.s, run.e, lines, 0.3f);
                    const float spanA = static_cast<float>(base) + 0.5f + span.a;
                    const float spanB = static_cast<float>(base) + 0.5f + span.b;
                    wkOwned(cuts, std::max(spanA, run.s), spanB, span.endB == WkEnd::Continue, [&](float a, float b, bool, bool) {
                        const uint32_t hh = wkHash(static_cast<int>(std::lround(a * 8.0f)), abs, axis * 2 + (face > 0 ? 1 : 0), 0x91A);
                        out.add(Kind::Plank, hh, axis, a - static_cast<float>(base) - 0.5f, b - static_cast<float>(base) - 0.5f, v, board, z0, z1, yaw);
                    });
                }
                if (wkWindowAxis(me) == axis) {
                    wkWindowFillers(spec, me, Kind::Plank, z0, z1, v, board, yaw, wkHash(cell.x, cell.y, abs, face + 7), out);
                }
            }
            // Trim: a corner board where this face turns an outside corner, an end board on a free end.
            for (const WkSpan& span : wkSpans(spec, me, axis, 2, true, face, 0.0f, 0.0f, spec.height)) {
                const float trimV = static_cast<float>(face) * (h + board * 0.5f);
                if (span.endA == WkEnd::Corner) {
                    out.add(Kind::CornerBoard, wkHash(cell.x, cell.y, axis, face), axis, -h - board, -h - board + 0.10f, trimV, board, 0.0f, spec.height, yaw);
                }
                if (span.endB == WkEnd::Corner) {
                    out.add(Kind::CornerBoard, wkHash(cell.x, cell.y, axis, face + 3), axis, h + board - 0.10f, h + board, trimV, board, 0.0f, spec.height, yaw);
                }
            }
        }
        // The frame between the claddings: plates and studs, an end board over a free end.
        for (const WkSpan& span : wkSpans(spec, me, axis, 1, true, 0, 0.0f, 0.0f, spec.height)) {
            float a = span.a, b = span.b;
            if (span.endA == WkEnd::Corner) {
                a = -h + board;
            }
            if (span.endB == WkEnd::Corner) {
                b = h - board;
            }
            const float plateYaw = axis == 0 ? 0.0f : kWkPi * 0.5f;
            out.add(Kind::Plate, wkHash(cell.x, cell.y, axis, 1), axis, a, b, 0.0f, inner, 0.0f, 0.05f, plateYaw);
            out.add(Kind::Plate, wkHash(cell.x, cell.y, axis, 2), axis, a, b, 0.0f, inner, spec.height - 0.05f, spec.height, plateYaw);
            std::vector<float> studs;
            const float s0 = static_cast<float>(base) + 0.5f + a;
            const float s1 = static_cast<float>(base) + 0.5f + b;
            for (float g : wkLines(s0, s1, spec.studSpacing, 0.0f, [](int) { return true; })) {
                if (g >= s0 + 0.03f && g < s1 - 0.03f) {
                    studs.push_back(g - static_cast<float>(base) - 0.5f);
                }
            }
            if (span.endA != WkEnd::Continue) {
                studs.push_back(a + 0.025f);
            }
            if (span.endB != WkEnd::Continue) {
                studs.push_back(b - 0.025f);
            }
            if (me.window.on && wkWindowAxis(me) == axis) {
                studs.push_back(-me.window.halfWidth - 0.025f);
                studs.push_back(me.window.halfWidth + 0.025f);
                out.add(Kind::Plate, wkHash(cell.x, cell.y, axis, 3), axis, -me.window.halfWidth, me.window.halfWidth, 0.0f, inner, me.window.lintel, me.window.lintel + 0.05f, plateYaw);
                out.add(Kind::Plate, wkHash(cell.x, cell.y, axis, 4), axis, -me.window.halfWidth, me.window.halfWidth, 0.0f, inner, me.window.sill - 0.05f, me.window.sill, plateYaw);
            }
            std::sort(studs.begin(), studs.end());
            float last = -10.0f;
            for (float u : studs) {
                if (u - last < 0.06f) {
                    continue;
                }
                last = u;
                const bool inOpening = me.window.on && wkWindowAxis(me) == axis && std::fabs(u) < me.window.halfWidth;
                const float sYaw = axis == 0 ? 0.0f : kWkPi * 0.5f;
                if (inOpening) {
                    out.add(Kind::Stud, wkHash(cell.x, cell.y, static_cast<int>(u * 100.0f), 5), axis, u - 0.025f, u + 0.025f, 0.0f, inner, 0.05f, me.window.sill - 0.05f, sYaw);
                    out.add(Kind::Stud, wkHash(cell.x, cell.y, static_cast<int>(u * 100.0f), 6), axis, u - 0.025f, u + 0.025f, 0.0f, inner, me.window.lintel + 0.05f, spec.height - 0.05f, sYaw);
                } else {
                    out.add(Kind::Stud, wkHash(cell.x, cell.y, static_cast<int>(u * 100.0f), 7), axis, u - 0.025f, u + 0.025f, 0.0f, inner, 0.05f, spec.height - 0.05f, sYaw);
                }
            }
            // End boards: across the end of a free wall.
            const auto endBoard = [&](float u, float outward) {
                // The board lies across the wall (its length along v), facing out along u.
                Piece p;
                const float yawEnd = axis == 0 ? (outward > 0 ? kWkPi * 0.5f : -kWkPi * 0.5f) : (outward > 0 ? kWkPi : 0.0f);
                const float uc = u + outward * board * 0.5f;
                out.add(Kind::EndBoard, wkHash(cell.x, cell.y, axis, outward > 0 ? 8 : 9), 1 - axis, -h - board, h + board, uc, board, 0.0f, spec.height, yawEnd);
                (void)p;
            };
            if (span.endA == WkEnd::Free) {
                endBoard(span.a, -1.0f);
            }
            if (span.endB == WkEnd::Free) {
                endBoard(span.b, 1.0f);
            }
        }
    }
}

// ---- Steel ---------------------------------------------------------------------------------------------------------

void wkSteel(const Spec& spec, const Cell& cell, const CellSides& me, const Query& query, WkOut& out) {
    const float h = spec.thickness * 0.5f;
    for (int axis = 0; axis < 2; ++axis) {
        const int face = axis == 0 ? (cell.outsideX >= 0 ? 1 : -1) : (cell.outsideY >= 0 ? 1 : -1);
        const int base = axis == 0 ? cell.x : cell.y;
        const float sheetV = static_cast<float>(face) * (h - spec.sheet * 0.5f);
        const float frameV = static_cast<float>(face) * (h - spec.sheet - spec.frame * 0.5f);
        const float yaw = wkFaceYaw(axis, face);
        const float memberYaw = axis == 0 ? 0.0f : kWkPi * 0.5f;
        const auto spansOf = [&](const CellSides& s) { return wkSpans(spec, s, axis, 2, true, face, 0.0f, 0.0f, spec.height); };
        const std::vector<WkSpan> mine = spansOf(me);
        for (const WkSpan& span : mine) {
            const WkRun run = wkWalk(span, axis, cell.x, cell.y, query, spansOf);
            const float runLen = run.e - run.s;
            if (runLen < 0.05f) {
                continue;
            }
            // Sheets by the run's length: one up to 1.5 m, else as few as fit at most 3 m each.
            const int sheets = runLen <= 1.5f ? 1 : static_cast<int>(std::ceil(runLen / 3.0f - 1.0e-3f));
            const float width = runLen / static_cast<float>(sheets);
            std::vector<float> cuts;
            for (int i = 0; i <= sheets; ++i) {
                cuts.push_back(run.s + width * static_cast<float>(i));
            }
            const Kind sheetKind = width <= 1.5f ? Kind::Sheet1 : (width <= 2.5f ? Kind::Sheet2 : Kind::Sheet3);
            const float spanA = static_cast<float>(base) + 0.5f + span.a;
            const float spanB = static_cast<float>(base) + 0.5f + span.b;
            wkOwned(cuts, std::max(spanA, run.s), spanB, span.endB == WkEnd::Continue, [&](float a, float b, bool, bool) {
                const uint32_t hh = wkHash(static_cast<int>(std::lround(a * 8.0f)), cell.storey, axis * 2 + (face > 0 ? 1 : 0), 0x57E);
                out.add(sheetKind, hh, axis, a - static_cast<float>(base) - 0.5f, b - static_cast<float>(base) - 0.5f, sheetV, spec.sheet, 0.0f, spec.height, yaw);
            });
            // The frame behind, in this cell: rails at four heights, posts at the cell's edges, the sheets' edges and the
            // ends.
            const float a = span.a, b = span.b;
            const float railHeights[4] = {0.05f, 1.0f, 2.0f, spec.height - 0.05f};
            for (float zr : railHeights) {
                out.add(Kind::Rail, wkHash(cell.x, cell.y, axis, static_cast<int>(zr * 10.0f)), axis, a, b, frameV, spec.frame, zr - spec.frame * 0.5f, zr + spec.frame * 0.5f, memberYaw);
            }
            std::vector<float> posts;
            for (float g : cuts) {
                posts.push_back(g - static_cast<float>(base) - 0.5f);
            }
            posts.push_back(-0.5f);
            posts.push_back(0.0f);
            std::vector<float> kept;
            for (float u : posts) {
                const float uc = std::clamp(u, a + spec.frame * 0.5f, b - spec.frame * 0.5f);
                // Only posts in this cell's span (the next cell has the one on the shared edge).
                if (u < a - kWkEps || u >= b - kWkEps) {
                    if (!(std::fabs(u - b) < kWkEps && span.endB != WkEnd::Continue)) {
                        continue;
                    }
                }
                kept.push_back(uc);
            }
            std::sort(kept.begin(), kept.end());
            float last = -10.0f;
            for (float u : kept) {
                if (u - last < 0.06f) {
                    continue;
                }
                last = u;
                out.add(Kind::Post, wkHash(cell.x, cell.y, static_cast<int>(u * 100.0f), axis), axis, u - spec.frame * 0.5f, u + spec.frame * 0.5f, frameV, spec.frame, 0.0f, spec.height, memberYaw);
            }
            // Outside corner: an angle over the two sheets' edges (laid once, by the east-west wall).
            const auto corner = [&](float u, float outward) {
                if (axis != 0) {
                    return;
                }
                const float leg = 0.08f;
                // Its box: from the corner back along both walls.
                const float uc = u + outward * (spec.sheet - leg * 0.5f);
                const float vc = static_cast<float>(face) * (h + spec.sheet - leg * 0.5f);
                // Local +x and +y point out of the two faces (the heel outside); pick the turn that does that.
                const float yawC = outward > 0 ? (face > 0 ? 0.0f : -kWkPi * 0.5f) : (face > 0 ? kWkPi * 0.5f : kWkPi);
                out.add(Kind::CornerAngle, wkHash(cell.x, cell.y, face, outward > 0 ? 1 : 2), 0, uc - leg * 0.5f, uc + leg * 0.5f, vc, leg, 0.0f, spec.height, yawC);
            };
            if (span.endA == WkEnd::Corner) {
                corner(-h, -1.0f);
            }
            if (span.endB == WkEnd::Corner) {
                corner(h, 1.0f);
            }
        }
        // Over and under a window: sheet cut to the opening.
        if (me.window.on && wkWindowAxis(me) == axis) {
            wkWindowFillers(spec, me, Kind::Sheet1, 0.0f, spec.height, sheetV, spec.sheet, yaw, wkHash(cell.x, cell.y, 0x3A, axis), out);
            const float w = me.window.halfWidth;
            out.add(Kind::Rail, wkHash(cell.x, cell.y, 0x3B, axis), axis, -w, w, frameV, spec.frame, me.window.sill - spec.frame, me.window.sill, memberYaw);
            out.add(Kind::Rail, wkHash(cell.x, cell.y, 0x3C, axis), axis, -w, w, frameV, spec.frame, me.window.lintel, me.window.lintel + spec.frame, memberYaw);
        }
    }
}

// Rails and plates crossing a window opening come out of it (they run the cell's whole stretch).
void wkCutOpening(const CellSides& me, std::vector<Piece>& pieces) {
    if (!me.window.on) {
        return;
    }
    const int axis = wkWindowAxis(me);
    const float w = me.window.halfWidth;
    std::vector<Piece> kept;
    std::vector<int> remap(pieces.size(), -1);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        const bool along = p.kind == Kind::Rail || p.kind == Kind::Plate;
        const float u = axis == 0 ? p.box.centre.x : p.box.centre.y;
        const float z0 = p.box.centre.z - p.box.half.z, z1 = p.box.centre.z + p.box.half.z;
        const bool inBand = z1 > me.window.sill + 0.01f && z0 < me.window.lintel - 0.01f;
        const float pyaw = std::fmod(std::fabs(p.box.yaw) + 0.01f, kWkPi);
        const bool pieceAlongAxis = (axis == 0) == (pyaw < 0.5f || pyaw > kWkPi - 0.5f);
        if (!along || !inBand || !pieceAlongAxis || std::fabs(u) - p.box.half.x >= w) {
            remap[i] = static_cast<int>(kept.size());
            kept.push_back(p);
            continue;
        }
        const float u0 = u - p.box.half.x, u1 = u + p.box.half.x;
        const auto part = [&](float a, float b) {
            if (b - a < 0.01f) {
                return;
            }
            Piece q = p;
            const float mid = (a + b) * 0.5f;
            if (axis == 0) {
                q.box.centre.x = mid;
            } else {
                q.box.centre.y = mid;
            }
            q.box.half.x = (b - a) * 0.5f;
            kept.push_back(q);
        };
        part(u0, std::min(u1, -w));
        part(std::max(u0, w), u1);
    }
    for (Piece& p : kept) {
        if (p.attach >= 0) {
            p.attach = static_cast<int16_t>(remap[static_cast<std::size_t>(p.attach)]);
        }
    }
    pieces = kept;
}

}  // namespace

const char* kindName(Kind kind) {
    switch (kind) {
        case Kind::Block: return "Block";
        case Kind::Half: return "Half";
        case Kind::Lintel: return "Lintel";
        case Kind::Fill: return "Fill";
        case Kind::Plank: return "Plank";
        case Kind::Stud: return "Stud";
        case Kind::Plate: return "Plate";
        case Kind::CornerBoard: return "CornerBoard";
        case Kind::EndBoard: return "EndBoard";
        case Kind::Log: return "Log";
        case Kind::HalfLog: return "HalfLog";
        case Kind::Sheet1: return "Sheet_1";
        case Kind::Sheet2: return "Sheet_2";
        case Kind::Sheet3: return "Sheet_3";
        case Kind::Post: return "Post";
        case Kind::Rail: return "Rail";
        case Kind::CornerAngle: return "CornerAngle";
        case Kind::Count: break;
    }
    return "Block";
}

wallfx::V3 nominalSize(Kind kind, float course) {
    switch (kind) {
        case Kind::Block: return {0.5f, 0.25f, course};
        case Kind::Half: return {0.25f, 0.25f, course};
        case Kind::Lintel: return {1.0f, 0.25f, course};
        case Kind::Fill: return {1.0f, 0.2f, 1.0f};
        case Kind::Plank: return {1.0f, 0.025f, 0.2f};
        case Kind::Stud: return {0.05f, 0.2f, 1.0f};
        case Kind::Plate: return {1.0f, 0.2f, 0.05f};
        case Kind::CornerBoard: return {0.1f, 0.025f, 1.0f};
        case Kind::EndBoard: return {0.25f, 0.025f, 1.0f};
        case Kind::Log: return {1.0f, 0.25f, 0.25f};
        case Kind::HalfLog: return {1.0f, 0.25f, 0.125f};
        case Kind::Sheet1: return {1.0f, 0.02f, 3.0f};
        case Kind::Sheet2: return {2.0f, 0.02f, 3.0f};
        case Kind::Sheet3: return {3.0f, 0.02f, 3.0f};
        case Kind::Post: return {0.05f, 0.05f, 3.0f};
        case Kind::Rail: return {1.0f, 0.05f, 0.05f};
        case Kind::CornerAngle: return {0.08f, 0.08f, 3.0f};
        case Kind::Count: break;
    }
    return {1.0f, 1.0f, 1.0f};
}

std::vector<Piece> layout(const Spec& spec, const Cell& cell, const Query& query) {
    std::vector<Piece> pieces;
    const CellSides me = query(cell.x, cell.y);
    if (!me.kit) {
        return pieces;
    }
    WkOut out{spec, pieces};
    switch (spec.style) {
        case Style::Masonry:
            wkMasonry(spec, cell, me, query, out);
            {
                const int courses = std::max(1, static_cast<int>(std::lround(spec.height / spec.course)));
                const float ch = spec.height / static_cast<float>(courses);
                for (int c = 0; c < courses; ++c) {
                    const float z0 = ch * static_cast<float>(c);
                    const int axis = wkWindowAxis(me);
                    const uint32_t hh = wkHash(cell.x, cell.y, cell.storey * courses + c, 0x3D);
                    const float yaw = (axis == 0 ? 0.0f : kWkPi * 0.5f) + ((hh & 1U) ? kWkPi : 0.0f);
                    wkWindowFillers(spec, me, Kind::Lintel, z0, z0 + ch, 0.0f, spec.thickness, yaw, hh, out);
                }
            }
            break;
        case Style::Log: wkLogs(spec, cell, me, query, out); break;
        case Style::Plank: wkPlanks(spec, cell, me, query, out); break;
        case Style::Steel: wkSteel(spec, cell, me, query, out); break;
    }
    wkCutOpening(me, pieces);
    return pieces;
}

std::vector<Piece> laidSoFar(const std::vector<Piece>& pieces, float share) {
    if (share >= 1.0f) {
        return pieces;
    }
    // When each piece goes on: its turn (0 frame, 1 cover, 2 trim), then its foot, then as laid out.
    struct Turn {
        int turn;
        float foot;
        int index;
    };
    // Sheets reach from foot to top, one or two to a cell: they rise with the work instead (strips riveted on one by one).
    const auto isSheet = [](Kind kind) { return kind == Kind::Sheet1 || kind == Kind::Sheet2 || kind == Kind::Sheet3; };
    std::vector<Turn> order;
    int counts[3] = {0, 0, 0};
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        if (p.attach >= 0) {
            continue;  // goes on with what it lies behind
        }
        if (isSheet(p.kind)) {
            continue;
        }
        int turn = 1;
        switch (p.kind) {
            case Kind::Stud:
            case Kind::Plate:
            case Kind::Post:
            case Kind::Rail: turn = 0; break;
            case Kind::CornerBoard:
            case Kind::EndBoard:
            case Kind::CornerAngle: turn = 2; break;
            default: break;
        }
        ++counts[turn];
        // In steps of 5 cm, so the pieces of one course keep the order they are laid out in.
        order.push_back(Turn{turn, std::floor((p.box.centre.z - p.box.half.z) * 20.0f + 0.5f), static_cast<int>(i)});
    }
    std::stable_sort(order.begin(), order.end(), [](const Turn& a, const Turn& b) { return a.turn != b.turn ? a.turn < b.turn : a.foot < b.foot; });
    size_t standing = 0;
    const float framed = counts[0] > 0 ? stages::kFrameShare : 0.0f;
    if (share < framed) {
        standing = static_cast<size_t>(std::ceil(std::max(0.0f, share) / framed * static_cast<float>(counts[0])));
    } else {
        const int rest = counts[1] + counts[2];
        standing = static_cast<size_t>(counts[0]) + static_cast<size_t>(std::floor((share - framed) / (1.0f - framed) * static_cast<float>(rest)));
    }
    std::vector<bool> up(pieces.size(), false);
    for (size_t i = 0; i < std::min(standing, order.size()); ++i) {
        up[static_cast<size_t>(order[i].index)] = true;
    }
    const float risen = framed < 1.0f ? std::clamp((share - framed) / (1.0f - framed), 0.0f, 1.0f) : 0.0f;
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (risen > 0.0f && isSheet(pieces[i].kind)) {
            up[i] = true;
        }
    }
    // Kept in the order laid out, with each fill pointing at its block's new place.
    std::vector<int> place(pieces.size(), -1);
    int kept = 0;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const int behind = pieces[i].attach;
        if (up[i] || (behind >= 0 && static_cast<size_t>(behind) < pieces.size() && up[static_cast<size_t>(behind)])) {
            place[i] = kept++;
        }
    }
    std::vector<Piece> out;
    out.reserve(static_cast<size_t>(kept));
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (place[i] < 0) {
            continue;
        }
        out.push_back(pieces[i]);
        if (isSheet(pieces[i].kind)) {
            wallfx::Box& box = out.back().box;
            const float foot = box.centre.z - box.half.z;
            box.half.z *= risen;
            box.centre.z = foot + box.half.z;
        }
        if (pieces[i].attach >= 0) {
            out.back().attach = static_cast<int16_t>(place[static_cast<size_t>(pieces[i].attach)]);
        }
    }
    return out;
}

wallfx::Pattern holePattern(Style style) {
    switch (style) {
        case Style::Masonry: return wallfx::Pattern::Masonry;
        case Style::Plank:
        case Style::Log: return wallfx::Pattern::Frame;
        case Style::Steel: return wallfx::Pattern::Sheet;
    }
    return wallfx::Pattern::Masonry;
}

std::vector<wallfx::Laid> holeBoxes(const Spec& spec, const std::vector<Piece>& pieces, std::vector<int>& pieceOf) {
    std::vector<wallfx::Laid> laid;
    pieceOf.clear();
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        wallfx::Laid l;
        l.box = p.box;
        switch (p.kind) {
            case Kind::Fill:
            case Kind::CornerBoard:
            case Kind::EndBoard:
            case Kind::CornerAngle:
                continue;  // drawn whole while any of the wall stands
            case Kind::Block:
            case Kind::Half:
            case Kind::Lintel: l.role = 0; break;
            case Kind::Plank:
            case Kind::Log:
            case Kind::HalfLog: {
                l.role = 1;
                l.grain = wallfx::V3{std::cos(p.box.yaw), std::sin(p.box.yaw), 0.0f};
                break;
            }
            case Kind::Stud:
                l.role = 2;
                l.grain = wallfx::V3{0.0f, 0.0f, 1.0f};
                break;
            case Kind::Plate:
                l.role = 2;
                l.grain = wallfx::V3{std::cos(p.box.yaw), std::sin(p.box.yaw), 0.0f};
                break;
            case Kind::Sheet1:
            case Kind::Sheet2:
            case Kind::Sheet3: l.role = 1; break;
            case Kind::Post:
            case Kind::Rail: l.role = 2; break;
            case Kind::Count: continue;
        }
        (void)spec;
        laid.push_back(l);
        pieceOf.push_back(static_cast<int>(i));
    }
    return laid;
}

std::vector<CellXY> affectedCells(const std::vector<CellXY>& changed, const std::function<bool(int, int)>& isKit) {
    std::vector<CellXY> out;
    static constexpr int kDx[4] = {0, 1, 0, -1};
    static constexpr int kDy[4] = {1, 0, -1, 0};
    for (const CellXY& c : changed) {
        out.push_back(c);
        for (int d = 0; d < 4; ++d) {
            for (int step = 1; step <= kRunReach; ++step) {
                const CellXY at{c.x + kDx[d] * step, c.y + kDy[d] * step};
                if (!isKit(at.x, at.y)) {
                    break;
                }
                out.push_back(at);
            }
        }
    }
    const auto less = [](const CellXY& a, const CellXY& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; };
    std::sort(out.begin(), out.end(), less);
    out.erase(std::unique(out.begin(), out.end(), [](const CellXY& a, const CellXY& b) { return a.x == b.x && a.y == b.y; }), out.end());
    return out;
}

std::vector<Slab> lightSlabs(const Spec& spec, const Cell& cell, const CellSides& sides, const std::vector<Piece>& pieces, const std::vector<bool>& gone) {
    std::vector<Slab> out;
    if (!sides.kit) {
        return out;
    }
    // From the cell itself, not its pieces: a board or sheet runs on over the cells beside its own.
    float face = 0.0f;
    float lost = 0.0f;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        if (p.attach >= 0 || p.kind == Kind::Fill) {
            continue;
        }
        const float each = p.box.half.x * p.box.half.z;
        face += each;
        lost += i < gone.size() && gone[i] ? each : 0.0f;
    }
    if (lost > 0.0f && lost >= face * 0.25f) {
        return out;
    }
    const float h = spec.thickness * 0.5f;
    for (int axis = 0; axis < 2; ++axis) {
        const bool neg = wkArm(sides, kWkNeg[axis]);
        const bool pos = wkArm(sides, kWkPos[axis]);
        const bool across = wkArm(sides, kWkNeg[1 - axis]) || wkArm(sides, kWkPos[1 - axis]);
        if (!neg && !pos && (across || axis == 1)) {
            continue;  // no wall this way (one that stands alone runs east-west)
        }
        // To the cell's edge where it goes on or ends free, to the corner's outer face where it turns.
        const float u0 = neg || !across ? -0.5f : -h;
        const float u1 = pos || !across ? 0.5f : h;
        float v0 = -h;
        float v1 = h;
        if (spec.style == Style::Steel) {
            // Only its sheet, on the wall's outside face.
            const bool up = (axis == 0 ? cell.outsideX : cell.outsideY) >= 0;
            (up ? v0 : v1) = up ? h - spec.sheet : -h + spec.sheet;
        }
        const auto add = [&out, axis, v0, v1](float a, float b, float z0, float z1) {
            if (b - a < 0.02f || z1 - z0 < 0.02f) {
                return;
            }
            out.push_back(axis == 0 ? Slab{{a, v0, z0}, {b, v1, z1}} : Slab{{v0, a, z0}, {v1, b, z1}});
        };
        if (sides.window.on && axis == wkWindowAxis(sides)) {
            add(u0, u1, 0.0f, sides.window.sill);
            add(u0, u1, sides.window.lintel, spec.height);
            add(u0, -sides.window.halfWidth, sides.window.sill, sides.window.lintel);
            add(sides.window.halfWidth, u1, sides.window.sill, sides.window.lintel);
        } else {
            add(u0, u1, 0.0f, spec.height);
        }
    }
    return out;
}

std::vector<Slab> joinSlabs(std::vector<Slab> slabs, float inset) {
    constexpr float kSame = 0.01f;
    constexpr float kGap = 0.05f;
    const auto pass = [&slabs](bool alongX) {
        const auto lo = [alongX](const Slab& s) { return alongX ? s.min.x : s.min.y; };
        const auto hi = [alongX](const Slab& s) { return alongX ? s.max.x : s.max.y; };
        const auto acrossLo = [alongX](const Slab& s) { return alongX ? s.min.y : s.min.x; };
        const auto acrossHi = [alongX](const Slab& s) { return alongX ? s.max.y : s.max.x; };
        // In whole centimetres, so slabs of one run sort together and the order is a strict one.
        const auto cm = [](float v) { return std::lround(v * 100.0f); };
        std::sort(slabs.begin(), slabs.end(), [&](const Slab& a, const Slab& b) {
            const long ka[5] = {cm(acrossLo(a)), cm(acrossHi(a)), cm(a.min.z), cm(a.max.z), cm(lo(a))};
            const long kb[5] = {cm(acrossLo(b)), cm(acrossHi(b)), cm(b.min.z), cm(b.max.z), cm(lo(b))};
            return std::lexicographical_compare(ka, ka + 5, kb, kb + 5);
        });
        std::vector<Slab> joined;
        for (const Slab& s : slabs) {
            if (!joined.empty()) {
                Slab& last = joined.back();
                const bool same = std::fabs(acrossLo(last) - acrossLo(s)) <= kSame && std::fabs(acrossHi(last) - acrossHi(s)) <= kSame &&
                                  std::fabs(last.min.z - s.min.z) <= kSame && std::fabs(last.max.z - s.max.z) <= kSame;
                if (same && lo(s) <= hi(last) + kGap) {
                    (alongX ? last.max.x : last.max.y) = std::max(hi(last), hi(s));
                    continue;
                }
            }
            joined.push_back(s);
        }
        slabs = std::move(joined);
    };
    pass(true);
    pass(false);
    const auto drawIn = [inset](float& a, float& b) {
        const float by = std::max(0.0f, std::min(inset, (b - a) * 0.5f - 0.005f));
        a += by;
        b -= by;
    };
    for (Slab& s : slabs) {
        drawIn(s.min.x, s.max.x);
        drawIn(s.min.y, s.max.y);
        drawIn(s.min.z, s.max.z);
    }
    return slabs;
}

}  // namespace wallkit
}  // namespace colony
