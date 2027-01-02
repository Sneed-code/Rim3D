#include "ColonySim/SoftSwing.h"

#include <algorithm>
#include <cmath>

namespace colony::soft {

namespace {
using arm::add;
using arm::dot;
using arm::length;
using arm::mul;
using arm::sub;

constexpr double kSoftStep = 1.0 / 240.0;
constexpr double kSoftSideways = 1.3;   // times the stiffness: the breastbone and the side of the chest hold it there
constexpr double kSoftInOut = 1.7;      // the ribs behind it
constexpr double kSoftInto = 0.4;       // the share of a move towards the ribs that is drawn: it flattens, it doesn't sink in
constexpr double kSoftLargest = 2.3;    // the mass at the old end of the slider (1)
constexpr double kSoftMostShock = 600;  // cm/s in one frame: more is a correction of the animation, not a movement
}  // namespace

double breastMass(double size, double weight) {
    // Volume roughly doubles from the default to MakeHuman's largest cup, and again to our largest; halves to the smallest.
    const double at = std::clamp(size, -1.0, 2.0);
    const double most = 2.6 + 3.9 * std::max(at - 1.0, 0.0);
    return std::clamp(std::pow(2.0, 1.2 * (at + 0.3 * std::clamp(weight, -1.0, 1.0))), 0.35, most);
}

Spring breastSpring(double looseness, double mass) {
    // The same tissue with more weight on it swings slower (stiffness / mass) and settles later (damping / root of mass).
    // Beyond the old largest size there is more tissue to hold it too: half of that, or it would hang like a pendulum.
    const double loose = std::clamp(looseness, 0.0, 1.0);
    const double m = std::clamp(mass, 0.2, 7.0);
    const double held = m <= kSoftLargest ? m : kSoftLargest * std::sqrt(m / kSoftLargest);
    Spring s;
    s.stiffness = (165.0 + (72.0 - 165.0) * loose) / held;
    s.damping = (6.7 + (3.9 - 6.7) * loose) / std::sqrt(held);
    s.room = std::min((7.0 + 4.0 * loose) * std::pow(m, 0.5), 18.0);
    return s;
}

V3 breastMiddle(double shoulders, double mass) {
    // Measured on the base body (30.8 cm between the shoulder joints): 9.8 to the side, 12.5 ahead, 3.4 down for the default
    // size; 10.5, 15, 6 at MakeHuman's largest.
    const double k = shoulders / 30.8;
    const double big = std::cbrt(std::clamp(mass, 0.2, 7.0));
    return V3{(7.6 + 2.2 * big) * k, (4.5 + 8.0 * big) * k, (4.7 - 8.1 * big) * k};
}

Ball breastBall(const V3& shoulderL, const V3& shoulderR, const V3& ahead, double mass, bool right) {
    // Small and average: one ball before the breastbone, as it always was; arms and guns are posed against that. Large ones stand
    // out to the sides, and arms went through them: from there on it is the ball the skin itself makes, measured on the body at
    // the slider's 0.6, 1, 1.5 and 2 (the skin lies within a centimetre of it).
    const V3 across = sub(shoulderR, shoulderL);
    const double shoulders = length(across);
    const double k = shoulders / 30.8;
    const double big = std::cbrt(std::clamp(mass, 0.2, 7.0));
    const double real = std::clamp((mass - 1.4) / 0.8, 0.0, 1.0);
    const V3 side = arm::normal(across);
    const double aside = (4.0 + 3.8 * big) * k * real;
    Ball ball;
    ball.radius = (0.2 - 0.02 * real) * shoulders * big;
    ball.middle = add(mul(side, right ? aside : -aside), mul(ahead, (2.7 + 7.1 * big) * k * real + 0.5 * ball.radius * (1.0 - real)));
    ball.middle = sub(ball.middle, mul(arm::cross(ahead, side), (0.5 + 5.8 * big) * k * real));
    return ball;
}

V3 swing(Swing& s, const Spring& spring, V3 place, V3 ahead, V3 up, double seconds) {
    const double frame = std::clamp(seconds, 0.0, 0.1);
    if (!s.started || length(sub(place, s.place)) > 50.0) {
        s = Swing{};
        s.place = place;
        s.started = true;
        return s.offset;
    }
    const V3 side = arm::cross(ahead, up);
    const double room = std::max(spring.room, 0.1);
    if (frame > 1e-5) {
        const V3 speed = mul(sub(place, s.place), 1.0 / frame);
        V3 shock = sub(speed, s.speed);
        const double much = length(shock);
        if (much > kSoftMostShock) {
            shock = mul(shock, kSoftMostShock / much);
        }
        s.place = place;
        s.speed = speed;
        const int steps = std::max(1, static_cast<int>(std::ceil(frame / kSoftStep)));
        const double dt = frame / steps;
        for (int i = 0; i < steps; ++i) {
            // Harder towards the limit; never so hard that a step overshoots.
            const double far = length(s.offset) / room;
            const double hard = spring.stiffness * std::min(1.0 + far * far * far, 12.0);
            const V3 pull = add(add(mul(side, kSoftSideways * dot(s.offset, side)), mul(ahead, kSoftInOut * dot(s.offset, ahead))),
                                mul(up, dot(s.offset, up)));
            s.velocity = sub(s.velocity, mul(shock, 1.0 / steps));
            s.velocity = sub(s.velocity, mul(add(mul(pull, hard), mul(s.velocity, spring.damping)), dt));
            s.offset = add(s.offset, mul(s.velocity, dt));
        }
    }
    // Drawn inside the room, flattening out towards its edge; less of it towards the ribs.
    const double far = length(s.offset) / room;
    V3 shown = mul(s.offset, 1.0 / std::cbrt(1.0 + far * far * far));
    const double in = -dot(shown, ahead);
    if (in > 0.0) {
        shown = add(shown, mul(ahead, in * (1.0 - kSoftInto)));
    }
    return shown;
}

}  // namespace colony::soft
