// Paratroopers (docs/design/gliders.md section 5).
#include "ColonySim/Airdrop.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kAirdropSteps = 30.0f;   // steps in a real second at 1x
constexpr float kAirdropAway = 140.0f;   // metres off the map it appears and vanishes
constexpr int kAirdropMostRuns = 6;
constexpr int kAirdropZoneTries = 240;
constexpr int kAirdropOpenR = 5;         // the landing place is open ground this many cells around
constexpr float kAirdropWide = 34.0f;    // metres between two craft side by side
constexpr float kAirdropSpread = 9.0f;   // each picks its own spot this far from the line's middle, at most

}  // namespace

AirdropSystem::AirdropSystem(Things& things, Map& map, GlideSystem& glide, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things), map_(map), glide_(glide), defs_(defs), time_(time), rng_(rng) {}

bool AirdropSystem::style(const std::string& faction, AirdropStyle& out) const {
    const Def* d = defs_.find("Factions", faction);
    if (d == nullptr || d->text("paradrop.craft").empty()) {
        return false;
    }
    out.craft = d->text("paradrop.craft");
    out.gear = d->text("paradrop.gear", out.gear);
    out.chance = static_cast<float>(d->number("paradrop.chance", out.chance));
    out.minPoints = static_cast<float>(d->number("paradrop.minPoints", out.minPoints));
    out.heightM = std::clamp(static_cast<float>(d->number("paradrop.heightM", out.heightM)), 30.0f, 400.0f);
    out.speedMps = std::clamp(static_cast<float>(d->number("paradrop.speedMps", out.speedMps)), 8.0f, 90.0f);
    out.gapS = std::clamp(static_cast<float>(d->number("paradrop.gapS", out.gapS)), 0.1f, 5.0f);
    const DefId gear = defs_.idOf("Things", out.gear);
    return gear.valid() && glide_.isGlider(gear) && defs_.find("Things", out.craft) != nullptr;
}

bool AirdropSystem::findZone(CellPos target, float minM, float maxM, CellPos& zone) const {
    // The most open of a few places, rather than the first that will do.
    int best = 0;
    for (int attempt = 0; attempt < kAirdropZoneTries; ++attempt) {
        const float angle = rng_.unit() * 6.2831853f;
        const float far = minM + rng_.unit() * (maxM - minM);
        const CellPos c{target.x + static_cast<int>(std::lround(far * std::cos(angle))), target.y + static_cast<int>(std::lround(far * std::sin(angle))), 0};
        if (!map_.onGround(c) || !map_.walkable(c)) {
            continue;
        }
        int open = 0;
        for (int dy = -kAirdropOpenR; dy <= kAirdropOpenR; ++dy) {
            for (int dx = -kAirdropOpenR; dx <= kAirdropOpenR; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, 0};
                const float x = static_cast<float>(n.x) + 0.5f;
                const float y = static_cast<float>(n.y) + 0.5f;
                open += map_.onGround(n) && map_.walkable(n) && map_.buildingAt(n) == kNoEntity && map_.waterDepthAt(x, y) < 0.5f && map_.openToSky(x, y) ? 1 : 0;
            }
        }
        if (open > best && map_.regions().canReach(c, target)) {
            best = open;
            zone = c;
        }
    }
    return best * 2 > (2 * kAirdropOpenR + 1) * (2 * kAirdropOpenR + 1);
}

