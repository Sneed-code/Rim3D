#include "ColonySim/Trains.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kTrainSteps = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kTrainHalfWide = 1.45f;
constexpr float kTrainTopM = 3.9f;       // its roof over the rails
// The carriage's armchairs (carriage_kit.py): five bays of two facing pairs, from the end where the model's x is lowest.
constexpr float kTrainSeatM = 1.11f;     // a cushion's top over the rails: the floor is at .66
constexpr float kTrainBay0 = -5.38f;
constexpr float kTrainBayM = 2.08f;
constexpr float kTrainFacingM = 1.14f;   // from a seat to the one across from it
constexpr float kTrainAisleM = 0.93f;    // from the aisle's middle to a seat's
constexpr float kTrainHipBackM = 0.05f;  // hips rest a little behind the cushion's middle
constexpr float kTrainBogieM = 0.35f;    // of a car's length: how far from its middle each bogie runs
constexpr float kTrainCrossM = 60.0f;    // a crossover between the two tracks is this long
constexpr float kTrainBrake = 1.1f;      // a driver who sees something on the line, metres a second a second
constexpr float kTrainShortM = 22.0f;    // and stops so far short of it
constexpr int64_t kTrainLookEvery = 300; // steps between two looks at whether the line is whole

float trainRowX(int row) { return kTrainBay0 + kTrainBayM * static_cast<float>(row / 2) + (row % 2 != 0 ? kTrainFacingM : 0.0f); }

Entity trainSolid(int i) { return static_cast<Entity>(kTrainSolids - static_cast<uint32_t>(i)); }

}  // namespace

// ---- The timetable -------------------------------------------------------------------------------------------------

float RailTimetable::covered(int64_t steps) const {
    const float t = static_cast<float>(std::max<int64_t>(0, steps));
    const float up = speed_ / accel_;
    return t < up ? 0.5f * accel_ * t * t : 0.5f * accel_ * up * up + speed_ * (t - up);
}

RailTimetable::RailTimetable(const World& world, const RailRules& rules) {
    speed_ = rules.speed / kTrainSteps;
    accel_ = rules.accel / (kTrainSteps * kTrainSteps);
    tileM_ = std::max(50.0f, rules.tileM);
    headway_ = std::max<int64_t>(1200, static_cast<int64_t>(rules.headwayHours * static_cast<double>(kSecondsPerHour)));
    const int64_t dwell = std::max<int64_t>(60, static_cast<int64_t>(rules.dwellMinutes * 60.0));
    const int64_t share = headway_ / static_cast<int64_t>(std::max<size_t>(1, world.railLines().size()));
    for (const std::vector<int>& tiles : world.railLines()) {
        if (tiles.size() < 2) {
            continue;
        }
        Line line;
        line.offset = share * static_cast<int64_t>(lines_.size());
        const auto stops = [&](size_t i) {
            return i == 0 || i + 1 == tiles.size() ||
                   std::any_of(world.railStops().begin(), world.railStops().end(), [&](const WorldRailStop& s) { return s.tile == tiles[i]; });
        };
        size_t last = 0;
        line.calls.push_back(Call{tiles[0], true, 0, 0});
        for (size_t i = 1; i < tiles.size(); ++i) {
            line.calls.push_back(Call{tiles[i], stops(i), 0, 0});
            if (!stops(i)) {
                continue;
            }
            // From stand to stand: up to speed, along, down again; the tiles passed on the way at their own times.
            const float far = static_cast<float>(i - last) * tileM_;
            const float ramp = speed_ * speed_ / accel_;
            const float steps = far >= ramp ? far / speed_ + speed_ / accel_ : 2.0f * std::sqrt(far / accel_);
            const int64_t leave = line.calls[last].leave;
            line.calls[i].arrive = leave + static_cast<int64_t>(std::ceil(steps));
            line.calls[i].leave = line.calls[i].arrive + (i + 1 == tiles.size() ? 0 : dwell);
            for (size_t k = last + 1; k < i; ++k) {
                const float d = static_cast<float>(k - last) * tileM_;
                int64_t lo = 0;
                int64_t hi = line.calls[i].arrive - leave;
                while (lo < hi) {
                    const int64_t mid = (lo + hi) / 2;
                    const float w = static_cast<float>(mid) / static_cast<float>(line.calls[i].arrive - leave);
                    const float at = (1.0f - w) * covered(mid) + w * (far - covered(line.calls[i].arrive - leave - mid));
                    if (at < d) {
                        lo = mid + 1;
                    } else {
                        hi = mid;
                    }
                }
                line.calls[k].arrive = line.calls[k].leave = leave + lo;
            }
            last = i;
        }
        const int64_t run = line.calls.back().arrive;
        line.cycle = (2 * run + 2 * dwell + headway_ - 1) / headway_ * headway_;
        line.trains = static_cast<int>(line.cycle / headway_);
        // What is left over it waits at the last town, and a little in the city, so that the next one finds the platform free.
        const int64_t stand = line.cycle - 2 * run - dwell;
        const int64_t extra = std::clamp<int64_t>(stand - (headway_ - 60), 0, std::max<int64_t>(0, share - dwell));
        line.back = run + stand - extra;
        lines_.push_back(std::move(line));
    }
}

