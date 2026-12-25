#include "ColonySim/Cloth.h"

#include "ColonySim/ClothVec.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony::cloth {

namespace {

constexpr float kClothAir = 1.2f;       // kg per cubic metre
constexpr float kClothPush = 1.0f;     // pressure of the wind square on
constexpr float kClothMost = 1.015f;
constexpr float kClothThrow = 1500.0f;  // m/s2 per metre of face
constexpr float kClothRub = 0.06f;      // and along it
constexpr float kClothDrag = 0.35f;     // of what a body pushes it out
constexpr float kClothGrip = 0.55f;     // how much of its slide a point loses on what it touches
constexpr float kClothSnug = 0.06f;     // cloth that can leave the body no further than this lies on it all the time
constexpr float kClothFastest = 28.0f;  // m/s

uint32_t clothHash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float clothUnit(uint32_t seed, uint32_t n) {
    return static_cast<float>(clothHash(seed * 0x9e3779b9U + n * 0x85ebca6bU + 17U) & 0xffffffU) / 16777216.0f;
}

}  // namespace

Vec flatOf(const Hang& hang, float u, float v) {
    const float x = (u - 0.5f) * hang.width;
    if (hang.lie == Lie::Out) {
        const float main = 1.0f - hang.valance;
        const float slope = hang.height * main;
        const float s = std::min(v / main, 1.0f);
        return {x, -s * std::sqrt(std::max(0.01f, slope * slope - hang.drop * hang.drop)), -s * hang.drop - std::max(0.0f, v - main) * hang.height};
    }
    if (hang.lie == Lie::Over) {
        return {x, (0.5f - v) * hang.height, 0.0f};
    }
    return {x, 0.0f, -v * hang.height};
}

namespace {

Vec clothGusts(const Wind& wind, const Vec& at) {
    Vec out;
    for (const Gust& gust : wind.gusts) {
        const Vec off = at - gust.at;
        const float far = length(off);
        if (far < gust.radius) {
            const float share = std::min(1.0f, 2.0f * (1.0f - far / gust.radius));
            out = out + gust.along * share + (far > 1e-4f ? off * (gust.out * share / far) : Vec{0.0f, 0.0f, gust.out * share});
        }
    }
    return out;
}

}  // namespace

Vec windAt(const Wind& wind, const Vec& at, float time) {
    const float speed = length(wind.velocity);
    if (speed < 1e-3f) {
        return wind.velocity + clothGusts(wind, at);
    }
    const Vec along = wind.velocity * (1.0f / speed);
    const Vec side = unit(Vec{-along.y, along.x, 0.0f});
    // Six eddies from 4 m down to half a metre, carried downwind; the small ones are weaker. Each swings the wind sideways, up
    // and in strength. With a period every one of them goes round a whole number of times in it.
    Vec out = wind.velocity;
    constexpr float kTwoPi = 6.2831853f;
    for (uint32_t n = 0; n < 6; ++n) {
        const float size = 4.2f / std::pow(1.52f, static_cast<float>(n));
        const float k = kTwoPi / size;
        float turns = 0.8f * speed / size;  // a second
        if (wind.period > 0.0f) {
            turns = std::max(1.0f, std::round(turns * wind.period)) / wind.period;
        }
        const float r0 = clothUnit(wind.seed, n * 5U);
        const float r1 = clothUnit(wind.seed, n * 5U + 1U);
        const float r2 = clothUnit(wind.seed, n * 5U + 2U);
        const float lean = (clothUnit(wind.seed, n * 5U + 3U) - 0.5f) * 1.2f;
        const float reach = dot(at, along) + lean * dot(at, side) + 0.35f * lean * at.z;
        const float turn = k * reach - kTwoPi * (time * turns - r0);
        const float strong = wind.eddies * speed * (0.62f / std::sqrt(1.0f + 0.7f * static_cast<float>(n)));
        out = out + side * (strong * std::sin(turn)) + along * (0.55f * strong * std::sin(turn * 1.0f + kTwoPi * r1)) +
              Vec{0.0f, 0.0f, 0.4f * strong * std::sin(turn + kTwoPi * r2)};
    }
    return out + clothGusts(wind, at);
}

bool Sheet::cut(int i, int j, bool down) const {
    const std::vector<uint8_t>& cuts = down ? cutDown_ : cutAcross_;
    return !cuts.empty() && cuts[static_cast<size_t>(at(i, j))] != 0;
}