int AirdropSystem::send(const std::string& faction, uint32_t squad, const std::vector<std::string>& kinds, CellPos target, float minM, float maxM, CellPos& zone) {
    AirdropStyle how;
    if (kinds.empty() || !style(faction, how) || !findZone(target, minM, maxM, zone)) {
        return 0;
    }
    const float width = static_cast<float>(map_.width());
    const float height = static_cast<float>(map_.height());
    const float zx = static_cast<float>(zone.x) + 0.5f;
    const float zy = static_cast<float>(zone.y) + 0.5f;
    const float heading = rng_.unit() * 6.2831853f;
    const float ux = std::cos(heading);
    const float uy = std::sin(heading);
    float top = map_.heightAt(zx, zy);
    for (float s = -240.0f; s <= 240.0f; s += 8.0f) {
        const float x = zx + ux * s;
        const float y = zy + uy * s;
        if (x > 1.0f && y > 1.0f && x < width - 1.0f && y < height - 1.0f) {
            top = std::max(top, map_.heightAt(x, y) + how.heightM * 0.4f);  // never lower than that over a hill on its way
        }
    }
    const float z = std::max(map_.heightAt(zx, zy) + how.heightM, top);
    // How far the wind takes a canopy on the way down.
    const GliderSpec* gear = glide_.spec(defs_.idOf("Things", how.gear));
    const float sink = std::max(0.5f, glide_.rules().sinkMps * (gear != nullptr ? gear->sinkFactor : 1.0f));
    const float seconds = (z - map_.heightAt(zx, zy)) / sink;
    const WindHere wind = glide_.windAt(zx, zy, map_.heightAt(zx, zy) + how.heightM * 0.5f);
    const float jx = zx - wind.x * seconds;
    const float jy = zy - wind.y * seconds;

    const Def* craft = defs_.find("Things", how.craft);
    const size_t seats = static_cast<size_t>(std::max(1, static_cast<int>(craft->number("shuttle.passengerSeats", 8))));
    const size_t loads = std::min<size_t>(kAirdropMostRuns, (kinds.size() + seats - 1) / seats);
    const size_t each = std::max(seats, (kinds.size() + loads - 1) / loads);
    const int gap = std::max(1, static_cast<int>(std::lround(how.gapS * kAirdropSteps)));
    int aboard = 0;
    for (size_t n = 0; n < loads; ++n) {
        AirdropRun run;
        for (size_t i = n * each; i < std::min(kinds.size(), (n + 1) * each); ++i) {
            run.kinds.push_back(kinds[i]);
        }
        if (run.kinds.empty()) {
            break;
        }
        // The others fly beside and behind the first, to either side in turn.
        const float side = kAirdropWide * static_cast<float>((n + 1) / 2) * (n % 2 == 0 ? 1.0f : -1.0f);
        const float behind = 18.0f * static_cast<float>((n + 1) / 2);
        const float mx = jx - uy * side;
        const float my = jy + ux * side;
        const float lineM = how.speedMps * static_cast<float>(gap) / kAirdropSteps * static_cast<float>(run.kinds.size() - 1);
        const float reach = std::hypot(width, height) * 0.5f + std::hypot(mx - width * 0.5f, my - height * 0.5f) + kAirdropAway + behind;
        run.id = nextId_++;
        run.craft = how.craft;
        run.gear = how.gear;
        run.faction = faction;
        run.squad = squad;
        run.dirX = ux;
        run.dirY = uy;
        run.startX = mx - ux * reach;
        run.startY = my - uy * reach;
        run.z = z + 5.0f * static_cast<float>(n);
        run.speed = how.speedMps;
        run.zoneX = zx - uy * side * 0.5f;
        run.zoneY = zy + ux * side * 0.5f;
        run.startStep = time_.steps;
        run.gap = gap;
        // Somebody thrown out at its speed goes on ahead a little before the cloth holds.
        run.firstJump = time_.steps + static_cast<int64_t>((reach - 0.5f * lineM - 0.8f * how.speedMps) / how.speedMps * kAirdropSteps);
        run.endStep = time_.steps + static_cast<int64_t>(2.0f * reach / how.speedMps * kAirdropSteps);
        aboard += static_cast<int>(run.kinds.size());
        runs_.push_back(std::move(run));
    }
    return aboard;
}

void AirdropSystem::place(const AirdropRun& run, float& x, float& y) const {
    const float s = static_cast<float>(time_.steps - run.startStep) / kAirdropSteps * run.speed;
    x = run.startX + run.dirX * s;
    y = run.startY + run.dirY * s;
}