int64_t RailTimetable::phase(const Line& line, int number, int64_t step) const {
    const int64_t p = (step + line.offset + static_cast<int64_t>(number) * headway_) % line.cycle;
    return p < 0 ? p + line.cycle : p;
}

// Metres from the city's stop so many steps after leaving it.
float RailTimetable::placeAt(const Line& line, int64_t t, bool* standing) const {
    size_t from = 0;
    if (standing != nullptr) {
        *standing = false;
    }
    for (size_t i = 0; i < line.calls.size(); ++i) {
        const Call& c = line.calls[i];
        if (!c.stop) {
            continue;
        }
        const float here = static_cast<float>(i) * tileM_;
        if (t < c.arrive) {
            const int64_t leave = line.calls[from].leave;
            const float start = static_cast<float>(from) * tileM_;
            const float w = static_cast<float>(t - leave) / static_cast<float>(std::max<int64_t>(1, c.arrive - leave));
            return start + (1.0f - w) * covered(t - leave) + w * (here - start - covered(c.arrive - t));
        }
        if (t <= c.leave || i + 1 == line.calls.size()) {
            if (standing != nullptr) {
                *standing = true;
            }
            return here;
        }
        from = i;
    }
    return 0.0f;
}

RailTimetable::Place RailTimetable::place(const Line& line, int number, int64_t step) const {
    const int64_t p = phase(line, number, step);
    const int64_t run = line.calls.back().arrive;
    Place out;
    if (p < line.back) {
        const int64_t t = std::min(p, run);
        out.outward = true;
        out.m = placeAt(line, t, &out.standing);
        out.speed = t < run && !out.standing ? (placeAt(line, t + 1, nullptr) - out.m) * kTrainSteps : 0.0f;
        return out;
    }
    const int64_t t = std::max<int64_t>(0, run - (p - line.back));
    out.outward = false;
    out.m = placeAt(line, t, &out.standing);
    out.speed = t > 0 && !out.standing ? (placeAt(line, t - 1, nullptr) - out.m) * kTrainSteps : 0.0f;
    return out;
}

void RailTimetable::near(int tile, int64_t step, float reach, std::vector<TrainPass>& out) const {
    out.clear();
    for (size_t l = 0; l < lines_.size(); ++l) {
        const Line& line = lines_[l];
        const auto at = std::find_if(line.calls.begin(), line.calls.end(), [tile](const Call& c) { return c.tile == tile; });
        if (at == line.calls.end()) {
            continue;
        }
        const float here = static_cast<float>(at - line.calls.begin()) * tileM_;
        for (int n = 0; n < line.trains; ++n) {
            const Place p = place(line, n, step);
            const float s = p.m - here;
            if (std::fabs(s) <= reach) {
                out.push_back(TrainPass{static_cast<int>(l), n, p.outward, p.standing, s, p.speed, p.outward ? s < 0.0f : s > 0.0f});
            }
        }
    }
}

