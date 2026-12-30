#include "ColonySim/ClothWorn.h"

#include "ColonySim/ClothVec.h"

#include "ProcgenJson.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony::cloth {

namespace {
using WornJson = nlohmann::json;
constexpr float kWornTwoPi = 6.2831853f;

float wornTurn(const Vec& p, float middleX, float middleY) {
    const float u = std::atan2(p.y - middleY, p.x - middleX) / kWornTwoPi;
    return u - std::floor(u);
}
// Does the name fit the pattern, where '*' is any text?
bool wornFits(const char* pattern, const char* name) {
    if (*pattern == '\0') {
        return *name == '\0';
    }
    if (*pattern == '*') {
        return wornFits(pattern + 1, name) || (*name != '\0' && wornFits(pattern, name + 1));
    }
    return *pattern == *name && wornFits(pattern + 1, name + 1);
}
}  // namespace

bool readWornRules(const std::string& text, std::vector<WornRule>& out, std::string& error) {
    out.clear();
    const WornJson root = WornJson::parse(text, nullptr, false);
    if (!root.is_object() || !root.contains("worn") || !root["worn"].is_array()) {
        error = "no list of worn cloth";
        return false;
    }
    for (const WornJson& one : root["worn"]) {
        if (!one.is_object() || !one.contains("garments") || !one["garments"].is_array() || !one.contains("fabric") || !one["fabric"].is_string()) {
            error = "worn cloth without garments or fabric";
            return false;
        }
        WornRule rule;
        rule.fabric = one["fabric"].get<std::string>();
        rule.all = !(one.contains("below") && one["below"].is_number());
        rule.below = rule.all ? 0.0f : one["below"].get<float>();
        rule.widest = one.contains("widest") && one["widest"].is_number() ? one["widest"].get<float>() : 1.0f;
        for (const WornJson& name : one["garments"]) {
            if (!name.is_string()) {
                error = "a garment's name is not text";
                return false;
            }
            rule.garment = name.get<std::string>();
            out.push_back(rule);
        }
    }
    return true;
}

const WornRule* wornRuleFor(const std::vector<WornRule>& rules, const std::string& garment) {
    for (const WornRule& rule : rules) {
        if (wornFits(rule.garment.c_str(), garment.c_str())) {
            return &rule;
        }
    }
    return nullptr;
}

WornShell WornShell::make(const std::vector<WornPoint>& garment, const WornRule& rule, float hips, int cols, int rows) {
    WornShell out;
    out.widest = rule.widest;
    // The middle is the body's own axis.
    float high = -std::numeric_limits<float>::max(), low = std::numeric_limits<float>::max();
    std::vector<const WornPoint*> loose;
    for (const WornPoint& point : garment) {
        if ((rule.all || point.at.z <= hips + rule.below) && point.at.x * point.at.x + point.at.y * point.at.y <= rule.widest * rule.widest) {
            loose.push_back(&point);
            high = std::max(high, point.at.z);
            low = std::min(low, point.at.z);
        }
    }
    if (loose.size() < 20 || high - low < 0.08f) {
        return out;
    }
    out.cols = cols;
    out.rows = rows;
    out.top = high;
    out.bottom = low;
    const size_t count = static_cast<size_t>(cols) * static_cast<size_t>(rows);
    out.points.resize(count);
    out.reach.assign(count, 0.0f);

    // Every point into its cell; a cell keeps the innermost, so the shell clears the body and what is worn over it goes along.
    std::vector<const WornPoint*> cell(count, nullptr);
    std::vector<float> radius(count, 0.0f), top(static_cast<size_t>(cols), low);
    const auto round = [](const WornPoint& p) { return std::sqrt(p.at.x * p.at.x + p.at.y * p.at.y); };
    const float step = (high - low) / static_cast<float>(rows - 1);
    for (const WornPoint* point : loose) {
        const int i = static_cast<int>(std::floor(wornTurn(point->at, 0.0f, 0.0f) * static_cast<float>(cols) + 0.5f)) % cols;
        const int j = std::clamp(static_cast<int>(std::floor((high - point->at.z) / step + 0.5f)), 0, rows - 1);
        const size_t n = static_cast<size_t>(j * cols + i);
        const float r = round(*point);
        if (!cell[n] || r < radius[n]) {
            cell[n] = point;
            radius[n] = r;
        }
        top[static_cast<size_t>(i)] = std::max(top[static_cast<size_t>(i)], point->at.z);
    }
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            // An empty cell (above its top edge, below its hem, a slit): as the nearest that has cloth, first along its own column.
            const size_t n = static_cast<size_t>(j * cols + i);
            const WornPoint* from = cell[n];
            float r = radius[n];
            float best = std::numeric_limits<float>::max();
            for (int dj = -rows; !cell[n] && dj <= rows; ++dj) {
                for (int di = -cols / 2; di <= cols / 2; ++di) {
                    const int jj = j + dj, ii = (i + di + cols) % cols;
                    if (jj < 0 || jj >= rows) {
                        continue;
                    }
                    const size_t m = static_cast<size_t>(jj * cols + ii);
                    const float far = static_cast<float>(dj * dj) + 9.0f * static_cast<float>(di * di);
                    if (cell[m] && far < best) {
                        best = far;
                        from = cell[m];
                        r = radius[m];
                    }
                }
            }
            WornPoint& point = out.points[n];
            point = *from;
            const float turn = kWornTwoPi * static_cast<float>(i) / static_cast<float>(cols);
            point.at = {r * std::cos(turn), r * std::sin(turn), high - step * static_cast<float>(j)};
            // Free from its own edge down: a little under the belt, most of a stride at the hem.
            const float under = top[static_cast<size_t>(i)] - point.at.z - 0.04f;
            out.reach[n] = under <= 0.0f ? 0.0f : std::min(1.2f * under, 1.5f);
        }
    }
    // The cells' own jumps from fold to fold would be sewn in as folds of the shell: smoothed round and down.
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<Vec> soft(count);
        for (int j = 0; j < rows; ++j) {
            for (int i = 0; i < cols; ++i) {
                const auto at = [&](int a, int b) { return out.points[static_cast<size_t>(std::clamp(b, 0, rows - 1) * cols + (a + cols) % cols)].at; };
                const Vec here = at(i, j);
                const Vec mean = (at(i - 1, j) + at(i + 1, j) + at(i, j - 1) + at(i, j + 1)) * 0.25f;
                soft[static_cast<size_t>(j * cols + i)] = {mix(here, mean, 0.5f).x, mix(here, mean, 0.5f).y, here.z};
            }
        }
        for (size_t n = 0; n < count; ++n) {
            out.points[n].at = soft[n];
        }
    }
    return out;
}

