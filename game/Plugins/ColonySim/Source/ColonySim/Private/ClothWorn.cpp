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
constexpr float kCapeWhole = 1.0f / 0.92f;  // the bodies come a little in, for garments cut close
constexpr float kCapeStiff = 6.0f;
constexpr float kCapeClear = 0.050f;  // metres a cape keeps off its wearer's own body: shirt and trousers are in between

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
float wornEase(float from, float to, float at) {
    const float t = std::clamp((at - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

int wornPart(const WornPoint& point, const WornBody& body) {
    float share[5] = {};
    for (int k = 0; k < 4; ++k) {
        const int bone = point.bones[k];
        const int part = bone >= 0 && bone < static_cast<int>(body.part.size()) ? body.part[static_cast<size_t>(bone)] : -1;
        if (part >= 0) {
            share[part] += point.weights[k];
        }
    }
    const int most = static_cast<int>(std::max_element(share, share + 5) - share);
    return share[most] > 0.01f ? most : -1;
}

// Carried by both legs: cloth between them, not the inside of one trouser leg beside the other.
bool wornBetween(const WornPoint& point, const WornBody& body) {
    float left = 0.0f, right = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const int bone = point.bones[k];
        const int part = bone >= 0 && bone < static_cast<int>(body.part.size()) ? body.part[static_cast<size_t>(bone)] : -1;
        left += part == 2 ? point.weights[k] : 0.0f;
        right += part == 3 ? point.weights[k] : 0.0f;
    }
    return std::fabs(point.at.x) < 0.04f && std::min(left, right) > 0.15f;
}

// The widest stretch of the turn round the body with no cloth under a height, of a turn, and its middle.
float wornOpen(const std::vector<WornPoint>& garment, const WornBody& body, float under, float& middle) {
    constexpr int kBins = 90;
    bool any[kBins] = {};
    for (const WornPoint& point : garment) {
        if (point.at.z < under && wornPart(point, body) >= 0) {
            any[std::min(static_cast<int>(wornTurn(point.at, 0.0f, 0.0f) * static_cast<float>(kBins)), kBins - 1)] = true;
        }
    }
    int best = 0, from = 0;
    for (int n = 0; n < kBins; ++n) {
        int run = 0;
        while (run < kBins && !any[(n + run) % kBins]) {
            ++run;
        }
        if (run > best) {
            best = run;
            from = n;
        }
    }
    middle = (static_cast<float>(from) + 0.5f * static_cast<float>(best)) / static_cast<float>(kBins);
    return static_cast<float>(best) / static_cast<float>(kBins);
}

float wornShoulders(const WornBody& body) { return std::max(body.limbs[0].from.z, body.limbs[1].from.z); }

// By its shape alone: from the shoulders to under the hips, wide open on one side, no sleeves.
bool wornCape(const std::vector<WornPoint>& garment, const WornBody& body) {
    float high = -std::numeric_limits<float>::max(), low = std::numeric_limits<float>::max();
    size_t sleeves = 0;
    for (const WornPoint& point : garment) {
        high = std::max(high, point.at.z);
        low = std::min(low, point.at.z);
        for (int limb = 0; limb < 2; ++limb) {
            const Vec from = body.limbs[limb].from, bone = body.limbs[limb].to - from, off = point.at - from;
            const float t = dot(off, bone) / std::max(dot(bone, bone), 1e-6f);
            sleeves += t > 0.3f && t < 1.1f && length(off - bone * t) < 0.09f && wornPart(point, body) == limb ? 1 : 0;
        }
    }
    if (garment.empty() || wornShoulders(body) < 0.1f || high < wornShoulders(body) - 0.05f || low > body.hips - 0.05f || sleeves * 25 > garment.size()) {
        return false;
    }
    float middle = 0.0f;
    return wornOpen(garment, body, wornShoulders(body) - 0.15f, middle) > 0.15f;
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
        if (!one.is_object() || !one.contains("garments") || !one["garments"].is_array() ||
            (one.contains("fabric") && !one["fabric"].is_string()) || (!one.contains("fabric") && !one.value("still", false))) {
            error = "worn cloth without garments or fabric";
            return false;
        }
        WornRule rule;
        rule.fabric = one.value("fabric", std::string());
        rule.still = one.value("still", false);
        rule.cape = one.value("cape", false);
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

const char* fabricOfTear(int tear) {
    switch (tear) {
    case 1: return "shirting";
    case 2: return "knit";
    case 3: return "leather";
    default: return nullptr;
    }
}

const WornRule* wornRuleFor(const std::vector<WornRule>& rules, const std::string& garment) {
    for (const WornRule& rule : rules) {
        if (wornFits(rule.garment.c_str(), garment.c_str())) {
            return &rule;
        }
    }
    return nullptr;
}

bool WornShell::roll(const std::vector<WornPoint>& own, WornShell& out, std::vector<float>& edgeTop, std::vector<float>& edgeLow) {
    if (own.size() < 20 || out.top - out.bottom < 0.08f) {
        out.cols = out.rows = 0;
        return false;
    }
    const int cols = out.cols, rows = out.rows;
    const float high = out.top, low = out.bottom;
    const size_t count = static_cast<size_t>(cols) * static_cast<size_t>(rows);
    out.points.resize(count);
    out.reach.assign(count, 0.0f);

    // Every point into its cell; a cell keeps the innermost, so the shell clears the body and what is worn over it goes along.
    std::vector<const WornPoint*> cell(count, nullptr);
    std::vector<float> radius(count, 0.0f);
    edgeTop.assign(static_cast<size_t>(cols), low);
    edgeLow.assign(static_cast<size_t>(cols), high);
    const float step = (high - low) / static_cast<float>(rows - 1);
    for (const WornPoint& point : own) {
        const size_t i = out.gap > 0.0f ? static_cast<size_t>(std::lround(std::clamp((wornTurn(point.at, 0.0f, 0.0f) - out.gap) / (1.0f - 2.0f * out.gap), 0.0f, 1.0f) * static_cast<float>(cols - 1)))
                                        : static_cast<size_t>(std::floor(wornTurn(point.at, 0.0f, 0.0f) * static_cast<float>(cols) + 0.5f)) % static_cast<size_t>(cols);
        const int j = std::clamp(static_cast<int>(std::floor((high - point.at.z) / step + 0.5f)), 0, rows - 1);
        const size_t n = static_cast<size_t>(j * cols) + i;
        const float r = std::sqrt(point.at.x * point.at.x + point.at.y * point.at.y);
        if (!cell[n] || r < radius[n]) {
            cell[n] = &point;
            radius[n] = r;
        }
        edgeTop[i] = std::max(edgeTop[i], point.at.z);
        edgeLow[i] = std::min(edgeLow[i], point.at.z);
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
                    const int jj = j + dj, ii = out.beside(i + di);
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
            const float turn = kWornTwoPi * out.turnOf(i);
            point.at = {r * std::cos(turn), r * std::sin(turn), high - step * static_cast<float>(j)};
        }
    }
    // The cells' own jumps from fold to fold would be sewn in as folds of the shell: smoothed round and down.
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<Vec> soft(count);
        for (int j = 0; j < rows; ++j) {
            for (int i = 0; i < cols; ++i) {
                const auto at = [&](int a, int b) { return out.points[static_cast<size_t>(std::clamp(b, 0, rows - 1) * cols + out.beside(a))].at; };
                const Vec here = at(i, j);
                const Vec mean = (at(i - 1, j) + at(i + 1, j) + at(i, j - 1) + at(i, j + 1)) * 0.25f;
                soft[static_cast<size_t>(j * cols + i)] = {mix(here, mean, 0.5f).x, mix(here, mean, 0.5f).y, here.z};
            }
        }
        for (size_t n = 0; n < count; ++n) {
            out.points[n].at = soft[n];
        }
    }
    return true;
}

WornShell WornShell::make(const std::vector<WornPoint>& garment, const WornRule& rule, float hips, int cols, int rows) {
    // The middle is the body's own axis.
    WornShell out;
    out.widest = rule.widest;
    out.cols = cols;
    out.rows = rows;
    out.top = -std::numeric_limits<float>::max();
    out.bottom = std::numeric_limits<float>::max();
    std::vector<WornPoint> loose;
    for (const WornPoint& point : garment) {
        if ((rule.all || point.at.z <= hips + rule.below) && point.at.x * point.at.x + point.at.y * point.at.y <= rule.widest * rule.widest) {
            loose.push_back(point);
            out.top = std::max(out.top, point.at.z);
            out.bottom = std::min(out.bottom, point.at.z);
        }
    }
    std::vector<float> edgeTop, edgeLow;
    if (!roll(loose, out, edgeTop, edgeLow)) {
        return out;
    }
    for (size_t n = 0; n < out.points.size(); ++n) {
        // Free from its own edge down: a little under the belt, most of a stride at the hem.
        const float under = edgeTop[n % static_cast<size_t>(cols)] - out.points[n].at.z - 0.04f;
        out.reach[n] = under <= 0.0f ? 0.0f : std::min(1.2f * under, 1.5f);
    }
    return out;
}

WornShell WornShell::hang(const std::vector<WornPoint>& garment, const WornBody& body, int cols, int rows) {
    WornShell out;
    out.cols = cols;
    out.rows = rows;
    out.cape = true;
    out.widest = 0.0f;
    out.top = -std::numeric_limits<float>::max();
    out.bottom = std::numeric_limits<float>::max();
    out.fit = Fit{0.01f, -1.0f, 0.35f};
    float middle = 0.0f;
    const float open = wornOpen(garment, body, wornShoulders(body) - 0.15f, middle);
    if (open > 0.07f) {
        out.gap = 0.5f * open;
        out.x = {std::cos(kWornTwoPi * middle), std::sin(kWornTwoPi * middle), 0.0f};
        out.y = cross(out.z, out.x);
    }
    const float cone = out.gap > 0.0f ? kWornCone : 0.0f;
    std::vector<WornPoint> own;
    for (const WornPoint& point : garment) {
        if (!body.part.empty() && wornPart(point, body) < 0) {
            continue;  // a hood goes with the head
        }
        WornPoint one = point;
        const float r = std::sqrt(point.at.x * point.at.x + point.at.y * point.at.y);
        one.at = {dot(point.at, out.x), dot(point.at, out.y), point.at.z - cone * r};
        own.push_back(one);
        out.top = std::max(out.top, one.at.z);
        out.bottom = std::min(out.bottom, one.at.z);
        out.widest = std::max(out.widest, 1.05f * r);
    }
    std::vector<float> edgeTop, edgeLow;
    if (!roll(own, out, edgeTop, edgeLow)) {
        return out;
    }
    for (int i = 0; i < cols; ++i) {
        // Sewn or pinned where it begins; it lies heavy on the shoulders and gives there only as far as a raised arm lifts it; past them it is
        // free, as far as falling over its wearer's head.
        float down = 0.0f, yoke = 0.0f;
        Vec last;
        for (int j = 0; j < rows; ++j) {
            WornPoint& point = out.points[static_cast<size_t>(j * cols + i)];
            const bool bCloth = point.at.z <= edgeTop[static_cast<size_t>(i)];
            const float r = std::sqrt(point.at.x * point.at.x + point.at.y * point.at.y);
            point.at = out.x * point.at.x + out.y * point.at.y + out.z * (point.at.z + cone * r);
            down += j > 0 && bCloth ? distance(last, point.at) : 0.0f;
            last = point.at;
            yoke = point.at.z > wornShoulders(body) - 0.03f ? down : yoke;
// (Its front edges are fastened across the chest a hand under the neck.)
            const bool bClasp = out.gap > 0.0f && (i == 0 || i == cols - 1) && down < 0.09f * wornShoulders(body);
            const float free = down - std::min(down, yoke);
            out.reach[static_cast<size_t>(j * cols + i)] = down < 0.05f || bClasp ? 0.0f : 0.35f * std::max(down - free - 0.05f, 0.0f) + 2.2f * free;
        }
    }
    return out;
}

std::vector<WornShell> WornShell::dress(const std::vector<WornPoint>& garment, const WornRule& rule, const WornBody& body, int cols, int rows) {
    std::vector<WornShell> out;
    if (rule.still || garment.empty()) {
        return out;
    }
    if (rule.cape || (rule.fitted && wornCape(garment, body))) {
        out.push_back(hang(garment, body, cols, rows));
        if (out.back().cols == 0) {
            out.clear();
        }
        return out;
    }
    if (!rule.fitted && rule.all) {
        out.push_back(make(garment, rule, body.hips, cols, rows));
        if (out.back().cols == 0) {
            out.clear();
        }
        return out;
    }
    std::vector<int> part(garment.size());
    // Cloth from one leg across to the other: a skirt, a coat, a robe. It swings round both.
    const float knee = 0.5f * (body.limbs[2].from.z + body.limbs[2].to.z) + 0.1f;
    int across = 0;
    float high = -1.0f;
    for (size_t n = 0; n < garment.size(); ++n) {
        part[n] = wornPart(garment[n], body);
        across += body.part.empty() || garment[n].at.z > body.hips - 0.18f || garment[n].at.z < knee - 0.35f || !wornBetween(garment[n], body) ? 0 : 1;
        high = std::max(high, garment[n].at.z);
    }
    const bool bSkirt = across >= 5 || !rule.fitted;
    const Fit snug{0.075f, 0.004f};

    for (int limb = 0; limb < 4; ++limb) {
        const Vec bone = body.limbs[limb].from - body.limbs[limb].to;
        const bool bLeg = limb >= 2;
        if (length(bone) < 0.1f || (bLeg && bSkirt)) {
            continue;
        }
        WornShell shell;
        shell.origin = body.limbs[limb].from;
        shell.z = unit(bone);
        shell.x = unit(Vec{0.0f, -1.0f, 0.0f} + shell.z * shell.z.y);
        shell.y = cross(shell.z, shell.x);
        // The middle line parts the legs; an arm starts where the chest ends.
        const float sign = shell.origin.x < 0.0f ? -1.0f : 1.0f;
        shell.side = sign * (bLeg ? 1e-4f : 0.93f * std::fabs(shell.origin.x));
        shell.cols = std::max(cols / 2, 8);
        shell.rows = std::max(rows * 5 / 8, 8);
        shell.top = 0.0f;
        shell.bottom = 0.0f;
        shell.widest = 0.0f;
        shell.fit = snug;
        shell.part = limb;
        std::vector<WornPoint> own;
        for (size_t n = 0; n < garment.size(); ++n) {
            const Vec off = garment[n].at - shell.origin;
            WornPoint point = garment[n];
            point.at = {dot(off, shell.x), dot(off, shell.y), dot(off, shell.z)};
            if (part[n] == limb && point.at.z <= 0.0f && garment[n].at.x * sign > std::fabs(shell.side)) {
                own.push_back(point);
                shell.bottom = std::min(shell.bottom, point.at.z);
                shell.widest = std::max(shell.widest, 1.08f * std::sqrt(point.at.x * point.at.x + point.at.y * point.at.y));
            }
        }
        shell.widest = std::min(shell.widest, 0.4f);
        std::vector<float> edgeTop, edgeLow;
        if (!roll(own, shell, edgeTop, edgeLow)) {
            continue;
        }
        for (size_t n = 0; n < shell.points.size(); ++n) {
            Vec& at = shell.points[n].at;
            const float down = -at.z, hem = std::max(0.0f, at.z - edgeLow[n % static_cast<size_t>(shell.cols)]);
            const float room = (bLeg ? 0.030f : 0.022f) + (bLeg ? 0.022f : 0.012f) * (1.0f - wornEase(0.0f, 0.12f, hem));
            shell.reach[n] = room * (bLeg ? wornEase(0.09f, 0.22f, down) : wornEase(0.05f, 0.16f, down));
            at = shell.origin + shell.x * at.x + shell.y * at.y + shell.z * at.z;
        }
        out.push_back(std::move(shell));
    }

    WornShell trunk;
    trunk.cols = cols;
    trunk.rows = rows;
    trunk.fit = snug;
    trunk.top = -std::numeric_limits<float>::max();
    trunk.bottom = std::numeric_limits<float>::max();
    trunk.widest = 0.0f;
    std::vector<WornPoint> own;
    for (size_t n = 0; n < garment.size(); ++n) {
        const float r = std::sqrt(garment[n].at.x * garment[n].at.x + garment[n].at.y * garment[n].at.y);
        const bool bMine = part[n] == 4 || (bSkirt && part[n] >= 2);
        if (bMine && r <= (rule.fitted ? 0.8f : std::max(rule.widest, 0.3f))) {
            own.push_back(garment[n]);
            trunk.top = std::max(trunk.top, garment[n].at.z);
            trunk.bottom = std::min(trunk.bottom, garment[n].at.z);
            trunk.widest = std::max(trunk.widest, 1.05f * r);
        }
    }
    const bool bTop = high > body.hips + 0.22f;
    std::vector<float> edgeTop, edgeLow;
    if ((bTop || bSkirt) && roll(own, trunk, edgeTop, edgeLow)) {
        // Snug round the chest, and over the hips where it is cut loose: a stride at the hem.
        const float belt = std::min(body.hips + (rule.fitted ? -0.02f : rule.below), bTop ? 1e9f : high - 0.05f);
        for (size_t n = 0; n < trunk.points.size(); ++n) {
            const float z = trunk.points[n].at.z;
            const size_t column = n % static_cast<size_t>(cols);
            const float hem = std::max(0.0f, z - edgeLow[column]);
            const float room = 0.034f + 0.018f * (1.0f - wornEase(0.0f, 0.14f, hem));
            trunk.reach[n] = bTop ? room * wornEase(0.10f, 0.28f, edgeTop[column] - z) : 0.0f;
            for (const WornShell& sleeve : out) {
                if (sleeve.part < 2) {  // round the armhole it goes with the sleeve sewn to it, or the armpit gapes
                    trunk.reach[n] *= wornEase(0.11f, 0.23f, distance(trunk.points[n].at, sleeve.origin));
                }
            }
            if (!bSkirt && !out.empty() && out.back().part >= 2) {
                // Trousers sit close where the legs begin: nothing sags between them, and no ledge where one shell hands over to the next.
                trunk.reach[n] *= wornEase(0.025f, 0.095f, z - std::max(body.limbs[2].from.z, body.limbs[3].from.z));
            }
            if (bSkirt && z < belt) {
                trunk.reach[n] = std::max(trunk.reach[n], std::min(1.2f * (belt - z), 1.5f));
            }
        }
        out.push_back(std::move(trunk));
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
    const Vec off = unworn - origin;
    Vec at{dot(off, x), dot(off, y), dot(off, z)};
    at.z -= gap > 0.0f ? kWornCone * std::sqrt(at.x * at.x + at.y * at.y) : 0.0f;
    v = (top - at.z) / std::max(top - bottom, 0.01f);
    u = wornTurn(at, 0.0f, 0.0f);
    if (cols == 0 || v <= 0.0f || at.x * at.x + at.y * at.y > widest * widest || (side > 0.0f && unworn.x < side) || (side < 0.0f && unworn.x > side)) {
        return false;
    }
    v = std::min(v, 1.0f);
    if (gap > 0.0f) {
        u = std::clamp((u - gap) / (1.0f - 2.0f * gap), 0.0f, 0.9999f);
    }
    return true;
}

int wornCovers(const std::vector<WornPoint>& garment, const WornBody& body) {
    int many[5] = {};
    for (const WornPoint& point : garment) {
        const int part = wornPart(point, body);
        many[std::max(part, 0)] += part >= 0 ? 1 : 0;
    }
    int out = 0;
    for (int part = 0; part < 5; ++part) {
        out |= many[part] > 12 && many[part] * 25 > static_cast<int>(garment.size()) ? 1 << part : 0;
    }
    return out;
}

int wornShellAt(const std::vector<WornShell>& shells, const Vec& unworn, float& u, float& v) {
    for (size_t n = 0; n < shells.size(); ++n) {
        if (shells[n].where(unworn, u, v)) {
            return static_cast<int>(n);
        }
    }
    return -1;
}

std::vector<float> damageTexels(const std::vector<WornPoint>& garment, const WornBody& body, const WornDamage& damage) {
    std::vector<float> out(static_cast<size_t>(kDamageMarks) * 8U, 0.0f);
    size_t next = 0;
    const auto put = [&](const Vec& at, float size, const Vec& way, int kind, float own) {
        if (next < static_cast<size_t>(kDamageMarks)) {
            const float all[8] = {at.x, at.y, at.z, size, way.x, way.y, way.z, 16.0f * static_cast<float>(kind) + std::clamp(own, 0.0f, 0.999f)};
            std::copy(all, all + 8, out.begin() + static_cast<std::ptrdiff_t>(8U * next++));
        }
    };
    if (garment.empty()) {
        return out;
    }
    std::vector<int> part(garment.size());
    for (size_t n = 0; n < garment.size(); ++n) {
        part[n] = wornPart(garment[n], body);
    }
    // Straight out of the body at a place, by the limb it is on.
    const auto outOf = [&](const Vec& at, int limb) {
        if (limb < 0 || limb > 3) {
            return unit(Vec{at.x, at.y, 0.0f});
        }
        const Vec from = body.limbs[limb].from, bone = body.limbs[limb].to - from;
        return unit(at - from - bone * (dot(at - from, bone) / std::max(dot(bone, bone), 1e-6f)));
    };
    for (size_t m = 0; m < damage.marks.size() && m < kClothMarksMost; ++m) {
        const ClothMark& mark = damage.marks[m];
        const uint32_t seed = (static_cast<uint32_t>(mark.seed) + 1U) * 2654435761U ^ (damage.seed * 40503U);
        const auto dice = [seed](uint32_t n) {
            uint32_t x = seed + n * 0x9e3779b9U;
            x = (x ^ (x >> 15)) * 0x2c1b3c6dU;
            x = (x ^ (x >> 12)) * 0x297a2d39U;
            return static_cast<float>((x ^ (x >> 15)) & 0xffffffU) / 16777216.0f;
        };
        size_t best = garment.size();
        const Vec spot = m < damage.spots.size() ? damage.spots[m] : Vec{};
        if (dot(spot, spot) > 0.0f) {
            float near = 0.09f * 0.09f;
            for (size_t n = 0; n < garment.size(); ++n) {
                const Vec off = garment[n].at - spot;
                if (dot(off, off) < near) {
                    near = dot(off, off);
                    best = n;
                }
            }
        }
        if (best == garment.size()) {
            const auto fits = [&](size_t n) {
                switch (mark.place) {
                case ClothPlace::LeftArm: return part[n] == 0;
                case ClothPlace::RightArm: return part[n] == 1;
                case ClothPlace::LeftLeg: return part[n] == 2;
                case ClothPlace::RightLeg: return part[n] == 3;
                case ClothPlace::Hips: return part[n] >= 2 && garment[n].at.z > body.hips - 0.16f && garment[n].at.z < body.hips + 0.10f;
                case ClothPlace::Torso: return part[n] == 4 && garment[n].at.z > body.hips + 0.04f;
                default: return part[n] == -1;
                }
            };
            // The one its own dice fall on; the same however often it is asked.
            float low = 2.0f;
            for (size_t n = 0; n < garment.size(); ++n) {
                const float roll = fits(n) ? dice(100U + static_cast<uint32_t>(n)) : 2.0f;
                if (roll < low) {
                    low = roll;
                    best = n;
                }
            }
            if (best == garment.size()) {
                continue;  // the garment is not there
            }
        }
        const Vec at = garment[best].at;
        const Vec away = outOf(at, part[best]);
        const Vec round = unit(cross(Vec{0.0f, 0.0f, 1.0f}, away)), up = cross(away, round);
        const float lean = 3.1415927f * dice(1U);
        const Vec along = round * std::cos(lean) + up * std::sin(lean);
        const float mm = static_cast<float>(mark.size) * 0.001f;
        switch (mark.kind) {
        case ClothMarkKind::Hole: put(at, std::max(0.5f * mm, 0.0045f) * 1.25f, away, 0, dice(2U)); break;
        case ClothMarkKind::Slash: put(at, std::max(mm, 0.02f), along, 1, dice(2U)); break;
        case ClothMarkKind::Burn: put(at, std::max(mm, 0.02f), away, 2, dice(2U)); break;
        case ClothMarkKind::Rip: put(at, std::max(1.2f * mm, 0.03f), along, 3, dice(2U)); break;
        }
    }
    // What years do: thin where it bends and rubs, frayed where it ends.
    const float thin = wornEase(0.25f, 0.95f, damage.wear), frayed = wornEase(0.12f, 0.85f, damage.wear);
    const auto nearest = [&](const Vec& at, int limb, float most) {
        size_t best = garment.size();
        float near = most * most;
        for (size_t n = 0; n < garment.size(); ++n) {
            const Vec off = garment[n].at - at;
            if ((limb < 0 || part[n] == limb) && dot(off, off) < near) {
                near = dot(off, off);
                best = n;
            }
        }
        return best;
    };
    for (int limb = 0; limb < 4; ++limb) {
        const Vec from = body.limbs[limb].from, to = body.limbs[limb].to;
        if (distance(from, to) < 0.1f) {
            continue;
        }
        const bool bLeg = limb >= 2;
        float most = -1.0f, wide = 0.0f;
        const Vec bone = unit(to - from);
        for (size_t n = 0; n < garment.size(); ++n) {
            if (part[n] == limb) {
                most = std::max(most, dot(garment[n].at - from, bone));
            }
        }
        // The middle of its hem, and how wide it is round that: no wider, or an arm's reaches the flank beside it.
        Vec middle;
        float count = 0.0f;
        for (size_t n = 0; n < garment.size(); ++n) {
            if (part[n] == limb && dot(garment[n].at - from, bone) > most - 0.03f) {
                middle = middle + garment[n].at;
                count += 1.0f;
            }
        }
        middle = middle * (1.0f / std::max(count, 1.0f));
        middle = middle + bone * (most - dot(middle - from, bone));
        for (size_t n = 0; n < garment.size(); ++n) {
            const Vec off = garment[n].at - middle;
            if (part[n] == limb && dot(off, bone) > -0.03f) {
                wide = std::max(wide, length(off - bone * dot(off, bone)));
            }
        }
        if (thin > 0.0f) {
            const size_t at = nearest(mix(from, to, 0.5f) + body.front * (bLeg ? 0.07f : -0.05f), limb, 0.12f);
            if (at < garment.size()) {
                put(garment[at].at, bLeg ? 0.085f : 0.06f, bone, 4, thin);
            }
        }
        if (frayed > 0.0f && most > 0.1f) {
            put(middle, std::sqrt(wide * wide + 0.045f * 0.045f), bone * -1.0f, 5, frayed);
        }
    }
    float low = std::numeric_limits<float>::max(), wide = 0.0f;
    for (size_t n = 0; n < garment.size(); ++n) {
        low = part[n] == 4 ? std::min(low, garment[n].at.z) : low;
        wide = part[n] == 4 ? std::max(wide, std::sqrt(garment[n].at.x * garment[n].at.x + garment[n].at.y * garment[n].at.y)) : wide;
    }
    // (Where it goes on down the legs, their hems are its own.)
    const bool bLegs = std::any_of(part.begin(), part.end(), [](int one) { return one == 2 || one == 3; });
    if (frayed > 0.0f && wide > 0.0f && !bLegs) {
        put({0.0f, 0.0f, low}, wide + 0.05f, {0.0f, 0.0f, 1.0f}, 5, frayed);
    }
    return out;
}

Vec wornAt(const WornShell& shell, const std::vector<Vec>& grid, float u, float v) {
    const float x = u * static_cast<float>(shell.gap > 0.0f ? shell.cols - 1 : shell.cols), y = v * static_cast<float>(shell.rows - 1);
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
                const auto at = [&](int a, int b) { return grid[static_cast<size_t>(std::clamp(b, 0, shell.rows - 1) * shell.cols + shell.beside(a))]; };
                return unit(cross(at(i + 1, j) - at(i - 1, j), at(i, j - 1) - at(i, j + 1)));
            };
            out[static_cast<size_t>(j * shell.cols + i)] = facing(now) - facing(carried);
        }
    }
}