void Sheet::build(float du, float dv, uint32_t seed, const std::vector<Rip>& rips) {
    du_ = du;
    dv_ = dv;
    const size_t count = static_cast<size_t>(cols_) * static_cast<size_t>(rows_);
    links_.clear();
    bends_.clear();
    cutDown_.assign(count, 0);
    cutAcross_.assign(count, 0);
    // cutDown_ at (i, j): the thread from (i, j) to (i + 1, j) is gone (a rip running down between them).
    for (const Rip& rip : rips) {
        const int lines = rip.down ? cols_ : rows_;
        const int length = rip.down ? rows_ : cols_;
        const int line = std::clamp(static_cast<int>(rip.at * static_cast<float>(lines - 1)), 0, lines - 2);
        for (int n = 0; n < length; ++n) {
            const float t = static_cast<float>(n) / static_cast<float>(length - 1);
            if (t >= rip.from - 1e-4f && t <= rip.to + 1e-4f) {
                if (rip.down) {
                    cutDown_[static_cast<size_t>(at(line, n))] = 1;
                } else {
                    cutAcross_[static_cast<size_t>(at(n, line))] = 1;
                }
            }
        }
    }
    mass_.assign(count, 0.0f);
    const int across = round_ ? cols_ : cols_ - 1;
    for (int j = 0; j < rows_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            const float edgeU = !round_ && (i == 0 || i == cols_ - 1) ? 0.5f : 1.0f;
            const float edgeV = j == 0 || j == rows_ - 1 ? 0.5f : 1.0f;
            mass_[static_cast<size_t>(at(i, j))] = fabric_.weight * du * dv * edgeU * edgeV;
        }
    }
    const auto next = [this](int i) { return i + 1 < cols_ ? i + 1 : i + 1 - cols_; };
    const float skew = std::sqrt(du * du + dv * dv);
    for (int j = 0; j < rows_; ++j) {
        for (int i = 0; i < across; ++i) {
            if (!cut(i, j, true)) {
                links_.push_back({at(i, j), at(next(i), j), du, du / (fabric_.stretch * dv)});
            }
            if (j + 1 < rows_ && !cut(i, j, true) && !cut(i, j + 1, true) && !cut(i, j, false) && !cut(next(i), j, false)) {
                links_.push_back({at(i, j), at(next(i), j + 1), skew, 1.0f / fabric_.shear});
                links_.push_back({at(next(i), j), at(i, j + 1), skew, 1.0f / fabric_.shear});
            }
        }
    }
    for (int j = 0; j + 1 < rows_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            if (!cut(i, j, false)) {
                links_.push_back({at(i, j), at(i, j + 1), dv, dv / (fabric_.stretch * du)});
            }
        }
    }
    // Stiffness against folding, with the creases it was folded away in: lines right across at uneven places, and shorter ones
    // where it was crushed. A crease only says how sharp; which way it goes, the cloth finds out.
    std::vector<float> creaseU(static_cast<size_t>(cols_), 0.0f), creaseV(static_cast<size_t>(rows_), 0.0f);
    for (uint32_t n = 0; n < 5; ++n) {
        const float u = (static_cast<float>(n) + 0.5f + 0.5f * (clothUnit(seed, 100U + n) - 0.5f)) / 5.0f;
        const float strong = 0.5f + 0.5f * clothUnit(seed, 120U + n);
        creaseU[static_cast<size_t>(std::clamp(static_cast<int>(u * static_cast<float>(cols_)), 0, cols_ - 1))] = strong;
        creaseV[static_cast<size_t>(std::clamp(static_cast<int>(u * static_cast<float>(rows_)), 0, rows_ - 1))] = strong;
    }
    const auto crushed = [&](int i, int j, uint32_t way) {
        const uint32_t spot = static_cast<uint32_t>((j / 3) * 131 + i / 3) * 2U + way;
        const float r = clothUnit(seed ^ 0x55aaU, spot);
        return r > 0.62f ? (r - 0.62f) / 0.38f * 0.7f : 0.0f;
    };
    for (int j = 0; j < rows_; ++j) {
        for (int i = 0; i < (round_ ? cols_ : cols_ - 2); ++i) {
            const int m = next(i), e = next(m);
            if (!cut(i, j, true) && !cut(m, j, true)) {
                const float fold = fabric_.crease * std::max(creaseU[static_cast<size_t>(m)], crushed(m, j, 0U));
                bends_.push_back({at(i, j), at(m, j), at(e, j), 0.55f * fold * du, du * du * du / (fabric_.bend * dv)});
            }
        }
    }
    for (int j = 0; j + 2 < rows_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            if (!cut(i, j, false) && !cut(i, j + 1, false)) {
                const float fold = fabric_.crease * std::max(creaseV[static_cast<size_t>(j + 1)], crushed(i, j + 1, 1U));
                bends_.push_back({at(i, j), at(i, j + 1), at(i, j + 2), 0.55f * fold * dv, dv * dv * dv / (fabric_.bend * du)});
            }
        }
    }
    wetNow_ = -1.0f;
}

void Sheet::tether(float du, float dv) {
    // No point gets further from the nearest places it is held than the cloth between them is long: stops a storm stretching it.
    tethers_.clear();
    std::vector<int> pins;
    for (int n = 0; n < cols_ * rows_; ++n) {
        if (held_[static_cast<size_t>(n)]) {
            pins.push_back(n);
        }
    }
    if (pins.empty()) {
        return;
    }
    for (int n = 0; n < cols_ * rows_; ++n) {
        if (held_[static_cast<size_t>(n)]) {
            continue;
        }
        int best[2] = {-1, -1};
        float far[2] = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        for (const int pin : pins) {
            const float a = static_cast<float>(pin % cols_ - n % cols_) * du;
            const float b = static_cast<float>(pin / cols_ - n / cols_) * dv;
            const float d = std::sqrt(a * a + b * b);
            if (d < far[0]) {
                far[1] = far[0];
                best[1] = best[0];
                far[0] = d;
                best[0] = pin;
            } else if (d < far[1]) {
                far[1] = d;
                best[1] = pin;
            }
        }
        for (int k = 0; k < 2; ++k) {
            if (best[k] >= 0) {
                tethers_.push_back({n, best[k], far[k] * kClothMost});
            }
        }
    }
}