int64_t RailTimetable::nextAt(int tile, int64_t step) const {
    int64_t best = -1;
    for (const Line& line : lines_) {
        const auto at = std::find_if(line.calls.begin(), line.calls.end(), [tile](const Call& c) { return c.tile == tile; });
        if (at == line.calls.end()) {
            continue;
        }
        const int64_t run = line.calls.back().arrive;
        for (int n = 0; n < line.trains; ++n) {
            const int64_t p = phase(line, n, step);
            // It comes twice on its way there and back; to the ends of the line only once.
            const int64_t outward = at == line.calls.begin() ? line.back + run : at->arrive;
            const int64_t inward = at + 1 == line.calls.end() ? at->arrive : line.back + run - at->leave;
            for (const int64_t event : {outward, inward}) {
                const int64_t wait = ((event - p) % line.cycle + line.cycle) % line.cycle;
                best = best < 0 ? wait : std::min(best, wait);
            }
        }
    }
    return best;
}

int64_t RailTimetable::travelSteps(int fromTile, int toTile) const {
    for (const Line& line : lines_) {
        const Call* a = nullptr;
        const Call* b = nullptr;
        for (const Call& c : line.calls) {
            a = c.tile == fromTile && c.stop ? &c : a;
            b = c.tile == toTile && c.stop ? &c : b;
        }
        if (a != nullptr && b != nullptr) {
            return a->arrive <= b->arrive ? std::max<int64_t>(0, b->arrive - a->leave) : a->arrive - b->leave;
        }
    }
    return -1;
}

void RailTimetable::onMap(int64_t step, std::vector<OnMap>& out) const {
    out.clear();
    for (size_t l = 0; l < lines_.size(); ++l) {
        const Line& line = lines_[l];
        for (int n = 0; n < line.trains; ++n) {
            const Place p = place(line, n, step);
            const float k = std::clamp(p.m / tileM_, 0.0f, static_cast<float>(line.calls.size() - 1));
            const size_t i = std::min(static_cast<size_t>(k), line.calls.size() - 2);
            out.push_back(OnMap{static_cast<int>(l), line.calls[i].tile, line.calls[i + 1].tile, k - static_cast<float>(i), p.outward});
        }
    }
}

// ---- On a map --------------------------------------------------------------------------------------------------------

TrainSystem::TrainSystem(Map& map, const World& world, int tile, const RailLayout& layout, const RailRules& rules, const GameTime& time)
    : map_(map), tile_(tile), layout_(layout), rules_(rules), time_(time), timetable_(world, rules) {
    for (const std::vector<int>& line : world.railLines()) {
        if (line.size() < 2) {
            continue;
        }
        int route = -1;
        const auto at = std::find(line.begin(), line.end(), tile);
        if (at != line.end()) {
            const int from = at == line.begin() ? -1 : world.directionTo(tile, *(at - 1));
            const int to = at + 1 == line.end() ? -1 : world.directionTo(tile, *(at + 1));
            for (size_t r = 0; r < layout.routes.size() && route < 0; ++r) {
                route = layout.routes[r].from == from && layout.routes[r].to == to ? static_cast<int>(r) : -1;
            }
            route = route < 0 && !layout.routes.empty() ? 0 : route;
        }
        routeOfLine_.push_back(route);
    }
}

// Trains keep to the right. Where the line ends they cross over before the last platform, to leave from it again; from the
// city they cross after it.
float TrainSystem::sideOf(const RailRoute& route, float s, bool outward) const {
    const float half = rules_.platformLengthM() * 0.5f;
    if (outward && route.to < 0 && route.stopAt >= 0.0f) {
        const float t = std::clamp((s - (route.stopAt - half - kTrainCrossM)) / kTrainCrossM, 0.0f, 1.0f);
        return kRailTrackM * (1.0f - 2.0f * t * t * (3.0f - 2.0f * t));
    }
    if (outward && route.from < 0 && route.stopAt >= 0.0f) {
        const float t = std::clamp((s - (route.stopAt + half)) / kTrainCrossM, 0.0f, 1.0f);
        return -kRailTrackM * (1.0f - 2.0f * t * t * (3.0f - 2.0f * t));
    }
    return outward ? kRailTrackM : -kRailTrackM;
}

