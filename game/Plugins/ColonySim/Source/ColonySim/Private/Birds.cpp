#include "ColonySim/Birds.h"

#include <algorithm>
#include <cmath>

namespace colony {
namespace {

constexpr float kBirdPi = 3.14159265f;
constexpr float kBirdArriveAt = 140.0f;   // metres from the viewer a new bird comes in from
constexpr float kBirdTooFar = 220.0f;     // and past which it is let go and comes in again
constexpr float kBirdNearest = 12.0f;     // perches are looked for between these distances of the viewer
constexpr float kBirdFarthest = 75.0f;
constexpr float kBirdApart = 0.9f;        // metres between two that sit side by side
constexpr float kBirdClear = 3.0f;        // metres it keeps over whatever it flies across
constexpr float kBirdApproach = 9.0f;     // metres from its perch it starts to come down to it
constexpr float kBirdGiveUp = 25.0f;      // seconds before it tries another perch
constexpr float kBirdCliff = 15.0f;       // metres of rise ahead it goes round instead of over
constexpr float kBirdEvery = 2.5f;        // seconds between two that arrive

float birdDistance(const BirdSpot& a, float x, float y) { return std::hypot(a.x - x, a.y - y); }

float birdTurn(float from, float to) { return std::remainder(to - from, 2.0f * kBirdPi); }

float birdEase(float from, float to, float seconds, float rate) {
    return from + (to - from) * std::min(1.0f, seconds * rate);
}

}  // namespace

void BirdFlock::step(float seconds, float eyeX, float eyeY, int most, bool rest, const BirdWorld& world) {
    if (seconds <= 0.0f) {
        return;
    }
    seconds = std::min(seconds, 0.1f);
    const size_t want = static_cast<size_t>(std::max(0, most));
    if (birds_.size() > want) {
        birds_.resize(want);
    }
    untilNext_ -= seconds;
    if (birds_.size() < want && untilNext_ <= 0.0f && !rest) {
        untilNext_ = kBirdEvery;
        arrive(birds_.emplace_back(), eyeX, eyeY, world);
    }
    for (Bird& bird : birds_) {
        if (birdDistance(bird.at, eyeX, eyeY) > kBirdTooFar) {
            arrive(bird, eyeX, eyeY, world);
        }
        if (bird.mode == BirdMode::Sit) {
            sit(bird, seconds, rest, world);
        } else {
            fly(bird, seconds, eyeX, eyeY, world);
        }
    }
}

void BirdFlock::scare(float x, float y, float range) {
    for (Bird& bird : birds_) {
        const float far = birdDistance(bird.at, x, y);
        if (far > range) {
            continue;
        }
        bird.noise = BirdSpot{x, y, 0.0f};
        bird.noiseRange = range;
        if (bird.mode == BirdMode::Fly) {
            flee(bird);
        } else if (bird.startle < 0.0f) {
            // The nearest go first, the rest a moment after them.
            bird.startle = 0.1f + 0.6f * (far / std::max(range, 1.0f)) * rng_.range(0.5f, 1.0f);
        }
    }
}

void BirdFlock::arrive(Bird& bird, float eyeX, float eyeY, const BirdWorld& world) {
    bird = Bird{};
    const float angle = rng_.range(-kBirdPi, kBirdPi);
    bird.at.x = eyeX + std::cos(angle) * kBirdArriveAt;
    bird.at.y = eyeY + std::sin(angle) * kBirdArriveAt;
    bird.at.z = world.top(bird.at.x, bird.at.y) + rng_.range(10.0f, 20.0f);
    bird.heading = angle > 0.0f ? angle - kBirdPi : angle + kBirdPi;
    bird.speed = kind_.cruise;
    bird.goal = BirdSpot{eyeX, eyeY, bird.at.z};
    bird.beat = rng_.unit();
}

void BirdFlock::takeOff(Bird& bird) {
    bird.mode = BirdMode::Fly;
    bird.startle = -1.0f;
    bird.landing = false;
    bird.wait = 0.0f;
    bird.speed = 2.0f;
    bird.climb = 2.5f;
    bird.beat = 0.0f;
    bird.stroke = rng_.range(2.0f, 4.0f);  // it flaps hard to get going
    const float reach = rng_.range(20.0f, 45.0f);
    bird.goal = BirdSpot{bird.at.x + std::cos(bird.heading) * reach, bird.at.y + std::sin(bird.heading) * reach, bird.at.z + rng_.range(4.0f, 9.0f)};
}

void BirdFlock::flee(Bird& bird) {
    float away = std::atan2(bird.at.y - bird.noise.y, bird.at.x - bird.noise.x);
    away += rng_.range(-0.5f, 0.5f);
    const float reach = bird.noiseRange + rng_.range(20.0f, 50.0f);
    bird.goal = BirdSpot{bird.at.x + std::cos(away) * reach, bird.at.y + std::sin(away) * reach, bird.at.z + rng_.range(6.0f, 14.0f)};
    bird.landing = false;
    bird.fear = rng_.range(12.0f, 25.0f);
    bird.wait = 0.0f;
}

bool BirdFlock::choosePerch(Bird& bird, float eyeX, float eyeY, const BirdWorld& world) {
    float x = eyeX;
    float y = eyeY;
    float nearest = kBirdNearest;
    float farthest = kBirdFarthest;
    // Half the time next to another that already sits: that is all a flock is.
    if (rng_.unit() < 0.5f) {
        const Bird& other = birds_[rng_.below(static_cast<uint32_t>(birds_.size()))];
        if (&other != &bird && other.mode == BirdMode::Sit && other.startle < 0.0f && birdDistance(other.at, eyeX, eyeY) < kBirdFarthest) {
            x = other.at.x;
            y = other.at.y;
            nearest = 1.0f;
            farthest = 10.0f;
        }
    }
    BirdSpot spot;
    if (!world.findPerch(rng_, x, y, nearest, farthest, spot)) {
        return false;
    }
    if (bird.noiseRange > 0.0f && birdDistance(spot, bird.noise.x, bird.noise.y) < bird.noiseRange && bird.fear > -30.0f) {
        return false;  // not back to where it was frightened, for half a minute more
    }
    for (const Bird& other : birds_) {
        if (&other == &bird) {
            continue;
        }
        const BirdSpot& taken = other.mode == BirdMode::Sit ? other.at : other.goal;
        if ((other.mode == BirdMode::Sit || other.landing) && birdDistance(taken, spot.x, spot.y) < kBirdApart) {
            return false;
        }
    }
    bird.goal = spot;
    bird.landing = true;
    bird.wait = kBirdGiveUp;
    return true;
}

void BirdFlock::sit(Bird& bird, float seconds, bool rest, const BirdWorld& world) {
    bird.pitch = birdEase(bird.pitch, 0.0f, seconds, 8.0f);
    bird.bank = birdEase(bird.bank, 0.0f, seconds, 8.0f);
    if (bird.startle >= 0.0f) {
        bird.startle -= seconds;
        if (bird.startle < 0.0f) {
            takeOff(bird);
            bird.climb = 4.0f;
            flee(bird);
        }
        return;
    }
    if (!rest) {
        bird.wait -= seconds;
    }
    bird.look -= seconds;
    if (bird.look <= 0.0f) {
        // Looks straight on most of the time, with quick glances aside.
        const bool aside = bird.pose == 0 && kind_.sitPoses > 1;
        bird.pose = aside ? 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(kind_.sitPoses - 1))) : 0;
        bird.look = aside ? rng_.range(0.6f, 2.5f) : rng_.range(1.5f, 7.0f);
        if (bird.wait <= 0.0f || !world.holds(bird.at)) {
            takeOff(bird);
        }
    }
}

