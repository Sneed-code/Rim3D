#include "ColonySim/CarryPose.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <string>

namespace colony::carrypose {

using arm::add;
using arm::dot;
using arm::mul;
using arm::normal;
using arm::sub;

namespace {

// The grid over the backs: 2 cm up the spine by 3 cm across it.
constexpr int kCarryRows = 90;
constexpr int kCarryCols = 24;
constexpr int kCarryCells = kCarryRows * kCarryCols;
constexpr float kCarryLowUp = -110.0f;
constexpr float kCarryLowRight = -36.0f;
constexpr float kCarryNone = 1.0e8f;
// How far the backs press into each other where they meet hardest (flesh gives that much; a pack gives less), over all but
// the deepest 5% of the grid (a shoulder blade's tip, a strap).
constexpr float kCarryPress = 1.6f;
constexpr float kCarryPressPack = 1.1f;  // 0.5 left 9 cm of gap, 1.6 pressed 4.4 cm into it (PC runs 15, 16)
constexpr float kCarryDeepShare = 0.05f;
// And that deepest 5% no further than this: a spot on a pack's tanks went 5 cm in where only the rest was counted.
constexpr float kCarryDeepest = 2.6f;  // walking, the carrier's back comes up to 1.5 cm further out at a spot (PC, 12-27)
// Just clear of a hard pack where it comes nearest: running drives the edge at its top 3 cm and more further in (PC, 12-28).
constexpr float kCarryDeepestPack = -0.5f;
// A surface is read off the points this near (cm).
constexpr double kCarryNear = 2.5;
constexpr float kCarryMiddle = 13.0f;    // the gap is judged this far either side of the spine
constexpr float kCarryPackProud = 3.0f;  // a pack counts where it stands this far off the back (not its straps)
constexpr size_t kCarryFewestCells = 12;
constexpr int kCarryFewestGapCells = 6;
// What a degree of tilt and a cm of slide must win in gap (cm) to be worth it.
constexpr float kCarryTiltCost = 0.03f;
constexpr float kCarrySlideCost = 0.05f;
constexpr float kCarryStayWorth = 0.25f;
// And what a cm too little between the heads costs: more than any gap it could close.
constexpr float kCarryHeadCost = 4.0f;
// It lies well once a fit would move it out or in, or close its gap, by no more than this (cm).
constexpr float kCarryGoodEnough = 0.4f;
// But too deep by no more than this: a back that rises under it as the carrier breathes and walks then has room.
constexpr float kCarryDeepEnough = 0.2f;
// On a pack the hanging body sways more from look to look: with the limits above it never came to rest.
constexpr float kCarryGoodEnoughPack = 1.0f;
constexpr float kCarryDeepEnoughPack = 0.4f;
// And over a pack it may have to tip this far. All of it is searched at once: in steps of 18 degrees it came to rest
// half way, stiffly out over the carrier's head with 8 cm of gap, because every small step from there looked worse.
constexpr float kCarryTiltPack = 54.0f;
constexpr int kArmAsideSteps = 15;

int carryCell(float up, float right) {
    const int row = static_cast<int>(std::floor((up - kCarryLowUp) / 2.0f));
    const int col = static_cast<int>(std::floor((right - kCarryLowRight) / 3.0f));
    return row < 0 || row >= kCarryRows || col < 0 || col >= kCarryCols ? -1 : row * kCarryCols + col;
}

struct CarryTurn {
    float c = 1.0f;
    float s = 0.0f;
    explicit CarryTurn(float degrees) : c(std::cos(degrees * 0.01745329252f)), s(std::sin(degrees * 0.01745329252f)) {}
    // Top away from the back's outside (towards the carrier) for a positive turn.
    void apply(float& up, float& back, const BackPoint& about) const {
        const float u = up - about.up;
        const float b = back - about.back;
        up = about.up + u * c + b * s;
        back = about.back + b * c - u * s;
    }
};

// Of each 1 by 1.5 cm patch only the point furthest out (`sign` 1) or nearest the carrier (-1): what can touch, a tenth of
// the points.
std::vector<BackPoint> carryThin(const std::vector<BackPoint>& points, float sign) {
    constexpr int rows = kCarryRows * 2;
    constexpr int cols = kCarryCols * 2;
    std::vector<int> found(static_cast<size_t>(rows * cols), -1);
    for (size_t i = 0; i < points.size(); ++i) {
        const int row = static_cast<int>(std::floor((points[i].up - kCarryLowUp)));
        const int col = static_cast<int>(std::floor((points[i].right - kCarryLowRight) / 1.5f));
        if (row < 0 || row >= rows || col < 0 || col >= cols) continue;
        int& best = found[static_cast<size_t>(row * cols + col)];
        if (best < 0 || points[i].back * sign > points[static_cast<size_t>(best)].back * sign) best = static_cast<int>(i);
    }
    std::vector<BackPoint> out;
    for (const int i : found) {
        if (i >= 0) out.push_back(points[static_cast<size_t>(i)]);
    }
    return out;
}

// Points sorted by the grid's cells, so a cell's own and its neighbours' are found at once.
struct CarryBuckets {
    std::vector<int> first;  // of each cell, and one past the last
    std::vector<BackPoint> points;