void WornCloth::start(const std::vector<WornShell>* shells, const Fabric& fabric, int under) {
    clear();
    shells_ = shells;
    if (!shells) {
        return;
    }
    parts_.resize(shells->size());
    wave_ = std::clamp(0.032f * std::pow(std::max(fabric.bend, 1e-6f) / 7e-5f, 0.2f), 0.02f, 0.075f);
    for (size_t k = 0; k < shells->size(); ++k) {
        const WornShell& shell = (*shells)[k];
        Part& part = parts_[k];
        std::vector<Vec> cut(shell.points.size());
        for (size_t n = 0; n < cut.size(); ++n) {
            cut[n] = shell.points[n].at;
        }
        // What is worn under something else hardly moves in there. A knit is cut close and gives instead of folding.
        const bool bUnder = (under & (1 << shell.part)) != 0;
        std::vector<float> reach = shell.reach;
        for (float& r : reach) {
            r *= bUnder ? 0.12f : 1.0f;
        }
        Fit fit = shell.fit;
        fit.slack *= bUnder ? 0.3f : fabric.shear < 30.0f ? 0.6f : 1.0f;
        // A cape is lined or thick, and its points stand wide apart: it bows over an elbow instead of breaking there.
        Fabric cloth = fabric;
        cloth.bend *= shell.cape ? kCapeStiff : 1.0f;
        part.sheet.wear(cut, reach, cloth, shell.cols, shell.rows, shell.gap <= 0.0f, fit);
        part.cut = cut;
        part.pushed.assign(cut.size(), {});
        part.loose = !shell.reach.empty() && *std::max_element(shell.reach.begin(), shell.reach.end()) > 0.08f;
        part.widest = shell.widest;
        part.span = shell.top - shell.bottom;
        part.off.assign(cut.size(), {});
        part.turns.assign(cut.size(), {});
    }
}

