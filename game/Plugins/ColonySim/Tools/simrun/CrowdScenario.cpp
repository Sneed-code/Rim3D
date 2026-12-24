#include "CrowdScenario.h"

#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/ColonyReport.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/JobTitles.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Research.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StockKeeper.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace crowdscenario {

using namespace colony;

namespace {

constexpr int kSearch = 110;  // cells round the landing the settlement may use

// Puts finished buildings, stockpiles and goods on the map, block by block, the nearest free ground first.
class Settlement {
public:
    explicit Settlement(Sim& sim) : sim_(sim), centre_(*sim.stockpileCell()) {
        for (int dy = -kSearch; dy <= kSearch; ++dy) {
            for (int dx = -kSearch; dx <= kSearch; ++dx) {
                spots_.push_back(CellPos{centre_.x + dx, centre_.y + dy, 0});
            }
        }
        std::stable_sort(spots_.begin(), spots_.end(), [&](CellPos a, CellPos b) { return far(a) < far(b); });
    }

    // The corner of a free width by height patch with a path's width round it; false when the ground is full.
    bool site(int width, int height, CellPos& out) {
        for (const CellPos c : spots_) {
            if (free(c, width, height)) {
                out = c;
                taken_.push_back(CellRect{c.x, c.y, width, height, 0});
                for (int y = c.y; y < c.y + height; ++y) {
                    for (int x = c.x; x < c.x + width; ++x) {
                        sim_.plants().remove(CellPos{x, y, 0});
                    }
                }
                return true;
            }
        }
        return false;
    }

    Entity build(const char* def, CellPos cell, Rot4 rot = Rot4::North) {
        const Entity made = sim_.things().spawn(def, cell, 1, rot);
        if (made == kNoEntity) {
            std::fprintf(stderr, "crowd: no room for a %s at %d,%d\n", def, cell.x, cell.y);
        } else {
            sim_.things().registry().emplace_or_replace<BuiltOf>(made, BuiltOf{sim_.defs().idOf("Things", "WoodLog")});
        }
        return made;
    }

    // A walled room with a door in the middle of its south wall.
    bool room(int width, int height, CellPos& inside) {
        CellPos at;
        if (!site(width, height, at)) {
            return false;
        }
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (x == 0 || y == 0 || x == width - 1 || y == height - 1) {
                    build(y == 0 && x == width / 2 ? "Door" : "Wall", CellPos{at.x + x, at.y + y, 0});
                }
            }
        }
        inside = CellPos{at.x + 1, at.y + 1, 0};
        return true;
    }

    void goods(const char* def, int count, const CellRect& area) {
        const int limit = std::max(1, static_cast<int>(sim_.defs().get(sim_.defs().idOf("Things", def)).integer("stackLimit", 75)));
        while (count > 0 && nextGood_ < area.sizeX * area.sizeY) {
            const int put = std::min(count, limit);
            sim_.things().spawn(def, CellPos{area.minX + nextGood_ % area.sizeX, area.minY + nextGood_ / area.sizeX, 0}, put);
            count -= put;
            ++nextGood_;
        }
    }
    void newStore() { nextGood_ = 0; }

private:
    int far(CellPos c) const { return (c.x - centre_.x) * (c.x - centre_.x) + (c.y - centre_.y) * (c.y - centre_.y); }
    bool free(CellPos at, int width, int height) const {
        for (const CellRect& r : taken_) {
            if (at.x < r.minX + r.sizeX + 2 && at.x + width + 2 > r.minX && at.y < r.minY + r.sizeY + 2 && at.y + height + 2 > r.minY) {
                return false;
            }
        }
        for (int y = at.y - 1; y <= at.y + height; ++y) {
            for (int x = at.x - 1; x <= at.x + width; ++x) {
                const CellPos c{x, y, 0};
                if (!sim_.map().inBounds(c) || !sim_.map().groundWalkable(c) || sim_.map().buildingAt(c) != kNoEntity) {
                    return false;
                }
            }
        }
        return true;
    }

    Sim& sim_;
    CellPos centre_;
    std::vector<CellPos> spots_;
    std::vector<CellRect> taken_;
    int nextGood_ = 0;
};

DepartmentCommand order(const char* item, int perTen) {
    DepartmentCommand c;
    c.action = DepartmentAction::OrderAdd;
    c.text = item;
    c.value = perTen;
    c.value2 = 1;
    return c;
}

}  // namespace