// Metres along the route of a point `past` metres past the tile's middle by the timetable. In one connected world the way over
// the tile is as long as it is, and a train must be at the edge just when it comes in over the next tile's: near the edges
// a metre is a metre, in between the timetable's metres are stretched to fit. `pace` is that stretch here.
float TrainSystem::along(const RailRoute& route, float past, float& pace) const {
    const float middle = route.stopAt >= 0.0f ? route.stopAt : route.length() * 0.5f;
    pace = 1.0f;
    if (!layout_.onward || (past < 0.0f ? route.from : route.to) < 0) {
        return middle + past;
    }
    const float half = rules_.tileM * 0.5f;
    const float own = past < 0.0f ? middle : route.length() - middle;
    const float even = std::min({rules_.trainM() * 0.5f + 10.0f, half * 0.5f, own * 0.5f});
    const float way = past < 0.0f ? -1.0f : 1.0f;
    const float d = std::fabs(past);
    if (d >= half - even) {
        return middle + way * (own - (half - d));
    }
    pace = (own - even) / (half - even);
    return middle + way * d * pace;
}

bool TrainSystem::seatAt(uint32_t craft, int seat, TrainSeat& out) const {
    for (const TrainView& v : trains_) {
        if (craftOf(v) != craft || seat < 1 || (seat - 1) / kSeatsACar >= static_cast<int>(v.cars.size()) || goodsCar(v, static_cast<size_t>((seat - 1) / kSeatsACar))) {
            continue;
        }
        const int car = (seat - 1) / kSeatsACar;
        const int row = (seat - 1) % kSeatsACar / 2;
        const float turned = v.cars[static_cast<size_t>(car)].flipped ? -1.0f : 1.0f;
        const bool back = row % 2 != 0;
        const float ahead = turned * (trainRowX(row) + (back ? kTrainHipBackM : -kTrainHipBackM));
        const float side = (seat - 1) % 2 == 0 ? -kTrainAisleM : kTrainAisleM;
        out.looks = back ? -turned : turned;
        out.side = side;
        out.pose = v.cars[static_cast<size_t>(car)].pose;
        out.pose.x += out.pose.dirX * ahead - out.pose.dirY * side;
        out.pose.y += out.pose.dirY * ahead + out.pose.dirX * side;
        out.pose.z += kTrainSeatM + out.pose.slope * ahead;
        out.speed = v.outward ? v.speed : -v.speed;
        out.s = v.s + (static_cast<float>(car) - 0.5f * static_cast<float>(rules_.cars - 1)) * rules_.carM + ahead;
        out.route = v.route;
        out.standing = v.standing;
        return true;
    }
    return false;
}

uint32_t TrainSystem::standingBy(float x, float y, float reach, int& seat) const {
    uint32_t best = 0;
    float nearest = reach;
    if (layout_.viaduct) {
        return 0;
    }
    for (const TrainView& v : trains_) {
        for (size_t car = 0; v.standing && car < v.cars.size(); ++car) {
            if (goodsCar(v, car)) {
                continue;
            }
            const RailPose& p = v.cars[car].pose;
            const float ahead = (x - p.x) * p.dirX + (y - p.y) * p.dirY;
            const float side = -(x - p.x) * p.dirY + (y - p.y) * p.dirX;
            const float dx = std::max(0.0f, std::fabs(ahead) - rules_.carM * 0.5f);
            const float dy = std::max(0.0f, std::fabs(side) - kTrainHalfWide);
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < nearest) {
                nearest = d;
                best = craftOf(v);
                int row = 0;
                for (int k = 1; k < kSeatsACar / 2; ++k) {
                    const float at = v.cars[car].flipped ? -ahead : ahead;
                    row = std::fabs(trainRowX(k) - at) < std::fabs(trainRowX(row) - at) ? k : row;
                }
                seat = static_cast<int>(car) * kSeatsACar + row * 2 + (side > 0.0f ? 2 : 1);
            }
        }
    }
    return best;
}

