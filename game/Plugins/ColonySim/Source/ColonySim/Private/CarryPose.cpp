#include "ColonySim/CarryPose.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>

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
constexpr float kCarryMiddle = 13.0f;    // the gap is judged this far either side of the spine
constexpr float kCarryPackProud = 3.0f;  // a pack counts where it stands this far off the back (not its straps)
constexpr size_t kCarryFewestCells = 12;
constexpr int kCarryFewestGapCells = 6;
// What a degree of tilt, a degree of curl and a cm of slide must win in gap (cm) to be worth it.
constexpr float kCarryTiltCost = 0.03f;
constexpr float kCarryCurlCost = 0.02f;
constexpr float kCarrySlideCost = 0.05f;
constexpr float kCarryStayWorth = 0.25f;
constexpr size_t kCarryLookTwice = 6;
constexpr int kArmAsideSteps = 15;
constexpr float kCarryBlend = 6.0f;  // a joint's bend spreads this far either way along the back (cm)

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

// The back curled `degrees` further forward, its chest held where it is.
void carryCurl(std::vector<BackPoint>& points, const BackFitInput& in, float degrees) {
    if (degrees == 0.0f) return;
    const CarryTurn top(-degrees * kCurlShoulders);
    const CarryTurn loins(degrees * kCurlLoins);
    const CarryTurn waist(degrees * kCurlWaist);
    BackPoint waistAt = in.waist;
    loins.apply(waistAt.up, waistAt.back, in.loins);
    const auto ease = [](BackPoint& p, const CarryTurn& turn, const BackPoint& about, float share) {
        if (share <= 0.0f) return;
        float up = p.up;
        float back = p.back;
        turn.apply(up, back, about);
        p.up += (up - p.up) * share;
        p.back += (back - p.back) * share;
    };
    for (BackPoint& p : points) {
        const float rest = p.up;
        ease(p, top, in.shoulders, std::clamp((rest - in.shoulders.up + kCarryBlend) / (2.0f * kCarryBlend), 0.0f, 1.0f));
        ease(p, loins, in.loins, std::clamp((in.loins.up - rest + kCarryBlend) / (2.0f * kCarryBlend), 0.0f, 1.0f));
        ease(p, waist, waistAt, std::clamp((in.waist.up - rest + kCarryBlend) / (2.0f * kCarryBlend), 0.0f, 1.0f));
    }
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
        for (const BackPoint& p : carried) {
            float up = p.up;
            float back = p.back;
            turn.apply(up, back, chest);
            const int cell = carryCell(up + slide, p.right);
            if (cell >= 0) theirs_[static_cast<size_t>(cell)] = std::min(theirs_[static_cast<size_t>(cell)], back);
        }
        depths_.clear();
        for (size_t c = 0; c < static_cast<size_t>(kCarryCells); ++c) {
            if (both(c)) depths_.push_back(mine_[c] - theirs_[c]);
        }
        CarryLie out;
        if (depths_.size() < kCarryFewestCells) return out;
        const size_t skip = std::min(depths_.size() - 1, static_cast<size_t>(static_cast<float>(depths_.size()) * kCarryDeepShare));
        std::nth_element(depths_.begin(), depths_.begin() + static_cast<std::ptrdiff_t>(skip), depths_.end(), std::greater<float>());
        out.press = depths_[skip];
        out.deepest = *std::max_element(depths_.begin(), depths_.begin() + static_cast<std::ptrdiff_t>(skip) + 1);
        out.push = out.press - (onPack_ ? kCarryPressPack : kCarryPress);
        out.cells = static_cast<int>(depths_.size());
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

private:
    static void fill(const std::vector<BackPoint>& points, std::vector<float>& cells) {
        for (const BackPoint& p : points) {
            const int cell = carryCell(p.up, p.right);
            if (cell >= 0) cells[static_cast<size_t>(cell)] = std::max(cells[static_cast<size_t>(cell)], p.back);
        }
    }
    bool both(size_t cell) const { return mine_[cell] > -kCarryNone && theirs_[cell] < kCarryNone; }

    std::vector<float> mine_;
    std::vector<char> pack_;
    std::vector<float> theirs_;
    std::vector<float> depths_;
    bool onPack_ = false;
};

