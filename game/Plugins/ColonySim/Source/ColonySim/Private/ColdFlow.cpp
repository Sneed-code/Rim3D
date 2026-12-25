#include "ColonySim/ColdFlow.h"

#include <algorithm>
#include <cmath>

// Cone of cold, the air: docs/design/abilities.md "Cone of cold".

namespace colony::cold {

namespace {

constexpr float kColdGap = 0.03f;   // metres a parcel is set off a surface it struck
constexpr int kColdKnocks = 7;      // after that many it is only a breath
constexpr int kColdSubSteps = 3;    // stretches a step at most, one for each knock

Vec coldAdd(const Vec& a, const Vec& b, float s = 1.0f) { return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }
Vec coldMul(const Vec& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float coldDot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float coldLen(const Vec& a) { return std::sqrt(coldDot(a, a)); }
Vec coldUnit(const Vec& a) {
    const float l = coldLen(a);
    return l > 1.0e-5f ? coldMul(a, 1.0f / l) : Vec{1.0f, 0.0f, 0.0f};
}
// Two ways square to it.
void coldAcross(const Vec& way, Vec& side, Vec& up) {
    const Vec z = std::abs(way.z) > 0.95f ? Vec{1.0f, 0.0f, 0.0f} : Vec{0.0f, 0.0f, 1.0f};
    side = coldUnit(Vec{way.y * z.z - way.z * z.y, way.z * z.x - way.x * z.z, way.x * z.y - way.y * z.x});
    up = Vec{side.y * way.z - side.z * way.y, side.z * way.x - side.x * way.z, side.x * way.y - side.y * way.x};
}

}  // namespace

Stream::Stream(const Numbers& numbers, const Vec& mouth, const Vec& way, uint64_t seed) : numbers_(numbers), start_(mouth), way_(coldUnit(way)), seed_(seed) {
    parcels_.reserve(static_cast<size_t>(std::max(0, numbers.parcels)));
}

void Stream::restore(const Numbers& numbers, const Saved& saved) {
    numbers_ = numbers;
    start_ = saved.start;
    way_ = saved.way;  // as it was: made a unit again it would come out a hair different
    seed_ = saved.seed;
    age_ = saved.age;
    out_ = saved.out;
    stopped_ = saved.stopped;
    parcels_ = saved.parcels;
}

float Stream::chance(int parcel, int what) const {
    uint64_t h = seed_ + static_cast<uint64_t>(parcel) * 0x9e3779b97f4a7c15ULL + static_cast<uint64_t>(what) * 0xc2b2ae3d27d4eb4fULL;
    h = (h ^ (h >> 30u)) * 0xbf58476d1ce4e5b9ULL;
    h = (h ^ (h >> 27u)) * 0x94d049bb133111ebULL;
    h ^= h >> 31u;
    return static_cast<float>(h >> 40u) * (1.0f / 16777216.0f);
}

void Stream::step(float dt, const Vec& mouth, bool blowing, const Meets& meets, std::vector<Strike>& strikes,
                  const std::function<void(const Parcel& p, const Vec& from)>& passes) {
    age_ += dt;
    if (!blowing) {
        stopped_ = true;
    }
    if (!stopped_) {
        const float share = std::min(1.0f, age_ / std::max(numbers_.seconds, dt));
        const int want = static_cast<int>(static_cast<float>(numbers_.parcels) * share + 0.5f);
        Vec side, up;
        coldAcross(way_, side, up);
        // Slowed by the air so that it just reaches: out along x = v / k (1 - e^(-k t)).
        const float opens = (numbers_.wide - numbers_.mouth) / numbers_.reach;
        for (; out_ < want; ++out_) {
            // Evenly over the mouth (a sunflower's seeds), each a little off its place.
            const float r = std::sqrt((static_cast<float>(out_ % 97) + chance(out_, 1)) / 97.0f);
            const float turn = static_cast<float>(out_ % 97) * 2.3999632f + 0.9f * chance(out_, 2);
            const float a = r * std::cos(turn);
            const float b = r * std::sin(turn);
            const float gust = 0.88f + 0.24f * chance(out_, 3);
            Parcel p;
            p.at = coldAdd(coldAdd(mouth, side, a * numbers_.mouth), up, b * numbers_.mouth * 0.9f);
            const Vec goes = coldUnit(coldAdd(coldAdd(way_, side, a * opens + 0.02f * (chance(out_, 4) - 0.5f)), up, b * opens + 0.02f * (chance(out_, 5) - 0.5f)));
            p.speed = coldMul(goes, numbers_.speed * gust);
            // The mouth may be half in a wall: then it comes from the middle.
            Met met;
            if (meets(mouth, p.at, kNoEntity, met)) {
                p.at = mouth;
            }
            parcels_.push_back(p);
        }
    }
    const float drag = std::exp(-dt * numbers_.speed / (numbers_.reach * 1.18f));
    size_t kept = 0;
    for (size_t i = 0; i < parcels_.size(); ++i) {
        Parcel p = parcels_[i];
        p.speed = coldMul(p.speed, drag);
        const float fast = coldLen(p.speed);
        p.speed.z -= numbers_.sink * dt * std::clamp(1.4f - fast / numbers_.speed * 2.0f, 0.1f, 1.0f);
        float left = dt;
        for (int part = 0; part < kColdSubSteps && left > 1.0e-4f; ++part) {
            const Vec from = p.at;
            const Vec to = coldAdd(p.at, p.speed, left);
            Met met;
            const bool struck = meets(from, to, p.last, met);
            p.at = struck ? coldAdd(met.at, met.normal, kColdGap) : to;
            p.gone += coldLen(Vec{p.at.x - from.x, p.at.y - from.y, p.at.z - from.z});
            passes(p, from);
            if (!struck) {
                break;
            }
            left *= 1.0f - std::clamp(met.t, 0.0f, 1.0f);
            const float into = -coldDot(p.speed, met.normal);
            const float speed = coldLen(p.speed);
            Strike s;
            s.at = met.at;
            s.normal = met.normal;
            s.way = coldUnit(p.speed);
            s.cold = p.cold * std::clamp(0.25f + 0.75f * into / std::max(6.0f, speed), 0.2f, 1.0f);
            s.hard = std::max(0.0f, into);
            s.thing = met.thing;
            s.pawn = met.pawn;
            strikes.push_back(s);
            p.last = met.pawn ? met.thing : kNoEntity;
            if (into > 0.0f) {
                // What went into the surface comes back a little and runs out over it, any way it likes, most of all on.
                const Vec along = coldAdd(p.speed, met.normal, into);
                Vec side, up;
                coldAcross(met.normal, side, up);
                const float turn = 6.2831853f * chance(static_cast<int>(i) * 31 + p.knocks, 11 + static_cast<int>(p.gone * 7.0f));
                const Vec out = coldAdd(coldMul(side, std::cos(turn)), up, std::sin(turn));
                p.speed = coldAdd(coldAdd(coldMul(along, numbers_.rub), met.normal, into * numbers_.bounce), out, into * numbers_.splash);
            }
            p.cold *= 0.86f;
            ++p.knocks;
        }
        const Vec off{p.at.x - start_.x, p.at.y - start_.y, p.at.z - start_.z};
        if (coldLen(off) <= numbers_.reach && coldLen(p.speed) >= numbers_.slowest && p.knocks < kColdKnocks && p.gone < numbers_.reach * 1.7f) {
            parcels_[kept++] = p;
        }
    }
    parcels_.resize(kept);
}

}  // namespace colony::cold