void TrainSystem::show(int line, int number, bool outward, bool standing, float s, float speed) {
    const int r = routeOf(line);
    const RailRoute& route = layout_.routes[static_cast<size_t>(r)];
    const float train = rules_.trainM();
    if (s < -train || s > route.length() + train) {
        return;
    }
    TrainView v;
    v.s = s;
    v.line = line;
    v.number = number;
    v.route = r;
    v.outward = outward;
    v.standing = standing;
    v.speed = speed;
    for (int k = 0; k < rules_.cars; ++k) {
        const float at = v.s + (static_cast<float>(k) - 0.5f * static_cast<float>(rules_.cars - 1)) * rules_.carM;
        const float bogie = rules_.carM * kTrainBogieM;
        const RailPose a = route.at(at - bogie, sideOf(route, at - bogie, outward));
        const RailPose b = route.at(at + bogie, sideOf(route, at + bogie, outward));
        TrainCar car;
        car.pose.x = 0.5f * (a.x + b.x);
        car.pose.y = 0.5f * (a.y + b.y);
        car.pose.z = 0.5f * (a.z + b.z);
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const float len = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
        car.pose.dirX = dx / len;
        car.pose.dirY = dy / len;
        car.pose.slope = (b.z - a.z) / len;
        car.off = railOffGround(route.wayAt(at));
        car.head = k == 0 || k + 1 == rules_.cars;
        car.flipped = k == 0;
        v.cars.push_back(car);
    }
    trains_.push_back(std::move(v));
}

void TrainSystem::look(int64_t steps) {
    lookedAt_ = steps;
    trains_.clear();
    if (!layout_.any()) {
        return;
    }
    if (!blocked_) {
        due(passes_, steps);
        for (const TrainPass& p : passes_) {
            if (heldTrain(p.line, p.number) == nullptr) {
                float pace = 1.0f;
                const float s = along(layout_.routes[static_cast<size_t>(routeOf(p.line))], p.s, pace);
                show(p.line, p.number, p.outward, p.standing, s, std::fabs(p.speed) * pace);
            }
        }
    }
    for (const HeldTrain& h : held_) {
        show(h.line, h.number, h.outward, h.speed <= 0.0f && h.going == 0, h.s, h.speed);
    }
}

void TrainSystem::due(std::vector<TrainPass>& out) const {
    due(out, time_.steps);
}

void TrainSystem::due(std::vector<TrainPass>& out, int64_t steps) const {
    timetable_.near(tile_, steps, rules_.tileM * 0.5f + rules_.trainM() + 400.0f, out);
    std::erase_if(out, [this](const TrainPass& p) { return routeOf(p.line) < 0; });
}

float TrainSystem::along(const TrainPass& pass) const {
    const RailRoute& route = layout_.routes[static_cast<size_t>(routeOf(pass.line))];
    float pace = 1.0f;
    return along(route, pass.s, pace);
}

bool TrainSystem::stopShort(int line, bool outward, float& s) const {
    const int r = routeOf(line);
    if (r < 0 || r >= static_cast<int>(blocks_.size()) || blocks_[static_cast<size_t>(r)].from > blocks_[static_cast<size_t>(r)].to) {
        return false;
    }
    const float room = rules_.trainM() * 0.5f + kTrainShortM;
    s = outward ? blocks_[static_cast<size_t>(r)].from - room : blocks_[static_cast<size_t>(r)].to + room;
    return true;
}

const HeldTrain* TrainSystem::heldTrain(int line, int number) const {
    const auto it = std::find_if(held_.begin(), held_.end(), [&](const HeldTrain& h) { return h.line == line && h.number == number; });
    return it != held_.end() ? &*it : nullptr;
}

const TrainView* TrainSystem::train(int line, int number) const {
    const auto it = std::find_if(trains_.begin(), trains_.end(), [&](const TrainView& v) { return v.line == line && v.number == number; });
    return it != trains_.end() ? &*it : nullptr;
}

bool TrainSystem::hold(int line, int number, bool outward, float s, float speed, float stopAt) {
    if (routeOf(line) < 0 || layout_.viaduct) {
        return false;
    }
    for (HeldTrain& h : held_) {
        if (h.line == line && h.number == number) {
            h.going = 0;
            h.stopAt = stopAt;
            return true;
        }
    }
    held_.push_back(HeldTrain{line, number, outward, s, std::fabs(speed), stopAt, 0});
    return true;
}

