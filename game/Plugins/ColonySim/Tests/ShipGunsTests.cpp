#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "ColonySim/Defs.h"
#include "ColonySim/ShipGuns.h"
#include <doctest.h>

using namespace colony;

namespace {

struct ShipGunsWorld {
    DefDatabase defs;
    ShipBattery battery;
    ShipGunsWorld() {
        std::vector<std::string> errors;
        REQUIRE(DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors));
        std::string error;
        const bool loaded = battery.load(defs, "ImperialShip", error);
        INFO(error);
        REQUIRE(loaded);
    }
    size_t gun(const std::string& defName, const std::string& start = "") const {
        for (size_t i = 0; i < battery.gunCount(); ++i) {
            if (battery.kindOf(i).defName == defName && battery.mount(i).name.rfind(start, 0) == 0) {
                return i;
            }
        }
        FAIL("no gun " << defName);
        return 0;
    }
};

// How close a shell from this shot comes to a target that keeps moving.
double shipGunsMiss(const ShipShot& shot, double speed, const ShipTarget& target) {
    double best = 1e9;
    for (int tick = 0; tick < 8000; ++tick) {
        const double t = tick * 0.05;
        const double dx = shot.from.x + shot.direction.x * speed * t - target.at.x - target.velocity.x * t;
        const double dy = shot.from.y + shot.direction.y * speed * t - target.at.y - target.velocity.y * t;
        const double dz = shot.from.z + shot.direction.z * speed * t - target.at.z - target.velocity.z * t;
        best = std::min(best, std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    return best;
}

std::vector<ShipTarget> shipGunsRing(double radius, double height) {
    std::vector<ShipTarget> out;
    for (int i = 0; i < 12; ++i) {
        const double a = i * 3.14159265 / 6.0;
        out.push_back({{radius * std::cos(a), 90.0 + radius * std::sin(a), height}, {}});
    }
    return out;
}

}  // namespace

TEST_CASE("ship guns: every gun of the ship loads and at rest points clear of the hull") {
    ShipGunsWorld w;
    CHECK(w.battery.gunCount() == 38);
    for (size_t g = 0; g < w.battery.gunCount(); ++g) {
        const ShipGunState& s = w.battery.state(g);
        INFO(w.battery.mount(g).name);
        for (size_t b = 0; b < s.barrels.size(); ++b) {
            const ShipShot shot = w.battery.shotAt(g, b, s.yaw, s.pitch);
            CHECK_FALSE(w.battery.hullInTheWay(shot.from, shot.direction, 0.5));
        }
    }
    ShipBattery none;
    std::string error;
    CHECK_FALSE(none.load(w.defs, "NoSuchShip", error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("ship guns: every gun has somewhere it can fire") {
    ShipGunsWorld w;
    std::vector<ShipTarget> all;
    for (const double height : {-200.0, -90.0, -30.0, 0.0, 30.0, 120.0}) {
        const std::vector<ShipTarget> ring = shipGunsRing(200.0, height);
        all.insert(all.end(), ring.begin(), ring.end());
    }
    // The lances are fixed and only reach what is straight ahead of them.
    for (size_t g = 0; g < w.battery.gunCount(); ++g) {
        const ShipShot ahead = w.battery.shotAt(g, 0, 0.0, 0.0);
        all.push_back({{ahead.from.x + ahead.direction.x * 200.0, ahead.from.y + ahead.direction.y * 200.0,
                        ahead.from.z + ahead.direction.z * 200.0}, {}});
    }
    for (size_t g = 0; g < w.battery.gunCount(); ++g) {
        INFO(w.battery.mount(g).name);
        CHECK(std::any_of(all.begin(), all.end(), [&](const ShipTarget& t) { return w.battery.canHit(g, t); }));
    }
}

TEST_CASE("ship guns: limits and turning speed hold, and no shot crosses the ship") {
    ShipGunsWorld w;
    size_t shots = 0;
    for (const double height : {-120.0, 10.0, 90.0}) {
        w.battery.engage(shipGunsRing(220.0, height));
        for (int i = 0; i < 1500; ++i) {
            std::vector<double> before;
            for (size_t g = 0; g < w.battery.gunCount(); ++g) {
                before.push_back(w.battery.state(g).yaw);
            }
            w.battery.step();
            for (size_t g = 0; g < w.battery.gunCount(); ++g) {
                const ShipGunMount& m = w.battery.mount(g);
                const ShipGunState& s = w.battery.state(g);
                double gap = std::fabs(s.yaw - before[g]);
                gap = std::min(gap, 360.0 - gap);
                const bool fine = s.yaw >= m.yawMin && s.yaw <= m.yawMax && s.pitch >= m.pitchMin && s.pitch <= m.pitchMax &&
                                  gap <= w.battery.kindOf(g).turnSpeed + 1e-6;
                if (!fine) {
                    FAIL("gun " << m.name << " yaw " << s.yaw << " pitch " << s.pitch);
                }
            }
            for (const ShipShot& shot : w.battery.shots()) {
                ++shots;
                if (w.battery.hullInTheWay(shot.from, shot.direction, w.battery.kindOf(shot.gun).range)) {
                    FAIL("shot through the ship from " << w.battery.mount(shot.gun).name);
                }
            }
        }
    }
    CHECK(shots > 1000);
}

TEST_CASE("ship guns: each barrel keeps the loading time of the gun it is like") {
    ShipGunsWorld w;
    const Def* mortar = w.defs.find("Things", "Gun_Mortar");
    REQUIRE(mortar != nullptr);
    const size_t g = w.gun("IS_TurretHeavy");
    w.battery.aim(g, {{w.battery.mount(g).at.x, w.battery.mount(g).at.y - 300.0, 60.0}, {}});
    REQUIRE(w.battery.canHit(g, w.battery.state(g).target));
    std::vector<std::vector<int>> times(w.battery.kindOf(g).muzzles.size());
    for (int i = 0; i < 4000; ++i) {
        w.battery.step();
        for (const ShipShot& shot : w.battery.shots()) {
            CHECK(shot.gun == g);
            times[shot.barrel].push_back(i);
        }
    }
    const int cycle = static_cast<int>(mortar->number("verbs.0.warmupTime") + mortar->number("stats.rangedWeaponCooldown"));
    for (const std::vector<int>& barrel : times) {
        REQUIRE(barrel.size() >= 3);
        CHECK(barrel[1] - barrel[0] == cycle);
        CHECK(barrel[2] - barrel[1] == cycle);
    }
    CHECK(times[0][0] != times[1][0]);
}

TEST_CASE("ship guns: a moving target is led and hit") {
    ShipGunsWorld w;
    for (const std::string kind : {"IS_TurretMedium", "IS_TurretLight", "IS_Casemate", "IS_Flak"}) {
        size_t hits = 0;
        size_t shots = 0;
        for (size_t g = 0; g < w.battery.gunCount(); ++g) {
            if (w.battery.kindOf(g).defName != kind) {
                continue;
            }
            // 60 m a second, crossing the way the gun faces at rest. Guns whose view the hull blocks just hold fire.
            const ShipShot ahead = w.battery.shotAt(g, 0, 0.0, 0.0);
            const double height = kind == "IS_Flak" ? -120.0 : 25.0;
            const ShipPoint d = ahead.direction;
            const ShipPoint middle{ahead.from.x + d.x * 160.0, ahead.from.y + d.y * 160.0, ahead.from.z + height};
            w.battery.aim(g, {{middle.x + d.y * 120.0, middle.y - d.x * 120.0, middle.z}, {-d.y * 2.0, d.x * 2.0, 0.0}});
            for (int i = 0; i < 130; ++i) {
                const ShipTarget now = w.battery.state(g).target;
                w.battery.step();
                for (const ShipShot& shot : w.battery.shots()) {
                    ++shots;
                    hits += shipGunsMiss(shot, w.battery.kindOf(g).shellSpeed, now) < 2.5 ? 1u : 0u;
                }
            }
            w.battery.ceaseFire(g);
        }
        INFO(kind << " " << hits << " of " << shots);
        CHECK(shots > 0);
        CHECK(hits == shots);
    }
}

TEST_CASE("ship guns: ceasing fire swings the gun home and stops it") {
    ShipGunsWorld w;
    const size_t g = w.gun("IS_TurretMedium");
    w.battery.aim(g, {{w.battery.mount(g).at.x + 150.0, w.battery.mount(g).at.y, 60.0}, {}});
    for (int i = 0; i < 300; ++i) {
        w.battery.step();
    }
    CHECK(std::fabs(w.battery.state(g).yaw) > 45.0);
    w.battery.ceaseFire(g);
    size_t shots = 0;
    for (int i = 0; i < 400; ++i) {
        w.battery.step();
        shots += w.battery.shots().size();
    }
    CHECK(shots == 0);
    CHECK(w.battery.state(g).yaw == doctest::Approx(0.0));
    CHECK_FALSE(w.battery.state(g).turning);
    for (const ShipBarrelState& b : w.battery.state(g).barrels) {
        CHECK(b.recoil == doctest::Approx(0.0));
    }
}
