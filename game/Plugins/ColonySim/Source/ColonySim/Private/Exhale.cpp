// Smoke breathed out and off the ember (docs/design/smoking.md).
#include "ColonySim/Exhale.h"

#include <algorithm>
#include <cmath>

namespace colony::exhale {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kExhaleTwoPi = 6.28318530718f;

V exAdd(const V& a, const V& b) { return V{a.x + b.x, a.y + b.y, a.z + b.z}; }
V exSub(const V& a, const V& b) { return V{a.x - b.x, a.y - b.y, a.z - b.z}; }
V exMul(const V& a, float s) { return V{a.x * s, a.y * s, a.z * s}; }
float exDot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float exLength(const V& a) { return std::sqrt(exDot(a, a)); }
V exCross(const V& a, const V& b) { return V{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V exUnit(const V& a, const V& other) {
    const float d = exLength(a);
    return d > 1.0e-5f ? exMul(a, 1.0f / d) : other;
}
float exSmooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Swirls that neither gather nor part the smoke: the curl of a few slow waves, each running its own way.
V exCurl(const V& at, float clock, float size) {
    struct Wave {
        V k, a;
        float speed, phase;
    };
    static const Wave waves[] = {{{0.9f, 0.3f, 0.5f}, {0.2f, 0.8f, -0.5f}, 0.50f, 0.3f},  {{-0.5f, 1.0f, 0.3f}, {0.7f, 0.2f, 0.6f}, 0.43f, 1.9f},
                                 {{0.3f, -0.6f, 1.1f}, {-0.6f, 0.7f, 0.3f}, 0.61f, 4.1f}, {{1.6f, 1.1f, -0.9f}, {0.3f, -0.4f, 0.5f}, 0.92f, 2.7f},
                                 {{-1.2f, 0.7f, 1.9f}, {0.5f, 0.3f, 0.2f}, 1.10f, 5.3f}};
    V sum;
    for (const Wave& w : waves) {
        const float phase = exDot(w.k, at) / size + clock * w.speed + w.phase;
        sum = exAdd(sum, exMul(exCross(w.k, w.a), std::cos(phase)));
    }
    return exMul(sum, 0.55f);
}

}  // namespace

Kind kindFrom(const std::string& smokes) {
    return smokes == "joint" ? Kind::Joint : smokes == "pipe" ? Kind::Pipe : smokes == "bong" ? Kind::Bong : smokes == "cough" ? Kind::Cough : Kind::None;
}

float Puff::thickness() const {
    // Seen through its middle: so much smoke over the round it fills.
    return 1.0f - std::exp(-smoke / std::max(1.0e-6f, radius * radius));
}

void Smoker::begin(uint64_t seed) {
    *this = Smoker();
    rng_ = Rng(splitMix64(seed), 77);
    begun_ = true;
    side_ = rng_.unit() < 0.5f ? -1.0f : 1.0f;
}

// A draw of `drew` seconds is over; the next one is `free` seconds away.
void Smoker::drawn(const Person& person, float drew, float free, float ended) {
    const float big = person.kind == Kind::Bong ? 2.4f : person.kind == Kind::Pipe ? 1.25f : 1.0f;
    const float pick = rng_.unit();
    way_ = pick < 0.34f ? Way::Ahead : pick < 0.54f ? Way::Up : pick < 0.66f ? Way::Aside : pick < 0.83f ? Way::Nose : pick < 0.93f ? Way::Slow : Way::Rings;
    if (person.kind == Kind::Bong && (way_ == Way::Nose || way_ == Way::Rings)) {
        way_ = Way::Ahead;  // too much of it
    }
    if (rng_.unit() < 0.3f) {
        side_ = -side_;
    }
    amount_ = std::clamp(0.55f + 0.4f * drew, 0.6f, 1.5f) * big * rng_.range(0.8f, 1.2f);
    hold_ = rng_.range(0.45f, 1.1f);
    bool filmed = false;
    for (size_t i = 0; person.breaths != nullptr && i < person.breaths->size(); ++i) {
        const float after = (*person.breaths)[i] - ended;
        for (const float later : {after, after + (person.loop ? person.length : 0.0f)}) {
            if (later >= 0.0f && later < free && (!filmed || later < hold_)) {
                hold_ = later;
                filmed = true;
            }
        }
    }
    whole_ = way_ == Way::Slow ? rng_.range(2.6f, 3.8f) : way_ == Way::Nose ? rng_.range(1.5f, 2.3f) : rng_.range(1.3f, 2.4f);
    whole_ *= person.kind == Kind::Bong ? 1.5f : 1.0f;
    // All of it is out before the next draw.
    if (filmed) {
        whole_ = std::min(whole_, std::max(0.5f, free - 0.25f - hold_));
    } else if (const float room = std::max(0.9f, free - 0.25f); hold_ + whole_ > room) {
        const float less = room / (hold_ + whole_);
        hold_ *= less;
        whole_ *= less;
    }
    left_ = whole_;
    owed_ = 0.0f;
    rings_ = way_ == Way::Rings ? 2 + static_cast<int>(rng_.below(3)) : 0;
    ringIn_ = 0.0f;
}

void Smoker::breathe(const Rules& rules, const Person& person, float seconds, std::vector<Puff>& out) {
    const V up{0.0f, 0.0f, 1.0f};
    const V ahead = exUnit(person.ahead, V{1.0f, 0.0f, 0.0f});
    const V right = exUnit(person.right, V{0.0f, -1.0f, 0.0f});
    const V over = exUnit(exCross(right, ahead), up);  // up along the face
    const float size = std::max(0.3f, person.size);
    const float gone = 1.0f - left_ / whole_;
    // Hard at first, trailing off.
    float push = std::pow(std::max(0.0f, 1.0f - gone), 0.7f) * exSmooth(gone * 9.0f + 0.25f);
    float speed = 1.9f;
    V way = exAdd(ahead, exMul(over, -0.10f));
    switch (way_) {
        case Way::Ahead: break;
        case Way::Up: way = exAdd(ahead, exMul(over, 0.95f)); speed = 2.1f; break;
        case Way::Aside: way = exAdd(exAdd(ahead, exMul(right, 0.85f * side_)), exMul(over, -0.05f)); speed = 1.8f; break;
        case Way::Nose: speed = 1.15f; break;
        case Way::Slow: way = exAdd(ahead, exMul(over, 0.15f)); speed = 0.32f; push = 0.6f + 0.4f * push; break;
        case Way::Rings: speed = 0.5f; break;
        case Way::Cough: speed = 2.3f; push = std::max(0.0f, std::sin(gone * 3.0f * 3.14159f)); break;  // in three bursts
        case Way::Count: break;
    }
    way = exUnit(way, ahead);
    if (way_ == Way::Rings && rings_ > 0) {
        lips_ = 0.75f;
        ringIn_ -= seconds;
        if (ringIn_ <= 0.0f) {
            constexpr int kRound = 14;
            const V along = exUnit(exAdd(ahead, exMul(over, rng_.range(0.15f, 0.45f))), ahead);
            const float wide = rng_.range(0.020f, 0.026f) * size;
            const float fast = rng_.range(0.55f, 0.85f);
            for (int i = 0; i < kRound; ++i) {
                Puff p;
                p.ring = true;
                p.middle = person.mouth;
                p.at = person.mouth;
                p.along = along;
                p.round = kExhaleTwoPi * static_cast<float>(i) / static_cast<float>(kRound);
                p.wide = wide;
                p.radius = 0.0085f * size;
                p.smoke = 0.000052f * amount_ * size * size;
                p.blown = exMul(along, fast);
                p.turn = rng_.range(0.0f, kExhaleTwoPi);
                p.spin = rng_.range(-0.4f, 0.4f);
                p.look = rng_.next();
                out.push_back(p);
            }
            --rings_;
            ringIn_ = rng_.range(0.45f, 0.7f);
        }
        left_ = std::max(left_, 0.4f);  // the rest follows after the last one
        return;
    }
    const bool nose = way_ == Way::Nose;
    lips_ = nose ? 0.0f : way_ == Way::Cough ? 0.9f * push : way_ == Way::Slow ? 0.55f : 0.30f + 0.15f * push;
    owed_ += seconds * rules.perSecond * (nose ? 3.6f : 1.0f) * (0.35f + 0.65f * push);
    while (owed_ >= 1.0f) {
        owed_ -= 1.0f;
        Puff p;
        const float v = speed * push * rng_.range(0.82f, 1.12f);
        V from = person.mouth;
        V to = way;
        float mouth = rules.mouthM * size;
        if (nose) {
            // Down out of both nostrils, a little apart, a thumb's width over the lips.
            const float s = rng_.unit() < 0.5f ? -1.0f : 1.0f;
            from = exAdd(exAdd(from, exMul(over, 0.024f * size)), exAdd(exMul(right, 0.008f * s * size), exMul(ahead, 0.006f * size)));
            to = exUnit(exAdd(exAdd(exMul(ahead, 0.55f), exMul(over, -1.0f)), exMul(right, 0.16f * s)), ahead);
            mouth *= 0.55f;
        }
        const V off{rng_.range(-1.0f, 1.0f), rng_.range(-1.0f, 1.0f), rng_.range(-1.0f, 1.0f)};
        to = exUnit(exAdd(to, exMul(off, 0.07f)), to);
        // Those of one frame are strung out along the way, not in a lump.
        p.at = exAdd(from, exMul(to, v * seconds * rng_.unit()));
        p.blown = exMul(to, v);
        p.radius = mouth * rng_.range(0.9f, 1.3f);
        p.smoke = 0.00060f * amount_ * size * size * rng_.range(0.7f, 1.3f) * (0.3f + 0.7f * push) * (nose ? 0.22f : 1.0f);
        p.heat = 0.45f;
        p.turn = rng_.range(0.0f, kExhaleTwoPi);
        p.spin = rng_.range(-0.9f, 0.9f);
        p.look = rng_.next();
        out.push_back(p);
    }
}

void Smoker::step(const Rules& rules, const Person& person, float seconds, std::vector<Puff>& out) {
    if (!begun_ || seconds <= 0.0f) {
        return;
    }
    seconds = std::min(seconds, 0.25f);
    float glow = person.lit ? 0.22f + 0.05f * std::sin(static_cast<float>(out.size()) + person.time * 3.1f) : 0.0f;
    const bool draws = !stopping_ && person.kind != Kind::None && person.draws != nullptr && !person.draws->empty() && person.length > 0.0f;
    if (draws) {
        const float now = person.time;
        const bool wrapped = last_ >= 0.0f && now < last_ - 0.02f;
        const size_t count = person.draws->size();
        for (size_t i = 0; i < count; ++i) {
            const MotionTake::Draw& d = (*person.draws)[i];
            if (now >= d.from && now <= d.to) {
                glow = 0.35f + 0.65f * exSmooth((now - d.from) / std::max(0.15f, 0.35f * (d.to - d.from)));
                left_ = hold_ = 0.0f;  // whatever was left of the last breath is swallowed
            }
            const bool over = last_ >= 0.0f && (wrapped ? (d.to > last_ || d.to <= now) : (d.to > last_ && d.to <= now));
            if (over && !(wrapped && !person.loop && d.to > last_)) {
                const bool last = i + 1 == count;
                const float next = !last ? (*person.draws)[i + 1].from : person.loop ? person.length + person.draws->front().from : person.length + 3.0f;
                drawn(person, d.to - d.from, next - d.to, d.to);
                if (person.kind == Kind::Cough) {
                    way_ = Way::Cough;
                    hold_ = 0.0f;
                    whole_ = left_ = 1.5f;
                    rings_ = 0;
                }
            }
        }
    }
    last_ = draws ? person.time : -1.0f;
    ember_ += (glow - ember_) * std::min(1.0f, seconds * (glow > ember_ ? 9.0f : 2.6f));

    lips_ = 0.0f;
    if (hold_ > 0.0f) {
        hold_ -= seconds;
    } else if (left_ > 0.0f) {
        breathe(rules, person, seconds, out);
        left_ -= seconds;
    }

    // The thread off the ember: thin, blue, straight up a hand's breadth, then it curls.
    if (person.lit && person.close && !stopping_) {
        wispOwed_ += seconds * rules.wispPerSecond;
        // A hand that moves draws the thread out thin: no row of dots behind it.
        const V from = tipKnown_ ? tipWas_ : person.tip;
        const float moved = exLength(exAdd(person.tip, exMul(from, -1.0f))) / std::max(0.001f, seconds);
        const float thin = 1.0f / (1.0f + std::pow(moved / 0.35f, 2.0f));
        while (wispOwed_ >= 1.0f) {
            wispOwed_ -= 1.0f;
            Puff p;
            p.at = exAdd(exAdd(from, exMul(exAdd(person.tip, exMul(from, -1.0f)), rng_.unit())), V{rng_.range(-0.0015f, 0.0015f), rng_.range(-0.0015f, 0.0015f), 0.14f * seconds * rng_.unit()});
            p.blown = V{0.0f, 0.0f, 0.16f};
            p.radius = 0.0060f;
            p.smoke = 0.0000085f * rng_.range(0.6f, 1.4f) * thin;
            p.heat = 1.0f;
            p.warmth = 1;
            p.turn = rng_.range(0.0f, kExhaleTwoPi);
            p.spin = rng_.range(-0.7f, 0.7f);
            p.look = rng_.next();
            out.push_back(p);
        }
    }
    tipWas_ = person.tip;
    tipKnown_ = person.lit;
}

void Cloud::step(const Rules& rules, float seconds, const Air& air, const Floor& floor) {
    seconds = std::clamp(seconds, 0.0f, 0.25f);
    clock_ = std::fmod(clock_ + seconds, 10000.0f);
    for (Puff& p : puffs_) {
        const V wind = air ? air(p.at) : V{};
        const float blows = exLength(wind);
        p.age += seconds;
        p.turn += p.spin * seconds;
        const float fast = exLength(p.blown);
        const float was = p.radius;
        if (p.ring) {
            // A ring holds itself together for a second or two, widening slowly; in any wind, or when it is spent, it is smoke like other.
            p.middle = exAdd(p.middle, exMul(exAdd(p.blown, wind), seconds));
            p.blown = exMul(p.blown, std::exp(-0.75f * seconds));
            p.wide += seconds * (0.020f + 0.02f * fast);
            p.radius += seconds * (0.0035f + 0.5f * rules.stirWind * blows);
            const V side = exUnit(exCross(p.along, V{0.0f, 0.0f, 1.0f}), V{1.0f, 0.0f, 0.0f});
            const V over = exCross(side, p.along);
            const float wobble = 1.0f + 0.05f * std::sin(p.round * 3.0f + p.age * 4.0f) * std::min(1.0f, p.age);
            p.at = exAdd(p.middle, exAdd(exMul(side, std::cos(p.round) * p.wide * wobble), exMul(over, std::sin(p.round) * p.wide * wobble)));
            p.ring = blows < 0.9f && p.age < 2.6f;
        } else {
            // A jet slows as it takes in air: as much as it widens by.
            p.blown = exMul(p.blown, 1.0f / (1.0f + rules.spread * fast * seconds / std::max(0.004f, p.radius)));
            const float eases = p.warmth == 1 ? std::min(1.0f, p.age * 0.9f) : std::min(1.0f, p.age * 2.5f);  // the ember's thread is smooth at first
            p.radius += seconds * (rules.spread * fast * (p.warmth == 1 ? 0.10f : 1.0f) + eases * (rules.stirStill + rules.stirWind * blows));
            p.heat *= (was * was) / (p.radius * p.radius);
            p.blown.z += rules.warm * p.heat * seconds;
            const V curl = exCurl(p.at, clock_, rules.curlM);
            const float stir = eases * (rules.curlStill + rules.curlWind * std::min(blows, 3.0f));
            p.at = exAdd(p.at, exMul(exAdd(exAdd(p.blown, wind), exMul(curl, stir)), seconds));
            if (floor) {
                const float low = floor(p.at) + 0.5f * p.radius;
                if (p.at.z < low) {
                    p.at.z = low;
                    p.blown.z = std::max(0.0f, p.blown.z);
                }
            }
        }
        p.smoke *= std::exp(-seconds / rules.settles);
    }
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [&rules](const Puff& p) { return p.thickness() < rules.seen * (p.warmth == 1 ? 3.0f : 1.0f) && p.age > 0.2f; }), puffs_.end());
    if (static_cast<int>(puffs_.size()) > rules.most) {
        std::stable_sort(puffs_.begin(), puffs_.end(), [](const Puff& a, const Puff& b) { return a.thickness() > b.thickness(); });
        puffs_.resize(static_cast<size_t>(rules.most));
    }
}

float atLips(const std::vector<MotionTake::Draw>& draws, float time, float length, bool loop, float ease) {
    float most = 0.0f;
    const auto near = [ease](const MotionTake::Draw& d, float t) {
        const float out = t < d.from ? d.from - t : t > d.to ? t - d.to : 0.0f;
        return exSmooth(1.0f - out / std::max(0.01f, ease));
    };
    for (const MotionTake::Draw& d : draws) {
        most = std::max(most, near(d, time));
        if (loop && length > 0.0f) {
            most = std::max({most, near(d, time - length), near(d, time + length)});
        }
    }
    return most;
}

V toLips(const V& held, const V& lips, float weight, float most) {
    V way = exMul(exSub(lips, held), std::clamp(weight, 0.0f, 1.0f));
    const float far = exLength(way);
    return far > most ? exMul(way, most / far) : way;
}

}  // namespace colony::exhale
