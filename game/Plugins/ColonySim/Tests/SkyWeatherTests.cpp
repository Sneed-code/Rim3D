#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/SkyWeather.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

const DefDatabase& skyDefs() {
    static const std::unique_ptr<DefDatabase> db = [] {
        auto made = std::make_unique<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *made, errors);
        return made;
    }();
    return *db;
}

struct SkyRig {
    Map map;
    Weather weather;
    int64_t now = 0;

    explicit SkyRig(uint64_t seed = 11, const char* biome = "TropicalRainforest")
        : map(MapSettings{16, 16, seed, true}), weather(map, skyDefs(), seed, biome) {}
    void to(int64_t seconds) {
        while (now < seconds) {
            weather.step(++now);
        }
    }
    std::string name(DefId id) const { return skyDefs().get(id).defName(); }
    SkyScene scene() const { return skySceneOf(weather, skyDefs(), static_cast<double>(now)); }
};

bool skyNear(double a, double b, double by) { return std::abs(a - b) <= by; }

}  // namespace

TEST_CASE("SkyWeather: the outlook is what comes, and looking changes nothing") {
    SkyRig rig;
    SkyRig unseen;
    int changes = 0;
    for (int i = 0; i < 40; ++i) {
        const WeatherOutlook seen = rig.weather.outlook();
        CHECK(seen.startsAt == rig.weather.weatherEndsAt());
        rig.to(seen.startsAt - 1);
        CHECK(rig.weather.outlook().next == seen.next);
        rig.to(seen.startsAt);
        CHECK(rig.weather.current() == seen.next);
        ++changes;
    }
    unseen.to(rig.now);
    CHECK(changes == 40);
    CHECK(unseen.weather.hash() == rig.weather.hash());
}

TEST_CASE("SkyWeather: the tropical cycle moves weather about without making more of it") {
    SkyRig rig;
    const char* const names[] = {"Clear", "Fog", "Rain", "FoggyRain", "DryThunderstorm", "RainyThunderstorm"};
    for (const char* name : names) {
        const DefId id = skyDefs().idOf("Weathers", name);
        double total = 0.0;
        int count = 0;
        for (int day = 0; day < kDaysPerYear; day += 5) {
            for (int minute = 0; minute < 24 * 60; minute += 30) {
                total += rig.weather.cycleFactor(id, day * kSecondsPerDay + minute * 60);
                ++count;
            }
        }
        INFO(name);
        CHECK(total / count == doctest::Approx(1.0).epsilon(0.001));
    }
    const DefId storm = skyDefs().idOf("Weathers", "RainyThunderstorm");
    const DefId fog = skyDefs().idOf("Weathers", "Fog");
    const int64_t summer = 20 * kSecondsPerDay;
    const int64_t winter = 50 * kSecondsPerDay;
    CHECK(rig.weather.cycleFactor(storm, summer + 16 * 3600) > 4.0 * rig.weather.cycleFactor(storm, summer + 8 * 3600));
    CHECK(rig.weather.cycleFactor(storm, summer + 16 * 3600) > 2.0 * rig.weather.cycleFactor(storm, winter + 16 * 3600));
    CHECK(rig.weather.cycleFactor(fog, winter + 5 * 3600) > 10.0 * rig.weather.cycleFactor(fog, winter + 14 * 3600));
    // Other biomes have no cycle: the wiki's commonalities at any hour.
    SkyRig temperate(11, "TemperateForest");
    CHECK(temperate.weather.cycleFactor(storm, summer + 16 * 3600) == 1.0);
}

TEST_CASE("SkyWeather: storms come mostly in the afternoon of the wet season, over many years") {
    int storms = 0;
    int afternoon = 0;
    int wet = 0;
    int dry = 0;
    for (uint64_t seed = 1; seed <= 10; ++seed) {
        SkyRig rig(seed);
        // Only the changes are looked at: jump from one to the next.
        for (int64_t at = rig.weather.weatherEndsAt(); at < 2 * kDaysPerYear * kSecondsPerDay; at = rig.weather.weatherEndsAt()) {
            rig.weather.step(at);
            if (!skyDefs().get(rig.weather.current()).flag("lightning")) {
                continue;
            }
            const GameTime when{at};
            const int64_t hour = (at % kSecondsPerDay) / kSecondsPerHour;
            ++storms;
            afternoon += hour >= 12 && hour < 21 ? 1 : 0;
            wet += when.season() == 1 ? 1 : 0;
            dry += when.season() == 3 ? 1 : 0;
        }
    }
    MESSAGE(storms << " storms in 20 years, " << afternoon << " began from 12:00 to 21:00, " << wet << " in summer, " << dry << " in winter");
    CHECK(storms > 100);
    CHECK(afternoon * 100 > storms * 52);
    CHECK(wet > 2 * dry);
}