    void sort(const std::vector<BackPoint>& from) {
        first.assign(static_cast<size_t>(kCarryCells) + 1, 0);
        for (const BackPoint& p : from) {
            if (const int cell = carryCell(p.up, p.right); cell >= 0) ++first[static_cast<size_t>(cell) + 1];
        }
        for (size_t c = 0; c < static_cast<size_t>(kCarryCells); ++c) first[c + 1] += first[c];
        points.resize(static_cast<size_t>(first.back()));
        next_ = first;
        for (const BackPoint& p : from) {
            if (const int cell = carryCell(p.up, p.right); cell >= 0) points[static_cast<size_t>(next_[static_cast<size_t>(cell)]++)] = p;
        }
    }

private:
    std::vector<int> next_;
};

// How far out a surface lies just at (up, right): a small plane through the points around it, the nearest counting most.
// False where too few are near to tell.
// `upright` is what share of a way straight out the shortest way out of the surface is: 1 on a level one, 0.4 on one that
// falls away by 66 degrees.
bool carrySurfaceAt(const CarryBuckets& surface, float up, float right, float& back, float& upright) {
    const int cell = carryCell(up, right);
    if (cell < 0) return false;
    const int row = cell / kCarryCols;
    const int col = cell % kCarryCols;
    double w = 0.0, wu = 0.0, wr = 0.0, wb = 0.0, wuu = 0.0, wur = 0.0, wrr = 0.0, wub = 0.0, wrb = 0.0;
    int near = 0;
    for (int r = std::max(0, row - 1); r <= std::min(kCarryRows - 1, row + 1); ++r) {
        for (int c = std::max(0, col - 1); c <= std::min(kCarryCols - 1, col + 1); ++c) {
            const size_t at = static_cast<size_t>(r * kCarryCols + c);
            for (int i = surface.first[at]; i < surface.first[at + 1]; ++i) {
                const BackPoint& p = surface.points[static_cast<size_t>(i)];
                const double u = static_cast<double>(p.up - up);
                const double x = static_cast<double>(p.right - right);
                const double d = u * u + x * x;
                if (d > kCarryNear * kCarryNear) continue;
                const double share = 1.0 / (0.25 + d);
                const double b = static_cast<double>(p.back);
                w += share;
                wu += share * u;
                wr += share * x;
                wb += share * b;
                wuu += share * u * u;
                wur += share * u * x;
                wrr += share * x * x;
                wub += share * u * b;
                wrb += share * x * b;
                ++near;
            }
        }
    }
    if (near < 4) return false;
    const double mu = wu / w, mr = wr / w, mb = wb / w;
    const double uu = wuu / w - mu * mu, ur = wur / w - mu * mr, rr = wrr / w - mr * mr;
    const double ub = wub / w - mu * mb, rb = wrb / w - mr * mb;
    const double det = uu * rr - ur * ur;
    if (det < 0.02 * (uu + rr) * (uu + rr) || uu + rr < 0.1) return false;  // (all in a line, or in a heap)
    const double slopeUp = (ub * rr - rb * ur) / det;
    const double slopeRight = (rb * uu - ub * ur) / det;
    back = static_cast<float>(mb - slopeUp * mu - slopeRight * mr);
    upright = static_cast<float>(1.0 / std::sqrt(1.0 + slopeUp * slopeUp + slopeRight * slopeRight));
    return true;
}

struct CarryLie {
    bool ok = false;
    float press = 0.0f;
    float deepest = 0.0f;
    float gap = 0.0f;  // after pushing it out so that it presses the margin
    float push = 0.0f;
    int cells = 0;
};

class CarryMeasure {
public:
    explicit CarryMeasure(const BackFitInput& in) : mine_(kCarryCells, -kCarryNone), pack_(kCarryCells, 0) {
        fill(in.carrier, mine_);
        carrier_.sort(carryThin(in.carrier, 1.0f));
        if (!in.pack.empty()) {
            std::vector<float> body(kCarryCells, -kCarryNone);
            fill(in.body, body);
            for (const BackPoint& p : in.pack) {
                const int cell = carryCell(p.up, p.right);
                if (cell < 0) continue;
                const size_t at = static_cast<size_t>(cell);
                if (p.back > body[at] + kCarryPackProud && mine_[at] <= p.back + 0.01f) {
                    pack_[at] = 1;
                    onPack_ = true;
                }
            }
        }
    }