void Sheet::hang(const Hang& hang, const Fabric& fabric, int cols, int rows, uint32_t seed) {
    cols_ = std::max(cols, 3);
    rows_ = std::max(rows, 3);
    round_ = false;
    bulky_ = hang.bulky;
    bar_ = hang.lie == Lie::Out && hang.valance > 0.0f ? static_cast<int>(std::lround((1.0f - hang.valance) * static_cast<float>(rows_ - 1))) : 0;
    fabric_ = fabric;
    fit_ = {};
    gravity_ = {0.0f, 0.0f, -9.81f};
    const size_t count = static_cast<size_t>(cols_) * static_cast<size_t>(rows_);
    const float longer = 1.0f + hang.slack;
    const float du = hang.width * (hang.lie == Lie::Down ? 1.0f / std::max(hang.gather, 0.1f) : longer) / static_cast<float>(cols_ - 1);
    const float dv = hang.height * (hang.lie == Lie::Over ? 1.0f : longer) / static_cast<float>(rows_ - 1);
    build(du, dv, seed, hang.rips);
    reachOwn_ = 0.8f * std::min(du, dv);

    // Flat in its frame.
    p_.assign(count, {});
    flat_.assign(count, {});
    const float narrow = hang.width / static_cast<float>(cols_ - 1);
    // Pushed together along its top it stands in pleats: it goes out and back in runs of two to four points, uneven as a hand
    // leaves them, no further from point to point than the cloth is long.
    const float pleat = std::sqrt(std::max(0.0f, du * du - narrow * narrow));
    std::vector<float> pleats(static_cast<size_t>(cols_), 0.0f);
    {
        const bool bEven = hang.gather < 0.8f;
        float way = 1.0f, deep = 1.0f;
        int run = 0;
        uint32_t turnNo = 0;
        for (size_t i = 1; i < pleats.size(); ++i) {
            if (run-- <= 0) {
                way = -way;
                run = bEven ? 1 : 1 + static_cast<int>(3.0f * clothUnit(seed, 300U + turnNo));
                deep = (bEven ? 0.85f : 0.45f) + (bEven ? 0.15f : 0.55f) * clothUnit(seed, 330U + turnNo);
                ++turnNo;
            }
            // Never far from the line it hangs on.
            if (std::fabs(pleats[i - 1] + way * pleat) > 3.0f * pleat) {
                way = -way;
            }
            pleats[i] = pleats[i - 1] + way * pleat * deep;
        }
    }
    for (int j = 0; j < rows_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(cols_ - 1);
            const float v = static_cast<float>(j) / static_cast<float>(rows_ - 1);
            const Vec flat = flatOf(hang, u, v);
            const size_t n = static_cast<size_t>(at(i, j));
            flat_[n] = flat;
            Vec start = flat;
            if (hang.lie == Lie::Down) {
                start.z -= hang.sag * 4.0f * u * (1.0f - u);
                start.y += pleats[static_cast<size_t>(i)];
            }
            const float bump = 0.004f;
            start.y += bump * (clothUnit(seed, 1000U + static_cast<uint32_t>(n)) - 0.5f);
            if (hang.lie != Lie::Down) {
                start.z += bump * (clothUnit(seed, 5000U + static_cast<uint32_t>(n)) - 0.5f);
            }
            p_[n] = start;
        }
    }

    held_.assign(count, 0);
    for (const Hold& hold : hang.holds) {
        const bool upright = hold.side == Side::Left || hold.side == Side::Right;
        const int many = upright ? rows_ : cols_;
        const float size = upright ? hang.height : hang.width;
        const int row = hold.side == Side::Top      ? 0
                        : hold.side == Side::Bottom ? rows_ - 1
                                                    : std::clamp(static_cast<int>(std::lround(hold.at * static_cast<float>(rows_ - 1))), 0, rows_ - 1);
        const int col = hold.side == Side::Left ? 0 : cols_ - 1;
        const auto hold1 = [&](int n) { held_[static_cast<size_t>(upright ? at(col, n) : at(n, row))] = 1; };
        const float span = (hold.to - hold.from) * size;
        if (hold.every <= 0.0f) {
            for (int n = 0; n < many; ++n) {
                const float t = static_cast<float>(n) / static_cast<float>(many - 1);
                if (t >= hold.from - 1e-3f && t <= hold.to + 1e-3f) {
                    hold1(n);
                }
            }
        } else {
            const int gaps = std::max(1, static_cast<int>(std::lround(span / hold.every)));
            for (int k = 0; k <= gaps; ++k) {
                const float t = hold.from + (hold.to - hold.from) * static_cast<float>(k) / static_cast<float>(gaps);
                hold1(std::clamp(static_cast<int>(std::lround(t * static_cast<float>(many - 1))), 0, many - 1));
            }
        }
    }
    if (hang.rod > 0.0f) {
        for (int i = 0; i < cols_; ++i) {
            mass_[static_cast<size_t>(at(i, rows_ - 1))] += hang.rod * du;
        }
    }
    own_ = {};
    if (hang.wall >= 0.0f) {
        own_.planes.push_back({{0.0f, -1.0f, 0.0f}, -hang.wall});
    }
    for (size_t n = 0; n + 1 < hang.boxes.size(); n += 2) {
        own_.boxes.push_back({hang.boxes[n], hang.boxes[n + 1], 0.03f});
    }
    tether(du, dv);
    last_ = p_;
    v_.assign(count, {});
    worn_.clear();
    reach_.clear();
}

void Sheet::wear(const std::vector<Vec>& worn, const std::vector<float>& reach, const Fabric& fabric, int cols, int rows, bool round, const Fit& fit) {
    cols_ = std::max(cols, 3);
    rows_ = std::max(rows, 3);
    round_ = round;
    bulky_ = !round;  // a cape folds over on itself; a sleeve can't
    reachOwn_ = 0.045f;
    fabric_ = fabric;
    fit_ = fit;
    gravity_ = {0.0f, 0.0f, -9.81f};
    const size_t count = static_cast<size_t>(cols_) * static_cast<size_t>(rows_);
    if (worn.size() != count || reach.size() != count) {
        cols_ = rows_ = 0;
        p_.clear();
        return;
    }
    float du = 0.0f, dv = 0.0f;
    const int across = round_ ? cols_ : cols_ - 1;
    for (int j = 0; j < rows_; ++j) {
        for (int i = 0; i < across; ++i) {
            du += distance(worn[static_cast<size_t>(at(i, j))], worn[static_cast<size_t>(at((i + 1) % cols_, j))]);
        }
    }
    for (int j = 0; j + 1 < rows_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            dv += distance(worn[static_cast<size_t>(at(i, j))], worn[static_cast<size_t>(at(i, j + 1))]);
        }
    }
    du = std::max(du / static_cast<float>(across * rows_), 0.005f);
    dv = std::max(dv / static_cast<float>(cols_ * (rows_ - 1)), 0.005f);
    build(du, dv, 1U, {});
    // A garment is cut to its shape: each thread rests as long as it is there, and the folds sewn in stay.
    for (Link& link : links_) {
        link.rest = distance(worn[static_cast<size_t>(link.a)], worn[static_cast<size_t>(link.b)]) * (1.0f + fit.slack);
    }
    for (Bend& bend : bends_) {
        const Vec c = worn[static_cast<size_t>(bend.a)] + worn[static_cast<size_t>(bend.b)] - worn[static_cast<size_t>(bend.m)] * 2.0f;
        bend.rest = length(c) * fit.keep;
    }
    held_.assign(count, 0);
    for (size_t n = 0; n < count; ++n) {
        held_[n] = reach[n] <= 1e-4f ? 1 : 0;
    }
    tethers_.clear();
    p_ = last_ = flat_ = worn_ = wornLast_ = worn;
    reach_ = reach;
    v_.assign(count, {});
    own_ = {};
}