void WornShell::carry(const std::vector<WornBone>& bones, std::vector<Vec>& out) const {
    out.resize(points.size());
    for (size_t n = 0; n < points.size(); ++n) {
        const WornPoint& point = points[n];
        Vec sum;
        float all = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const int b = point.bones[k];
            if (b < 0 || b >= static_cast<int>(bones.size()) || point.weights[k] <= 0.0f) {
                continue;
            }
            const WornBone& bone = bones[static_cast<size_t>(b)];
            sum = sum + (bone.x * point.at.x + bone.y * point.at.y + bone.z * point.at.z + bone.at) * point.weights[k];
            all += point.weights[k];
        }
        out[n] = all > 0.0f ? sum * (1.0f / all) : point.at;
    }
}

bool WornShell::where(const Vec& unworn, float& u, float& v) const {
    const float x = unworn.x - middleX, y = unworn.y - middleY;
    v = (top - unworn.z) / std::max(top - bottom, 0.01f);
    u = wornTurn(unworn, middleX, middleY);
    if (cols == 0 || v <= 0.0f || x * x + y * y > widest * widest) {
        return false;
    }
    v = std::min(v, 1.0f);
    return true;
}

Vec wornAt(const WornShell& shell, const std::vector<Vec>& grid, float u, float v) {
    const float x = u * static_cast<float>(shell.cols), y = v * static_cast<float>(shell.rows - 1);
    const int i = std::min(static_cast<int>(x), shell.cols - 1), j = std::min(static_cast<int>(y), shell.rows - 2);
    const auto at = [&](int a, int b) { return grid[static_cast<size_t>(b * shell.cols + a % shell.cols)]; };
    const float fx = x - static_cast<float>(i), fy = y - static_cast<float>(j);
    return mix(mix(at(i, j), at(i + 1, j), fx), mix(at(i, j + 1), at(i + 1, j + 1), fx), fy);
}

void wornTurns(const WornShell& shell, const std::vector<Vec>& carried, const std::vector<Vec>& now, std::vector<Vec>& out) {
    out.assign(shell.points.size(), {});
    if (carried.size() != out.size() || now.size() != out.size()) {
        return;
    }
    for (int j = 0; j < shell.rows; ++j) {
        for (int i = 0; i < shell.cols; ++i) {
            const auto facing = [&](const std::vector<Vec>& grid) {
                const auto at = [&](int a, int b) { return grid[static_cast<size_t>(std::clamp(b, 0, shell.rows - 1) * shell.cols + (a + shell.cols) % shell.cols)]; };
                return unit(cross(at(i + 1, j) - at(i - 1, j), at(i, j - 1) - at(i, j + 1)));
            };
            out[static_cast<size_t>(j * shell.cols + i)] = facing(now) - facing(carried);
        }
    }
}

float wornPack(const Vec& turn) {
    // A turn is up to 2 long each way.
    const auto part = [](float x) { return static_cast<int>(std::lround(std::clamp(x * 0.5f, -1.0f, 1.0f) * 127.0f)) + 128; };
    return static_cast<float>(part(turn.x) + 256 * part(turn.y) + 65536 * part(turn.z));
}

}  // namespace colony::cloth