    CarryLie lie(const std::vector<BackPoint>& carried, const BackPoint& chest, float tilt, float slide) {
        theirs_.assign(kCarryCells, kCarryNone);
        const CarryTurn turn(tilt);
        moved_.clear();
        for (const BackPoint& p : carried) {
            BackPoint at = p;
            turn.apply(at.up, at.back, chest);
            at.up += slide;
            const int cell = carryCell(at.up, at.right);
            if (cell < 0) continue;
            theirs_[static_cast<size_t>(cell)] = std::min(theirs_[static_cast<size_t>(cell)], at.back);
            moved_.push_back(at);
        }
        carried_.sort(carryThin(moved_, -1.0f));  // (its outside only: skin under clothes would draw the surface in)
        order_.clear();
        depth_.assign(kCarryCells, -kCarryNone);
        for (size_t c = 0; c < static_cast<size_t>(kCarryCells); ++c) {
            if (!both(c)) continue;
            depth_[c] = mine_[c] - theirs_[c];
            order_.push_back(static_cast<int>(c));
        }
        CarryLie out;
        if (order_.size() < kCarryFewestCells) return out;
        const size_t skip = std::min(order_.size() - 1, static_cast<size_t>(static_cast<float>(order_.size()) * kCarryDeepShare));
        // The exact look only makes a cell less deep, so it is taken from the deepest down until the rest can't matter.
        std::sort(order_.begin(), order_.end(), [&](int a, int b) { return depth_[static_cast<size_t>(a)] > depth_[static_cast<size_t>(b)]; });
        depths_.clear();  // the skip + 1 deepest, deepest first
        for (const int c : order_) {
            float& depth = depth_[static_cast<size_t>(c)];
            if (depths_.size() > skip && depths_[skip] >= depth) break;
            depth = depthIn(static_cast<size_t>(c), false);
            depths_.insert(std::upper_bound(depths_.begin(), depths_.end(), depth, std::greater<float>()), depth);
            if (depths_.size() > skip + 1) depths_.pop_back();
        }
        out.press = depths_[skip];
        out.deepest = depths_[0];
        out.push = std::max(out.press - (onPack_ ? kCarryPressPack : kCarryPress), out.deepest - (onPack_ ? kCarryDeepestPack : kCarryDeepest));
        out.cells = static_cast<int>(order_.size());
        // Over the pack; down the middle of the back without one, or if the pack and the back hardly meet.
        float sum = 0.0f;
        int count = 0;
        for (int pass = onPack_ ? 0 : 1; pass < 2 && count < kCarryFewestGapCells; ++pass) {
            sum = 0.0f;
            count = 0;
            for (size_t c = 0; c < static_cast<size_t>(kCarryCells); ++c) {
                const float across = kCarryLowRight + (static_cast<float>(c % static_cast<size_t>(kCarryCols)) + 0.5f) * 3.0f;
                if (both(c) && (pass == 0 ? pack_[c] != 0 : std::fabs(across) < kCarryMiddle)) {
                    sum += theirs_[c] + out.push - mine_[c];
                    ++count;
                }
            }
        }
        out.ok = count > 0;
        out.gap = count > 0 ? sum / static_cast<float>(count) : 0.0f;
        return out;
    }