void Sheet::rip(const Rip& rip) {
    if (p_.empty()) {
        return;
    }
    const int lines = rip.down ? cols_ : rows_;
    const int length = rip.down ? rows_ : cols_;
    const int line = std::clamp(static_cast<int>(rip.at * static_cast<float>(lines - 1)), 0, lines - 2);
    bool bNew = false;
    for (int n = 0; n < length; ++n) {
        const float t = static_cast<float>(n) / static_cast<float>(length - 1);
        if (t >= rip.from - 1e-4f && t <= rip.to + 1e-4f) {
            uint8_t& gone = rip.down ? cutDown_[static_cast<size_t>(at(line, n))] : cutAcross_[static_cast<size_t>(at(n, line))];
            bNew = bNew || gone == 0;
            gone = 1;
        }
    }
    if (!bNew) {
        return;
    }
    // Every thread that ran across it lets go, straight or slanting.
    const auto parted = [this, &rip, line](int a, int b) {
        const int alongA = rip.down ? a % cols_ : a / cols_, alongB = rip.down ? b % cols_ : b / cols_;
        const int crossA = rip.down ? a / cols_ : a % cols_, crossB = rip.down ? b / cols_ : b % cols_;
        const int low = std::min(alongA, alongB), high = std::max(alongA, alongB);
        if (low > line || high <= line || high - low > 2) {
            return false;  // high - low > 2: round the back of a round piece, never through here
        }
        const auto gone = [this, &rip, line](int n) { return rip.down ? cut(line, n, true) : cut(n, line, false); };
        return gone(crossA) || gone(crossB);
    };
    links_.erase(std::remove_if(links_.begin(), links_.end(), [&parted](const Link& l) { return parted(l.a, l.b); }), links_.end());
    bends_.erase(std::remove_if(bends_.begin(), bends_.end(), [&parted](const Bend& b) { return parted(b.a, b.b); }), bends_.end());
}

void Sheet::loosen(const std::vector<float>& reach) {
    if (reach.size() != p_.size() || worn_.empty()) {
        return;
    }
    bool bNew = false;
    for (size_t n = 0; n < reach.size(); ++n) {
        const uint8_t held = reach[n] <= 1e-4f ? 1 : 0;
        bNew = bNew || held != held_[n];
        held_[n] = held;
    }
    reach_ = reach;
    if (bNew) {
        inverse_.clear();
    }
}

void Sheet::shift(const Vec& by) {
    for (std::vector<Vec>* points : {&p_, &last_}) {
        for (Vec& p : *points) {
            p = p + by;
        }
    }
}

void Sheet::begin(const std::vector<Vec>& worn) {
    if (worn.size() != worn_.size()) {
        return;
    }
    p_ = last_ = worn_ = wornLast_ = worn;
    v_.assign(p_.size(), {});
}

void Sheet::carry(const std::vector<Vec>& worn) {
    if (worn.size() == worn_.size()) {
        worn_ = worn;
    }
}

void Sheet::place(const std::vector<Vec>& points, const std::vector<Vec>& velocity) {
    if (points.size() != p_.size()) {
        return;
    }
    p_ = last_ = points;
    if (velocity.size() == p_.size()) {
        v_ = velocity;
    } else {
        v_.assign(p_.size(), {});
    }
}

void Sheet::air(float time, const Wind& wind) {
    // The air at every face, once a step: it changes slowly against the cloth.
    const int across = round_ ? cols_ : cols_ - 1;
    air_.resize(p_.size());
    for (int j = 0; j + 1 < rows_; ++j) {
        for (int i = 0; i < across; ++i) {
            const size_t a = static_cast<size_t>(at(i, j)), d = static_cast<size_t>(at((i + 1) % cols_, j + 1));
            air_[a] = windAt(wind, (p_[a] + p_[d]) * 0.5f, time);
        }
    }
}

void Sheet::blow(float h) {
    // Every face is a small sail: the wind it feels is the air against its own movement, pressing along its normal and rubbing.
    const int across = round_ ? cols_ : cols_ - 1;
    const float most = kClothThrow * std::min(du_, dv_);
    for (int j = 0; j + 1 < rows_; ++j) {
        for (int i = 0; i < across; ++i) {
            if (cut(i, j, true) || cut(i, j, false)) {
                continue;
            }
            const int right = (i + 1) % cols_;
            const size_t a = static_cast<size_t>(at(i, j)), b = static_cast<size_t>(at(right, j));
            const size_t c = static_cast<size_t>(at(i, j + 1)), d = static_cast<size_t>(at(right, j + 1));
            const Vec area = cross(p_[d] - p_[a], p_[c] - p_[b]) * 0.5f;
            const float size = length(area);
            if (size < 1e-8f) {
                continue;
            }
            const Vec felt = air_[a] - (v_[a] + v_[b] + v_[c] + v_[d]) * 0.25f;
            const float speed = length(felt);
            const Vec n = area * (1.0f / size);
            const float into = dot(felt, n);
            const float press = 0.5f * kClothAir * size * speed * fabric_.air;
            const Vec force = n * (press * kClothPush * into) + (felt - n * into) * (press * kClothRub);
            // A small light face can only be thrown so hard before the threads could not follow.
            const float throwing = length(force) * 0.25f * (inverse_[a] + inverse_[b] + inverse_[c] + inverse_[d]) * 0.25f;
            const Vec part = force * (0.25f * h / (1.0f + throwing / most));
            for (const size_t k : {a, b, c, d}) {
                v_[k] = v_[k] + part * inverse_[k];
            }
        }
    }
}