// Only the skin nearest the carrier can touch it: the nearest point of each 1 by 1.5 cm patch, a tenth of the points.
std::vector<BackPoint> carryThin(const std::vector<BackPoint>& points) {
    constexpr int rows = kCarryRows * 2;
    constexpr int cols = kCarryCols * 2;
    std::vector<int> nearest(static_cast<size_t>(rows * cols), -1);
    for (size_t i = 0; i < points.size(); ++i) {
        const int row = static_cast<int>(std::floor((points[i].up - kCarryLowUp)));
        const int col = static_cast<int>(std::floor((points[i].right - kCarryLowRight) / 1.5f));
        if (row < 0 || row >= rows || col < 0 || col >= cols) continue;
        int& best = nearest[static_cast<size_t>(row * cols + col)];
        if (best < 0 || points[i].back < points[static_cast<size_t>(best)].back) best = static_cast<int>(i);
    }
    std::vector<BackPoint> out;
    for (const int i : nearest) {
        if (i >= 0) out.push_back(points[static_cast<size_t>(i)]);
    }
    return out;
}

V3 carryLerp(const V3& a, const V3& b, double t) { return add(a, mul(sub(b, a), t)); }

}  // namespace

BackFit fitBacks(const BackFitInput& in) {
    BackFit out;
    CarryMeasure measure(in);
    const CarryLie now = measure.lie(in.carried, in.chest, 0.0f, 0.0f);
    if (!now.ok) return out;
    out.pressNow = now.press;
    out.deepestNow = now.deepest;
    out.gapNow = now.gap - now.push;

    struct Try {
        float score = std::numeric_limits<float>::max();
        float tilt = 0.0f;
        float curl = 0.0f;
        float slide = 0.0f;
    };
    const auto cost = [&](const CarryLie& lie, float tilt, float curl, float slide) {
        return lie.gap + kCarryTiltCost * std::fabs(tilt) + kCarryCurlCost * std::fabs(in.curl + curl) + kCarrySlideCost * std::fabs(in.slide + slide);
    };
    // First roughly: every curl and slide, each with its best tilt.
    const std::vector<BackPoint> thin = carryThin(in.carried);
    std::vector<BackPoint> curled;
    std::vector<Try> tries;
    for (int c = -3; c <= 3; ++c) {
        const float curl = static_cast<float>(c) * (kCurlMost / 3.0f) - in.curl;
        curled = thin;
        carryCurl(curled, in, curl);
        for (int k = 0; k <= 2; ++k) {
            Try best;
            best.curl = curl;
            best.slide = static_cast<float>(k) * (kSlideMost * 0.5f) - in.slide;
            for (float tilt = -kTiltMost; tilt <= kTiltMost + 0.01f; tilt += 3.0f) {
                const CarryLie lie = measure.lie(curled, in.chest, tilt, best.slide);
                if (!lie.ok) continue;
                const float score = cost(lie, tilt, curl, best.slide);
                if (score < best.score) {
                    best.score = score;
                    best.tilt = tilt;
                }
            }
            if (best.score < std::numeric_limits<float>::max()) tries.push_back(best);
        }
    }
    std::sort(tries.begin(), tries.end(), [](const Try& l, const Try& r) { return l.score < r.score; });
    if (tries.size() > kCarryLookTwice) tries.resize(kCarryLookTwice);
    // Then exactly, with every point: the likeliest, and staying curled as it is, which only something clearly better beats
    // (or it would shift about from fit to fit).
    Try stay;
    tries.push_back(stay);
    float best = std::numeric_limits<float>::max();
    for (const Try& t : tries) {
        const bool stays = std::fabs(t.curl) < 0.01f && std::fabs(t.slide) < 0.01f;
        curled = in.carried;
        carryCurl(curled, in, t.curl);
        for (int step = -2; step <= 2; ++step) {
            const float tilt = t.tilt + static_cast<float>(step);
            const CarryLie lie = measure.lie(curled, in.chest, tilt, t.slide);
            if (!lie.ok) continue;
            const float score = cost(lie, tilt, t.curl, t.slide) - (stays ? kCarryStayWorth : 0.0f);
            if (score >= best) continue;
            best = score;
            out.ok = true;
            out.tilt = tilt;
            out.curl = t.curl;
            out.slide = t.slide;
            out.push = lie.push;
            out.gap = lie.gap;
            out.cells = lie.cells;
        }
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