    bool onPack() const { return onPack_; }

    // How deep the two are in each other as they were laid last, by the shortest way out: over a pack's top edge the body
    // falls away by up to 70 degrees, and 6 cm straight out are 2 cm of flesh there.
    void sunk(BackFit& out) {
        float most = -kCarryNone;
        depths_.clear();
        for (size_t c = 0; c < static_cast<size_t>(kCarryCells); ++c) {
            if (!both(c)) continue;
            const float in = depthIn(c, true);
            depths_.push_back(in);
            if (in <= most) continue;
            most = in;
            out.deepUp = kCarryLowUp + (static_cast<float>(c / static_cast<size_t>(kCarryCols)) + 0.5f) * 2.0f;
            out.deepRight = kCarryLowRight + (static_cast<float>(c % static_cast<size_t>(kCarryCols)) + 0.5f) * 3.0f;
            out.deepOnPack = pack_[c] != 0;
        }
        if (depths_.empty()) return;
        std::sort(depths_.begin(), depths_.end(), std::greater<float>());
        out.deepestNow = depths_[0];
        out.pressNow = depths_[std::min(depths_.size() - 1, static_cast<size_t>(static_cast<float>(depths_.size()) * kCarryDeepShare))];
    }

private:
    static void fill(const std::vector<BackPoint>& points, std::vector<float>& cells) {
        for (const BackPoint& p : points) {
            const int cell = carryCell(p.up, p.right);
            if (cell >= 0) cells[static_cast<size_t>(cell)] = std::max(cells[static_cast<size_t>(cell)], p.back);
        }
    }
    // How deep the two are in each other in a cell, compared at the same places. The furthest point of the one against the
    // nearest of the other, wherever in the cell they are, says too much where the backs are steep: a body tipped 58 degrees
    // over a pack's top edge falls 3 cm within a cell, and lying just on it counted as that deep (PC runs of 2026-12-27).
    // Straight out from the carrier, or (`shortest`) by the shortest way out.
    float depthIn(size_t cell, bool shortest) const {
        const float most = mine_[cell] - theirs_[cell];
        float found = -kCarryNone;
        float back = 0.0f;
        float upright = 1.0f;
        for (int i = carrier_.first[cell]; i < carrier_.first[cell + 1]; ++i) {
            const BackPoint& p = carrier_.points[static_cast<size_t>(i)];
            if (!carrySurfaceAt(carried_, p.up, p.right, back, upright)) continue;
            found = std::max(found, std::min(p.back - back, most) * (shortest ? upright : 1.0f));
        }
        if (found > -kCarryNone) return found;
        // At the rim of the carried back too few of its points are near: the other way round then.
        for (int i = carried_.first[cell]; i < carried_.first[cell + 1]; ++i) {
            const BackPoint& p = carried_.points[static_cast<size_t>(i)];
            if (!carrySurfaceAt(carrier_, p.up, p.right, back, upright)) continue;
            found = std::max(found, std::min(back - p.back, most) * (shortest ? upright : 1.0f));
        }
        return found > -kCarryNone ? found : most;  // (can't tell: the careful answer)
    }
    bool both(size_t cell) const { return mine_[cell] > -kCarryNone && theirs_[cell] < kCarryNone; }