void AirdropSystem::step() {
    if (runs_.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    const float width = static_cast<float>(map_.width());
    const float height = static_cast<float>(map_.height());
    for (AirdropRun& run : runs_) {
        if (run.jumped >= static_cast<int>(run.kinds.size()) || time_.steps < run.firstJump + static_cast<int64_t>(run.gap) * run.jumped) {
            continue;
        }
        const std::string kind = run.kinds[static_cast<size_t>(run.jumped)];
        ++run.jumped;
        float x = 0.0f;
        float y = 0.0f;
        place(run, x, y);
        x = std::clamp(x, 3.0f, width - 3.0f);
        y = std::clamp(y, 3.0f, height - 3.0f);
        const CellPos zone{static_cast<int>(std::clamp(run.zoneX, 1.0f, width - 2.0f)), static_cast<int>(std::clamp(run.zoneY, 1.0f, height - 2.0f)), 0};
        const Entity pawn = maker_ ? maker_(run, kind, zone) : kNoEntity;
        if (pawn == kNoEntity) {
            continue;
        }
        if (launch_ && launch_(pawn, x, y, run.z - 1.0f, run.dirX * run.speed * 0.8f, run.dirY * run.speed * 0.8f)) {
            continue;  // one with wings needs nothing on its back: it opens them
        }
        const Entity pack = things_.spawn(defs_.idOf("Things", run.gear), zone);
        if (pack != kNoEntity) {
            things_.despawn(pack);
            reg.get_or_emplace<Gear>(pawn).inventory.push_back(pack);
            reg.emplace_or_replace<EquippedBy>(pack, EquippedBy{pawn});
        }
        const float side = (rng_.unit() * 2.0f - 1.0f) * 2.0f;
        const int wait = 24 + static_cast<int>(rng_.below(16));
        if (glide_.jump(pawn, x, y, run.z - 1.0f, run.dirX * run.speed * 0.8f - run.dirY * side, run.dirY * run.speed * 0.8f + run.dirX * side, 0.0f, wait, 25.0f)) {
            const float gx = std::clamp(run.zoneX + (rng_.unit() * 2.0f - 1.0f) * kAirdropSpread, 3.0f, width - 3.0f);
            const float gy = std::clamp(run.zoneY + (rng_.unit() * 2.0f - 1.0f) * kAirdropSpread, 3.0f, height - 3.0f);
            glide_.aimFor(pawn, gx, gy, map_.heightAt(gx, gy));
        }
    }
    runs_.erase(std::remove_if(runs_.begin(), runs_.end(), [&](const AirdropRun& r) { return time_.steps >= r.endStep; }), runs_.end());
}

bool AirdropSystem::restore(const AirdropSaved& saved, std::string& error) {
    uint32_t last = 0;
    for (const AirdropRun& r : saved.runs) {
        if (r.id <= last || r.id >= saved.nextId || r.gap < 1 || r.jumped < 0 || r.jumped > static_cast<int>(r.kinds.size()) ||
            !std::isfinite(r.startX + r.startY + r.dirX + r.dirY + r.z + r.speed + r.zoneX + r.zoneY)) {
            error = "the save has a drop craft that doesn't add up";
            return false;
        }
        last = r.id;
    }
    runs_ = saved.runs;
    nextId_ = saved.nextId;
    return true;
}

void AirdropSystem::hashState(StateHasher& h) const {
    if (nextId_ == 1) {
        return;  // as before there were any
    }
    h.add(nextId_);
    for (const AirdropRun& r : runs_) {
        h.add(r.id);
        h.add(r.craft.data(), r.craft.size());
        h.add(r.squad);
        h.add(r.startX);
        h.add(r.startY);
        h.add(r.dirX);
        h.add(r.z);
        h.add(r.firstJump);
        h.add(r.endStep);
        h.add(r.jumped);
        h.add(static_cast<uint64_t>(r.kinds.size()));
    }
}

}  // namespace colony