void TrainSystem::letGo(int line, int number, bool back) {
    for (HeldTrain& h : held_) {
        if (h.line == line && h.number == number) {
            h.going = back ? int8_t{-1} : int8_t{1};
        }
    }
}

void TrainSystem::stepHeld() {
    constexpr float kStep = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
    for (HeldTrain& h : held_) {
        const float way = h.outward ? 1.0f : -1.0f;
        if (h.going == 0) {
            const float left = (h.stopAt - h.s) * way;
            const float most = left > 0.05f ? std::sqrt(2.0f * kTrainBrake * left) : 0.0f;
            h.speed = std::min(h.speed, most);
            if (h.speed < 0.15f) {
                h.speed = 0.0f;
            }
            h.s += way * h.speed * kStep;
            continue;
        }
        h.speed = std::min(rules_.speed, h.speed + rules_.accel * kStep);
        h.s += way * static_cast<float>(h.going) * h.speed * kStep;
    }
    std::erase_if(held_, [this](const HeldTrain& h) {
        const float length = layout_.routes[static_cast<size_t>(routeOf(h.line))].length();
        return h.going != 0 && (h.s < -rules_.trainM() || h.s > length + rules_.trainM());
    });
}

void TrainSystem::lineClear() {
    if (time_.steps - checked_ < kTrainLookEvery) {
        return;
    }
    checked_ = time_.steps;
    blocked_ = false;
    blocks_.assign(layout_.routes.size(), Block{1.0f, 0.0f});
    if (layout_.viaduct || layout_.ground.empty()) {
        return;
    }
    // Only where the trains themselves pass: a station's own posts stand right beside them.
    for (size_t r = 0; r < layout_.routes.size(); ++r) {
        const RailRoute& route = layout_.routes[r];
        Block& block = blocks_[r];
        for (float at = 0.0f; at <= route.length(); at += 1.0f) {
            for (const float side : {-3.3f, -kRailTrackM, -0.9f, 0.9f, kRailTrackM, 3.3f}) {
                const RailPose pose = route.at(at, side);
                const CellPos c{static_cast<int>(std::floor(pose.x)), static_cast<int>(std::floor(pose.y)), 0};
                if (map_.inBounds(c) && layout_.groundAt(c) == RailGround::Bed &&
                    (map_.passage(c) == Passage::Blocked || map_.terrain(c) == Terrain::Rock || (map_.terrain(c) == Terrain::Water && !map_.hasDeck(c)))) {
                    block.from = block.from <= block.to ? block.from : at;
                    block.to = at;
                    blocked_ = true;
                    break;
                }
            }
        }
    }
    for (const CellPos c : layout_.bridges) {
        if (layout_.groundAt(c) == RailGround::Bed && !map_.hasDeck(c)) {
            blocked_ = true;
        }
    }
}

void TrainSystem::solids() {
    std::vector<int> now;
    for (const TrainView& v : trains_) {
        if (v.standing && !layout_.viaduct) {
            now.push_back(v.line * 100 + v.number);
        }
    }
    if (now == stood_) {
        return;
    }
    for (size_t i = 0; i < stood_.size(); ++i) {
        map_.solids().clear(trainSolid(static_cast<int>(i)), map_);
    }
    stood_ = now;
    int i = 0;
    for (const TrainView& v : trains_) {
        if (!v.standing || layout_.viaduct) {
            continue;
        }
        std::vector<SolidPlate> plates;
        for (const TrainCar& car : v.cars) {
            if (car.off) {
                continue;
            }
            const float half = rules_.carM * 0.5f - 0.1f;
            std::vector<float> xyz;
            for (const float a : {-half, half}) {
                for (const float s : {-kTrainHalfWide, kTrainHalfWide}) {
                    for (const float z : {0.0f, kTrainTopM}) {
                        xyz.push_back(car.pose.x + car.pose.dirX * a - car.pose.dirY * s);
                        xyz.push_back(car.pose.y + car.pose.dirY * a + car.pose.dirX * s);
                        xyz.push_back(z);
                    }
                }
            }
            SolidPlate plate;
            if (solidPlateFromPoints(xyz.data(), xyz.size() / 3, plate)) {
                plate.building = trainSolid(i);
                plate.piece = static_cast<uint16_t>(plates.size());
                plates.push_back(plate);
            }
        }
        map_.solids().set(trainSolid(i), std::move(plates), map_);
        ++i;
    }
}

