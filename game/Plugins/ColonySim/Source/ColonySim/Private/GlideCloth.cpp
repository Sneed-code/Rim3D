#include "ColonySim/GlideCloth.h"

#include "ColonySim/ClothVec.h"

#include <algorithm>
#include <cmath>

namespace colony::cloth {

namespace {

constexpr float kSailStep = 1.0f / 60.0f;
constexpr int kSailSubsteps = 8;
constexpr float kSailSettle = 0.7f;     // seconds the real cloth goes on once it is all open
constexpr float kSailEase = 0.45f;      // and gives way to the ripple in
constexpr float kSailRipping = 2.2f;    // chords a second a rip runs
constexpr int kSailTears = 5;
constexpr int kSailGores = 28;          // tools/gliders/model.py
constexpr float kSailPi = 3.14159265f;
constexpr float kSailVanish = 0.86f;    // from here on it goes into the bag

float sailSmooth(float x, float a, float b) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float sailUnit(uint32_t seed, uint32_t n) {
    uint32_t x = seed * 0x9e3779b9U + n * 0x85ebca6bU + 29U;
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return static_cast<float>(x & 0xffffffU) / 16777216.0f;
}

}  // namespace

float foldSeconds(SailKind kind) { return kind == SailKind::Poled ? 1.0f : kind == SailKind::Wing ? 3.8f : 4.4f; }

FoldPose foldPose(SailKind kind, float part) {
    FoldPose out;
    if (kind == SailKind::Poled) {
        const float t = sailSmooth(part, 0.0f, 0.65f);
        out.span = 1.0f - 0.90f * t;
        out.high = 1.0f - 0.45f * t;
        out.down = 0.75f * sailSmooth(part, 0.05f, 0.8f);
        out.tip = 48.0f * sailSmooth(part, 0.1f, 0.75f);
    } else {
        out.gather = sailSmooth(part, 0.76f, 0.95f);
    }
    return out;
}

Vec Sail::placed(const Vec& rest, const SailPose& pose) const {
    return pose.across * (rest.x * pose.span) + pose.ahead * (rest.y * pose.chord) + pose.up * (rest.z * pose.high);
}

Vec Sail::coarseRest(int i, int j) const {
    const float a = static_cast<float>(i) / static_cast<float>(rest_.kind == SailKind::Round ? cols_ : cols_ - 1) * static_cast<float>(rest_.rows - 1);
    const float b = static_cast<float>(j) / static_cast<float>(lines_ - 1) * static_cast<float>(rest_.columns - 1);
    const int a0 = std::clamp(static_cast<int>(a), 0, rest_.rows - 2), b0 = std::clamp(static_cast<int>(b), 0, rest_.columns - 2);
    const auto at = [this](int row, int column) { return rest_.points[static_cast<size_t>(row * rest_.columns + column)]; };
    const float fa = a - static_cast<float>(a0), fb = b - static_cast<float>(b0);
    return mix(mix(at(a0, b0), at(a0, b0 + 1), fb), mix(at(a0 + 1, b0), at(a0 + 1, b0 + 1), fb), fa);
}

std::vector<Vec> Sail::coarseWorn(const SailPose& pose) const {
    std::vector<Vec> out(static_cast<size_t>(cols_ * lines_));
    for (int j = 0; j < lines_; ++j) {
        for (int i = 0; i < cols_; ++i) {
            out[static_cast<size_t>(j * cols_ + i)] = placed(coarseRest(i, j), pose);
        }
    }
    return out;
}

// How loose the cloth is at a point: 0 where it is held (its front edge, its seams' ends) to 1 at its free edge.
float Sail::looseAt(float along, float back) const {
    if (rest_.kind == SailKind::Round) {
        return back * back * back;  // the skirt
    }
    if (rest_.kind == SailKind::Wing) {
        const float off = std::fabs(back - 0.49f) / 0.51f;
        return off * off * off;  // the back edge, top and belly
    }
    return std::pow(back, 1.6f) * (0.55f + 0.45f * std::fabs(std::sin(kSailPi * std::fabs(along * 2.0f - 1.0f) * 2.0f)));
}

std::vector<float> Sail::reaches(float loose) const {
    std::vector<float> out(static_cast<size_t>(cols_ * lines_));
    for (int j = 0; j < lines_; ++j) {
        const float back = static_cast<float>(j) / static_cast<float>(lines_ - 1);
        for (int i = 0; i < cols_; ++i) {
            const float along = static_cast<float>(i) / static_cast<float>(rest_.kind == SailKind::Round ? cols_ : cols_ - 1);
            float reach = 0.04f + 0.16f * looseAt(along, back);
            float hold = 1.0f;  // how much of the looseness it gets
            if (rest_.kind == SailKind::Poled) {
                bool tied = j == 0;
                for (const float batten : rest_.battens) {
                    tied = tied || static_cast<int>(std::lround(batten * static_cast<float>(cols_ - 1))) == i;
                }
                hold = tied ? 0.0f : 1.0f;
            } else if (rest_.kind == SailKind::Wing) {
                bool line = false;
                for (const float loop : {0.575f, 0.70f, 0.84f}) {
                    line = line || static_cast<int>(std::lround(loop * static_cast<float>(lines_ - 1))) == j;
                }
                hold = line && std::abs(i - (cols_ - 1) / 2) % 2 == 1 ? 0.0f : 1.0f;
                reach *= 0.7f;
            } else if (j == lines_ - 1 && i % 2 == 0) {
                hold = 0.03f;  // where the lines pull
            }
            // A torn edge has nothing beside it to hold it back.
            for (const Tear& tear : tears_) {
                const bool torn = tear.top ? back <= tear.now + 0.02f : back >= 1.0f - tear.now - 0.02f;
                const int off = i <= tear.line ? tear.line - i : i - tear.line - 1;
                if (tear.now > 0.0f && torn && off < 4) {
                    const float deep = tear.top ? tear.now - back : back - (1.0f - tear.now);
                    reach += std::max(deep, 0.0f) * 0.9f * (1.0f - 0.25f * static_cast<float>(off));
                }
            }
            out[static_cast<size_t>(j * cols_ + i)] = hold * (reach + (3.5f - reach) * loose);
        }
    }
    return out;
}

void Sail::start(const SailRest& rest, const Fabric& fabric, uint32_t seed) {
    *this = Sail();
    if (!rest.valid()) {
        return;
    }
    rest_ = rest;
    fabric_ = fabric;
    seed_ = seed;
    cols_ = rest.kind == SailKind::Poled ? 41 : rest.kind == SailKind::Wing ? 25 : 2 * kSailGores;
    lines_ = rest.kind == SailKind::Poled ? 13 : rest.kind == SailKind::Wing ? 25 : 11;
    clock_ = 20.0f * sailUnit(seed, 1);
    // Where it would tear: the middles between what holds it, a few of them, the first where it is loosest.
    std::vector<float> spots;
    if (rest.kind == SailKind::Poled && rest.battens.size() >= 2) {
        for (size_t n = 0; n + 1 < rest.battens.size(); ++n) {
            spots.push_back(0.5f * (rest.battens[n] + rest.battens[n + 1]));
        }
    } else {
        for (int n = 0; n < 12; ++n) {
            spots.push_back((static_cast<float>(n) + 0.5f) / 12.0f);
        }
    }
    for (int n = 0; n < kSailTears && !spots.empty(); ++n) {
        const uint32_t draw = 10U + 7U * static_cast<uint32_t>(n);
        const size_t pick = std::min(static_cast<size_t>(sailUnit(seed, draw) * static_cast<float>(spots.size())), spots.size() - 1);
        Tear tear;
        const int around = rest.kind == SailKind::Round ? cols_ : cols_ - 1;
        tear.line = std::clamp(static_cast<int>(spots[pick] * static_cast<float>(around)), 1, cols_ - 3);
        tear.at = (static_cast<float>(tear.line) + 0.5f) / static_cast<float>(around);
        tear.row = std::clamp(static_cast<int>(tear.at * static_cast<float>(rest.rows - 1)), 1, rest.rows - 3);
        tear.most = 0.40f + 0.42f * sailUnit(seed, draw + 1U);
        tear.top = rest.kind == SailKind::Wing;
        if (tear.top) {
            tear.most *= 0.48f;  // the top is the first half of the way round
        }
        tear.after = 0.17f * static_cast<float>(n);
        tears_.push_back(tear);
        spots.erase(spots.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    const size_t grid = static_cast<size_t>(rest.rows * rest.columns);
    const size_t all = grid + tears_.size() * 2U * static_cast<size_t>(rest.columns);
    out_.assign(all, {});
    normal_.assign(all, {0.0f, 0.0f, 1.0f});
    source_.resize(all);
    aside_.assign(all, 0.0f);
    half_.assign(all, 0);
    for (size_t n = 0; n < grid; ++n) {
        source_[n] = static_cast<int>(n);
    }
    size_t next = grid;
    for (const Tear& tear : tears_) {
        for (int side = 0; side < 2; ++side) {
            for (int c = 0; c < rest.columns; ++c) {
                source_[next] = tear.row * rest.columns + c;
                aside_[next] = 0.5f + 0.64f * (sailUnit(seed, 900U + static_cast<uint32_t>(tear.row * 64 + c)) - 0.5f);  // threads never break in line
                half_[next] = static_cast<uint8_t>(side + 1);
                ++next;
            }
        }
    }
    shape();
}

bool Sail::gone(const Tear& tear, int column) const {
    const float back = static_cast<float>(column) / static_cast<float>(rest_.columns - 1);
    return tear.now > 0.0f && (tear.top ? back <= tear.now : back >= 1.0f - tear.now);
}

void Sail::shape() {
    const int rows = rest_.rows, columns = rest_.columns;
    const int grid = rows * columns;
    triangles_.clear();
    const auto quad = [this](int a, int b, int c, int d) {
        for (const int n : {a, b, c, c, b, d}) {
            triangles_.push_back(n);
        }
    };
    for (int i = 0; i + 1 < rows; ++i) {
        for (int j = 0; j + 1 < columns; ++j) {
            const int a = i * columns + j;
            int edge = -1;
            for (size_t t = 0; t < tears_.size(); ++t) {
                if (tears_[t].row == i && (gone(tears_[t], j) || gone(tears_[t], j + 1))) {
                    edge = grid + static_cast<int>(t) * 2 * columns + j;
                }
            }
            if (edge < 0) {
                quad(a, a + 1, a + columns, a + columns + 1);
            } else {
                quad(a, a + 1, edge, edge + 1);
                quad(edge + columns, edge + columns + 1, a + columns, a + columns + 1);
            }
        }
    }
    ++version_;
}

void Sail::tear(const SailPose& pose) {
    bool bNew = false;
    rips_.clear();
    for (Tear& tear : tears_) {
        const float past = pose.torn - tear.after;
        const float want = past > 0.0f ? tear.most * std::clamp(0.35f + past / 0.3f, 0.0f, 1.0f) : 0.0f;
        if (want > tear.now + 1e-4f) {
            // It runs: at once when it was torn before it was opened.
            const float was = tear.now;
            tear.now = sheet_ ? std::min(want, tear.now + kSailRipping * pose.seconds) : want;
            const float cell = 1.0f / static_cast<float>(rest_.columns - 1);
            bNew = bNew || static_cast<int>(was / cell) != static_cast<int>(tear.now / cell) || was <= 0.0f;
        }
        if (tear.now > 0.0f) {
            const float at = (static_cast<float>(tear.line) + 0.25f) / static_cast<float>(cols_ - 1);
            rips_.push_back({true, at, tear.top ? 0.0f : 1.0f - tear.now, tear.top ? tear.now : 1.0f});
            if (sheet_) {
                sheet_->rip(rips_.back());
            }
        }
    }
    if (bNew) {
        shape();
        if (sheet_ && !down_) {
            sheet_->loosen(reaches(0.0f));
        }
    }
}

void Sail::wake(const SailPose& pose, float open) {
    // At its full size, so its threads are as long as they are; then carried to where its frame is now.
    SailPose full = pose;
    full.span = full.chord = full.high = 1.0f;
    const std::vector<Vec> wide = coarseWorn(full);
    std::vector<Vec> now = coarseWorn(pose);
    sheet_ = std::make_unique<Sheet>();
    sheet_->wear(wide, reaches(1.0f - sailSmooth(open, 0.35f, 1.0f)), fabric_, cols_, lines_, rest_.kind == SailKind::Round);
    sheet_->carry(now);
    sheet_->step(1e-4f, 0.0f, {}, {}, 0.0f, 1);
    if (pose.span < 0.98f) {
        // Folded up between its poles: every other thread hangs down (or in, round a parachute), as far as it is long.
        for (int j = 0; j < lines_; ++j) {
            for (int i = 0; i < cols_; ++i) {
                const size_t n = static_cast<size_t>(j * cols_ + i);
                const size_t o = static_cast<size_t>(j * cols_ + (i + 1 < cols_ ? i + 1 : i - 1));
                const float whole = distance(wide[n], wide[o]), narrow = distance(now[n], now[o]);
                const float deep = 0.9f * std::sqrt(std::max(0.0f, whole * whole - narrow * narrow));
                if (i % 2 == 1 && !sheet_->held()[n]) {
                    const Vec in = rest_.kind == SailKind::Round ? unit(pose.up * dot(now[n], pose.up) - now[n]) : pose.up * -1.0f;
                    now[n] = now[n] + in * (deep * (0.8f + 0.2f * sailUnit(seed_, 200U + static_cast<uint32_t>(i))));
                }
            }
        }
    }
    sheet_->place(now, {});
    over_ = 0.0f;
    rips_.clear();
    for (const Tear& tear : tears_) {
        if (tear.now > 0.0f) {
            sheet_->rip({true, (static_cast<float>(tear.line) + 0.25f) / static_cast<float>(cols_ - 1), tear.top ? 0.0f : 1.0f - tear.now, tear.top ? tear.now : 1.0f});
        }
    }
}

void Sail::run(const SailPose& pose, const Shapes& shapes) {
    Wind wind;
    wind.velocity = pose.air;
    wind.eddies = 0.30f;
    wind.seed = seed_;
    over_ = std::min(over_ + pose.seconds, 3.0f * kSailStep);
    while (over_ >= kSailStep) {
        over_ -= kSailStep;
        sheet_->step(kSailStep, clock_, wind, shapes, 0.0f, kSailSubsteps);
    }
}

void Sail::fly(const SailPose& pose, float open) {
    if (!rest_.valid()) {
        return;
    }
    clock_ += pose.seconds;
    down_ = false;
    settled_ = open >= 0.999f ? settled_ + pose.seconds : 0.0f;
    const bool opening = settled_ < kSailSettle;
    const bool want = pose.real && (opening || pose.torn > 0.0f);
    if (want && !sheet_) {
        wake(pose, open);
        share_ = opening && open < 0.98f ? 1.0f : 0.01f;
    }
    tear(pose);
    share_ = std::clamp(share_ + (want ? pose.seconds / 0.2f : -pose.seconds / kSailEase), 0.0f, 1.0f);
    if (share_ <= 0.0f) {
        sheet_.reset();
    }
    if (sheet_) {
        if (opening) {
            sheet_->loosen(reaches(1.0f - sailSmooth(open, 0.35f, 1.0f)));
        }
        atRest_ = coarseWorn(pose);
        sheet_->carry(atRest_);
        run(pose, {});
    }
    draw(pose);
}

void Sail::fold(const SailPose& pose, float part) {
    if (!rest_.valid()) {
        return;
    }
    clock_ += pose.seconds;
    const bool lines = rest_.kind != SailKind::Poled;
    if (pose.real && !sheet_) {
        wake(pose, 1.0f);
    }
    share_ = sheet_ ? std::min(1.0f, share_ + pose.seconds / 0.12f) : 0.0f;
    if (sheet_) {
        const float gather = foldPose(rest_.kind, part).gather;
        std::vector<float> reach = reaches(1.0f);
        atRest_ = coarseWorn(pose);
        std::vector<Vec> worn = atRest_;
        if (lines) {
            // Its lines have gone slack: no point gets further from the hands than they are long, and in the end they are hauled in.
            for (size_t n = 0; n < reach.size(); ++n) {
                reach[n] = length(worn[n]) * 1.03f * (1.0f - gather) + 0.16f * gather;
                worn[n] = {0.0f, 0.0f, -0.7f};
            }
        }
        if (!down_ || lines) {
            sheet_->loosen(reach);
        }
        down_ = true;
        sheet_->shift(pose.moved * -1.0f);
        sheet_->carry(worn);
        Shapes shapes;
        if (pose.ground > -900.0f) {
            shapes.planes.push_back({{0.0f, 0.0f, 1.0f}, pose.ground});
            shapes.capsules.push_back({{0.0f, 0.0f, pose.ground + 0.2f}, {0.0f, 0.0f, pose.ground + 1.5f}, 0.2f, 0.2f});
        }
        run(pose, shapes);
    }
    draw(pose);
    const float left = sheet_ ? 1.0f - sailSmooth(part, kSailVanish, 1.0f) : 1.0f - part;
    if (left < 1.0f) {
        const Vec bag{0.0f, 0.0f, lines ? -0.7f : -0.5f};
        for (Vec& p : out_) {
            p = bag + (p - bag) * left;
        }
    }
}

void Sail::draw(const SailPose& pose) {
    const int rows = rest_.rows, columns = rest_.columns;
    const bool round = rest_.kind == SailKind::Round;
    // Ripples run from the held edge to the free one, quicker the faster it flies.
    const float fast = std::clamp(length(pose.air) / 12.0f, 0.15f, 1.6f);
    const float high = 0.007f + 0.013f * fast + 0.03f * pose.torn;
    const float clock = clock_ * (5.0f + 9.0f * fast);
    const std::vector<Vec>* real = sheet_ && share_ > 0.0f ? &sheet_->points() : nullptr;
    const float share = share_ * share_ * (3.0f - 2.0f * share_);
    const auto off = [this, real](int i, int j) {
        const size_t n = static_cast<size_t>(j * cols_ + i);
        return (*real)[n] - atRest_[n];
    };
    for (size_t n = 0; n < out_.size(); ++n) {
        const int row = source_[n] / columns, column = source_[n] % columns;
        const float aside = aside_[n];
        const Vec& here = rest_.points[static_cast<size_t>(source_[n])];
        const Vec rest = aside > 0.0f ? mix(here, rest_.points[static_cast<size_t>(source_[n] + columns)], aside) : here;
        const float along = (static_cast<float>(row) + aside) / static_cast<float>(rows - 1);
        const float back = static_cast<float>(column) / static_cast<float>(columns - 1);
        const Vec base = placed(rest, pose);
        // Whole waves round, so a round canopy's first and last row stay together.
        const float wave = std::sin(back * 11.0f - clock + 2.0f * std::sin(along * 2.0f * kSailPi * 3.0f)) +
                           0.5f * std::sin(back * 23.0f - clock * 1.7f + 1.5f * std::sin(along * 2.0f * kSailPi * 7.0f + 1.0f));
        Vec ripple = pose.up * (high * looseAt(along, back) * wave);
        // Beside a rip: the two edges stand apart and beat about.
        int side = half_[n];
        for (const Tear& tear : tears_) {
            if (gone(tear, column) && (row == tear.row || row == tear.row + 1)) {
                side = side != 0 ? side : row == tear.row ? 1 : 2;
                const float deep = tear.top ? tear.now - back : back - 1.0f + tear.now;
                const float way = side == 1 ? -1.0f : 1.0f;
                ripple = ripple + pose.across * (way * 0.16f * deep) + pose.up * (deep * (0.05f * way + 0.10f * std::sin(clock * 1.3f + way + back * 6.0f)));
            }
        }
        Vec moved = ripple;
        if (real != nullptr) {
            float a = along * static_cast<float>(round ? cols_ : cols_ - 1);
            const float b = back * static_cast<float>(lines_ - 1);
            int a0 = std::clamp(static_cast<int>(a), 0, round ? cols_ - 1 : cols_ - 2);
            const int b0 = std::clamp(static_cast<int>(b), 0, lines_ - 2);
            float fa = std::clamp(a - static_cast<float>(a0), 0.0f, 1.0f);
            const float fb = std::clamp(b - static_cast<float>(b0), 0.0f, 1.0f);
            if (sheet_->torn(a0, b0) || sheet_->torn(a0, b0 + 1)) {
                fa = (side != 0 ? side == 2 : fa > 0.5f) ? 1.0f : 0.0f;  // cloth on one side of a rip knows nothing of the other
            }
            const int a1 = a0 + 1 < cols_ ? a0 + 1 : 0;
            const Vec cloth = mix(mix(off(a0, b0), off(a0, b0 + 1), fb), mix(off(a1, b0), off(a1, b0 + 1), fb), fa);
            moved = mix(ripple, cloth, share);
        }
        out_[n] = base + moved;
    }
    // Normals from the neighbours on this side of any rip.
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < columns; ++j) {
            int before = i > 0 ? i - 1 : (round ? rows - 2 : 0);
            int after = i + 1 < rows ? i + 1 : (round ? 1 : rows - 1);
            for (const Tear& tear : tears_) {
                if (gone(tear, j)) {
                    after = tear.row == i ? i : after;
                    before = tear.row + 1 == i ? i : before;
                }
            }
            const auto at = [this, columns](int row, int column) { return out_[static_cast<size_t>(row * columns + column)]; };
            const Vec down = at(i, std::min(j + 1, columns - 1)) - at(i, std::max(j - 1, 0));
            normal_[static_cast<size_t>(i * columns + j)] = unit(cross(at(after, j) - at(before, j), down));
        }
    }
    for (size_t n = static_cast<size_t>(rows * columns); n < out_.size(); ++n) {
        normal_[n] = normal_[static_cast<size_t>(source_[n] + (half_[n] == 2 ? columns : 0))];
    }
}

std::vector<Vec> Sail::lineEnds() const {
    std::vector<Vec> out;
    if (rest_.kind == SailKind::Round) {
        for (int g = 0; g < kSailGores; ++g) {
            out.push_back(out_[static_cast<size_t>(g * (rest_.rows - 1) / kSailGores * rest_.columns + rest_.columns - 1)]);
        }
    } else if (rest_.kind == SailKind::Wing) {
        for (int i = 1; i < cols_ - 1; i += 2) {
            for (const float loop : {0.575f, 0.70f, 0.84f}) {
                const int row = i * (rest_.rows - 1) / (cols_ - 1);
                out.push_back(out_[static_cast<size_t>(row * rest_.columns + static_cast<int>(std::lround(loop * static_cast<float>(rest_.columns - 1))))]);
            }
        }
    }
    return out;
}

}  // namespace colony::cloth