void Sheet::collide(const Shapes& shapes) {
    const float gap = fabric_.thickness;
    const auto rest = [](Vec& p, Vec& before, const Vec& out, float deep) {
        p = p + out * deep;
        const Vec slide = p - before;
        const Vec along = slide - out * dot(slide, out);
        p = p - along * kClothGrip;
    };
    for (size_t n = 0; n < p_.size(); ++n) {
        if (held_[n]) {
            continue;
        }
        for (const Plane& plane : shapes.planes) {
            const float deep = plane.offset + gap - dot(p_[n], plane.normal);
            if (deep > 0.0f) {
                rest(p_[n], last_[n], plane.normal, deep);
            }
        }
        for (const Box& box : shapes.boxes) {
            const Vec q = p_[n] - box.middle;
            const Vec inner{std::max(box.half.x - box.round, 0.0f), std::max(box.half.y - box.round, 0.0f), std::max(box.half.z - box.round, 0.0f)};
            const Vec near{std::clamp(q.x, -inner.x, inner.x), std::clamp(q.y, -inner.y, inner.y), std::clamp(q.z, -inner.z, inner.z)};
            const Vec off = q - near;
            const float far = length(off);
            if (far > 1e-6f) {
                if (far < box.round + gap) {
                    rest(p_[n], last_[n], off * (1.0f / far), box.round + gap - far);
                }
            } else {
                // Deep inside: out by the nearest face, never down.
                const float dx = inner.x - std::fabs(q.x), dy = inner.y - std::fabs(q.y), dz = inner.z - q.z;
                if (dz <= dx && dz <= dy) {
                    rest(p_[n], last_[n], {0.0f, 0.0f, 1.0f}, dz + box.round + gap);
                } else if (dx <= dy) {
                    rest(p_[n], last_[n], {q.x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f}, dx + box.round + gap);
                } else {
                    rest(p_[n], last_[n], {0.0f, q.y < 0.0f ? -1.0f : 1.0f, 0.0f}, dy + box.round + gap);
                }
            }
        }
        for (const Lump& lump : shapes.lumps) {
            const Vec off = p_[n] - lump.middle;
            const float h = dot(off, lump.z), a = dot(off, lump.x), b = dot(off, lump.y);
            if (lump.around < 3 || lump.along < 2 || h <= lump.low - gap || h >= lump.high + gap) {
                continue;
            }
            const float far = std::sqrt(a * a + b * b);
            const float turn = std::atan2(b, a) / 6.2831853f;
            const float u = (turn - std::floor(turn)) * static_cast<float>(lump.around);
            const float w = std::clamp((h - lump.low) / std::max(lump.high - lump.low, 1e-4f), 0.0f, 1.0f) * static_cast<float>(lump.along - 1);
            const int i = std::min(static_cast<int>(u), lump.around - 1), k = std::min(static_cast<int>(w), lump.along - 2);
            const auto out = [&lump](int x, int y) { return lump.radius[static_cast<size_t>(y * lump.around + x % lump.around)]; };
            const float fu = u - static_cast<float>(i), fw = w - static_cast<float>(k);
            const float r = (out(i, k) * (1.0f - fu) + out(i + 1, k) * fu) * (1.0f - fw) + (out(i, k + 1) * (1.0f - fu) + out(i + 1, k + 1) * fu) * fw + gap;
            if (far >= r) {
                continue;
            }
            // Out by the side or over the end, whichever is nearer.
            const float side = r - far, up = lump.high + gap - h, down = h - lump.low + gap;
            if (side <= std::min(up, down) || far > 0.6f * r) {
                const Vec way = far > 1e-5f ? (lump.x * a + lump.y * b) * (1.0f / far) : lump.x;
                rest(p_[n], last_[n], way, std::min(side, std::max(0.012f, 0.35f * side)));
            } else {
                rest(p_[n], last_[n], lump.z * (up < down ? 1.0f : -1.0f), std::min(up, down));
            }
        }
        for (const Capsule& capsule : shapes.capsules) {
            const Vec bone = capsule.b - capsule.a;
            const float size = dot(bone, bone);
            const float t = size > 1e-8f ? std::clamp(dot(p_[n] - capsule.a, bone) / size, 0.0f, 1.0f) : 0.0f;
            const Vec off = p_[n] - (capsule.a + bone * t);
            const float r = capsule.ra + (capsule.rb - capsule.ra) * t + gap;
            const float far2 = dot(off, off);
            if (far2 < r * r) {
                const float far = std::sqrt(far2);
                rest(p_[n], last_[n], far > 1e-5f ? off * (1.0f / far) : Vec{0.0f, -1.0f, 0.0f}, r - far);
            }
        }
    }
}

