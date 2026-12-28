#include "ColonySim/AirTraffic.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>
#include <vector>

// Traffic in the air and on the ground (docs/design/air-traffic.md): who gets which place, who waits, who gives way, and how a craft is
// rolled into a hangar and out again. AirTraffic (AirTraffic.cpp) knows the places; this moves the craft.

namespace colony {

namespace {

constexpr float kSkyWayPi = 3.14159265358979f;
constexpr float kSkyWayDt = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
constexpr int64_t kSkyWayAskEvery = 15;        // steps between two rounds of giving places
constexpr int64_t kSkyWayLookEvery = 30;       // steps between two looks at a place that was given
constexpr int64_t kSkyWayPatience = 20 * kStepsPerRealSecondAt1x;  // waiting this long, any open ground will do
constexpr float kSkyWayLowFuel = 0.08f;        // or with this little left in the tank
constexpr int kSkyWayLayers = 4;               // of the stack they wait in
constexpr float kSkyWayLayerM = 8.0f;
constexpr float kSkyWayCrowdM = 60.0f;         // others this near it, or its place
constexpr float kSkyWayLowM = 14.0f;           // crossing among others it flies no lower, over those that stand
constexpr float kSkyWayAheadS = 6.0f;          // how far ahead it looks for others
constexpr float kSkyWayRollSpeed = 1.2f;       // m/s
constexpr int64_t kSkyWayParkSteps = 15 * kStepsPerRealSecondAt1x;  // on the pad this long, it is rolled in
constexpr int64_t kSkyWayPeopleSteps = 8 * kStepsPerRealSecondAt1x;

float skyWayTurn(float from, float to) {
    float d = std::fmod(to - from, 2.0f * kSkyWayPi);
    if (d > kSkyWayPi) {
        d -= 2.0f * kSkyWayPi;
    } else if (d <= -kSkyWayPi) {
        d += 2.0f * kSkyWayPi;
    }
    return d;
}

// Whether `other` keeps its way and the one with this rank and id gives way.
bool skyWayFirst(const AirBody& other, int rank, uint32_t id) { return other.rank != rank ? other.rank > rank : other.id < id; }

}  // namespace

bool AircraftSystem::standing(const Aircraft& a) const {
    switch (a.phase) {
        case AircraftPhase::Parked:
        case AircraftPhase::Spooling:
        case AircraftPhase::Settling:
        case AircraftPhase::Taxiing:
        case AircraftPhase::Wreck:
        case AircraftPhase::Overturned: return true;
        default: return false;
    }
}

bool AircraftSystem::waiting(const Aircraft& a) const { return a.phase == AircraftPhase::Flying && !a.cleared && a.waitSince >= 0; }

void AircraftSystem::keepPlace(uint32_t id, float x, float y, float yaw, int level) {
    if (Aircraft* a = get(id); a != nullptr && traffic_ != nullptr) {
        a->padX = x;
        a->padY = y;
        a->padYaw = yaw;
        a->padLevel = static_cast<int8_t>(level);
        a->cleared = true;
    }
}

void AircraftSystem::arrivedNew(uint32_t id, float x, float y, int level) {
    if (Aircraft* a = get(id); a != nullptr && traffic_ != nullptr) {
        a->padX = x;
        a->padY = y;
        a->padLevel = static_cast<int8_t>(level);
        a->cleared = false;
        a->rollThen = 3;
    }
}

// The floor of a hangar it stands in, not the roof over it.
float AircraftSystem::standGround(const Aircraft& a) const {
    const float top = groundAt(a.x, a.y);
    return traffic_ != nullptr && rollGround_ && top - a.z > 1.5f ? rollGround(a, a.x, a.y, true) : top;
}

bool AircraftSystem::beginFlight(Aircraft& a, std::string& error) {
    const AircraftSpec* s = spec(a.def);
    if (traffic_ != nullptr && s != nullptr && traffic_->underRoof(a, *s) && groundAt(a.x, a.y) - a.z > 1.5f) {
        AirSpot to;
        const RollWay way = traffic_->wayOut(a, *s, to);
        if (way != RollWay::Open) {
            error = way == RollWay::Taken ? "something stands on the pad before it" : "there is no way out from under this roof";
            return false;
        }
        a.rollX = to.x;
        a.rollY = to.y;
        a.rollYaw = to.yaw;
        a.rollThen = 1;
        setPhase(a, AircraftPhase::Taxiing);
        return true;
    }
    a.padX = a.x;
    a.padY = a.y;
    a.padYaw = a.yaw;
    a.padLevel = static_cast<int8_t>(traffic_ != nullptr ? traffic_->levelAt(a.x, a.y, a.z) : 0);
    a.rollThen = 0;
    a.cleared = false;
    a.waitSince = -1;
    setPhase(a, AircraftPhase::Spooling);
    return true;
}

// It can't fly on (its tank is dry, its rider is gone): down where it is, or on the nearest open ground if anything is there.
void AircraftSystem::setDownHere(Aircraft& a, const AircraftSpec& s) {
    a.padX = a.x;
    a.padY = a.y;
    a.padYaw = a.yaw;
    a.rollThen = 2;
    a.waitSince = -1;
    a.cleared = true;
    setPhase(a, AircraftPhase::Landing);
    if (traffic_ == nullptr) {
        return;
    }
    a.padLevel = static_cast<int8_t>(traffic_->levelAt(a.x, a.y, groundAt(a.x, a.y)));
    AirSpot spot;
    if (!traffic_->freeHere(a, s) && traffic_->findGround(a, s, a.x, a.y, 60.0f, spot)) {
        a.padX = spot.x;
        a.padY = spot.y;
        a.padYaw = spot.yaw;
        a.padLevel = static_cast<int8_t>(spot.level);
        if (std::hypot(spot.x - a.x, spot.y - a.y) > 2.0f) {
            a.order = AircraftOrder::Return;
            setPhase(a, AircraftPhase::Flying);
        }
    }
}

// ---- Who is up there -----------------------------------------------------------------------------

void AircraftSystem::lookAtAir() {
    air_.clear();
    for (const Aircraft& a : aircraft_) {
        const AircraftSpec* s = spec(a.def);
        if (s == nullptr || s->ground || standing(a)) {
            continue;
        }
        AirBody b;
        b.id = a.id;
        const bool column = a.phase == AircraftPhase::Landing || a.phase == AircraftPhase::Lifting;
        const bool hands = a.rider != kNoEntity && a.order == AircraftOrder::Hold;
        b.rank = a.phase == AircraftPhase::Crashing || hands ? 5 : column ? 3 : a.rider != kNoEntity || a.order == AircraftOrder::Ferry ? 2 : 1;
        b.x = a.x;
        b.y = a.y;
        b.z = a.z;
        b.vx = a.vx;
        b.vy = a.vy;
        b.yaw = a.yaw;
        b.length = s->size[0];
        b.width = s->size[1];
        b.height = s->size[2];
        b.column = !column ? 0 : a.phase == AircraftPhase::Landing ? -1 : 1;
        air_.push_back(b);
    }
    if (traffic_ != nullptr) {
        traffic_->shuttlesInAir(air_);
    }
}

void AircraftSystem::givePlaces() {
    queue_.clear();
    std::vector<Aircraft*> asking;
    for (Aircraft& a : aircraft_) {
        const AircraftSpec* s = spec(a.def);
        if (s == nullptr || s->ground || (a.phase != AircraftPhase::Flying && a.phase != AircraftPhase::Landing)) {
            continue;
        }
        if (a.cleared && (now_ + static_cast<int64_t>(a.id)) % kSkyWayLookEvery == 0 && a.order != AircraftOrder::Ferry && !traffic_->holds(a, *s)) {
            // Built over, knocked down, or somebody flown by hand set down on it: round again, unless it is all but down.
            if (a.phase == AircraftPhase::Flying || a.z - groundAt(a.x, a.y) > 3.0f) {
                if (a.rollThen == 2) {
                    setDownHere(a, *s);
                    continue;
                }
                a.cleared = false;
                if (a.phase == AircraftPhase::Landing) {
                    a.order = a.order == AircraftOrder::Hold ? AircraftOrder::Return : a.order;
                    setPhase(a, AircraftPhase::Flying);
                }
            }
        }
        const bool home = a.order == AircraftOrder::Return || (s->robot && a.target == kNoEntity && (a.order == AircraftOrder::Guard || a.order == AircraftOrder::Hold)) ||
                          (a.rider == kNoEntity && !s->rideable && a.order == AircraftOrder::Hold);
        if (a.phase != AircraftPhase::Flying || a.cleared || !home) {
            if (!home) {
                a.waitSince = -1;
            }
            continue;
        }
        if (a.waitSince < 0) {
            a.waitSince = now_;
        }
        asking.push_back(&a);
    }
    if (asking.empty()) {
        return;
    }
    const auto low = [&](const Aircraft& a) {
        const float share = fuelShare(a);
        return share >= 0.0f && share < 0.25f;
    };
    std::sort(asking.begin(), asking.end(), [&](const Aircraft* l, const Aircraft* r) {
        if (low(*l) != low(*r)) {
            return low(*l);
        }
        return l->waitSince != r->waitSince ? l->waitSince < r->waitSince : l->id < r->id;
    });
    {
        // A few of them each step, so that a hundred at once cost no more than one: the whole queue in kSkyWayAskEvery steps.
        const size_t each = std::max<size_t>(3, (asking.size() + kSkyWayAskEvery - 1) / kSkyWayAskEvery);
        const size_t first = static_cast<size_t>(now_ % kSkyWayAskEvery) * each;
        const std::vector<Aircraft*> turn(asking.begin() + static_cast<std::ptrdiff_t>(std::min(first, asking.size())),
                                          asking.begin() + static_cast<std::ptrdiff_t>(std::min(first + each, asking.size())));
        struct Full {
            float length;
            float width;
            bool ground;
        };
        std::vector<Full> full;  // a craft as big as one that found nothing won't either
        const bool places = traffic_->places();
        for (Aircraft* a : turn) {
            const AircraftSpec& s = *spec(a->def);
            const bool ground = !places || a->faction != kPlayerFaction || s.robot || now_ - a->waitSince >= kSkyWayPatience ||
                                (fuelShare(*a) >= 0.0f && fuelShare(*a) < kSkyWayLowFuel);
            const bool ours = a->faction == kPlayerFaction && !s.robot;
            const bool hopeless = ours && std::any_of(full.begin(), full.end(), [&](const Full& f) { return f.ground == ground && s.size[0] >= f.length && s.size[1] >= f.width; });
            AirSpot spot;
            if (!(hopeless ? traffic_->home(*a, s, spot) : traffic_->find(*a, s, ground, spot))) {
                if (ours && !hopeless) {
                    full.push_back(Full{s.size[0], s.size[1], ground});
                }
                continue;
            }
            a->padX = spot.x;
            a->padY = spot.y;
            a->padYaw = spot.yaw;
            a->padLevel = static_cast<int8_t>(spot.level);
            a->cleared = true;
            a->waitSince = -1;
            a->rollThen = 0;
        }
    }
    int rank = 0;
    for (const Aircraft* a : asking) {
        if (!a->cleared) {
            queue_[a->id] = rank++;
        }
    }
}

// The stack: round where it wants to land, in layers, all going round at the same pace.
void AircraftSystem::holdAt(const Aircraft& a, const AircraftSpec& s, float& x, float& y, float& z, float& yaw) const {
    const auto it = queue_.find(a.id);
    const int rank = it != queue_.end() ? it->second : 0;
    const int inLayer = (static_cast<int>(queue_.size()) + kSkyWayLayers - 1) / kSkyWayLayers;
    const float round = std::max(35.0f, 20.0f * static_cast<float>(inLayer) / (2.0f * kSkyWayPi));
    const float pace = std::min(9.0f, 0.5f * s.cruiseSpeed) / round;
    const float turn = 2.0f * kSkyWayPi / pace;
    const float along = std::fmod(static_cast<float>(now_ % 1080000) * kSkyWayDt, turn) * pace +
                        2.0f * kSkyWayPi * static_cast<float>(rank / kSkyWayLayers) / static_cast<float>(std::max(1, inLayer));
    x = a.padX + round * std::cos(along);
    y = a.padY + round * std::sin(along);
    yaw = along + 0.5f * kSkyWayPi;
    z = std::max(groundAt(a.padX, a.padY), clearanceGround(a)) + s.cruiseHeight + kSkyWayLayerM * static_cast<float>(rank % kSkyWayLayers);
}

// ---- Keeping apart -------------------------------------------------------------------------------

bool AircraftSystem::crowded(const Aircraft& a) const {
    return std::any_of(air_.begin(), air_.end(), [&](const AirBody& b) {
        return b.id != a.id && (std::hypot(b.x - a.x, b.y - a.y) < kSkyWayCrowdM ||
                                (a.order == AircraftOrder::Return && std::hypot(b.x - a.padX, b.y - a.padY) < kSkyWayCrowdM));
    });
}

float AircraftSystem::wayHeight(const Aircraft& a, const AircraftSpec& s) const {
    const float layer = static_cast<float>(a.id % static_cast<uint32_t>(kSkyWayLayers)) * (s.size[2] + 5.0f);
    return std::min(std::max(s.cruiseHeight, kSkyWayLowM) + layer, std::max(s.cruiseHeight, s.maxHeight - 2.0f));
}

void AircraftSystem::keepApart(const Aircraft& a, const AircraftSpec& s, float& wantVx, float& wantVy, float& wantZ, float& wantSpeed) const {
    const auto self = std::find_if(air_.begin(), air_.end(), [&](const AirBody& b) { return b.id == a.id; });
    if (self == air_.end()) {
        return;
    }
    const float mine = 0.5f * std::max(self->length, self->width);
    std::vector<std::pair<float, float>> shut;  // heights others are at, where it would come near them
    for (const AirBody& b : air_) {
        const bool first = skyWayFirst(b, self->rank, a.id);
        if (b.id == a.id || (!first && b.column != 0)) {
            continue;
        }
        const float rx = b.x - a.x;
        const float ry = b.y - a.y;
        const float room = mine + 0.5f * std::max(b.length, b.width) + 3.0f;
        const float near = std::sqrt(rx * rx + ry * ry);
        if (near > room + kSkyWayAheadS * 90.0f) {
            continue;
        }
        // How near they come on the ways they go now.
        const float vx = b.vx - a.vx;
        const float vy = b.vy - a.vy;
        const float v2 = vx * vx + vy * vy;
        const float when = v2 > 0.01f ? std::clamp(-(rx * vx + ry * vy) / v2, 0.0f, kSkyWayAheadS) : 0.0f;
        const float px = rx + vx * when;
        const float py = ry + vy * when;
        if (px * px + py * py > room * room) {
            continue;
        }
        const float over = 0.5f * (self->height + b.height) + 4.0f;
        const float dz = a.z - b.z;
        if (!first) {
            // The other gives way, but if they are all but in each other it does its share: up over it, or down under it.
            if (when < 2.0f && std::fabs(dz) < over) {
                wantZ = dz > 0.0f || (dz == 0.0f && a.id < b.id) ? std::max(wantZ, b.z + over) : std::min(wantZ, b.z - over);
            }
            continue;
        }
        // The way off from it.
        const float ox = near > 0.1f ? -rx / near : 1.0f;
        const float oy = near > 0.1f ? -ry / near : 0.0f;
        if (b.column != 0) {
            // Straight down or up it comes: over the one, under the other, or else round it.
            if (b.column < 0 ? dz > over : dz < -over || dz > over + 14.0f) {
                continue;
            }
            const float in = -(wantVx * ox + wantVy * oy);
            if (in > 0.0f) {
                wantVx += ox * in;
                wantVy += oy * in;
            }
            const float push = near < room ? 6.0f : 1.5f;
            wantVx += ox * push - oy * 3.0f;
            wantVy += oy * push + ox * 3.0f;
            wantSpeed = std::min(std::max(wantSpeed, 6.0f), s.hoverSpeed);
            continue;
        }
        shut.emplace_back(b.z - over - 1.0f, b.z + over + 1.0f);
        if (std::fabs(dz) < over && when < 2.5f) {
            // Not enough height between them in time: slower, and off to the side.
            wantVx = wantVx * 0.3f + ox * 5.0f;
            wantVy = wantVy * 0.3f + oy * 5.0f;
            wantSpeed = std::min(std::max(wantSpeed * 0.3f, 5.0f), s.hoverSpeed);
        }
    }
    if (shut.empty()) {
        return;
    }
    // The free height nearest to where it is; a work flight among the floating rocks only goes up.
    std::sort(shut.begin(), shut.end());
    std::vector<std::pair<float, float>> joined;
    for (const auto& gap : shut) {
        if (!joined.empty() && gap.first <= joined.back().second) {
            joined.back().second = std::max(joined.back().second, gap.second);
        } else {
            joined.push_back(gap);
        }
    }
    const float ground = clearanceGround(a) + s.minClearance;
    for (const auto& [low, high] : joined) {
        if (a.z > low && a.z < high) {
            const bool down = low > ground && a.order != AircraftOrder::Ferry && (a.z - low < high - a.z || high > ground + s.maxHeight);
            wantZ = down ? low : high;
        } else if (a.z >= high) {
            wantZ = std::max(wantZ, high);  // it stays on its side of them
        } else {
            wantZ = std::min(wantZ, low);
        }
    }
}

// Hills, roofs and masts ahead: up in time, and slower when it can't climb that fast.
void AircraftSystem::overTheLand(const Aircraft& a, const AircraftSpec& s, float& wantVx, float& wantVy, float& wantZ, float& wantSpeed) const {
    const float speed = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    if (speed < 3.0f) {
        return;
    }
    for (int i = 1; i <= 6; ++i) {
        const float t = 0.5f * static_cast<float>(i);
        const float need = groundAt(a.x + a.vx * t, a.y + a.vy * t) + s.minClearance + 1.0f;
        wantZ = std::max(wantZ, need);
        const float climb = need - a.z;
        if (climb > s.climbRate * t) {
            const float share = std::clamp(s.climbRate * t / climb, 0.15f, 1.0f);
            wantVx *= share;
            wantVy *= share;
            wantSpeed *= share;
            return;
        }
    }
}

// The last resort: hulls that would touch are borne apart, the one that gives way moved. Never the player's own hands.
void AircraftSystem::pushApart() {
    const std::vector<AirBody> was = air_;  // where they were before this step
    lookAtAir();
    for (Aircraft& a : aircraft_) {
        const auto self = std::find_if(air_.begin(), air_.end(), [&](const AirBody& b) { return b.id == a.id; });
        if (self == air_.end() || self->rank == 5) {
            continue;
        }
        for (const AirBody& b : air_) {
            if (b.id == a.id || !skyWayFirst(b, self->rank, a.id)) {
                continue;
            }
            const float dx = a.x - b.x;
            const float dy = a.y - b.y;
            const float dz = a.z - b.z;
            const float over = 0.5f * (self->height + b.height) + 1.0f;
            if (std::fabs(dz) >= over || !craftBoxesMeet(CraftBox{a.x, a.y, a.yaw, self->length, self->width}, CraftBox{b.x, b.y, b.yaw, b.length, b.width},
                                self->column != 0 && b.column != 0 ? 0.3f : 2.5f)) {
                continue;
            }
            const float near = std::sqrt(dx * dx + dy * dy);
            const float ox = near > 0.1f ? dx / near : 1.0f;
            const float oy = near > 0.1f ? dy / near : 0.0f;
            const float in = a.vx * ox + a.vy * oy;
            if (in < 0.0f) {
                a.vx -= ox * in * 0.3f;
                a.vy -= oy * in * 0.3f;
            }
            a.x += ox * 6.0f * kSkyWayDt;
            a.y += oy * 6.0f * kSkyWayDt;
            if (a.phase == AircraftPhase::Flying) {
                // On the way it is going already, else away from it.
                const bool rises = std::fabs(a.vz) > 0.5f ? a.vz > 0.0f : dz >= 0.0f;
                const float up = rises || a.z - over < clearanceGround(a) + 1.0f ? 1.0f : -1.0f;
                a.z += up * 4.0f * kSkyWayDt;
            }
        }
    }
    // And the hard rule: a step that would put two hulls into each other isn't made. The one that gives way stays where it was;
    // if that isn't enough, so does the other.
    struct Step {
        Aircraft* craft = nullptr;  // none: it can't be held (falling, flown by hand, a shuttle of LandingSystem's)
        const AirBody* before = nullptr;
        AirBody now;
        bool held = false;
    };
    std::vector<Step> all;
    for (const AirBody& b : air_) {
        Step one;
        one.now = b;
        const auto old = std::find_if(was.begin(), was.end(), [&](const AirBody& w) { return w.id == b.id; });
        one.before = b.id != 0 && old != was.end() ? &*old : nullptr;
        for (Aircraft& a : aircraft_) {
            if (a.id == b.id) {
                one.now.x = a.x;
                one.now.y = a.y;
                one.now.z = a.z;
                one.now.yaw = a.yaw;
                one.craft = b.rank == 5 ? nullptr : &a;
            }
        }
        all.push_back(one);
    }
    const auto meet = [](const AirBody& a, const AirBody& b) {
        return std::fabs(a.z - b.z) < 0.5f * (a.height + b.height) + 0.3f && std::hypot(a.x - b.x, a.y - b.y) < a.length + b.length + a.width + b.width &&
               craftBoxesMeet(CraftBox{a.x, a.y, a.yaw, a.length, a.width}, CraftBox{b.x, b.y, b.yaw, b.length, b.width}, 0.2f);
    };
    const auto hold = [](Step& one) {
        if (one.held || one.craft == nullptr || one.before == nullptr) {
            return false;
        }
        one.held = true;
        one.now.x = one.craft->x = one.before->x;
        one.now.y = one.craft->y = one.before->y;
        one.now.z = one.craft->z = one.before->z;
        one.now.yaw = one.craft->yaw = one.before->yaw;
        one.craft->vx *= 0.5f;
        one.craft->vy *= 0.5f;
        one.craft->vz *= 0.5f;
        return true;
    };
    for (bool again = true; again;) {  // each round holds at least one more, so it ends
        again = false;
        for (size_t i = 0; i < all.size(); ++i) {
            for (size_t j = i + 1; j < all.size(); ++j) {
                Step& a = all[i];
                Step& b = all[j];
                if (!meet(a.now, b.now) || (a.before != nullptr && b.before != nullptr && meet(*a.before, *b.before))) {
                    continue;  // those in each other already are let out
                }
                Step& gives = skyWayFirst(b.now, a.now.rank, a.now.id) ? a : b;
                Step& goes = &gives == &a ? b : a;
                again = hold(gives) || hold(goes) || again;
            }
        }
    }
}

bool AircraftSystem::airClear(const Aircraft& a, const AircraftSpec& s, bool up) const {
    const CraftBox box = up ? AirTraffic::boxOf(s, a.x, a.y, a.yaw) : AirTraffic::boxOf(s, a.padX, a.padY, a.padYaw);
    return std::none_of(air_.begin(), air_.end(), [&](const AirBody& b) {
        if (b.id == a.id || !(up ? b.z > a.z - 1.0f && b.z < a.z + 40.0f : b.z < a.z || (b.z == a.z && b.id < a.id))) {
            return false;
        }
        return craftBoxesMeet(box, CraftBox{b.x, b.y, b.yaw, b.length, b.width}, 1.0f);
    });
}

// ---- On the ground --------------------------------------------------------------------------------

void AircraftSystem::parkedCraft(Aircraft& a, const AircraftSpec& s) {
    if (a.faction != kPlayerFaction || s.robot || a.rider != kNoEntity || now_ - a.phaseStep < kSkyWayParkSteps || now_ < a.waitSince ||
        (now_ + static_cast<int64_t>(a.id)) % kSkyWayLookEvery != 0 || grounded_.count(a.id) != 0 || (stays_ && stays_(a.id))) {
        return;
    }
    AirSpot to;
    CraftBox round = AirTraffic::boxOf(s, a.x, a.y, a.yaw);
    round.length += 3.0f;
    round.width += 3.0f;
    if (!traffic_->standFor(a, s, to) || traffic_->clearPeople(round, to.level, 0.0f) > 0) {
        return;  // no hangar behind it, or somebody is busy with it
    }
    a.rollX = to.x;
    a.rollY = to.y;
    a.rollYaw = to.yaw;
    a.rollThen = 0;
    setPhase(a, AircraftPhase::Taxiing);
}

void AircraftSystem::roll(Aircraft& a, const AircraftSpec& s) {
    a.spin = std::max(0.0f, a.spin - kSkyWayDt / std::max(0.1f, s.spoolDownSeconds));
    a.vz = 0.0f;
    a.pitch = a.roll = 0.0f;
    const float dx = a.rollX - a.x;
    const float dy = a.rollY - a.y;
    const float far = std::sqrt(dx * dx + dy * dy);
    if (far < 0.02f) {
        a.x = a.rollX;
        a.y = a.rollY;
        a.yaw = a.rollYaw;
        a.vx = a.vy = 0.0f;
        const bool on = a.rollThen == 1;
        a.rollThen = 0;
        setPhase(a, AircraftPhase::Parked);
        if (on) {
            std::string why;
            if (!beginFlight(a, why)) {
                a.order = AircraftOrder::Hold;  // roofed over meanwhile
            }
        }
        return;
    }
    const float wx = dx / far;
    const float wy = dy / far;
    // What it comes to next, across its whole width: a door that isn't open yet, a wall that wasn't there before.
    const bool forward = wx * std::cos(a.yaw) + wy * std::sin(a.yaw) > 0.0f;
    const float half = 0.5f * s.size[0];
    bool shut = false;
    bool wall = false;
    const float ahead = std::min(far, 1.0f) + half;
    for (float along = -half; along <= ahead; along += 0.5f) {
        for (const float across : {-0.45f, -0.225f, 0.0f, 0.225f, 0.45f}) {
            const float px = a.x + wx * along - wy * across * s.size[1];
            const float py = a.y + wy * along + wx * across * s.size[1];
            shut = shut || rollGround(a, px, py, false) - a.z > 1.0f;
            wall = wall || rollGround(a, px, py, true) - a.z > 1.0f;
        }
    }
    CraftBox next = AirTraffic::boxOf(s, a.x + wx, a.y + wy, a.yaw);
    const bool people = traffic_->clearPeople(next, traffic_->levelAt(a.x, a.y, a.z), 5.0f * kSkyWayDt) > 0 && now_ - a.phaseStep < 5 * kSkyWayPeopleSteps;
    if (wall) {
        a.vx = a.vy = 0.0f;
        if (now_ - a.phaseStep > 60 * kStepsPerRealSecondAt1x) {  // built shut: it stays where it is
            a.rollThen = 0;
            a.order = AircraftOrder::Hold;
            setPhase(a, AircraftPhase::Parked);
        }
        return;
    }
    if (shut || people) {
        a.vx = wx * 0.06f;  // pushing at the door: that is what opens it (MovementSystem::updateDoors)
        a.vy = wy * 0.06f;
        return;
    }
    const float speed = std::min({kSkyWayRollSpeed, std::hypot(a.vx, a.vy) + 0.8f * kSkyWayDt, std::max(0.1f, far)});
    a.vx = wx * speed;
    a.vy = wy * speed;
    const float step = std::min(far, speed * kSkyWayDt);
    a.x += wx * step;
    a.y += wy * step;
    a.wheel = std::fmod(a.wheel + (forward ? step : -step) / std::max(0.1f, s.wheelRadius), 2.0f * kSkyWayPi);
    a.yaw += std::clamp(skyWayTurn(a.yaw, a.rollYaw), -0.1f * kSkyWayDt, 0.1f * kSkyWayDt);
    a.z = standGround(a);
}

}  // namespace colony