void BirdFlock::fly(Bird& bird, float seconds, float eyeX, float eyeY, const BirdWorld& world) {
    bird.fear = std::max(bird.fear - seconds, -60.0f);
    bird.wait -= seconds;
    const float toGoal = birdDistance(bird.goal, bird.at.x, bird.at.y);
    if (bird.landing ? bird.wait <= 0.0f : (bird.wait <= 0.0f && bird.fear <= 0.0f && toGoal < 60.0f)) {
        bird.landing = false;
        if (!choosePerch(bird, eyeX, eyeY, world)) {
            bird.wait = 0.5f;
        }
    }
    if (!bird.landing && birdDistance(bird.goal, bird.at.x, bird.at.y) < 12.0f) {
        // Nowhere to sit yet, or still frightened: on in a wide curve, round the viewer once it is calm.
        const float turn = bird.heading + rng_.range(0.3f, 1.0f);
        const float back = std::atan2(eyeY - bird.at.y, eyeX - bird.at.x);
        const bool home = bird.fear <= 0.0f && birdDistance(bird.at, eyeX, eyeY) > kBirdFarthest;
        const float way = home ? back : turn;
        bird.goal = BirdSpot{bird.at.x + std::cos(way) * 40.0f, bird.at.y + std::sin(way) * 40.0f, world.top(bird.at.x, bird.at.y) + rng_.range(8.0f, 16.0f)};
    }

    const float dx = bird.goal.x - bird.at.x;
    const float dy = bird.goal.y - bird.at.y;
    const float dz = bird.goal.z - bird.at.z;
    const float left = std::hypot(dx, dy);
    const bool close = bird.landing && left < kBirdApproach;

    // Touching down: it settles the last bit onto its feet.
    if (close && left < 0.35f && std::fabs(dz) < 0.35f) {
        bird.at.x = birdEase(bird.at.x, bird.goal.x, seconds, 12.0f);
        bird.at.y = birdEase(bird.at.y, bird.goal.y, seconds, 12.0f);
        bird.at.z = birdEase(bird.at.z, bird.goal.z, seconds, 12.0f);
        bird.pitch = birdEase(bird.pitch, 0.0f, seconds, 10.0f);
        bird.bank = birdEase(bird.bank, 0.0f, seconds, 10.0f);
        if (left < 0.05f && std::fabs(dz) < 0.05f) {
            bird.at = bird.goal;
            bird.mode = BirdMode::Sit;
            bird.landing = false;
            bird.pose = 0;
            bird.speed = 0.0f;
            bird.climb = 0.0f;
            bird.wait = rng_.range(20.0f, 90.0f);
            bird.look = rng_.range(0.5f, 3.0f);
            return;
        }
    } else {
        // Turning: tighter the slower it goes, so that it never circles its own perch.
        const float wanted = birdTurn(bird.heading, std::atan2(dy, dx));
        const float most = close ? 7.0f : 1.8f;
        const float rate = std::clamp(wanted * 3.0f, -most, most);
        bird.heading = std::remainder(bird.heading + std::clamp(rate * seconds, -std::fabs(wanted), std::fabs(wanted)), 2.0f * kBirdPi);
        // Slowing down for the perch, more so while it still points the wrong way.
        float speed = close ? std::min(kind_.cruise, 0.8f + left * 1.1f) * std::max(0.15f, std::cos(wanted)) : kind_.cruise;
        speed = std::max(speed, 0.2f);
        const float gain = (speed < bird.speed ? 14.0f : 6.0f) * seconds;
        bird.speed += std::clamp(speed - bird.speed, -gain, gain);
        bird.at.x += std::cos(bird.heading) * bird.speed * seconds;
        bird.at.y += std::sin(bird.heading) * bird.speed * seconds;

        // Height: over everything on its way, then down onto the perch from a little above it.
        float height = bird.goal.z + (bird.landing ? std::min(left * 0.25f, 8.0f) : 0.0f);
        if (!close) {
            float rise = 0.0f;
            for (const float ahead : {0.0f, 5.0f, 12.0f}) {
                const float x = bird.at.x + std::cos(bird.heading) * ahead;
                const float y = bird.at.y + std::sin(bird.heading) * ahead;
                const float over = world.top(x, y) + kBirdClear;
                height = std::max(height, over);
                rise = over - bird.at.z;
            }
            if (rise > kBirdCliff && toGoal > 12.0f && std::fabs(wanted) < 0.5f) {
                // A cliff: round it.
                const float way = bird.heading + 2.0f;
                bird.goal = BirdSpot{bird.at.x + std::cos(way) * 45.0f, bird.at.y + std::sin(way) * 45.0f, bird.at.z + 8.0f};
                bird.landing = false;
                bird.wait = 4.0f;
            }
        }
        const float climb = std::clamp((height - bird.at.z) * 1.6f, -5.0f, 5.0f);
        bird.climb = birdEase(bird.climb, climb, seconds, 5.0f);
        bird.at.z += bird.climb * seconds;

        const float lean = std::clamp(std::atan(rate * bird.speed / 9.81f), -0.8f, 0.8f);
        const float nose = close ? 0.35f * (1.0f - left / kBirdApproach) : 0.6f * std::atan2(bird.climb, std::max(bird.speed, 3.0f));
        bird.bank = birdEase(bird.bank, lean, seconds, 5.0f);
        bird.pitch = birdEase(bird.pitch, nose, seconds, 5.0f);
    }

    // Wings: strokes and glides by turns; it always flaps when it climbs, hurries or slows down.
    const bool effort = bird.climb > 0.8f || bird.fear > 0.0f || bird.speed < kind_.cruise * 0.8f;
    if (bird.stroke > 0.0f) {
        bird.stroke -= seconds;
        if (bird.stroke <= 0.0f) {
            bird.stroke = effort ? 0.5f : -rng_.range(0.6f, 1.8f);
        }
    } else {
        bird.stroke += seconds;
        if (bird.stroke >= 0.0f || effort) {
            bird.stroke = rng_.range(1.2f, 3.5f);
        }
    }
    const int poses = std::max(1, kind_.flyPoses);
    if (bird.stroke > 0.0f || bird.pose != kind_.glidePose) {
        bird.beat += seconds / std::max(0.05f, kind_.beatSeconds);
        bird.beat -= std::floor(bird.beat);
        const int before = bird.pose;
        bird.pose = std::min(poses - 1, static_cast<int>(bird.beat * static_cast<float>(poses)));
        if (bird.stroke <= 0.0f) {
            // The wings stop when they come past the glide, however few frames a second there are.
            const int gone = (bird.pose - before + poses) % poses;
            const int need = (kind_.glidePose - before + poses) % poses;
            if (need <= gone) {
                bird.pose = kind_.glidePose;
                bird.beat = (static_cast<float>(bird.pose) + 0.5f) / static_cast<float>(poses);
            }
        }
    }
}

}  // namespace colony