void Sheet::sweep(const std::vector<Capsule>& from, const std::vector<Capsule>& to, float before, float share) {
    const float gap = fabric_.thickness;
    // (Row by row, only what a body reaches in this step at all: most of a cape it doesn't. Points move little in between.)
    const size_t wide = static_cast<size_t>(cols_);
    low_.resize(static_cast<size_t>(rows_));
    high_.resize(low_.size());
    for (size_t j = 0; j < low_.size(); ++j) {
        Vec low = p_[j * wide], high = low;
        for (size_t i = 1; i < wide; ++i) {
            const Vec& p = p_[j * wide + i];
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        low_[j] = low;
        high_[j] = high;
    }
    backwards_ = !backwards_;  // where two meet neither has the last word
    for (size_t k = 0; k < to.size(); ++k) {
        const size_t c = backwards_ ? to.size() - 1 - k : k;
        const Vec a = mix(from[c].a, to[c].a, share), b = mix(from[c].b, to[c].b, share);
        const Vec a0 = mix(from[c].a, to[c].a, before), b0 = mix(from[c].b, to[c].b, before);
        const float ra = to[c].ra + gap, rb = to[c].rb + gap, most = std::max(ra, rb);
        const Vec least{std::min(a.x, b.x) - most, std::min(a.y, b.y) - most, std::min(a.z, b.z) - most};
        const Vec greatest{std::max(a.x, b.x) + most, std::max(a.y, b.y) + most, std::max(a.z, b.z) + most};
        const Vec bone = b - a;
        const float size = dot(bone, bone);
        for (size_t n = 0; n < p_.size(); ++n) {
            const size_t j = n / wide;
            if (n % wide == 0 && (greatest.x < low_[j].x || least.x > high_[j].x || greatest.y < low_[j].y || least.y > high_[j].y || greatest.z < low_[j].z || least.z > high_[j].z)) {
                n += wide - 1;
                continue;
            }
            if (held_[n]) {
                continue;
            }
            const float t = size > 1e-8f ? std::clamp(dot(p_[n] - a, bone) / size, 0.0f, 1.0f) : 0.0f;
            const Vec on = a + bone * t, off = p_[n] - on;
            const float r = ra + (rb - ra) * t, far2 = dot(off, off);
            if (far2 >= r * r) {
                continue;
            }
            // Out on the side it was on when the body came: a fast arm takes it along instead of passing through.
            const Vec was = last_[n] - mix(a0, b0, t);
            const float far = std::sqrt(far2);
            const Vec out = far > 0.5f * r ? off * (1.0f / far) : unit(off + was);
            p_[n] = on + out * r;
            const Vec slide = p_[n] - last_[n] - (on - mix(a0, b0, t));
            // It drags as hard as it is pressed on: what only lies there slides down until it hangs.
            const Vec drag = slide - out * dot(slide, out);
            const float dragged = length(drag);
            p_[n] = p_[n] - drag * std::min(0.6f * kClothGrip, kClothDrag * (r - far) / std::max(dragged, 1e-7f));
            // Put out of a body it goes on with that body, not faster: or whatever it was deep in would throw it across the field.
            last_[n] = last_[n] + out * std::max(0.0f, dot(slide, out));
        }
    }
}

void Sheet::press(float share) {
    // The body under a worn cloth: no point goes further in than the room there is, and what lies on it drags.
    for (size_t n = 0; n < p_.size(); ++n) {
        if (held_[n]) {
            continue;
        }
        const Vec move = (worn_[n] - wornLast_[n]) * share;
        const Vec off = p_[n] - (wornLast_[n] + move);
        const float deep = -fit_.inner - dot(off, outward_[n]);
        if (deep > 0.0f && reach_[n] < kClothSnug) {
            p_[n] = p_[n] + outward_[n] * deep;
            // Against the body as it moves.
            const Vec slide = p_[n] - last_[n] - (worn_[n] - wornLast_[n]) * pressStep_;
            p_[n] = p_[n] - (slide - outward_[n] * dot(slide, outward_[n])) * (0.35f * kClothGrip);
        }
    }
}

void Sheet::knock(const Vec& at, const Vec& speed, float radius) {
    if (radius <= 0.0f) {
        return;
    }
    for (size_t n = 0; n < p_.size(); ++n) {
        const float far = distance(p_[n], at);
        if (!held_[n] && far < radius) {
            const float share = 1.0f - far / radius;
            v_[n] = v_[n] + speed * (share * share * (3.0f - 2.0f * share));
        }
    }
}

void Sheet::calm(float share) {
    for (Vec& v : v_) {
        v = v * (1.0f - share);
    }
}

float Sheet::fastest() const {
    float most = 0.0f;
    for (size_t n = 0; n < v_.size(); ++n) {
        most = held_[n] ? most : std::max(most, dot(v_[n], v_[n]));
    }
    return std::sqrt(most);
}

void Sheet::apart() {
    // Keeps layers of the same cloth from passing through one another: points too near that aren't neighbours push apart.
    const float r = reachOwn_;
    const size_t count = p_.size();
    const size_t buckets = 2048;
    std::vector<int> head(buckets, -1), next(count, -1);
    const auto cell = [r](float x) { return static_cast<int>(std::floor(x / r)); };
    const auto bucket = [](int x, int y, int z) {
        return static_cast<size_t>((static_cast<uint32_t>(x) * 73856093U ^ static_cast<uint32_t>(y) * 19349663U ^ static_cast<uint32_t>(z) * 83492791U) & 2047U);
    };
    for (size_t n = 0; n < count; ++n) {
        const size_t k = bucket(cell(p_[n].x), cell(p_[n].y), cell(p_[n].z));
        next[n] = head[k];
        head[k] = static_cast<int>(n);
    }
    for (size_t n = 0; n < count; ++n) {
        const int cx = cell(p_[n].x), cy = cell(p_[n].y), cz = cell(p_[n].z);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    for (int m = head[bucket(cx + dx, cy + dy, cz + dz)]; m >= 0; m = next[static_cast<size_t>(m)]) {
                        if (m <= static_cast<int>(n)) {
                            continue;
                        }
                        const int ni = static_cast<int>(n);
                        if (std::abs(m % cols_ - ni % cols_) <= 2 && std::abs(m / cols_ - ni / cols_) <= 2) {
                            continue;
                        }
                        const size_t o = static_cast<size_t>(m);
                        const Vec off = p_[o] - p_[n];
                        const float far2 = dot(off, off);
                        const float w = inverse_[n] + inverse_[o];
                        if (far2 >= r * r || far2 < 1e-12f || w <= 0.0f) {
                            continue;
                        }
                        const float far = std::sqrt(far2);
                        const Vec push = off * (0.5f * (r - far) / (far * w));
                        p_[n] = p_[n] - push * inverse_[n];
                        p_[o] = p_[o] + push * inverse_[o];
                    }
                }
            }
        }
    }
}

