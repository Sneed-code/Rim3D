// In and out of a pool: the clips' own numbers, and where hands and feet belong (docs/design/pools.md "In and out").
#include "ColonySim/PoolMoves.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace colony {

namespace {

constexpr size_t kPoolRow = 28;
constexpr double kPoolWristRail = 0.6;    // cosine of how far a wrist bends, round a rail ...
constexpr double kPoolWristStone = 0.4;   // ... and pushing off the stone
constexpr double kPoolSoleM = 0.085;      // the clips' ankle over its sole, small metres
constexpr double kPoolLadderGirth = 0.7;

double poolSoft(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

SwimStroke poolStrokeOf(const std::string& name) {
    for (int i = 0; i < kSwimStrokes; ++i) {
        if (name == swimStrokeName(static_cast<SwimStroke>(i))) {
            return static_cast<SwimStroke>(i);
        }
    }
    return SwimStroke::None;
}

}  // namespace

namespace poolmove {
namespace {

// Which way the forearm points, for a hand `far` along `way` from its shoulder and the elbow on the side of `pole`.
arm::V3 poolForearm(const arm::V3& way, double far, double upperM, double foreM, const arm::V3& pole) {
    const double reach = std::clamp(far, std::abs(upperM - foreM) + 0.01, std::max(upperM + foreM, 0.02) * 0.999);
    const arm::V3 out = arm::normal(arm::sub(pole, arm::mul(way, arm::dot(pole, way))));
    const double c = std::clamp((upperM * upperM + reach * reach - foreM * foreM) / (2.0 * upperM * reach), -1.0, 1.0);
    const arm::V3 elbow = arm::add(arm::mul(way, upperM * c), arm::mul(out, upperM * std::sqrt(1.0 - c * c)));
    return arm::normal(arm::sub(arm::mul(way, reach), elbow));
}

}  // namespace

Contacts contacts(const PoolMove& move, double seconds, double size) {
    Contacts out;
    const size_t rows = move.contacts.size() / kPoolRow;
    if (rows < 2 || move.every <= 0.0f) {
        return out;
    }
    const double f = std::clamp(seconds / static_cast<double>(move.every), 0.0, static_cast<double>(rows - 1));
    const size_t i = std::min(static_cast<size_t>(f), rows - 2);
    const double u = f - static_cast<double>(i);
    const auto at = [&](size_t k) {
        return static_cast<double>(move.contacts[i * kPoolRow + k]) * (1.0 - u) + static_cast<double>(move.contacts[(i + 1) * kPoolRow + k]) * u;
    };
    const auto three = [&](size_t k) { return arm::V3{at(k), at(k + 1), at(k + 2)}; };
    // The ladder is one size for everybody; over the edge a larger body reaches further.
    const double grown = move.ladder ? 1.0 : size;
    for (size_t s = 0; s < 2; ++s) {
        const double sign = s == 0 ? 1.0 : -1.0;
        Hand& hand = out.hand[s];
        hand.weight = at(s * 10);
        hand.wrist = arm::mul(three(s * 10 + 1), grown);
        hand.fingers = arm::normal(three(s * 10 + 4));
        hand.palm = three(s * 10 + 7);
        hand.palm = arm::normal(arm::sub(hand.palm, arm::mul(hand.fingers, arm::dot(hand.palm, hand.fingers))));
        // At the ladder behind the hand, so the forearm comes the way the fingers go round the rail; behind the hands that push off
        // the stone.
        hand.elbow = move.ladder ? arm::sub(arm::V3{sign * 0.6, 0.0, -0.25}, hand.fingers) : arm::V3{sign * 0.6, 1.0, 0.1};
        Foot& foot = out.foot[s];
        foot.weight = at(20 + s * 4);
        foot.ankle = arm::mul(three(21 + s * 4), grown);
        foot.soleM = kPoolSoleM * static_cast<double>(kPoolGrown) * grown;
    }
    out.knee = move.ladder ? arm::V3{0.0, -1.0, 0.15} : arm::V3{};
    return out;
}

void settle(const PoolMove& move, Hand& hand, const arm::V3& shoulder, double upperM, double foreM, double size) {
    const double armM = upperM + foreM;
    const arm::V3 to = arm::sub(hand.wrist, shoulder);
    const double far = arm::length(to);
    if (hand.weight <= 0.0 || far < 1.0e-4 || armM < 1.0e-4) {
        hand.weight = 0.0;
        return;
    }
    hand.weight *= 1.0 - poolSoft((far / armM - 0.97) / 0.15);
    const arm::V3 way = poolForearm(arm::mul(to, 1.0 / far), far, upperM, foreM, hand.elbow);
    const double least = move.ladder ? kPoolWristRail : kPoolWristStone;
    if (const double c = arm::dot(way, hand.fingers); c < least) {
        const arm::V3 side = arm::normal(arm::sub(hand.fingers, arm::mul(way, c)));
        hand.fingers = arm::normal(arm::add(arm::mul(way, least), arm::mul(side, std::sqrt(1.0 - least * least))));
        hand.palm = arm::normal(arm::sub(hand.palm, arm::mul(hand.fingers, arm::dot(hand.palm, hand.fingers))));
    }
    if (!move.ladder) {
        hand.wrist.z += 0.20 * size * std::max(0.0, -hand.fingers.z - 0.1);
    }
}

double seatRiseM(const PoolMove& move, double girth) { return move.stroke == SwimStroke::SitIn ? 0.035 * std::max(0.0, girth) : 0.0; }

bool ladderFits(double girth) { return girth < kPoolLadderGirth; }

}  // namespace poolmove

const PoolMove* PoolMoveBook::of(SwimStroke stroke) const {
    for (const PoolMove& m : moves) {
        if (m.stroke == stroke) {
            return &m;
        }
    }
    return nullptr;
}

PoolMoveBook PoolMoveBook::read(const DefDatabase& defs) {
    PoolMoveBook book;
    for (const DefId id : defs.idsOfKind("PoolMoves")) {
        const Def& def = defs.get(id);
        const auto num = [&def](const char* path, double fallback) { return static_cast<float>(def.number(path, fallback)); };
        PoolMove m;
        m.stroke = poolStrokeOf(def.text("stroke"));
        m.clip = def.defName();
        m.seconds = num("seconds", 0.0);
        m.into = def.flag("into");
        m.ladder = def.flag("ladder");
        m.startOutM = num("startOutM", 0.0);
        m.endOutM = num("endOutM", 0.0);
        m.from = std::clamp(num("from", 0.0), 0.0f, m.seconds);
        m.to = std::clamp(num("to", 0.0), m.from, m.seconds);
        m.hipsM = num("hipsM", 1.0);
        m.every = num("every", 0.1);
        const size_t many = def.count("contacts");
        m.contacts.reserve(many);
        for (size_t i = 0; i < many; ++i) {
            m.contacts.push_back(num(("contacts." + std::to_string(i)).c_str(), 0.0));
        }
        if (m.stroke != SwimStroke::None && m.seconds > 0.0f && m.contacts.size() >= 2 * kPoolRow && m.contacts.size() % kPoolRow == 0) {
            book.moves.push_back(std::move(m));
        }
    }
    return book;
}

}  // namespace colony
