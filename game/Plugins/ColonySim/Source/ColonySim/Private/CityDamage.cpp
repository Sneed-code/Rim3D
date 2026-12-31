#include "ColonySim/CityDamage.h"

#include <algorithm>
#include <cmath>

#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/RoofCollapse.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Things.h"

namespace colony {
namespace {

constexpr float kCityDamageDeg = 57.295779513f;
constexpr double kCityDamageSteps = 30.0;  // of the sim in a second of falling

}  // namespace

CityDamage::CityDamage(Map& map, Things& things, HealthSystem& health, const DefDatabase& defs, std::shared_ptr<district::Breaking> breaking, float originX, float originY)
    : map_(map), things_(things), health_(health), breaking_(std::move(breaking)), originX_(originX), originY_(originY), originZ_(map.groundHeight(0, 0)),
      crush_(defs.idOf("DamageTypes", "Crush")) {}

bool CityDamage::breakable(CellPos c) const {
    if (c.level != 0 || !map_.inBounds(c)) {
        return false;
    }
    const auto [it, fresh] = cells_.emplace(c.y * map_.width() + c.x, false);
    if (fresh) {
        const double x = static_cast<double>(static_cast<float>(c.x) + 0.5f - originX_);
        const double y = static_cast<double>(static_cast<float>(c.y) + 0.5f - originY_);
        it->second = breaking_->over(x, y);
    }
    return it->second;
}

bool CityDamage::ray(float ax, float ay, float az, float bx, float by, float bz, float& t) const {
    double at = 0.0;
    const auto in = [&](float x, float y, float z) { return district::Vec3{static_cast<double>(x - originX_), static_cast<double>(y - originY_), static_cast<double>(z - originZ_)}; };
    if (!breaking_->ray(in(ax, ay, az), in(bx, by, bz), at)) {
        return false;
    }
    t = static_cast<float>(at);
    return true;
}

int CityDamage::hit(float x, float y, float z, float dx, float dy, float dz, float amount) {
    if (amount <= 0.0f) {
        return 0;
    }
    const district::Vec3 at{static_cast<double>(x - originX_), static_cast<double>(y - originY_), static_cast<double>(z - originZ_)};
    float took = breaking_->hit(at, {static_cast<double>(dx), static_cast<double>(dy), static_cast<double>(dz)}, amount);
    for (int k = 0; k < 8 && took <= 0.0f && dx == 0.0f && dy == 0.0f && dz == 0.0f; ++k) {  // a blow says where, not which way
        const double a = k * 0.78539816339744831;
        took = breaking_->hit({at.x - 0.6 * std::cos(a), at.y - 0.6 * std::sin(a), at.z}, {std::cos(a), std::sin(a), 0.0}, amount);
    }
    return static_cast<int>(std::lround(took));
}

void CityDamage::blast(float x, float y, float z, float radius, float walls, float things, float edge) {
    breaking_->blast({static_cast<double>(x - originX_), static_cast<double>(y - originY_), static_cast<double>(z - originZ_)}, static_cast<double>(radius), walls, things, edge);
}

int CityDamage::press(float x, float y, float radius, float pascals, float dirX, float dirY, float low, float high, int most) {
    return breaking_->press({static_cast<double>(x - originX_), static_cast<double>(y - originY_)}, static_cast<double>(radius), static_cast<double>(pascals),
                            {static_cast<double>(dirX), static_cast<double>(dirY)}, static_cast<double>(low - originZ_), static_cast<double>(high - originZ_), most);
}

void CityDamage::step(uint64_t steps, int64_t seconds, const RoofNumbers& numbers, Rng& rng) {
    steps_ = steps;
    breaking_->setDay(seconds);
    breaking_->step(static_cast<double>(steps) / kCityDamageSteps);
    ground(&numbers, &rng);
    const std::vector<district::BreakOp>& ops = breaking_->ops();
    for (told_ = std::min(told_, ops.size()); told_ < ops.size(); ++told_) {
        const district::BreakOp& op = ops[told_];
        const bool shown = !op.quiet && (op.what == district::BreakOp::What::Burst || op.what == district::BreakOp::What::Topple || op.what == district::BreakOp::What::Fall);
        if (shown) {
            tell(op.what == district::BreakOp::What::Burst ? op.made : op.what == district::BreakOp::What::Topple ? "topple" : "falls", op.at.x + originX_, op.at.y + originY_, op.at.z + originZ_,
                 op.power);
        }
    }
    std::erase_if(falls_, [&](const Fall& f) { return f.due <= steps; });
}

void CityDamage::dangers(std::vector<GrenadeDanger>& out) const {
    for (const Fall& f : falls_) {
        const float c = std::cos(f.yaw / kCityDamageDeg), s = std::sin(f.yaw / kCityDamageDeg);
        constexpr float kApart = 6.0f;
        const auto put = [&](float lx, float ly) {
            GrenadeDanger d;
            d.charged = true;
            d.x = f.x + lx * c - ly * s;
            d.y = f.y + lx * s + ly * c;
            d.z = originZ_ + 1.0f;
            d.radius = 5.0f;
            d.stepsToBlast = std::max(1, static_cast<int>(f.due - std::min(f.due, steps_)));
            d.age = static_cast<int>(steps_ - std::min(steps_, f.since)) + 12;  // it groans before it goes
            out.push_back(d);
        };
        for (float along = -f.hx; along <= f.hx; along += kApart) {  // out in the street, all round it: nobody hides behind a wall that falls
            put(along, -f.hy);
            put(along, f.hy);
        }
        for (float along = -f.hy; along <= f.hy; along += kApart) {
            put(-f.hx, along);
            put(f.hx, along);
        }
    }
}

void CityDamage::setCell(CellPos c, Passage passage, uint8_t dm) {
    const Passage was = map_.passage(c);
    const uint8_t high = map_.obstacleDm(c);
    if (was == passage && high == dm) {
        return;
    }
    undo_.cells.push_back({c, {was, high}});
    map_.setBuilding(c, kNoEntity, passage, dm);
}

void CityDamage::gone(const district::BreakGround& g) {
    district::Output one;
    one.pieces[g.mesh].push_back(g.at);
    std::vector<SolidPlate> plates = district::placedSolids(one, breaking_->book(), {static_cast<double>(g.at.x), static_cast<double>(g.at.y)}, 1.0);
    if (plates.empty()) {
        return;
    }
    float x0 = 1.0e9f, y0 = 1.0e9f, x1 = -1.0e9f, y1 = -1.0e9f;
    for (SolidPlate& p : plates) {
        p.minX += originX_;
        p.maxX += originX_;
        p.minY += originY_;
        p.maxY += originY_;
        x0 = std::min(x0, p.minX);
        y0 = std::min(y0, p.minY);
        x1 = std::max(x1, p.maxX);
        y1 = std::max(y1, p.maxY);
    }
    std::vector<SolidPlate> out = map_.solids().take(kCitySolids, plates, map_);
    if (out.empty()) {
        return;
    }
    undo_.plates.insert(undo_.plates.end(), out.begin(), out.end());
    for (int y = static_cast<int>(std::floor(y0)) - 1; y <= static_cast<int>(std::floor(y1)) + 1; ++y) {
        for (int x = static_cast<int>(std::floor(x0)) - 1; x <= static_cast<int>(std::floor(x1)) + 1; ++x) {
            const CellPos c{x, y, 0};
            // One decimetre is water and what else was shut without anything standing there.
            if (map_.inBounds(c) && map_.passage(c) == Passage::Blocked && map_.buildingAt(c) == kNoEntity && map_.obstacleDm(c) > 1 &&
                map_.solids().cellState(c) != SolidCell::Full && !breaking_->over(static_cast<double>(static_cast<float>(x) + 0.5f - originX_), static_cast<double>(static_cast<float>(y) + 0.5f - originY_))) {
                setCell(c, Passage::Open, 0);
            }
        }
    }
}

void CityDamage::landed(const district::BreakGround& g, const RoofNumbers* numbers, Rng* rng) {
    const float mx = static_cast<float>(g.middle.x) + originX_, my = static_cast<float>(g.middle.y) + originY_;
    const float yaw = static_cast<float>(g.yaw) / kCityDamageDeg, c = std::cos(yaw), s = std::sin(yaw);
    const float hx = static_cast<float>(g.hx), hy = static_cast<float>(g.hy), high = static_cast<float>(g.high);
    const auto under = [&](float x, float y) {
        const float lx = (x - mx) * c + (y - my) * s, ly = (y - my) * c - (x - mx) * s;
        return std::fabs(lx) <= hx && std::fabs(ly) <= hy;
    };
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [e, at, mover] : reg.view<const Position, const Mover>().each()) {
        (void)mover;
        if (at.level == 0 && under(at.x, at.y)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    const auto taken = [&](CellPos cell) {
        return std::any_of(pawns.begin(), pawns.end(), [&](Entity e) { return cellOf(reg.get<Position>(e)) == cell; });
    };
    const int reach = static_cast<int>(std::ceil(std::hypot(hx, hy))) + 1;
    int hurt = 0;
    for (int y = static_cast<int>(my) - reach; y <= static_cast<int>(my) + reach; ++y) {
        for (int x = static_cast<int>(mx) - reach; x <= static_cast<int>(mx) + reach; ++x) {
            const CellPos cell{x, y, 0};
            if (!map_.inBounds(cell) || !under(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) || map_.buildingAt(cell) != kNoEntity) {
                continue;
            }
            const auto dm = static_cast<uint8_t>(std::clamp(high * 10.0f, 1.0f, 254.0f));
            if (g.inside || high >= 0.9f) {
                if (map_.passage(cell) == Passage::Open && taken(cell)) {
                    continue;  // whoever is under it climbs out
                }
                if (!g.inside && map_.passage(cell) == Passage::Blocked) {
                    continue;
                }
                setCell(cell, Passage::Blocked, dm);
                cells_[cell.y * map_.width() + cell.x] = false;  // the heap is what stops a shot there now
            }
        }
    }
    if (numbers == nullptr || rng == nullptr) {
        return;
    }
    const bool heavy = g.inside && high > 1.5f;
    for (const Entity e : pawns) {
        bool struck = false;
        for (int n = 0; n < (heavy ? numbers->thickPawnHits : numbers->thinPawnHits); ++n) {
            struck = health_.applyDamage(e, crush_, heavy ? numbers->thickPawnDamage : numbers->thinPawnDamage, -1, *rng) || struck;
        }
        hurt += struck ? 1 : 0;
    }
    if (g.inside) {
        tell("down", mx, my, originZ_, high, hurt);
    }
}

void CityDamage::tell(const std::string& what, float x, float y, float z, float amount, int count) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::CityBroke;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    e.x = x;
    e.y = y;
    e.z = z;
    e.message = what;
    e.amount = amount;
    e.count = count;
    events_->push_back(std::move(e));
}

void CityDamage::ground(const RoofNumbers* numbers, Rng* rng) {
    for (const district::BreakGround& g : breaking_->takeGround()) {
        switch (g.what) {
        case district::BreakGround::What::Gone: gone(g); break;
        case district::BreakGround::What::Landed: landed(g, numbers, rng); break;
        case district::BreakGround::What::Falls:
            if (numbers != nullptr) {
                Fall f;
                f.x = static_cast<float>(g.middle.x) + originX_;
                f.y = static_cast<float>(g.middle.y) + originY_;
                f.hx = static_cast<float>(g.hx);
                f.hy = static_cast<float>(g.hy);
                f.yaw = static_cast<float>(g.yaw);
                f.since = steps_;
                f.due = steps_ + static_cast<uint64_t>((breaking_->rules().creak + std::sqrt(2.0 * std::max(1.0, g.high) / 9.81)) * kCityDamageSteps);
                falls_.push_back(f);
            }
            break;
        case district::BreakGround::What::Opened: break;  // a hole is nothing to walk through
        }
    }
}

void CityDamage::restore(const std::vector<district::BreakMark>& marks, int64_t seconds) {
    for (std::size_t n = undo_.cells.size(); n-- > 0;) {
        const auto& [c, was] = undo_.cells[n];
        map_.setBuilding(c, kNoEntity, was.first, was.second);
    }
    if (!undo_.plates.empty()) {
        map_.solids().give(kCitySolids, undo_.plates, map_);
    }
    undo_ = Undo{};
    falls_.clear();
    cells_.clear();
    breaking_->setDay(seconds);
    breaking_->restore(marks);
    ground(nullptr, nullptr);
    told_ = breaking_->ops().size();
}

void CityDamage::hashState(StateHasher& h) const {
    for (const district::BreakMark& m : breaking_->marks()) {  // a city that is whole hashes as before
        h.add(m.what);
        h.add(m.x);
        h.add(m.y);
        h.add(m.z);
        h.add(m.taken);
        h.add(m.day);
    }
}

void CityDamage::mend(int64_t seconds) {
    const std::vector<district::BreakMark> now = breaking_->marks();
    const std::vector<district::BreakMark> left = district::Breaking::mended(now, breaking_->rules(), seconds);
    if (left.size() < now.size()) {
        restore(left, seconds);
    }
}

}  // namespace colony