TEST_CASE("SkyWeather: a storm is seen coming, passes over and leaves, without a jump") {
    // The first seed whose weather goes from a dry sky to a rainy thunderstorm.
    for (uint64_t seed = 1; seed < 60; ++seed) {
        SkyRig rig(seed);
        WeatherOutlook next = rig.weather.outlook();
        int tries = 0;
        while (tries++ < 40 && !(rig.name(next.next) == "RainyThunderstorm" && rig.name(rig.weather.current()) == "Clear" &&
                                 rig.weather.weatherEndsAt() - rig.weather.weatherStartedAt() > 5 * 3600)) {
            rig.to(next.startsAt);
            next = rig.weather.outlook();
        }
        if (tries > 40) {
            continue;
        }
        const int64_t starts = next.startsAt;
        rig.to(starts - 2 * 3600);
        const SkyScene far = rig.scene();
        CHECK(far.coming.anvil > 0.9);
        CHECK(far.coming.topKm > 12.0);
        CHECK(far.comingEdgeKm > 25.0);
        CHECK(far.stormKm == doctest::Approx(far.comingEdgeKm));
        CHECK(far.stormComing > 0.1);
        CHECK(far.here.anvil == 0.0);
        // It comes from upwind.
        CHECK(far.towardStorm.x * far.travel.x + far.towardStorm.y * far.travel.y == doctest::Approx(-1.0));
        double lastKm = far.stormKm;
        double lastComing = far.stormComing;
        bool overhead = false;
        for (int64_t at = starts - 2 * 3600 + 30; at < starts + 2 * 3600; at += 30) {
            rig.to(at);
            const SkyScene now = rig.scene();
            // The same storm, whether it is still the next weather or has just become this one.
            CHECK(skyNear(now.stormKm, lastKm, 0.2));
            if (!overhead && now.stormKm == 0.0) {
                overhead = true;
                CHECK(lastComing > 0.97);
                CHECK(now.stormComing == 0.0);
                CHECK(rig.weather.effects().rainRate > 0.05f);
                CHECK(rig.weather.effects().rainRate < 0.5f);
            }
            if (!overhead) {
                CHECK(now.stormComing >= lastComing - 1e-9);
            }
            lastKm = now.stormKm;
            lastComing = now.stormComing;
        }
        CHECK(overhead);
        // Then it leaves downwind, and the ground steams if the next weather is dry.
        rig.to(rig.weather.weatherEndsAt());
        const bool dryAfter = skyDefs().get(rig.weather.current()).number("rainRate") == 0.0;
        rig.to(rig.now + 5760 + 1800);
        const SkyScene after = rig.scene();
        CHECK(after.leavingEdgeKm < -10.0);
        if (dryAfter) {
            CHECK(after.afterRain > 0.8);
            CHECK(after.damp > 0.9);
            CHECK(after.stormKm == doctest::Approx(-after.leavingEdgeKm));
            CHECK(after.towardStorm.x * after.travel.x + after.towardStorm.y * after.travel.y == doctest::Approx(1.0));
        }
        return;
    }
    CHECK_MESSAGE(false, "no seed had a clear sky followed by a rainy thunderstorm");
}

TEST_CASE("SkyWeather: every weather has its own clouds, and fair-weather cloud grows with the day") {
    const auto look = [](const char* name) { return cloudLookOf(skyDefs(), skyDefs().idOf("Weathers", name)); };
    for (const DefId id : skyDefs().idsOfKind("Weathers")) {
        INFO(skyDefs().get(id).defName());
        CHECK(skyDefs().get(id).has("visual.sky.cover"));
        const CloudLook c = cloudLookOf(skyDefs(), id);
        CHECK(c.topKm > c.baseKm);
        CHECK(c.topKm <= 15.0);  // the drawn cloud layer's top
    }
    CHECK(look("RainyThunderstorm").topKm > 4.0 * look("Clear").topKm);
    CHECK(look("RainyThunderstorm").rain > look("Rain").rain);
    CHECK(look("Clear").rain == 0.0);
    CHECK(look("FoggyRain").heap < look("Clear").heap);
    SkyRig rig;
    rig.to(5 * 3600);
    if (rig.name(rig.weather.current()) == "Clear") {
        const SkyScene dawn = rig.scene();
        CHECK(dawn.heating == 0.0);
        const SkyScene afternoon = skySceneOf(rig.weather, skyDefs(), 15.0 * 3600.0);
        CHECK(afternoon.heating == doctest::Approx(1.0));
        CHECK(afternoon.here.topKm > dawn.here.topKm);
        CHECK(afternoon.here.cover > dawn.here.cover);
    }
}
