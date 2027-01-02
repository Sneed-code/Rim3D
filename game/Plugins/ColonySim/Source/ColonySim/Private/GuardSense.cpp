#include "ColonySim/GuardSense.h"

#include <algorithm>
#include <cmath>

namespace colony {

GuardChoice guardSense(const GuardSelf& self, const std::vector<GuardThreat>& threats, const GuardMind& mind, float arc, float holds) {
    GuardChoice best;
    best.dx = self.fx;
    best.dy = self.fy;
    if (threats.empty()) {
        return best;
    }
    // Which way to face: toward the threat, or between two of them, that has the most damage before it. Something further off counts less.
    const float inside = std::cos(std::max(5.0f, arc - 8.0f) * 3.14159265f / 180.0f);
    const auto weight = [&](const GuardThreat& t) { return t.damage / (1.0f + std::max(0.0f, t.soon)); };
    float most = -1.0f;
    const auto tryWay = [&](float x, float y) {
        const float len = std::hypot(x, y);
        if (len < 1.0e-3f) {
            return;
        }
        x /= len;
        y /= len;
        float sum = 0.0f;
        for (const GuardThreat& t : threats) {
            sum += x * t.dx + y * t.dy >= inside ? weight(t) : 0.0f;
        }
        sum *= 1.0f + 0.02f * (x * self.fx + y * self.fy);  // all else the same, the way they face already
        if (sum > most) {
            most = sum;
            best.dx = x;
            best.dy = y;
        }
    };
    for (size_t i = 0; i < threats.size(); ++i) {
        tryWay(threats[i].dx, threats[i].dy);
        for (size_t j = i + 1; j < threats.size() && threats.size() <= 12; ++j) {
            tryWay(threats[i].dx + threats[j].dx, threats[i].dy + threats[j].dy);
        }
    }
    float soonest = 1.0e9f, hardest = 0.0f, late = 0.0f;
    std::vector<int> who;
    for (const GuardThreat& t : threats) {
        if (best.dx * t.dx + best.dy * t.dy < inside) {
            best.gets += t.damage;
            continue;
        }
        best.stops += t.damage;
        soonest = std::min(soonest, t.soon);
        hardest = std::max(hardest, t.soon <= mind.soon ? t.damage : 0.0f);
        late = std::max(late, t.flies && t.soon < mind.dodge ? t.damage : 0.0f);
        if (std::find(who.begin(), who.end(), t.who) == who.end()) {
            who.push_back(t.who);
        }
    }
    best.attackers = static_cast<int>(who.size());
    const float stops = std::min(best.stops, holds);
    if (stops < mind.least || soonest > mind.soon || best.gets > mind.behind * std::max(best.stops, 1.0e-3f)) {
        return best;
    }
    // Held fast, there is nothing better to do.
    const bool stuck = self.legs < mind.stuck;
    // Too many for one dodge: what one of them misses the next one hits.
    const bool many = static_cast<float>(best.attackers) >= mind.many && stops >= 1.5f * mind.least;
    // One hard blow or shot that they can't get away from any more.
    const bool heavy = hardest >= mind.heavy && (!self.canDodge || late >= mind.heavy);
    // Badly hurt: no more chances.
    const bool hurt = self.health < mind.hurt && (!self.canDodge || late >= mind.least);
    best.guard = stuck || many || heavy || hurt;
    return best;
}

}  // namespace colony