    std::vector<float> mine_;
    std::vector<char> pack_;
    std::vector<float> theirs_;
    std::vector<float> depth_;   // of each cell where both are
    std::vector<int> order_;     // those cells
    std::vector<float> depths_;  // the few deepest
    std::vector<BackPoint> moved_;
    CarryBuckets carrier_;
    CarryBuckets carried_;
    bool onPack_ = false;
};

V3 carryLerp(const V3& a, const V3& b, double t) { return add(a, mul(sub(b, a), t)); }

}  // namespace

BackFit fitBacks(const BackFitInput& in) {
    BackFit out;
    CarryMeasure measure(in);
    const std::vector<BackPoint> thin = carryThin(in.carried, -1.0f);
    const CarryLie now = measure.lie(in.carried, in.chest, 0.0f, 0.0f);
    if (!now.ok) return out;
    out.pushNow = now.push;
    measure.sunk(out);  // (as it was just laid)
    out.gapNow = now.gap - now.push;

    // What the heads lack once the body is moved so.
    const auto headShort = [&](float tilt, float slide, float push) {
        if (in.headApart <= 0.0f) return 0.0f;
        const CarryTurn turn(tilt);
        const auto at = [](const BackPoint& p) { return V3{p.up, p.right, p.back}; };
        BackPoint moved[2] = {in.carriedHead[0], in.carriedHead[1]};
        for (BackPoint& p : moved) {
            turn.apply(p.up, p.back, in.chest);
            p.up += slide;
            p.back += push;
        }
        double s = 0.0;
        double t = 0.0;
        const double apart = segmentDistance(at(in.head[0]), at(in.head[1]), at(moved[0]), at(moved[1]), s, t);
        return std::max(0.0f, in.headApart - static_cast<float>(apart));
    };
    out.headShortNow = headShort(0.0f, 0.0f, 0.0f);

    struct Try {
        float score = std::numeric_limits<float>::max();
        float tilt = 0.0f;
        float slide = 0.0f;
    };
    // (Staying where it is along the spine is only given up for something clearly better.)
    const auto cost = [&](const CarryLie& lie, float tilt, float slide) {
        return lie.gap + kCarryTiltCost * std::fabs(tilt) + kCarrySlideCost * std::fabs(in.slide + slide) + kCarryHeadCost * headShort(tilt, slide, lie.push) - (std::fabs(slide) < 0.01f ? kCarryStayWorth : 0.0f);
    };
    // First roughly: every slide with its best tilt.
    std::vector<Try> tries;
    const float tiltMost = measure.onPack() ? kCarryTiltPack : kTiltMost;
    for (int k = 0; k <= 2; ++k) {
        Try best;
        best.slide = static_cast<float>(k) * (kSlideMost * 0.5f) - in.slide;
        for (float tilt = -kTiltMost; tilt <= tiltMost + 0.01f; tilt += 3.0f) {
            const CarryLie lie = measure.lie(thin, in.chest, tilt, best.slide);
            if (!lie.ok) continue;
            const float score = cost(lie, tilt, best.slide);
            if (score < best.score) {
                best.score = score;
                best.tilt = tilt;
            }
        }
        if (best.score < std::numeric_limits<float>::max()) tries.push_back(best);
    }
    // Then exactly, with every point.
    float best = std::numeric_limits<float>::max();
    for (const Try& t : tries) {
        for (int step = -2; step <= 2; ++step) {
            const float tilt = t.tilt + static_cast<float>(step);
            const CarryLie lie = measure.lie(in.carried, in.chest, tilt, t.slide);
            if (!lie.ok) continue;
            const float score = cost(lie, tilt, t.slide);
            if (score >= best) continue;
            best = score;
            out.ok = true;
            out.tilt = tilt;
            out.slide = t.slide;
            out.push = lie.push;
            out.gap = lie.gap;
            out.cells = lie.cells;
            out.headShort = headShort(tilt, t.slide, lie.push);
        }
    }
    const float good = measure.onPack() ? kCarryGoodEnoughPack : kCarryGoodEnough;
    const float deep = measure.onPack() ? kCarryDeepEnoughPack : kCarryDeepEnough;
    out.lies = out.ok && out.headShortNow - out.headShort <= kCarryGoodEnough && now.push <= deep && now.push >= -good && out.gapNow - out.gap <= good;
    return out;
}

std::vector<std::string> backsText(const BackFitInput& in) {
    constexpr int cols = 9;
    constexpr float high = 4.0f;  // cm
    constexpr float wide = 4.0f;
    constexpr int rows = 30;
    constexpr float low = -80.0f;
    std::vector<float> mine(static_cast<size_t>(rows * cols), -kCarryNone);
    std::vector<float> theirs(static_cast<size_t>(rows * cols), kCarryNone);
    const auto cellOf = [&](const BackPoint& p) {
        const int row = static_cast<int>(std::floor((p.up - low) / high));
        const int col = static_cast<int>(std::floor(p.right / wide + static_cast<float>(cols) * 0.5f));
        return row < 0 || row >= rows || col < 0 || col >= cols ? -1 : row * cols + col;
    };
    for (const BackPoint& p : in.carrier) {
        if (const int cell = cellOf(p); cell >= 0) mine[static_cast<size_t>(cell)] = std::max(mine[static_cast<size_t>(cell)], p.back);
    }
    for (const BackPoint& p : in.carried) {
        if (const int cell = cellOf(p); cell >= 0) theirs[static_cast<size_t>(cell)] = std::min(theirs[static_cast<size_t>(cell)], p.back);
    }
    std::vector<std::string> out;
    for (int row = rows - 1; row >= 0; --row) {
        std::string line = std::to_string(static_cast<int>(low + (static_cast<float>(row) + 0.5f) * high)) + ":";
        bool any = false;
        for (const std::vector<float>* side : {&mine, &theirs}) {
            if (side == &theirs) line += " |";
            for (int col = 0; col < cols; ++col) {
                const float at = (*side)[static_cast<size_t>(row * cols + col)];
                const bool seen = std::fabs(at) < kCarryNone;
                any = any || seen;
                line += seen ? " " + std::to_string(static_cast<int>(std::lround(at * 10.0f))) : std::string(" .");
            }
        }
        if (any) out.push_back(line);
    }
    return out;
}

double segmentDistance(const V3& a0, const V3& a1, const V3& b0, const V3& b1, double& s, double& t) {
    const V3 u = sub(a1, a0);
    const V3 v = sub(b1, b0);
    const V3 w = sub(a0, b0);
    const double a = std::max(dot(u, u), 1e-12);
    const double b = dot(u, v);
    const double c = std::max(dot(v, v), 1e-12);
    const double d = dot(u, w);
    const double e = dot(v, w);
    const double det = a * c - b * b;
    s = det > 1e-9 * a * c ? std::clamp((b * e - c * d) / det, 0.0, 1.0) : 0.0;
    t = std::clamp((b * s + e) / c, 0.0, 1.0);
    s = std::clamp((b * t - d) / a, 0.0, 1.0);
    return arm::length(sub(carryLerp(a0, a1, s), carryLerp(b0, b1, t)));
}

ArmAside armAside(const V3& shoulder, const V3& elbow, const V3& wrist, const V3& aside, const std::vector<Limb>& limbs) {
    ArmAside out{elbow, wrist, 0.0};
    const V3 rest = normal(sub(elbow, shoulder));
    const double upper = arm::length(sub(elbow, shoulder));
    if (upper < 1e-6 || limbs.empty()) return out;
    // The arm turns at the shoulder as one piece, always about the same axis, so it eases aside and back without flipping.
    const V3 axis = normal(arm::cross(rest, aside));
    if (dot(axis, axis) < 0.5) return out;
    const V3 fore = sub(wrist, shoulder);
    // How much room is missing (below 0: to spare).
    const auto lack = [&](const V3& e, const V3& w) {
        double most = -std::numeric_limits<double>::max();
        for (const Limb& limb : limbs) {
            double s = 0.0;
            double t = 0.0;
            most = std::max(most, limb.room - segmentDistance(shoulder, e, limb.a, limb.b, s, t));
            most = std::max(most, limb.room - segmentDistance(e, w, limb.a, limb.b, s, t));
        }
        return most;
    };
    double least = lack(elbow, wrist);
    if (least <= 0.0) return out;
    // The smallest turn that is enough, or the one that helps most.
    for (int step = 1; step <= kArmAsideSteps; ++step) {
        const double turn = kArmAsideMost * step / kArmAsideSteps;
        const V3 e = add(shoulder, mul(arm::rotate(rest, axis, turn), upper));
        const V3 w = add(shoulder, arm::rotate(fore, axis, turn));
        const double left = lack(e, w);
        if (left >= least) continue;
        // Between two steps, so it moves smoothly.
        const double share = left <= 0.0 ? least / std::max(least - left, 1e-9) : 1.0;
        const double exact = out.degrees + (turn - out.degrees) * share;
        out.elbow = add(shoulder, mul(arm::rotate(rest, axis, exact), upper));
        out.wrist = add(shoulder, arm::rotate(fore, axis, exact));
        out.degrees = exact;
        least = left;
        if (left <= 0.0) break;
    }
    return out;
}

}  // namespace colony::carrypose
