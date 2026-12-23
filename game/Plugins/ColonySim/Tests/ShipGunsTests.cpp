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
        CHECK(DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors));
        std::string error;
        const bool loaded = battery.load(defs, "ImperialShip", error);
        INFO(error);
        CHECK(loaded);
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
    CHECK(mortar != nullptr);
    const size_t g = w.gun("IS_TurretHeavy");
    w.battery.aim(g, {{w.battery.mount(g).at.x, w.battery.mount(g).at.y - 300.0, 60.0}, {}});
    CHECK(w.battery.canHit(g, w.battery.state(g).target));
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
        CHECK(barrel.size() >= 3);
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

TEST_CASE("ship guns: a gun shot often enough sparks, comes off and never fires again") {
    ShipGunsWorld w;
    const size_t g = w.gun("IS_TurretMedium");
    CHECK(w.battery.part(g).gun);
    CHECK(w.battery.part(g).maxHealth == doctest::Approx(w.defs.find("Things", "Turret_Autocannon")->number("stats.maxHitPoints")));
    const ShipPoint at = w.battery.mount(g).at;
    const ShipPoint from{at.x + 60.0, at.y, at.z + 1.2};
    const ShipTarget enemy{{at.x + 200.0, at.y, at.z + 40.0}, {}};
    w.battery.aim(g, enemy);
    const double damage = w.battery.part(g).maxHealth / 4.0;
    for (int i = 0; i < 4; ++i) {
        CHECK(w.battery.part(g).sparking() == (i >= 2));
        const ShipHit hit = w.battery.shootAt(from, {-1.0, 0.0, 0.0}, 200.0, damage);
        CHECK(hit.what == ShipHit::What::Part);
        CHECK(hit.part == g);
        CHECK(hit.broke == (i == 3));
        CHECK(hit.at.x > at.x);
    }
    CHECK(w.battery.part(g).broken());
    CHECK_FALSE(w.battery.canHit(g, enemy));
    w.battery.engage({enemy});
    w.battery.aim(g, enemy);
    for (int i = 0; i < 600; ++i) {
        w.battery.step();
        for (const ShipShot& shot : w.battery.shots()) {
            CHECK(shot.gun != g);
        }
    }
    // The next shot goes through where it stood, and a refit brings it back.
    CHECK(w.battery.shootAt(from, {-1.0, 0.0, 0.0}, 60.0 + at.x, damage).what != ShipHit::What::Part);
    w.battery.setHealth(g, 1e9);
    CHECK(w.battery.canHit(g, enemy));
}

TEST_CASE("ship guns: masts, domes and panels come off, the hull stops shots and a blast reaches round") {
    ShipGunsWorld w;
    size_t loose = 0;
    for (size_t i = w.battery.gunCount(); i < w.battery.partCount(); ++i) {
        const ShipHullPart& p = w.battery.part(i);
        CHECK_FALSE(p.gun);
        CHECK(p.maxHealth > 0.0);
        ++loose;
        const ShipPoint middle{(p.lo.x + p.hi.x) * (p.mirror ? -0.5 : 0.5), (p.lo.y + p.hi.y) * 0.5, (p.lo.z + p.hi.z) * 0.5};
        ShipPoint c = p.at;
        c.x += p.size * (p.turn[0][0] * middle.x + p.turn[0][1] * middle.y + p.turn[0][2] * middle.z);
        c.y += p.size * (p.turn[1][0] * middle.x + p.turn[1][1] * middle.y + p.turn[1][2] * middle.z);
        c.z += p.size * (p.turn[2][0] * middle.x + p.turn[2][1] * middle.y + p.turn[2][2] * middle.z);
        const std::vector<size_t> off = w.battery.blast(c, 0.5, p.maxHealth);
        INFO(p.piece);
        CHECK(std::find(off.begin(), off.end(), i) != off.end());
        CHECK(p.broken());
    }
    CHECK(loose == 13);
    // Straight at the flank between the guns: the hull takes it and nothing breaks.
    const ShipHit hull = w.battery.shootAt({100.0, 90.0, 2.0}, {-1.0, 0.0, 0.0}, 200.0, 1000.0);
    CHECK(hull.what == ShipHit::What::Hull);
    CHECK(w.battery.shootAt({100.0, 90.0, 400.0}, {-1.0, 0.0, 0.0}, 200.0, 1000.0).what == ShipHit::What::Nothing);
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

TEST_CASE("ship guns: the drawn pieces of a gun meet where its shell leaves") {
    ShipGunsWorld w;
    ShipTarget target;
    target.at = {150.0, 40.0, 60.0};
    for (int i = 0; i < 90; ++i) {
        w.battery.engage({target});
        w.battery.step();
    }
    int turned = 0;
    for (size_t g = 0; g < w.battery.gunCount(); ++g) {
        const ShipGunState& s = w.battery.state(g);
        turned += std::fabs(s.yaw) > 1.0 ? 1 : 0;
        const ShipFrame base = w.battery.frameOf(g, ShipGunPiece::Base);
        CHECK(base.at.x == doctest::Approx(w.battery.mount(g).at.x));
        for (size_t b = 0; b < s.barrels.size(); ++b) {
            const ShipShot shot = w.battery.shotAt(g, b, s.yaw, s.pitch);
            ShipPoint muzzle = w.battery.kindOf(g).muzzles[b];
            muzzle.y -= s.barrels[b].recoil;  // slid home again
            const ShipPoint tip = w.battery.frameOf(g, ShipGunPiece::Barrel, b).point(muzzle);
            CHECK(std::hypot(tip.x - shot.from.x, tip.y - shot.from.y, tip.z - shot.from.z) < 1e-6);
            const ShipFrame pitch = w.battery.frameOf(g, ShipGunPiece::Pitch);
            const double size = w.battery.mount(g).size;
            CHECK(std::fabs(-pitch.turn[0][1] / size - shot.direction.x) < 1e-9);
            CHECK(std::fabs(-pitch.turn[2][1] / size - shot.direction.z) < 1e-9);
        }
    }
    CHECK(turned > 5);
    for (size_t p = 0; p < w.battery.partCount(); ++p) {
        const ShipPoint middle = w.battery.partMiddle(p);
        ShipPoint way{middle.x, 0.0, 0.0};
        way.x = middle.x < 0.0 ? 1.0 : -1.0;
        CHECK(std::fabs(middle.x) < 32.0);
        // A short shot that starts beside the middle meets this part or one it touches.
        const ShipHit hit = w.battery.shootAt({middle.x - way.x * 0.01, middle.y, middle.z}, way, 0.02, 0.0);
        CHECK(hit.what != ShipHit::What::Nothing);
    }
}
