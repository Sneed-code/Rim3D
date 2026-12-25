#include "ColonySim/ClothTorn.h"

#include "ColonySim/ClothVec.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony::cloth {

namespace {
constexpr float kTornTwoPi = 6.2831853f;
constexpr float kTornPast = 0.05f;    // metres the shell goes on past the torn edge, for the threads on it
constexpr float kTornStill = 0.035f;  // m/s: slower than this it has come to rest
constexpr float kTornLain = 1.6f;     // seconds after which it rests, whatever still trembles

float tornTurn(float a, float b) {
    const float u = std::atan2(b, a) / kTornTwoPi;
    return u - std::floor(u);
}
}  // namespace

bool TornCloth::start(const Start& in) {
    still_ = lain_ = 0.0f;
    down_ = {};
    off_.clear();
    turns_.clear();
    shell_ = {};
    shapes_ = {};
    if (in.cloth.size() < 24 || in.cols < 8 || in.rows < 5) {
        return false;
    }
    // Its axis goes through the middle of what is under it.
    Vec middle;
    const std::vector<Vec>& round = in.body.size() >= 24 ? in.body : in.cloth;
    for (const Vec& p : round) {
        middle = middle + p * (1.0f / static_cast<float>(round.size()));
    }
    shell_.origin = middle;
    shell_.z = unit(in.up);
    shell_.x = unit(in.front - shell_.z * dot(in.front, shell_.z));
    shell_.y = cross(shell_.z, shell_.x);
    const auto local = [this](const Vec& p) {
        const Vec q = p - shell_.origin;
        return Vec{dot(q, shell_.x), dot(q, shell_.y), dot(q, shell_.z)};
    };
    float low = std::numeric_limits<float>::max(), high = -low;
    std::vector<Vec> cloth;
    cloth.reserve(in.cloth.size());
    for (const Vec& p : in.cloth) {
        cloth.push_back(local(p));
        low = std::min(low, cloth.back().z);
        high = std::max(high, cloth.back().z);
    }
    if (high - low < 0.03f * in.scale) {
        return false;
    }
    const float past = kTornPast * in.scale;
    shell_.cols = in.cols;
    shell_.rows = in.rows;
    shell_.top = high + past;
    shell_.bottom = low - past;
    shell_.widest = 10.0f;
    const size_t cols = static_cast<size_t>(in.cols), rows = static_cast<size_t>(in.rows), count = cols * rows;
    const float step = (shell_.top - shell_.bottom) / static_cast<float>(in.rows - 1);

    // What is under it, as one lump.
    Lump lump;
    lump.middle = shell_.origin;
    lump.x = shell_.x;
    lump.y = shell_.y;
    lump.z = shell_.z;
    lump.around = 24;
    lump.along = 12;
    if (in.body.size() >= 24) {
        std::vector<Vec> body;
        body.reserve(in.body.size());
        lump.low = std::numeric_limits<float>::max();
        lump.high = -lump.low;
        for (const Vec& p : in.body) {
            body.push_back(local(p));
            lump.low = std::min(lump.low, body.back().z);
            lump.high = std::max(lump.high, body.back().z);
        }
        lump.radius.assign(static_cast<size_t>(lump.around * lump.along), 0.0f);
        for (const Vec& p : body) {
            const float u = tornTurn(p.x, p.y) * static_cast<float>(lump.around);
            const float w = (p.z - lump.low) / std::max(lump.high - lump.low, 1e-4f) * static_cast<float>(lump.along - 1);
            const size_t i = static_cast<size_t>(u + 0.5f) % static_cast<size_t>(lump.around);
            const size_t k = std::min(static_cast<size_t>(w + 0.5f), static_cast<size_t>(lump.along - 1));
            float& r = lump.radius[k * static_cast<size_t>(lump.around) + i];
            r = std::max(r, std::sqrt(p.x * p.x + p.y * p.y));
        }
        // An empty cell takes the mean of its neighbours that have one.
        for (int pass = 0; pass < 6; ++pass) {
            const std::vector<float> was = lump.radius;
            for (int k = 0; k < lump.along; ++k) {
                for (int i = 0; i < lump.around; ++i) {
                    float& r = lump.radius[static_cast<size_t>(k * lump.around + i)];
                    if (r > 0.0f) {
                        continue;
                    }
                    float sum = 0.0f, many = 0.0f;
                    for (const auto& [di, dk] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
                        const int kk = k + dk;
                        const float other = kk >= 0 && kk < lump.along ? was[static_cast<size_t>(kk * lump.around + (i + di + lump.around) % lump.around)] : 0.0f;
                        sum += other;
                        many += other > 0.0f ? 1.0f : 0.0f;
                    }
                    r = many > 0.0f ? sum / many : 0.0f;
                }
            }
        }
    }

    // The cloth's own radius on the grid; and in each column how far up and down it goes.
    std::vector<float> sum(count, 0.0f), many(count, 0.0f), top(cols, shell_.bottom), bottom(cols, shell_.top);
    for (const Vec& p : cloth) {
        const size_t i = static_cast<size_t>(tornTurn(p.x, p.y) * static_cast<float>(cols) + 0.5f) % cols;
        const size_t j = std::min(static_cast<size_t>(std::max((shell_.top - p.z) / step + 0.5f, 0.0f)), rows - 1);
        sum[j * cols + i] += std::sqrt(p.x * p.x + p.y * p.y);
        many[j * cols + i] += 1.0f;
        top[i] = std::max(top[i], p.z);
        bottom[i] = std::min(bottom[i], p.z);
    }
    std::vector<Vec> edge;
    for (const Vec& p : in.edge) {
        edge.push_back(local(p));
    }
    std::vector<Vec> home(count);
    shell_.points.resize(count);
    shell_.reach.assign(count, 0.0f);
    for (size_t j = 0; j < rows; ++j) {
        for (size_t i = 0; i < cols; ++i) {
            float r = many[j * cols + i] > 0.0f ? sum[j * cols + i] / many[j * cols + i] : 0.0f;
            float best = std::numeric_limits<float>::max();
            for (size_t jj = 0; r <= 0.0f && jj < rows; ++jj) {
                for (size_t di = 0; di < cols; ++di) {
                    const size_t ii = (i + di) % cols;
                    const float da = static_cast<float>(std::min(di, cols - di)), db = static_cast<float>(jj > j ? jj - j : j - jj);
                    const float far = 2.0f * da * da + db * db;
                    if (many[jj * cols + ii] > 0.0f && far < best) {
                        best = far;
                        sum[j * cols + i] = -sum[jj * cols + ii] / many[jj * cols + ii];
                    }
                }
            }
            r = r > 0.0f ? r : std::fabs(sum[j * cols + i]);
            sum[j * cols + i] = many[j * cols + i] > 0.0f ? sum[j * cols + i] : -r;
            const float turn = kTornTwoPi * static_cast<float>(i) / static_cast<float>(cols);
            const Vec at{r * std::cos(turn), r * std::sin(turn), shell_.top - step * static_cast<float>(j)};
            home[j * cols + i] = at;
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        const std::vector<Vec> was = home;
        for (size_t j = 0; j < rows; ++j) {
            for (size_t i = 0; i < cols; ++i) {
                const Vec mean = (was[j * cols + (i + 1) % cols] + was[j * cols + (i + cols - 1) % cols] + was[(j > 0 ? j - 1 : 0) * cols + i] + was[std::min(j + 1, rows - 1) * cols + i]) * 0.25f;
                const Vec soft = mix(was[j * cols + i], mean, 0.4f);
                home[j * cols + i] = {soft.x, soft.y, was[j * cols + i].z};
            }
        }
    }
    for (size_t n = 0; n < count; ++n) {
        const Vec& at = home[n];
        // Close to a tear it is free, further in the rest of the garment holds it down.
        float far = std::min(1.0f, std::max(0.0f, std::min(top[n % cols] - at.z, at.z - bottom[n % cols])) + 0.02f * in.scale);
        for (const Vec& p : edge) {
            far = std::min(far, distance(p, at));
        }
        const float k = far / (0.075f * in.scale);
        shell_.reach[n] = in.scale * (0.014f + 0.17f * std::exp(-k * std::sqrt(k)));
        shell_.points[n].at = shell_.origin + shell_.x * at.x + shell_.y * at.y + shell_.z * at.z;
        shell_.points[n].bones[0] = 0;
        shell_.points[n].weights[0] = 1.0f;
    }
    shell_.fit = {0.055f, -1.0f, 0.1f};
    std::vector<Vec> worn(count);
    for (size_t n = 0; n < count; ++n) {
        worn[n] = shell_.points[n].at;
    }
    sheet_.wear(worn, shell_.reach, in.fabric, in.cols, in.rows, true, shell_.fit);
    // Past its edge there is no cloth to hold it together: each strip hangs by itself, and a tear or two runs further in.
    const auto lineOf = [&](float z) { return std::clamp((shell_.top - z) / (shell_.top - shell_.bottom), 0.0f, 1.0f); };
    uint32_t dice = in.seed * 2654435761U + 12345U;
    const auto next = [&dice] {
        dice = dice * 1664525U + 1013904223U;
        return static_cast<float>(dice >> 8) / 16777216.0f;
    };
    for (size_t i = 0; i < cols; ++i) {
        const size_t other = (i + 1) % cols;
        const float deepTop = next() < 0.16f ? 0.045f * next() * in.scale : 0.0f, deepLow = next() < 0.16f ? 0.045f * next() * in.scale : 0.0f;
        const float line = (static_cast<float>(i) + 0.5f) / static_cast<float>(in.cols - 1);
        if (line >= 1.0f) {
            continue;  // (the last gap closes the ring)
        }
        sheet_.rip({true, line, 0.0f, lineOf(std::min(top[i], top[other]) - deepTop)});
        sheet_.rip({true, line, lineOf(std::max(bottom[i], bottom[other]) + deepLow), 1.0f});
    }
    // It must not start inside what is under it.
    if (!lump.radius.empty()) {
        shapes_.lumps.push_back(std::move(lump));
    }
    off_.assign(count, {});
    turns_.assign(count, {});
    return true;
}

void TornCloth::step(float seconds, float time, const Vec& down, const Vec& air, const Plane* ground, float wet) {
    if (off_.empty() || seconds <= 0.0f) {
        return;
    }
    shapes_.planes.clear();
    if (ground) {
        shapes_.planes.push_back(*ground);
    }
    sheet_.pull(down);
    Wind wind;
    wind.velocity = air;
    const int steps = std::max(1, static_cast<int>(std::ceil(seconds * 60.0f - 0.01f)));
    const float each = seconds / static_cast<float>(steps);
    for (int k = 0; k < steps; ++k) {
        sheet_.step(each, time + each * static_cast<float>(k), wind, shapes_, wet, 6);
    }
    // The piece lies: so does its cloth, soon.
    const Vec change = down - down_;
    lain_ = dot(change, change) < 4.0f && dot(air, air) < 0.09f ? lain_ + seconds : 0.0f;
    down_ = down;
    if (lain_ > 0.35f) {
        sheet_.calm(std::min(0.45f, 0.5f * (lain_ - 0.35f)));
    }
    // (What is caught between the piece and the ground never quite agrees with both: it has had its time.)
    still_ = sheet_.fastest() < kTornStill || lain_ > kTornLain ? still_ + seconds : 0.0f;
}

void TornCloth::finish() {
    const std::vector<Vec>& now = sheet_.points();
    if (now.size() != shell_.points.size()) {
        return;
    }
    std::vector<Vec> home(now.size());
    for (size_t n = 0; n < now.size(); ++n) {
        home[n] = shell_.points[n].at;
        off_[n] = now[n] - home[n];
    }
    wornTurns(shell_, home, now, turns_);
}

Vec TornCloth::moveOf(const Vec& at, Vec* turn) const {
    float u = 0.0f, v = 0.0f;
    if (off_.empty()) {
        return {};
    }
    shell_.where(at, u, v);
    v = std::clamp(v, 0.0f, 1.0f);
    if (turn) {
        *turn = wornAt(shell_, turns_, u, v);
    }
    return wornAt(shell_, off_, u, v);
}

}  // namespace colony::cloth
