#include "ColonySim/SkyWeather.h"

#include "ColonySim/Clock.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

double skySmooth(double from, double to, double x) {
    const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

const Def* skyWeatherDef(const DefDatabase& defs, DefId id) {
    return id.valid() && id.value < defs.size() ? &defs.get(id) : nullptr;
}

bool skyThunders(const DefDatabase& defs, DefId id) {
    const Def* def = skyWeatherDef(defs, id);
    return def != nullptr && def->flag("lightning");
}

bool skyRains(const DefDatabase& defs, DefId id) {
    const Def* def = skyWeatherDef(defs, id);
    return def != nullptr && def->number("rainRate") > 0.0;
}

// Heaped fair-weather cloud grows with the sun's warmth on the land and sinks back at night; sheets and storms keep
// their own engine going.
CloudLook skyHeated(CloudLook look, double heating) {
    const double share = look.heap * (1.0 - look.anvil) * (look.rain > 0.0 ? 0.0 : 1.0);
    look.cover *= 1.0 - share * 0.45 * (1.0 - heating);
    look.topKm = look.baseKm + (look.topKm - look.baseKm) * (1.0 - share * 0.6 * (1.0 - heating));
    return look;
}

}  // namespace

CloudLook cloudLookOf(const DefDatabase& defs, DefId weather) {
    CloudLook out;
    const Def* def = skyWeatherDef(defs, weather);
    if (def == nullptr) {
        return out;
    }
    out.cover = std::clamp(def->number("visual.sky.cover", out.cover), 0.0, 1.0);
    out.baseKm = std::max(0.05, def->number("visual.sky.baseKm", out.baseKm));
    out.topKm = std::max(out.baseKm + 0.1, def->number("visual.sky.topKm", out.topKm));
    out.extinction = std::max(0.0, def->number("visual.sky.extinction", out.extinction));
    out.heap = std::clamp(def->number("visual.sky.heap", out.heap), 0.0, 1.0);
    out.anvil = std::clamp(def->number("visual.sky.anvil", out.anvil), 0.0, 1.0);
    out.cirrus = std::clamp(def->number("visual.sky.cirrus", out.cirrus), 0.0, 1.0);
    out.rain = std::clamp(def->number("visual.sky.rain", out.rain), 0.0, 1.0);
    return out;
}

SkyScene skySceneOf(const Weather& weather, const DefDatabase& defs, double seconds) {
    SkyScene out;
    const DefId current = weather.current();
    const DefId previous = weather.previous().valid() ? weather.previous() : current;
    const WeatherOutlook outlook = weather.outlook();
    const DefId next = outlook.next.valid() ? outlook.next : current;

    const double hour = std::fmod(seconds, static_cast<double>(kSecondsPerDay)) / static_cast<double>(kSecondsPerHour);
    // Up from mid morning, most about 15:00, gone soon after sunset.
    out.heating = hour <= 15.0 ? skySmooth(8.0, 15.0, hour) : 1.0 - skySmooth(16.0, 20.0, hour);

    out.leaving = skyHeated(cloudLookOf(defs, previous), out.heating);
    out.here = skyHeated(cloudLookOf(defs, current), out.heating);
    out.coming = skyHeated(cloudLookOf(defs, next), out.heating);

    const double lag = kSkyArrivalShare * weather.transitionSeconds();
    const auto edgeKm = [&](double startsAt) { return (startsAt + lag - seconds) * kSkyFrontSpeed * 0.001; };
    out.leavingEdgeKm = edgeKm(static_cast<double>(weather.weatherStartedAt()));
    out.comingEdgeKm = std::max(out.leavingEdgeKm, edgeKm(static_cast<double>(outlook.startsAt)));
    out.travel = weather.windDirection();

    const bool thunderLeaving = previous != current && skyThunders(defs, previous);
    const bool thunderHere = skyThunders(defs, current);
    const bool thunderComing = next != current && skyThunders(defs, next);
    out.leavingWidthKm = thunderLeaving || (thunderHere && previous != current) ? 2.0 : 8.0;
    out.comingWidthKm = thunderComing || (thunderHere && next != current) ? 2.0 : 8.0;

    // The nearest thundercloud: how far the middle of the map is from each stormy band.
    double best = kSkyStormReachKm;
    const auto consider = [&](bool thunders, double distance, double sign) {
        if (thunders && distance < best) {
            best = distance;
            out.stormKm = distance;
            // Upwind is against the travel.
            out.towardStorm = WindDirection{-out.travel.x * sign, -out.travel.y * sign};
        }
    };
    consider(thunderHere, std::max({0.0, out.leavingEdgeKm, -out.comingEdgeKm}), out.leavingEdgeKm > 0.0 ? 1.0 : -1.0);
    consider(thunderComing, std::max(0.0, out.comingEdgeKm), 1.0);
    consider(thunderLeaving, std::max(0.0, -out.leavingEdgeKm), -1.0);

    // A storm on its way, whether it is still the next weather or has begun with its edge not here yet.
    double comingKm = -1.0;
    if (thunderHere && !thunderLeaving && out.leavingEdgeKm > 0.0) {
        comingKm = out.leavingEdgeKm;
    } else if (thunderComing && !thunderHere && out.comingEdgeKm > 0.0) {
        comingKm = out.comingEdgeKm;
    }
    if (comingKm >= 0.0) {
        out.stormComing = 1.0 - std::clamp(comingKm / kSkyStormReachKm, 0.0, 1.0);
    }

    // How long since it rained: known for the weather before this one, which is as long as wet ground steams.
    if (skyRains(defs, current)) {
        out.damp = 1.0;
    } else if (previous != current && skyRains(defs, previous)) {
        const double hours = std::max(0.0, seconds - static_cast<double>(weather.weatherStartedAt()) - weather.transitionSeconds() * 0.5) /
                             static_cast<double>(kSecondsPerHour);
        const double begun = skySmooth(0.0, 0.5 * weather.transitionSeconds(), seconds - static_cast<double>(weather.weatherStartedAt()));
        out.afterRain = begun * (1.0 - skySmooth(0.5, 5.0, hours));
        out.damp = 1.0 - skySmooth(4.0, 20.0, hours);
    }
    out.calm = 1.0 - skySmooth(0.6, 1.6, weather.windStrength());
    return out;
}

}  // namespace colony