// What hangs free past an awning's bar never goes through its roof: blown up in front it stops over the bar, blown in from
// the front it stays below.
void Sheet::under() {
    const float clear = fabric_.thickness + 0.004f;
    for (int i = 0; i < cols_; ++i) {
        const Vec bar = p_[static_cast<size_t>(at(i, bar_))];
        // How far the roof bellies out over the bar, here and in the threads beside.
        float front = bar.y;
        for (int c = std::max(i - 1, 0); c <= std::min(i + 1, cols_ - 1); ++c) {
            for (int k = std::max(bar_ - 8, 0); k < bar_; ++k) {
                front = std::min(front, p_[static_cast<size_t>(at(c, k))].y);
            }
        }
        for (int j = bar_ + 1; j < rows_; ++j) {
            const size_t n = static_cast<size_t>(at(i, j));
            Vec& p = p_[n];
            if (held_[n] || p.y <= front - clear) {
                continue;
            }
            if (p.y <= bar.y + 0.5f * dv_ && p.z > bar.z && last_[n].z > bar.z - clear) {
                p.y = front - clear;
                continue;
            }
            if (p.y <= bar.y) {
                continue;
            }
            float roof = p_[static_cast<size_t>(at(i, 0))].z;
            for (int k = bar_; k > 0; --k) {
                const Vec& low = p_[static_cast<size_t>(at(i, k))];
                const Vec& high = p_[static_cast<size_t>(at(i, k - 1))];
                if (p.y <= high.y) {
                    roof = low.z + (high.z - low.z) * std::clamp((p.y - low.y) / std::max(high.y - low.y, 1e-4f), 0.0f, 1.0f);
                    break;
                }
            }
            p.z = std::min(p.z, roof - clear);
        }
    }
}

void Sheet::step(float seconds, float time, const Wind& wind, const Shapes& shapes, float wet, int substeps, const std::vector<Capsule>* was) {
    if (p_.empty() || seconds <= 0.0f) {
        return;
    }
    substeps = std::max(substeps, 1);
    const float soaked = 1.0f + fabric_.soak * std::clamp(wet, 0.0f, 1.0f);
    if (std::fabs(soaked - wetNow_) > 1e-4f || inverse_.size() != p_.size()) {
        inverse_.assign(p_.size(), 0.0f);
        for (size_t n = 0; n < p_.size(); ++n) {
            inverse_[n] = held_[n] ? 0.0f : 1.0f / (mass_[n] * soaked);
        }
        wetNow_ = soaked;
    }
    const float h = seconds / static_cast<float>(substeps);
    const bool bWorn = !worn_.empty();
    // (A cape rubs on what it lies on and on itself.)
    const float still = 1.0f / (1.0f + (bWorn && !round_ ? 0.9f : 0.35f) * h);
    if (bWorn && fit_.inner >= 0.0f) {
        // Which way is out of the body, where it is carried.
        outward_.resize(p_.size());
        for (int j = 0; j < rows_; ++j) {
            for (int i = 0; i < cols_; ++i) {
                const int left = i > 0 ? i - 1 : (round_ ? cols_ - 1 : 0), right = i + 1 < cols_ ? i + 1 : (round_ ? 0 : i);
                const Vec across = worn_[static_cast<size_t>(at(right, j))] - worn_[static_cast<size_t>(at(left, j))];
                const Vec up = worn_[static_cast<size_t>(at(i, std::max(j - 1, 0)))] - worn_[static_cast<size_t>(at(i, std::min(j + 1, rows_ - 1)))];
                outward_[static_cast<size_t>(at(i, j))] = unit(cross(across, up));
            }
        }
    }
    // Swept bodies go one by one from where they were; what else there is stops it after them.
    const bool bSweep = was && was->size() == shapes.capsules.size();
    Shapes rest;
    if (bSweep) {
        rest.planes = shapes.planes;
        rest.boxes = shapes.boxes;
        rest.lumps = shapes.lumps;
    }
    air(time + 0.5f * seconds, wind);
    for (int s = 0; s < substeps; ++s) {
        if ((s & 1) == 0) {
            blow(s + 1 < substeps ? 2.0f * h : h);
        }
        const float share = static_cast<float>(s + 1) / static_cast<float>(substeps);
        pressStep_ = 1.0f / static_cast<float>(substeps);
        for (size_t n = 0; n < p_.size(); ++n) {
            last_[n] = p_[n];
            if (held_[n]) {
                if (bWorn) {
                    p_[n] = wornLast_[n] + (worn_[n] - wornLast_[n]) * share;
                }
                continue;
            }
            v_[n] = v_[n] + gravity_ * h;
            const float speed = length(v_[n]);
            if (speed > kClothFastest) {
                v_[n] = v_[n] * (kClothFastest / speed);
            }
            p_[n] = p_[n] + v_[n] * h;
        }
        const float hh = 1.0f / (h * h);
        const auto pull = [this, hh](const Link& link) {
            const size_t a = static_cast<size_t>(link.a), b = static_cast<size_t>(link.b);
            const float w = inverse_[a] + inverse_[b];
            const Vec off = p_[b] - p_[a];
            const float far = length(off);
            if (w > 0.0f && far > 1e-7f) {
                const Vec move = off * ((far - link.rest) / (far * (w + link.give * hh)));
                p_[a] = p_[a] + move * inverse_[a];
                p_[b] = p_[b] - move * inverse_[b];
            }
        };
        std::for_each(links_.begin(), links_.end(), pull);
        for (const Bend& bend : bends_) {
            const size_t a = static_cast<size_t>(bend.a), m = static_cast<size_t>(bend.m), b = static_cast<size_t>(bend.b);
            const Vec c = p_[a] + p_[b] - p_[m] * 2.0f;
            const float far = length(c);
            const float w = inverse_[a] + inverse_[b] + 4.0f * inverse_[m];
            if (w <= 0.0f || far < 1e-6f) {
                continue;
            }
            const Vec move = c * ((far - bend.rest) / (far * (w + bend.give * hh)));
            p_[a] = p_[a] - move * inverse_[a];
            p_[b] = p_[b] - move * inverse_[b];
            p_[m] = p_[m] + move * (2.0f * inverse_[m]);
        }
        // Once more, the other way: threads hardly stretch, however hard it blows.
        std::for_each(links_.rbegin(), links_.rend(), pull);
        for (const Tether& t : tethers_) {
            const size_t n = static_cast<size_t>(t.point);
            const Vec off = p_[n] - p_[static_cast<size_t>(t.pin)];
            const float far2 = dot(off, off);
            if (far2 > t.most * t.most) {
                p_[n] = p_[static_cast<size_t>(t.pin)] + off * (t.most / std::sqrt(far2));
            }
        }
        if (bWorn) {
            for (size_t n = 0; n < p_.size(); ++n) {
                if (!held_[n]) {
                    const Vec home = wornLast_[n] + (worn_[n] - wornLast_[n]) * share;
                    const Vec off = p_[n] - home;
                    const float far = length(off);
                    if (far > reach_[n]) {
                        p_[n] = home + off * (reach_[n] / far);
                        if (!round_) {
                            // The yoke of a cape hangs from its seam: at the end of its play it goes with the body and doesn't swing about there.
                            const Vec slide = p_[n] - last_[n] - (worn_[n] - wornLast_[n]) * pressStep_;
                            p_[n] = p_[n] - slide * kClothGrip;
                        }
                    }
                }
            }
            if (fit_.inner >= 0.0f) {
                press(share);
            }
        }
        if (bulky_ && (s & (bWorn ? 3 : 1)) == 1) {
            apart();
        }
        if (bar_ > 0) {
            under();
        }
        collide(own_);
        if (bSweep) {
            sweep(*was, shapes.capsules, share - 1.0f / static_cast<float>(substeps), share);
        }
        collide(bSweep ? rest : shapes);
        for (size_t n = 0; n < p_.size(); ++n) {
            v_[n] = (p_[n] - last_[n]) * (still / h);
        }
    }
    if (bWorn) {
        wornLast_ = worn_;
    }
}