int run(uint64_t seed, int mapSize, double days, const Options& options, std::shared_ptr<const DefDatabase> defs) {
    using Clock = std::chrono::steady_clock;
    SimSettings settings{seed, mapSize, 0, 0};
    settings.scenario = "Crashlanded";
    settings.wildAnimals = 30;
    Sim sim(settings, defs);
    if (!sim.setupErrors().empty() || !sim.stockpileCell()) {
        std::fprintf(stderr, "crowd: the colony could not be set up\n");
        return 2;
    }
    Settlement town(sim);
    const int people = options.people;
    const CellPos landing = *sim.stockpileCell();
    std::vector<Entity> stoves;

    // Stores first, in the middle: 144 cells for every 20 people, with some goods to begin with.
    const int stores = std::max(1, (people + 10) / 20);
    for (int i = 0; i < stores; ++i) {
        CellPos at;
        if (!town.site(12, 12, at)) {
            break;
        }
        const CellRect area{at.x, at.y, 12, 12, 0};
        const int each = people / stores + 1;
        town.newStore();
        town.goods("MealSurvivalPack", each * 5, area);
        town.goods("RawRice", each * 40, area);
        town.goods("WoodLog", each * 15, area);
        town.goods("Steel", each * 5, area);
        town.goods("Cloth", each * 10, area);
        town.goods("MedicineHerbal", each * 2, area);
        town.goods("ComponentIndustrial", each, area);
        sim.submit(CreateStockpileCommand{area});
    }
    const auto rooms = [&](int count, int width, int height, auto fill) {
        for (int i = 0; i < count; ++i) {
            CellPos in;
            if (town.room(width, height, in)) {
                fill(in, i);
            }
        }
    };
    rooms((people + 7) / 8, 10, 7, [&](CellPos in, int) {
        for (int bed = 0; bed < 8; ++bed) {
            town.build("Bed", CellPos{in.x + bed, in.y + 3, 0});
        }
        town.build("TorchLamp", CellPos{in.x + 7, in.y, 0});
    });
    rooms((people + 14) / 15, 9, 7, [&](CellPos in, int) {
        stoves.push_back(town.build("FueledStove", CellPos{in.x + 2, in.y + 3, 0}));
        town.build("ButcherTable", CellPos{in.x + 5, in.y + 3, 0});
        for (int chair = 0; chair < 3; ++chair) {
            town.build("DiningChair", CellPos{in.x + chair, in.y, 0});
        }
    });
    rooms((people + 24) / 25, 13, 8, [&](CellPos in, int i) {
        town.build(i % 2 == 0 ? "TailorBenchHand" : "FueledSmithy", CellPos{in.x + 2, in.y + 4, 0});
        town.build("StonecutterTable", CellPos{in.x + 6, in.y + 4, 0});
        town.build("SimpleResearchBench", CellPos{in.x + 8, in.y + 1, 0});
        town.build("HorseshoesPin", CellPos{in.x + 1, in.y + 1, 0});
    });
    for (int i = 0; i < (people + 9) / 10; ++i) {
        CellPos at;
        if (town.site(16, 14, at)) {
            sim.submit(CreateGrowingZoneCommand{CellRect{at.x, at.y, 16, 14, 0}, i % 4 == 3 ? "Plant_Potato" : "Plant_Rice"});
        }
    }

    int here = 0;
    for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
        (void)pawn;
        (void)colonist;
        ++here;
    }
    for (int i = 0; here < people && i < 40 * people; ++i) {
        const CellPos cell{landing.x - 20 + (i * 7) % 41, landing.y - 20 + (i * 3) % 41, 0};
        here += sim.map().walkable(cell) && sim.joinColonist(cell, seed * 1000 + static_cast<uint64_t>(i)) != kNoEntity ? 1 : 0;
    }
    if (options.departments) {
        sim.submit(DepartmentCommand{});  // SetUp
        for (const auto& [item, perTen] : std::vector<std::pair<const char*, int>>{
                 {"MealSimple", 30}, {"WoodLog", 300}, {"Steel", 200}, {"MedicineHerbal", 10}, {"Apparel_Pants", 2}}) {
            sim.submit(order(item, perTen));
        }
    } else {
        for (const Entity stove : stoves) {
            if (stove != kNoEntity) {
                sim.submit(AddBillCommand{stove, "CookMealSimple", BillMode::UntilHave, std::max(10, people * 3)});
            }
        }
        const CellRect marks{landing.x - 60, landing.y - 60, 120, 120, 0};
        sim.submit(DesignateCommand{marks, DesignationKind::CutPlant, true});
    }

    StepProfile profile;
    sim.setProfile(&profile);
    const int64_t steps = static_cast<int64_t>(days * static_cast<double>(kSecondsPerDay));
    std::vector<float> stepMs;
    stepMs.reserve(static_cast<size_t>(steps));
    float slow = 33.0f;  // a step that takes longer than a step is given at normal speed is told about
    int failed = 0;
    int deaths = 0;
    int64_t working = 0;
    int64_t idle = 0;
    int64_t off = 0;
    int64_t unable = 0;
    std::map<Entity, std::pair<std::string, int>> titles;  // each one's job title, and how often it changed
    for (int64_t i = 0; i < steps; ++i) {
        if (i % (kSecondsPerDay / 2) == 600) {
            // Building goes on: a row of wall for every two people, twice a day.
            Settlement* where = &town;
            CellPos at;
            for (int row = 0; row < (people + 1) / 2; ++row) {
                if (where->site(8, 1, at)) {
                    for (int x = 0; x < 8; ++x) {
                        sim.submit(PlaceBlueprintCommand{"Wall", "WoodLog", CellPos{at.x + x, at.y, 0}});
                    }
                }
            }
        }
        if (i % kSecondsPerHour == 0 && sim.research().current().empty()) {
            for (const ResearchProject& project : sim.research().projects()) {
                if (project.benchTier <= 1 && sim.research().available(project)) {
                    sim.submit(SetResearchCommand{project.defName});
                    break;
                }
            }
        }
        const std::vector<double> soFar = profile.ms;
        const auto before = Clock::now();
        sim.step();
        stepMs.push_back(static_cast<float>(std::chrono::duration<double, std::milli>(Clock::now() - before).count()));
        if (options.verbose && i > 0 && stepMs.back() > slow) {
            size_t dearest = 0;
            const auto took = [&](size_t s) { return profile.ms[s] - (s < soFar.size() ? soFar[s] : 0.0); };
            for (size_t s = 0; s < profile.ms.size(); ++s) {
                if (std::string(profile.names[s]) != "total" && took(s) > took(dearest)) {
                    dearest = s;
                }
            }
            std::fprintf(stderr, "step %lld took %.1f ms, %s %.1f\n", static_cast<long long>(i), static_cast<double>(stepMs.back()), profile.names[dearest],
                         took(dearest));
            slow = std::max(slow, stepMs.back() * 0.7f);
        }
        for (const Event& e : sim.events()) {
            if (e.type == EventType::CommandFailed) {
                ++failed;
                std::fprintf(stderr, "step %lld: a command failed: %s\n", static_cast<long long>(i), e.message.c_str());
            }
        }
        if (i % 60 == 0 && i > kSecondsPerHour) {
            for (const Entity pawn : sim.departments().people()) {
                switch (sim.departments().doingNow(pawn)) {
                    case DepartmentSystem::Doing::Working: ++working; break;
                    case DepartmentSystem::Doing::Idle: ++idle; break;
                    case DepartmentSystem::Doing::Off: ++off; break;
                    case DepartmentSystem::Doing::Unable: ++unable; break;
                }
                auto& [title, changes] = titles[pawn];
                const std::string now = sim.jobTitles().titleOf(pawn);
                changes += !title.empty() && now != title ? 1 : 0;
                title = now;
            }
        }
        if (options.verbose && i % (kSecondsPerDay / 4) == 0 && i > 0) {
            const ColonyReport now = colonyReport(sim);
            std::fprintf(stderr, "hour %lld: %d people, %d working, %d idle, food %.1f days\n", static_cast<long long>(i / kSecondsPerHour), now.people,
                         now.working, now.idle, static_cast<double>(now.foodDays));
        }
    }
    sim.setProfile(nullptr);

    double total = 0.0;
    for (const float v : stepMs) {
        total += static_cast<double>(v);
    }
    std::vector<std::pair<double, const char*>> rows;
    for (size_t i = 0; i < profile.names.size(); ++i) {
        if (std::string(profile.names[i]) != "total") {
            rows.emplace_back(profile.ms[i], profile.names[i]);
        }
    }
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < rows.size() && i < 12; ++i) {
        std::fprintf(stderr, "%-14s %9.4f ms\n", rows[i].second, rows[i].first / static_cast<double>(std::max<int64_t>(1, steps)));
    }
    std::vector<float> sorted(stepMs.begin() + (stepMs.empty() ? 0 : 1), stepMs.end());
    std::sort(sorted.begin(), sorted.end());
    const auto percentile = [&](double p) { return sorted.empty() ? 0.0 : static_cast<double>(sorted[static_cast<size_t>(p * static_cast<double>(sorted.size() - 1))]); };

    const auto reportStart = Clock::now();
    const ColonyReport report = colonyReport(sim);
    const double reportMs = std::chrono::duration<double, std::milli>(Clock::now() - reportStart).count();
    int starving = 0;
    for (const auto [pawn, needs, person] : sim.things().registry().view<const Needs, const Colonist>().each()) {
        (void)pawn;
        (void)person;
        starving += needs.malnutrition > 0.0f ? 1 : 0;
    }
    deaths = here - report.people;
    for (size_t i = 0; i < report.departments.size(); ++i) {
        const Department& d = sim.departments().departments()[i];
        const DepartmentReport& r = report.departments[i];
        const Colonist* head = d.head != kNoEntity ? sim.colonistOf(d.head) : nullptr;
        std::fprintf(stderr, "%-10s %3d of %3d people, idle %3d%%, %3d jobs waiting, head %s (level %d, span %d)\n", d.name.c_str(), r.people, r.target,
                     static_cast<int>(r.idleShare * 100.0f + 0.5f), r.waiting, head != nullptr ? head->lastName.c_str() : "none",
                     sim.departments().headLevel(d), r.span);
    }
    std::map<std::string, int> titled;
    int titleChanges = 0;
    int titleMost = 0;
    for (const auto& [pawn, title] : titles) {
        (void)pawn;
        ++titled[title.first.empty() ? "(none)" : title.first];
        titleChanges += title.second;
        titleMost = std::max(titleMost, title.second);
    }
    std::fprintf(stderr, "job titles, changed %d times, at most %d for one person:", titleChanges, titleMost);
    for (const auto& [title, count] : titled) {
        std::fprintf(stderr, " %s %d", title.c_str(), count);
    }
    std::fprintf(stderr, "\n");
    std::fprintf(stderr, "research %s, %.0f points\n", sim.research().current().c_str(), sim.research().progress(sim.research().current()));
    for (const StockOrder& o : sim.stock().orders()) {
        std::fprintf(stderr, "order %-20s %5d of %5d, state %d, %zu benches\n", sim.defs().get(o.item).defName().c_str(), sim.stock().stock(o),
                     sim.stock().wanted(o), static_cast<int>(o.state), o.bills.size());
    }
    for (const ColonyIssue& issue : report.issues) {
        std::fprintf(stderr, "[%d] %s. %s\n", issue.weight, issue.text.c_str(), issue.advice.c_str());
    }
    std::printf("{\"crowd\":{\"seed\":%llu,\"people\":%d,\"departments\":%s,\"days\":%.2f,\"avgStepMs\":%.3f,\"p99StepMs\":%.2f,\"maxStepMs\":%.2f,"
                "\"firstStepMs\":%.1f,\"idleShare\":%.3f,\"unableShare\":%.3f,\"foodDays\":%.1f,\"malnourished\":%d,\"deaths\":%d,\"things\":%zu,"
                "\"reportMs\":%.2f,\"commandsFailed\":%d,\"stateHash\":\"%016llx\"}}\n",
                static_cast<unsigned long long>(seed), here, options.departments ? "true" : "false", days,
                steps > 0 ? total / static_cast<double>(steps) : 0.0, percentile(0.99), percentile(1.0),
                stepMs.empty() ? 0.0 : static_cast<double>(stepMs[0]),
                static_cast<double>(idle) / static_cast<double>(std::max<int64_t>(1, idle + working)),
                static_cast<double>(unable) / static_cast<double>(std::max<int64_t>(1, unable + off + idle + working)), static_cast<double>(report.foodDays),
                starving, deaths, sim.things().count(), reportMs, failed, static_cast<unsigned long long>(sim.stateHash()));
    if (!options.save.empty()) {
        const std::vector<uint8_t> bytes = saveSim(sim);
        std::ofstream file(options.save, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    return failed > 0 ? 1 : 0;
}

}  // namespace crowdscenario