void WornCloth::knock(const Vec& at, const Vec& speed, float radius) {
    if (knocks_.size() < 16) {
        knocks_.push_back({at, speed, radius});
    }
    calm_ = 0.0f;
}

void WornCloth::step(const std::vector<WornBone>& bones, const Wind& wind, const std::vector<Capsule>& own, const std::vector<Capsule>& others, float wet, float seconds,
                     float time, bool coarse, const Plane* ground) {
    if (!any() || seconds <= 0.0f) {
        return;
    }
    // Where it is carried now; a body that was put somewhere else starts again there.
    bool bJumped = !started_;
    float moved = 0.0f;
    for (size_t k = 0; k < parts_.size(); ++k) {
        Part& part = parts_[k];
        part.before.swap(part.carried);
        (*shells_)[k].carry(bones, part.carried);
        bJumped = bJumped || part.before.size() != part.carried.size();
        for (size_t n = 0; !bJumped && n < part.carried.size(); n += 7) {
            const float far = distance(part.before[n], part.carried[n]);
            moved = std::max(moved, far);
        }
    }
    bJumped = bJumped || moved > 1.0f;
    if (bJumped) {
        for (Part& part : parts_) {
            part.before = part.carried;
            part.sheet.begin(part.carried);
        }
        started_ = true;
        calm_ = 0.0f;
        moved = 0.0f;
    }
    const float blowing = length(wind.velocity);
    const bool bQuiet = knocks_.empty() && wind.gusts.empty() && blowing < 0.35f && moved < 0.02f * seconds;
    calm_ = bQuiet ? calm_ : 0.0f;
    asleep_ = bQuiet && calm_ > 0.5f;
    if (asleep_) {
        // (It stays where it is on a body that breathes.)
        return;
    }
    const float each0 = coarse ? 1.0f / 30.0f : 1.0f / 60.0f;
    const int steps = std::max(1, static_cast<int>(std::ceil(seconds / each0 - 0.05f)));
    const float each = seconds / static_cast<float>(steps);
    float fastest = 0.0f;
    std::vector<Vec> now;
    // The bodies go from where they were to where they are over the steps.
    const bool bOwnWas = !bJumped && ownWas_.size() == own.size(), bOthersWas = !bJumped && othersWas_.size() == others.size();
    std::vector<Capsule> from, to, was;
    Shapes shapes;
    if (ground) {
        shapes.planes.push_back(*ground);
    }
    for (Part& part : parts_) {
        const bool bCape = (*shells_)[static_cast<size_t>(&part - parts_.data())].cape;
        from.clear();
        to.clear();
        const Vec middle = part.carried[part.carried.size() / 2];
        const float room = part.span + part.widest;
        const auto take = [&](const Capsule& body, const Capsule& before, bool bOwn) {
            const Vec bone = body.b - body.a;
            const float size = dot(bone, bone);
            const float t = size > 1e-8f ? std::clamp(dot(middle - body.a, bone) / size, 0.0f, 1.0f) : 0.0f;
            if (distance(body.a + bone * t, middle) < room + std::max(body.ra, body.rb)) {
                // (Another list than last time: not the same body, or one put somewhere else.)
                from.push_back(distance(before.a, body.a) < 0.7f && distance(before.b, body.b) < 0.7f ? before : body);
                to.push_back(body);
                if (bCape && bOwn) {  // it lies over what else is worn, and its points stand wide apart
                    for (Capsule* one : {&from.back(), &to.back()}) {
                        // (Feet are thin and wear thick shoes.)
                        one->ra = one->ra * kCapeWhole + kCapeClear + std::clamp(0.05f - one->ra, 0.0f, 0.02f);
                        one->rb = one->rb * kCapeWhole + kCapeClear + std::clamp(0.05f - one->rb, 0.0f, 0.02f);
                    }
                }
            }
        };
        if (part.loose) {
            for (size_t n = 0; n < own.size(); ++n) {
                take(own[n], bOwnWas ? ownWas_[n] : own[n], true);
            }
        }
        for (size_t n = 0; n < others.size(); ++n) {
            take(others[n], bOthersWas ? othersWas_[n] : others[n], false);
        }
        for (const Knock& knock : knocks_) {
            part.sheet.knock(knock.at, knock.speed, knock.radius);
        }
        now.resize(part.carried.size());
        for (int s = 0; s < steps; ++s) {
            const float share = static_cast<float>(s + 1) / static_cast<float>(steps);
            for (size_t n = 0; n < now.size(); ++n) {
                now[n] = mix(part.before[n], part.carried[n], share);
            }
            part.sheet.carry(now);
            const float past = static_cast<float>(s) / static_cast<float>(steps);
            was.resize(to.size());
            shapes.capsules.resize(to.size());
            for (size_t n = 0; n < to.size(); ++n) {
                const auto on = [&](float t) { return Capsule{mix(from[n].a, to[n].a, t), mix(from[n].b, to[n].b, t), to[n].ra, to[n].rb}; };
                was[n] = on(past);
                shapes.capsules[n] = on(share);
            }
            part.sheet.step(each, time + each * static_cast<float>(s), wind, shapes, wet, part.loose ? (bCape && coarse ? 14 : 10) : 6, &was);
        }
        const std::vector<Vec>& p = part.sheet.points();
        float shown = 0.0f;
        for (size_t n = 0; n < p.size(); ++n) {
            const Vec off = p[n] - part.carried[n];
            shown = std::max(shown, distance(off, part.off[n]));
            part.off[n] = off;
        }
        wornTurns((*shells_)[static_cast<size_t>(&part - parts_.data())], part.carried, p, part.turns);
        const WornShell& shell = (*shells_)[static_cast<size_t>(&part - parts_.data())];
        for (int j = 0; j < shell.rows; ++j) {
            for (int i = 0; i < shell.cols; ++i) {
                const auto two = [&](const std::vector<Vec>& grid, int di, int dj) {
                    const auto on = [&](int a, int b) { return grid[static_cast<size_t>(std::clamp(b, 0, shell.rows - 1) * shell.cols + shell.beside(a))]; };
                    return distance(on(i - di, j - dj), on(i + di, j + dj));
                };
                const auto left = [&](int di, int dj) {
                    const float long0 = two(part.cut, di, dj);
                    return long0 > 1e-4f ? std::clamp(1.0f - two(p, di, dj) / (long0 * (1.0f + 0.35f * shell.fit.slack)), -0.3f, 0.5f) : 0.0f;
                };
                part.pushed[static_cast<size_t>(j * shell.cols + i)] = {left(1, 0), left(0, 1), left(1, 1) - left(1, -1)};
            }
        }
        fastest = std::max(fastest, bCape ? shown / seconds : part.sheet.fastest());  // (a cape's yoke quivers unseen between two looks)
    }
    ownWas_ = own;
    othersWas_ = others;
    knocks_.clear();
    calm_ = bQuiet && fastest < 0.05f ? calm_ + seconds : 0.0f;
}

Vec WornCloth::moveOf(const Vec& unworn) const {
    float u = 0.0f, v = 0.0f;
    const int k = any() ? wornShellAt(*shells_, unworn, u, v) : -1;
    return k < 0 ? Vec{} : wornAt((*shells_)[static_cast<size_t>(k)], off(k), u, v);
}

float wornPack(const Vec& turn) {
    // A turn is up to 2 long each way.
    const auto part = [](float x) { return static_cast<int>(std::lround(std::clamp(x * 0.5f, -1.0f, 1.0f) * 127.0f)) + 128; };
    return static_cast<float>(part(turn.x) + 256 * part(turn.y) + 65536 * part(turn.z));
}

}  // namespace colony::cloth