void Sheet::tie(float z) {
    for (size_t n = 0; n < p_.size(); ++n) {
        if (std::fabs(p_[n].z - z) < 0.6f * dv_) {
            held_[n] = 1;
            v_[n] = {};
        }
    }
    inverse_.clear();
    tether(du_, dv_);
}

std::vector<Vec> Sheet::normals() const {
    std::vector<Vec> out(p_.size());
    for (int j = 0; j < rows_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            const int left = i > 0 ? (cut(i - 1, j, true) ? i : i - 1) : (round_ ? cols_ - 1 : 0);
            const int right = i + 1 < cols_ ? (cut(i, j, true) ? i : i + 1) : (round_ ? 0 : i);
            const int up = j > 0 ? j - 1 : 0;
            const int down = std::min(j + 1, rows_ - 1);
            const Vec across = p_[static_cast<size_t>(at(right, j))] - p_[static_cast<size_t>(at(left, j))];
            const Vec along = p_[static_cast<size_t>(at(i, down))] - p_[static_cast<size_t>(at(i, up))];
            // Towards the front (-y) of a piece hanging flat; up for one laid out.
            out[static_cast<size_t>(at(i, j))] = unit(cross(along, across) * -1.0f);
        }
    }
    return out;
}

float Sheet::worstStretch(float share) const {
    std::vector<float> all;
    all.reserve(links_.size());
    for (const Link& link : links_) {
        const bool bHeld = held_[static_cast<size_t>(link.a)] && held_[static_cast<size_t>(link.b)];
        if (link.give < 0.5f / fabric_.shear && !bHeld) {  // threads, not the skew links
            all.push_back(distance(p_[static_cast<size_t>(link.a)], p_[static_cast<size_t>(link.b)]) / link.rest);
        }
    }
    if (all.empty()) {
        return 1.0f;
    }
    const auto spot = all.begin() + static_cast<std::ptrdiff_t>(static_cast<float>(all.size() - 1) * std::clamp(share, 0.0f, 1.0f));
    std::nth_element(all.begin(), spot, all.end());
    return std::max(1.0f, *spot);
}

std::vector<float> Sheet::strain() const {
    std::vector<float> out(p_.size(), 0.0f);
    for (const Link& link : links_) {
        if (link.give < 0.5f / fabric_.shear) {
            const float pull = std::max(0.0f, distance(p_[static_cast<size_t>(link.a)], p_[static_cast<size_t>(link.b)]) / link.rest - 1.0f) * fabric_.stretch;
            out[static_cast<size_t>(link.a)] = std::max(out[static_cast<size_t>(link.a)], pull);
            out[static_cast<size_t>(link.b)] = std::max(out[static_cast<size_t>(link.b)], pull);
        }
    }
    return out;
}

const Fabric* Rules::fabric(const std::string& name) const {
    for (const Fabric& f : fabrics) {
        if (f.name == name) {
            return &f;
        }
    }
    return nullptr;
}

int Rules::hang(const std::string& name) const {
    for (size_t n = 0; n < hangs.size(); ++n) {
        if (hangs[n].name == name) {
            return static_cast<int>(n);
        }
    }
    return -1;
}

}  // namespace colony::cloth