float TrainSystem::comingTo(float x, float y, float within) const {
    float best = -1.0f;
    if (layout_.viaduct) {
        return best;
    }
    for (const TrainView& v : trains_) {
        if (v.standing || v.speed < 0.5f || v.cars.empty()) {
            continue;
        }
        const RailRoute& route = layout_.routes[static_cast<size_t>(v.route)];
        const float way = v.outward ? 1.0f : -1.0f;
        const float nose = v.s + way * rules_.trainM() * 0.5f;
        const float tail = v.s - way * rules_.trainM() * 0.5f;
        const float ahead = v.speed * within;
        // The points of the line it is over now or will be soon.
        const float from = v.outward ? tail : nose - ahead;
        const float to = v.outward ? nose + ahead : tail;
        for (float s = from; s <= to; s += 2.0f) {
            if (railOffGround(route.wayAt(s))) {
                continue;
            }
            const RailPose p = route.at(s, sideOf(route, s, v.outward));
            const float dx = x - p.x;
            const float dy = y - p.y;
            if (dx * dx + dy * dy < 2.6f * 2.6f) {
                const float wait = std::max(0.0f, (s - nose) * way / v.speed);
                best = best < 0.0f ? wait : std::min(best, wait);
            }
        }
    }
    return best;
}

TrainSystem::Saved TrainSystem::save() const {
    Saved out{lookedAt_, checked_, blocked_, told_, {}};
    for (const Block& b : blocks_) {
        out.blocks.emplace_back(b.from, b.to);
    }
    return out;
}

void TrainSystem::restore(const Saved& saved) {
    checked_ = saved.checked;
    blocked_ = saved.blocked;
    told_ = saved.told;
    blocks_.clear();
    if (saved.blocks.size() == layout_.routes.size()) {
        for (const auto& [from, to] : saved.blocks) {
            blocks_.push_back(Block{from, to});
        }
    }
    if (saved.lookedAt >= 0 && layout_.any()) {
        look(saved.lookedAt);
        solids();
    }
}

void TrainSystem::step(ThrowSystem& thrown, Rng& rng) {
    if (!layout_.any()) {
        return;
    }
    lineClear();
    stepHeld();
    look(time_.steps);
    solids();
    std::vector<int> here;
    std::vector<ThrowSystem::TrainRam> cars;
    for (const TrainView& v : trains_) {
        const int id = (v.line * 100 + v.number) * 2 + (v.standing ? 1 : 0);
        here.push_back(id);
        if (events_ != nullptr && std::find(told_.begin(), told_.end(), id) == told_.end()) {
            const bool was = std::find(told_.begin(), told_.end(), id ^ 1) != told_.end();
            Event e;
            e.type = EventType::Train;
            e.message = v.standing ? "stands" : was ? "leaves" : "comes";
            const RailPose& p = v.cars[v.cars.size() / 2].pose;
            e.cell = CellPos{std::clamp(static_cast<int>(p.x), 0, map_.width() - 1), std::clamp(static_cast<int>(p.y), 0, map_.height() - 1), 0};
            events_->push_back(std::move(e));
        }
        if (v.standing || layout_.viaduct) {
            continue;
        }
        const float way = v.outward ? 1.0f : -1.0f;
        for (const TrainCar& car : v.cars) {
            if (car.off) {
                continue;
            }
            cars.push_back(ThrowSystem::TrainRam{car.pose.x, car.pose.y, car.pose.dirX * way, car.pose.dirY * way, v.speed, rules_.carM * 0.5f,
                                                 kTrainHalfWide, rules_.carTonnes * 1000.0f * static_cast<float>(rules_.cars)});
        }
    }
    told_ = std::move(here);
    thrown.trainStep(cars, rng);
}

}  // namespace colony
