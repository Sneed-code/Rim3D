#include "SoakWatch.h"

#include "ColonySim/Pathfinder.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#ifdef COLONY_HASH_TRACE
#include "ColonySim/Hash.h"
#include <execinfo.h>
#endif
#include <fstream>
#include <map>

namespace soakwatch {

using namespace colony;

namespace {

// Built with COLONY_HASH_TRACE: prints where in the code the state hash of the two games first goes apart.
#ifdef COLONY_HASH_TRACE
void soakTraceStack(uint64_t value) {
    void* frames[24];
    const int n = backtrace(frames, 24);
    std::fprintf(stderr, "  hash adds %llu (as int %lld) at:", static_cast<unsigned long long>(value), static_cast<long long>(value));
    for (int i = 0; i < n; ++i) {
        std::fprintf(stderr, " %p", frames[i]);
    }
    std::fprintf(stderr, "\n");
}
void soakTraceHash(const Sim& a, const Sim& b) {
    std::vector<uint64_t> ta;
    std::vector<uint64_t> tb;
    (void)b.stateHash();  // what is worked out once (the world, the ground) is done before the lists are compared
    StateHasher::trace = &ta;
    (void)a.stateHash();
    StateHasher::trace = &tb;
    (void)b.stateHash();
    size_t at = 0;
    while (at < ta.size() && at < tb.size() && ta[at] == tb[at]) {
        ++at;
    }
    std::fprintf(stderr, "  hash goes apart at %zu of %zu and %zu\n", at, ta.size(), tb.size());
    StateHasher::traceStop = at;
    StateHasher::traceHook = soakTraceStack;
    for (const Sim* s : {&a, &b}) {
        ta.clear();
        StateHasher::trace = &ta;
        (void)s->stateHash();
    }
    StateHasher::trace = nullptr;
    StateHasher::traceHook = nullptr;
}
#else
void soakTraceHash(const Sim&, const Sim&) {}
#endif

std::string say(const char* format, ...) {
    char text[400];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    return text;
}

unsigned idOf(Entity e) { return static_cast<unsigned>(entt::to_integral(e)); }

std::string nameOf(const Sim& sim, Entity e) {
    const entt::registry& reg = sim.things().registry();
    if (e == kNoEntity || !reg.valid(e) || !reg.all_of<Thing>(e)) {
        return "-";
    }
    return sim.defs().get(reg.get<Thing>(e).def).defName();
}

uint64_t blend(uint64_t h, uint64_t v) { return (h ^ v) * 0x100000001B3ULL + 0x9E3779B97F4A7C15ULL; }

// What kind of person this is, for the issue lists.
const char* sideOf(const Sim& sim, Entity pawn) {
    const entt::registry& reg = sim.things().registry();
    if (reg.all_of<Visitor>(pawn)) {
        return "visitor";
    }
    if (reg.all_of<Prisoner>(pawn)) {
        return "prisoner";
    }
    if (reg.all_of<Raider>(pawn)) {
        return "raider";
    }
    if (reg.all_of<Animal>(pawn)) {
        return "animal";
    }
    return sim.fighters().factionOf(pawn) == kPlayerFaction ? "colonist" : "other";
}

}  // namespace

SoakWatch::SoakWatch(std::shared_ptr<const DefDatabase> defs, int reloadHours, std::string dumpBase)
    : defs_(std::move(defs)), reloadHours_(reloadHours), dumpBase_(std::move(dumpBase)) {
    // To find a save trouble's first step: no copy before SOAK_COPY_FROM, compared every step (not every minute) from
    // SOAK_FINE_FROM on; both in game seconds.
    if (const char* from = std::getenv("SOAK_COPY_FROM")) {
        copyFrom_ = std::atoll(from);
    }
    if (const char* fine = std::getenv("SOAK_FINE_FROM")) {
        fineFrom_ = std::atoll(fine);
    }
    // SOAK_COPY_HOURS: the copy plays along only this many game hours after each load (the rest of the time runs twice as fast).
    if (const char* hours = std::getenv("SOAK_COPY_HOURS")) {
        copyFor_ = std::atoll(hours) * kSecondsPerHour;
    }
    calm_ = std::getenv("SOAK_CALM") != nullptr;
    // SOAK_KEEP_AT: a game second to write a save at, to play on from by hand.
    if (const char* keep = std::getenv("SOAK_KEEP_AT")) {
        keepAt_ = std::atoll(keep);
    }
}

SoakWatch::~SoakWatch() = default;

void SoakWatch::issue(const Sim& sim, const std::string& kind, const std::string& detail) {
    Issue& it = issues_[kind];
    const int64_t now = sim.time().seconds;
    const std::string text = say("day %lld %02d:%02d ", static_cast<long long>(now / kSecondsPerDay), sim.time().hourOfDay(),
                                 static_cast<int>(now / 60 % 60)) + detail;
    if (it.count == 0) {
        it.firstAt = now;
        it.first = text;
        std::fprintf(stderr, "SOAK %s: %s\n", kind.c_str(), text.c_str());
        if (!dumpBase_.empty()) {
            std::string file = kind;
            for (char& c : file) {
                c = c == ' ' || c == '/' || c == ':' ? '_' : c;
            }
            std::string error;
            writeSaveFile(dumpBase_ + "." + file + ".save", saveSim(sim), error);
            if (!lastSave_.empty()) {
                writeSaveFile(dumpBase_ + "." + file + ".before.save", lastSave_, error);  // up to reloadHours_ earlier: play on from it
            }
        }
    }
    it.last = text;
    ++it.count;
}

void SoakWatch::afterStep(Sim& sim) {
    if (reloadHours_ > 0) {
        runCopy(sim);
    }
    events(sim);
    overlap(sim);
    where(sim);
    const int64_t now = sim.time().seconds;
    if (now == keepAt_ && !dumpBase_.empty()) {
        std::string error;
        writeSaveFile(dumpBase_ + ".kept.save", saveSim(sim), error);
    }
    if (now % 60 == 0) {
        minute(sim);
    }
    if (now % kSecondsPerHour == 0) {
        hour(sim);
    }
    if (now % kSecondsPerDay == 0) {
        daily(sim);
    }
}

// What a loaded game's ground, roofs and buildings are not like in the game it was saved from: such things are not hashed.
void soakCompareMaps(const char* name, const Sim& a, const Sim& b) {
    const Map& m = a.map();
    const Map& n = b.map();
    int told = 0;
    for (int level = 0; level < m.levels(); ++level) {
        for (int i = 0; i < m.width() * m.height(); ++i) {
            const CellPos c = m.cellAt(i, level);
            const auto say3 = [&](const char* what, double x, double y) {
                if (x != y && told < 12) {
                    ++told;
                    std::fprintf(stderr, "MAPDIFF step %lld %s: %s at %d,%d,%d is %g, loaded %g\n", static_cast<long long>(a.time().seconds), name, what, c.x, c.y,
                                 c.level, x, y);
                }
            };
            say3("roof", static_cast<double>(m.roof(c)), static_cast<double>(n.roof(c)));
            say3("terrain", static_cast<double>(m.terrain(c)), static_cast<double>(n.terrain(c)));
            say3("passage", static_cast<double>(m.passage(c)), static_cast<double>(n.passage(c)));
            say3("obstacle", static_cast<double>(m.obstacleDm(c)), static_cast<double>(n.obstacleDm(c)));
            say3("walkable", m.walkable(c) ? 1.0 : 0.0, n.walkable(c) ? 1.0 : 0.0);
            say3("building", static_cast<double>(entt::to_integral(m.buildingAt(c))), static_cast<double>(entt::to_integral(n.buildingAt(c))));
            if (level == 0) {
                say3("height", static_cast<double>(m.groundHeight(c)), static_cast<double>(n.groundHeight(c)));
                say3("trunk", m.hasTrunk(c) ? 1.0 : 0.0, n.hasTrunk(c) ? 1.0 : 0.0);
            }
        }
    }
}

void SoakWatch::runCopy(Sim& sim) {
    const int64_t now = sim.time().seconds;
    if (now < copyFrom_) {
        return;
    }
    if (copy_) {
        copy_->step();
        if (fineFrom_ >= 0 && now >= fineFrom_) {
            // Every step: the first moment two pawns think differently, even when it is gone again by the next step.
            for (const auto [pawn, mood] : sim.things().registry().view<const Mood>().each()) {
                if (!copy_->things().registry().valid(pawn) || sim.mood().target(pawn, now) == copy_->mood().target(pawn, now)) {
                    continue;
                }
                std::fprintf(stderr, "step %lld: mood target of %u: %f, in the copy %f\n", static_cast<long long>(now), idOf(pawn),
                             static_cast<double>(sim.mood().target(pawn, now)), static_cast<double>(copy_->mood().target(pawn, now)));
            }
        }
        if (fineFrom_ >= 0 && now >= fineFrom_) {
            for (const Sim* game : {static_cast<const Sim*>(&sim), static_cast<const Sim*>(copy_.get())}) {
                const PathStats& p = game->pathfinder().stats();
                std::fprintf(stderr, "step %lld: ways asked %llu searched %llu restarts %llu regions %llu cells %llu change %llu fire %llu solids %llu\n",
                             static_cast<long long>(now), static_cast<unsigned long long>(p.requests), static_cast<unsigned long long>(p.searches),
                             static_cast<unsigned long long>(p.restarts), static_cast<unsigned long long>(p.regionsExpanded),
                             static_cast<unsigned long long>(p.cellsExpanded), static_cast<unsigned long long>(const_cast<Map&>(game->map()).regions().changeCount()),
                             static_cast<unsigned long long>(const_cast<Map&>(game->map()).fireChanges()), static_cast<unsigned long long>(const_cast<Map&>(game->map()).solids().changes()));
            }
        }
        if ((now % 60 == 0 || (fineFrom_ >= 0 && now >= fineFrom_)) && copy_->stateHash() != sim.stateHash()) {
            issue(sim, "save copy went its own way", say("(%lld s after loading)", static_cast<long long>(now % (reloadHours_ * kSecondsPerHour))));
            if (!dumpBase_.empty() && saveTroubles_ == 0) {
                std::ofstream(dumpBase_ + ".diverge.a.json") << saveToJson(sim);
                std::ofstream(dumpBase_ + ".diverge.b.json") << saveToJson(*copy_);
            }
            // Moods often show it first: what each game thinks of the first pawn whose mood differs.
            for (const auto [pawn, mood] : sim.things().registry().view<const Mood>().each()) {
                const entt::registry& other = copy_->things().registry();
                if (!other.valid(pawn) || !other.all_of<Mood>(pawn) || other.get<Mood>(pawn).level == mood.level) {
                    continue;
                }
                for (const Sim* game : {static_cast<const Sim*>(&sim), static_cast<const Sim*>(copy_.get())}) {
                    std::string text;
                    for (const ThoughtView& t : game->mood().thoughts(pawn, now)) {
                        text += say(" %s %+.1f", t.def.c_str(), static_cast<double>(t.offset));
                    }
                    std::fprintf(stderr, "  mood of %u, %s: target %f %s\n", idOf(pawn), game == &sim ? "game" : "copy",
                                 static_cast<double>(game->mood().target(pawn, now)), text.c_str());
                }
                break;
            }
            ++saveTroubles_;
            copy_.reset();  // until the next load
        } else if (copyFor_ > 0 && now % (reloadHours_ * kSecondsPerHour) >= copyFor_) {
            copy_.reset();
        }
    }
    if (now % (reloadHours_ * kSecondsPerHour) == 0) {
        lastSave_ = saveSim(sim);
        SaveLoadResult loaded = loadSim(lastSave_, defs_);
        ++loads_;
        copy_.reset();
        if (!loaded.sim) {
            issue(sim, "save refused", loaded.error);
            ++saveTroubles_;
            return;
        }
        soakCompareMaps("here", sim, *loaded.sim);
        for (size_t i = 0; i < sim.otherMaps().size() && i < loaded.sim->otherMaps().size(); ++i) {
            soakCompareMaps("elsewhere", *sim.otherMaps()[i].sim, *loaded.sim->otherMaps()[i].sim);
        }
        if (loaded.sim->stateHash() != sim.stateHash()) {
            issue(sim, "save differs right after loading", "state hash");
            soakTraceHash(sim, *loaded.sim);
            if (!dumpBase_.empty()) {
                std::ofstream(dumpBase_ + ".load.a.json") << saveToJson(sim);
                std::ofstream(dumpBase_ + ".load.b.json") << saveToJson(*loaded.sim);
            }
            ++saveTroubles_;
            return;
        }
        if (saveSim(*loaded.sim) != lastSave_) {
            issue(sim, "save of the copy is another file", "");
            ++saveTroubles_;
        }
        copy_ = std::move(loaded.sim);
    }
}

// SOAK_WHERE=1: says at once when a person's middle is in rock without a top to stand on, and where it was the step before.
void SoakWatch::where(const Sim& sim) {
    static const bool on = std::getenv("SOAK_WHERE") != nullptr;
    if (!on) {
        return;
    }
    static std::map<Entity, std::pair<Position, bool>> was;
    const entt::registry& reg = sim.things().registry();
    for (const auto [pawn, person, pos, mover] : reg.view<const Colonist, const Position, const Mover>().each()) {
        (void)person;
        (void)mover;
        const CellPos c = cellOf(pos);
        const bool in = sim.map().inBounds(c) && sim.map().terrain(c) == Terrain::Rock && !reg.any_of<Perch, Traverse, Gliding, Thrown>(pawn);
        const auto it = was.find(pawn);
        if (in && (it == was.end() || !it->second.second)) {
            const Position old = it == was.end() ? Position{} : it->second.first;
            std::fprintf(stderr, "WHERE step %lld: %u in rock at %.2f,%.2f,%d (was %.2f,%.2f,%d) controlled %d\n", static_cast<long long>(sim.time().seconds),
                         idOf(pawn), static_cast<double>(pos.x), static_cast<double>(pos.y), pos.level, static_cast<double>(old.x), static_cast<double>(old.y), old.level,
                         reg.all_of<PlayerControl>(pawn) ? 1 : 0);
            for (const Event& e : sim.events()) {
                if (e.thing == pawn) {
                    std::fprintf(stderr, "    event %d %s\n", static_cast<int>(e.type), e.message.c_str());
                }
            }
        }
        was[pawn] = {pos, in};
    }
}

void SoakWatch::overlap(const Sim& sim) {
    const NarratorState& narrator = sim.narrator().state();
    std::string what;
    if (narrator.incidents > eventsWere_) {
        const IncidentFired* last = nullptr;
        for (const IncidentFired& f : narrator.fired) {
            last = last == nullptr || f.at > last->at ? &f : last;
        }
        what = last != nullptr ? last->incident : "an event";
    }
    eventsWere_ = narrator.incidents;
    for (const Squad& s : sim.raids().state().squads) {
        if (s.id > squadsWere_) {
            squadsWere_ = s.id;
            if (sim.fighters().alliedWithPlayer(s.side)) {
                continue;  // help the colony asked for comes because of the attack
            }
            what += say(" raid %u of %s (%zu)", s.id, s.faction.c_str(), s.members.size());
        }
    }
    if (gAskedEvents != askedWere_) {
        askedWere_ = gAskedEvents;
        askedLeft_ = 3;  // it happens within the next steps
    }
    const bool asked = askedLeft_ > 0;
    askedLeft_ = std::max(0, askedLeft_ - 1);
    if (!what.empty() && !asked) {
        std::fprintf(stderr, "EVENT day %.2f:%s%s%s\n", static_cast<double>(sim.time().seconds) / static_cast<double>(kSecondsPerDay), what.c_str(),
                     busyWas_.empty() ? "" : " ON TOP OF: ", busyWas_.c_str());
        if (!busyWas_.empty()) {
            issue(sim, "event on top of another", what + " while " + busyWas_);
        }
    }
    busyWas_.clear();
    if (std::string why; sim.homeBusy(&why)) {
        busyWas_ = why;
    }
}

void SoakWatch::events(const Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    for (const Event& e : sim.events()) {
        if ((e.type == EventType::PawnInjured || e.type == EventType::PawnPartLost) && reg.valid(e.thing) && reg.all_of<Colonist>(e.thing)) {
            std::vector<std::string>& hurts = pawns_[e.thing].hurts;
            const std::vector<std::string> labels = sim.health().partLabels(reg.get<Thing>(e.thing).def);
            const Worker* worker = reg.try_get<Worker>(e.thing);
            hurts.push_back(say("day %lld %02lld:%02lld %s %.1f %s (%s%s)", static_cast<long long>(sim.time().seconds / kSecondsPerDay), static_cast<long long>(sim.time().seconds % kSecondsPerDay / 3600),
                                static_cast<long long>(sim.time().seconds % 3600 / 60), e.def.valid() ? std::string(defs_->get(e.def).defName()).c_str() : "?",
                                static_cast<double>(e.amount), e.part >= 0 && static_cast<size_t>(e.part) < labels.size() ? labels[static_cast<size_t>(e.part)].c_str() : "?",
                                worker != nullptr ? jobTypeName(worker->job.type) : "-", reg.all_of<Fighter>(e.thing) ? ", fighting" : ""));
            if (hurts.size() > 6) {
                hurts.erase(hurts.begin());
            }
        }
        if (e.type == EventType::JobEnded) {
            pawns_[e.thing].lastEnd = std::string(jobTypeName(e.job)) + ": " + e.message;
        }
        if (e.type == EventType::JobStarted) {
            Pawn& p = pawns_[e.thing];
            ++p.jobsThisHour;
            ++p.jobKinds[static_cast<int>(e.job)];
        } else if (e.type == EventType::JobEnded && e.message.rfind("failed", 0) == 0) {
            const std::string who = reg.valid(e.thing) ? sideOf(sim, e.thing) : "gone";
            // What the job was about, and what a pawn it was about is doing.
            std::string about;
            if (e.target != kNoEntity && reg.valid(e.target)) {
                about = " (" + nameOf(sim, e.target);
                if (const Worker* worker = reg.try_get<Worker>(e.target)) {
                    about += std::string(" on ") + jobTypeName(worker->job.type);
                }
                about += reg.all_of<Fighter>(e.target) ? " fighting)" : ")";
            }
            ++jobFails_[who + " " + jobTypeName(e.job) + ": " + e.message + about];
        } else if (e.type == EventType::PawnDied && reg.valid(e.thing) && std::string(sideOf(sim, e.thing)) == "colonist") {
            issue(sim, "colonist died of " + e.message, say("%u", static_cast<unsigned>(entt::to_integral(e.thing))));
            for (const std::string& hurt : pawns_[e.thing].hurts) {
                std::fprintf(stderr, "    hurt: %s\n", hurt.c_str());
            }
        }
    }
}

void SoakWatch::minute(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    const int64_t now = sim.time().seconds;
    const float sizeM = static_cast<float>(sim.map().width());
    // A person somewhere who is no thing on the map: such a one isn't saved, so a loaded game goes its own way.
    for (const auto [pawn, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        if (!sim.things().spawned(pawn) || !reg.all_of<Thing, Mover>(pawn)) {
            issue(sim, "ghost of a person", say("%u at %f,%f spawned %d thing %d mover %d health %d", idOf(pawn), static_cast<double>(pos.x), static_cast<double>(pos.y),
                                                sim.things().spawned(pawn) ? 1 : 0, reg.all_of<Thing>(pawn) ? 1 : 0, reg.all_of<Mover>(pawn) ? 1 : 0,
                                                reg.all_of<Health>(pawn) ? 1 : 0));
        }
    }
    for (const auto [pawn, pos, mover] : reg.view<const Position, const Mover>().each()) {
        if (const Health* health = reg.try_get<Health>(pawn); reg.any_of<Outing, PlayerControl>(pawn) || (health != nullptr && (health->dead || health->downed))) {
            continue;  // out past the edge, by design
        }
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || pos.x < 0.0f || pos.y < 0.0f || pos.x >= sizeM || pos.y >= sizeM) {
            issue(sim, "pawn off the map", say("%s %u at %f,%f", nameOf(sim, pawn).c_str(), idOf(pawn), static_cast<double>(pos.x), static_cast<double>(pos.y)));
            continue;
        }
        const Health* health = reg.try_get<Health>(pawn);
        if (health == nullptr || health->dead) {
            continue;
        }
        Pawn& p = pawns_[pawn];
        // Inside a wall or rock for an hour.
        if (sim.map().walkable(cellOf(pos))) {
            p.blockedSince = -1;
        } else if (p.blockedSince < 0) {
            p.blockedSince = now;
        } else if (now - p.blockedSince == kSecondsPerHour) {
            const Entity in = sim.map().buildingAt(cellOf(pos));
            const std::string what = in == kNoEntity ? "rock or water" : nameOf(sim, in);
            if (what.rfind("Hive", 0) != 0) {  // a hive grew where it slept: it walks out when it wakes
                issue(sim, std::string(sideOf(sim, pawn)) + " inside something for an hour",
                      say("%s %u at %.1f,%.1f,%d in %s", nameOf(sim, pawn).c_str(), idOf(pawn), static_cast<double>(pos.x), static_cast<double>(pos.y), pos.level,
                          what.c_str()));
            }
        }
        // On a job that needs doing, with nothing changing for two hours.
        const Worker* worker = reg.try_get<Worker>(pawn);
        if (worker == nullptr) {
            continue;
        }
        const Job& job = worker->job;
        const CellPos cell = cellOf(pos);
        uint64_t fp = blend(static_cast<uint64_t>(cell.x) << 20 | static_cast<uint64_t>(cell.y), static_cast<uint64_t>(job.type));
        fp = blend(fp, static_cast<uint64_t>(job.step) << 8 | job.walk);
        fp = blend(fp, static_cast<uint64_t>(job.thing));
        fp = blend(fp, static_cast<uint64_t>(std::isfinite(job.progress) ? static_cast<int64_t>(job.progress * 1000.0f) : -1));
        if (job.type == JobType::BuildFrame && reg.valid(job.thing)) {
            const ConstructionSite* site = reg.try_get<ConstructionSite>(job.thing);
            fp = blend(fp, site != nullptr ? static_cast<uint64_t>(site->workDone * 1000.0f) : 0);
        }
        const bool still = job.type == JobType::None || job.type == JobType::Wait || jobIsLyingDown(job) || job.type == JobType::Recreate || job.type == JobType::Special ||
                           job.type == JobType::BedRest || job.type == JobType::SeekWarmth || health->downed;
        if (still || fp != p.still) {
            p.still = fp;
            p.stillSince = now;
        } else if (now - p.stillSince == 2 * kSecondsPerHour) {
            issue(sim, say("%s stuck on %s", sideOf(sim, pawn), jobTypeName(job.type)),
                  say("%u at %.1f,%.1f step %d walk %d repaths %d target %s cell %d,%d progress %.2f path %zu/%zu", idOf(pawn), static_cast<double>(pos.x),
                      static_cast<double>(pos.y), job.step, job.walk, job.repaths, nameOf(sim, job.thing).c_str(), job.cell.x, job.cell.y,
                      static_cast<double>(job.progress), mover.next, mover.path.size()));
        }
        if (!std::isfinite(health->bloodLoss) || health->bloodLoss < 0.0f || health->bloodLoss > 1.001f || !std::isfinite(health->movingFactor)) {
            issue(sim, "broken health number", say("%u blood loss %f moving %f", idOf(pawn), static_cast<double>(health->bloodLoss), static_cast<double>(health->movingFactor)));
        }
    }
}

void SoakWatch::hour(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    const int64_t now = sim.time().seconds;
    // Food anyone may eat, and whether anyone of the colony is up.
    int food = 0;
    for (const auto [item, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        (void)pos;
        const Def& def = sim.defs().get(thing.def);
        const int limit = static_cast<int>(def.integer("stackLimit", 1));
        // The year script lays out survival meals in stacks of 20.
        if (stack.count <= 0 || (stack.count > limit && def.defName() != "MealSurvivalPack")) {
            issue(sim, "stack of a wrong size", say("%s %u: %d of %d", def.defName().c_str(), idOf(item), stack.count, limit));
        }
        const std::string& name = def.defName();
        if (!reg.all_of<Forbidden>(item) && (name.rfind("Meal", 0) == 0 || name == "RawBerries" || name == "Pemmican" || name == "RawRice")) {
            food += stack.count;
        }
    }
    int up = 0;
    const auto ours = [&](Entity pawn) {
        return reg.all_of<Colonist>(pawn) && !reg.any_of<Visitor, Prisoner, Raider>(pawn) && sim.fighters().factionOf(pawn) == kPlayerFaction;
    };
    for (const auto [pawn, health, pos] : reg.view<const Health, const Position>().each()) {
        (void)pos;
        up += !health.dead && !health.downed && ours(pawn) ? 1 : 0;
    }
    const auto held = [now](bool on, int64_t& since, int64_t hours) {
        if (!on) {
            since = -1;
            return false;
        }
        if (since < 0) {
            since = now;
        }
        return now - since == hours * kSecondsPerHour;
    };
    for (const auto [pawn, health, needs, pos] : reg.view<const Health, const Needs, const Position>().each()) {
        if (health.dead) {
            continue;
        }
        Pawn& p = pawns_[pawn];
        const char* side = sideOf(sim, pawn);
        const Worker* worker = reg.try_get<Worker>(pawn);
        const char* job = worker != nullptr ? jobTypeName(worker->job.type) : "-";
        const std::string what = say("%u at %.0f,%.0f job %s%s%s food %.2f rest %.2f pain %.2f blood %.2f moving %.2f; %d up, food on map %d", idOf(pawn),
                                     static_cast<double>(pos.x), static_cast<double>(pos.y), job, health.downed ? " downed" : "",
                                     sim.mentalBreaks().active(pawn) ? " mental" : "", static_cast<double>(needs.food), static_cast<double>(needs.rest),
                                     static_cast<double>(health.pain), static_cast<double>(health.bloodLoss), static_cast<double>(health.movingFactor), up, food);
        const bool colonyCares = ours(pawn) || reg.all_of<Prisoner>(pawn);
        if (held(health.downed && health.rest == RestKind::Ground && up > 0, p.downSince, 24) && colonyCares) {
            issue(sim, std::string(side) + " left lying for a day", what);
        }
        if (held(needs.food <= 0.0f && food >= 20 && up > 0 && !health.protagonist, p.hungrySince, 12)) {
            issue(sim, std::string(side) + " starving 12 h with food about", what);
        }
        if (held(needs.rest <= 0.0f, p.tiredSince, 24) && !health.downed) {
            issue(sim, std::string(side) + " exhausted for a day", what);
        }
        if (!std::isfinite(needs.food) || !std::isfinite(needs.rest) || needs.food > 1.5f) {
            issue(sim, "broken need", what);
        }
    }
    for (auto it = pawns_.begin(); it != pawns_.end();) {
        Pawn& p = it->second;
        if (!reg.valid(it->first)) {
            it = pawns_.erase(it);
            continue;
        }
        if (p.jobsThisHour > 300) {
            int most = 0;
            int kind = 0;
            for (const auto& [k, n] : p.jobKinds) {
                if (n > most) {
                    most = n;
                    kind = k;
                }
            }
            issue(sim, say("%s keeps restarting %s", sideOf(sim, it->first), jobTypeName(static_cast<JobType>(kind))),
                  say("%u: %d jobs in an hour, %d of them that; the last to end was %s", idOf(it->first), p.jobsThisHour, most, p.lastEnd.c_str()));
        }
        p.jobsThisHour = 0;
        p.jobKinds.clear();
        ++it;
    }
    for (const auto [pawn, carrying] : reg.view<const Carrying>().each()) {
        if (!reg.valid(carrying.thing)) {
            issue(sim, "carrying a thing that is gone", say("%s %u", nameOf(sim, pawn).c_str(), idOf(pawn)));
        } else if (reg.all_of<Position>(carrying.thing) && !reg.all_of<Kidnapped>(carrying.thing) && !reg.all_of<Mover>(carrying.thing)) {
            issue(sim, "carried thing also on the map", say("%s %u carries %s", nameOf(sim, pawn).c_str(), idOf(pawn), nameOf(sim, carrying.thing).c_str()));
        }
    }
    // Building sites nobody finishes.
    for (const auto [site, construction] : reg.view<const ConstructionSite>().each()) {
        (void)construction;
        int64_t& since = sites_.try_emplace(site, now).first->second;
        if (now - since == 5 * kSecondsPerDay && up > 1) {
            const Position* at = reg.try_get<Position>(site);
            issue(sim, "site unbuilt for 5 days", say("%s %u at %.0f,%.0f", nameOf(sim, site).c_str(), idOf(site), at != nullptr ? static_cast<double>(at->x) : 0.0,
                                                    at != nullptr ? static_cast<double>(at->y) : 0.0));
        }
    }
    for (const Visit& v : sim.trade().state().visits) {
        if (v.kind != VisitKind::Settlement && now > v.leaveAt + kSecondsPerDay && !visitSaid_[v.id]) {
            visitSaid_[v.id] = true;
            std::string who;
            for (const Entity m : v.members) {
                if (reg.valid(m) && reg.all_of<Position, Mover, Health>(m)) {
                    const Position& at = reg.get<Position>(m);
                    const Mover& mv = reg.get<Mover>(m);
                    who += say(" %u at %.0f,%.0f%s%s path %zu/%zu", idOf(m), static_cast<double>(at.x), static_cast<double>(at.y), reg.get<Health>(m).downed ? " downed" : "",
                               mv.gaveUp ? " gave up" : "", mv.next, mv.path.size());
                }
            }
            issue(sim, say("visit a day late in leaving (%s)", visitKindName(v.kind)), who);
        }
    }
    for (const Squad& s : sim.raids().state().squads) {
        if (now > s.arrivedAt + 3 * kSecondsPerDay && !squadSaid_[s.id]) {
            squadSaid_[s.id] = true;
            std::string who;
            for (const Entity m : s.members) {
                if (reg.valid(m) && reg.all_of<Position, Mover, Health>(m)) {
                    const Position& at = reg.get<Position>(m);
                    const Mover& mv = reg.get<Mover>(m);
                    who += say(" %s %u at %.0f,%.0f%s%s path %zu/%zu", nameOf(sim, m).c_str(), idOf(m), static_cast<double>(at.x), static_cast<double>(at.y),
                               reg.get<Health>(m).downed ? " downed" : "", mv.gaveUp ? " gave up" : "", mv.next, mv.path.size());
                }
            }
            issue(sim, "raid here for 3 days", say("%s strategy %d state %d target %d,%d:", s.faction.c_str(), static_cast<int>(s.strategy), static_cast<int>(s.state),
                                                  s.target.x, s.target.y) + who);
        }
    }
    if (held(sim.raids().state().alarm, alarmSince_, 24)) {
        std::string who;
        for (const auto [pawn, faction, pos] : reg.view<const Faction, const Position>().each()) {
            const Animal* animal = reg.try_get<Animal>(pawn);
            if (faction.id != kPlayerFaction && !sim.health().incapacitated(pawn) && !reg.any_of<Visitor, Prisoner>(pawn) &&
                (animal == nullptr || animal->temper != AnimalTemper::Calm) && who.size() < 250) {
                who += say(" %s %u at %.0f,%.0f", nameOf(sim, pawn).c_str(), idOf(pawn), static_cast<double>(pos.x), static_cast<double>(pos.y));
            }
        }
        issue(sim, "alarm on for a day", who);
    }
    if (held(sim.fire().count() > 0, fireSince_, 24)) {
        issue(sim, "fire burning for a day", say("%zu fires", static_cast<size_t>(sim.fire().count())));
    }
}

void SoakWatch::daily(const Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    Day day;
    for (const auto [e, thing] : reg.view<const Thing>().each()) {
        ++day.things;
        day.items += thing.category == ThingCategory::Item ? 1 : 0;
        const Health* health = reg.try_get<Health>(e);
        if (health != nullptr && !health->dead) {
            (reg.all_of<Animal>(e) ? day.animals : day.people) += 1;
        }
    }
    day.saveBytes = saveSim(sim).size();
    days_.push_back(day);
}

void SoakWatch::report() const {
    const auto quote = [](const std::string& s) {
        std::string out;
        for (const char c : s) {
            out += c == '"' || c == '\\' ? '\'' : c;
        }
        return out;
    };
    for (const auto& [kind, it] : issues_) {
        std::printf("{\"soak\":{\"kind\":\"%s\",\"count\":%d,\"first\":\"%s\",\"last\":\"%s\"}}\n", quote(kind).c_str(), it.count, quote(it.first).c_str(),
                    quote(it.last).c_str());
    }
    for (const auto& [what, n] : jobFails_) {
        std::printf("{\"jobFail\":{\"what\":\"%s\",\"count\":%d}}\n", quote(what).c_str(), n);
    }
    for (size_t i = 0; i < days_.size(); i += 5) {
        const Day& d = days_[i];
        std::printf("{\"soakDay\":{\"day\":%zu,\"things\":%zu,\"items\":%zu,\"animals\":%zu,\"people\":%zu,\"saveBytes\":%zu}}\n", i + 1, d.things, d.items, d.animals,
                    d.people, d.saveBytes);
    }
    std::printf("{\"soakLoads\":%d,\"saveTroubles\":%d}\n", loads_, saveTroubles_);
}

}  // namespace soakwatch
