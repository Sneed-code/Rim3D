// The soak player's third part (SoakSystems.h): what the sky group added. The main character is taken over by hand now and
// then (walks, jumps, glides, shoots, uses talents, travels to other maps and back), oil fields and wires are built, and any
// event of the developer menu may come.
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Health.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Power.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wires.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"
#include "SoakSystems.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

namespace soaksystems {

namespace {

struct SkyMain {
    Sim* map = nullptr;
    int tile = -1;  // -1: home
    Entity pawn = kNoEntity;
};

// The main character, wherever it is.
SkyMain skyMain(Sim& sim) {
    const auto look = [](Sim& map) {
        for (const auto [pawn, person, pos] : map.things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            if (person.protagonist) {
                return pawn;
            }
        }
        return static_cast<Entity>(kNoEntity);
    };
    if (const Entity home = look(sim); home != kNoEntity) {
        return SkyMain{&sim, -1, home};
    }
    for (const OtherMap& other : sim.otherMaps()) {
        if (const Entity there = look(*other.sim); there != kNoEntity) {
            return SkyMain{other.sim.get(), other.tile, there};
        }
    }
    return SkyMain{};
}

}  // namespace

// An oil field with everything on one line of pipes, and poles with wires between them, near the landing.
void SoakSystems::buildSky(Sim& sim) {
    const auto place = [&](const std::string& def, CellPos at) { ask("place " + def, SpawnThingCommand{def, at, 1}); };
    const auto bare = [&](const CellRect& r) {
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, 0};
                if (!sim.map().inBounds(c) || !sim.map().groundWalkable(c) || sim.map().buildingAt(c) != kNoEntity ||
                    std::any_of(taken_.begin(), taken_.end(), [&](const CellRect& t) { return t.contains(c); })) {
                    return false;
                }
            }
        }
        return true;
    };
    std::vector<std::pair<std::string, CellPos>> jacks;
    for (const TarPatch& patch : sim.oil().patches()) {
        const CellRect r{static_cast<int>(patch.x) - 1, static_cast<int>(patch.y) - 3, 3, 7, 0};
        if (jacks.size() < 3 && bare(r) && sim.oil().whyNotBuild(sim.defs().idOf("Things", "PumpJack"), r, Rot4::North).empty()) {
            place("PumpJack", CellPos{r.minX, r.minY, 0});
            taken_.push_back(r);
            jacks.emplace_back("PumpJack", CellPos{r.minX, r.minY, 0});
        }
    }
    ask(jacks.empty() ? "oil: no place for a pump" : "oil: pumps", SetDayLengthCommand{sim.time().dayMinutes});
    // The rest of the works: a line of pipes with the machines standing on it, wherever a strip of 46 x 11 is free.
    const char* works[] = {"CrudeTank", "OilRefinery", "FuelTank", "GasTank", "GasPowerPlant", "FuelTankSmall", "WaterPump", "FuelPump"};
    const CellPos near = jacks.empty() ? landing_ : jacks.front().second;
    bool done = false;
    for (int r = 6; r <= 80 && !done; r += 3) {
        for (int side = 0; side < 8 && !done; ++side) {
            const int dx[] = {1, 1, 0, -1, -1, -1, 0, 1};
            const int dy[] = {0, 1, 1, 1, 0, -1, -1, -1};
            const CellRect strip{near.x + dx[side] * r - 23, near.y + dy[side] * r - 5, 46, 11, 0};
            if (!bare(strip)) {
                continue;
            }
            taken_.push_back(strip);
            done = true;
            for (int x = strip.minX; x < strip.minX + strip.sizeX; ++x) {
                place(x == strip.minX + 20 ? "PipeValve" : "Pipe", CellPos{x, strip.minY + 1, 0});
            }
            int x = strip.minX + 1;
            for (const char* def : works) {
                const Def* d = sim.defs().find("Things", def);
                if (d == nullptr) {
                    continue;
                }
                place(def, CellPos{x, strip.minY + 2, 0});
                const int w = static_cast<int>(d->numberAt("size", 0, 1.0));
                place("PowerConduit", CellPos{x + w, strip.minY + 2, 0});
                place("VanometricPowerCell", CellPos{x + w, strip.minY + 3, 0});
                x += w + 1;
            }
            for (const auto& [def, at] : jacks) {  // pipes from the pumps, along x and then y, where nothing stands
                (void)def;
                int px = at.x + 1;
                int py = at.y - 1;
                for (int guard = 0; guard < 300 && !(px >= strip.minX && px < strip.minX + strip.sizeX && py == strip.minY + 1); ++guard) {
                    const CellPos c{px, py, 0};
                    if (sim.map().inBounds(c) && sim.map().buildingAt(c) == kNoEntity) {
                        place("Pipe", c);
                    }
                    const int goal = strip.minX + 5;
                    if (px != goal) {
                        px += px < goal ? 1 : -1;
                    } else {
                        py += py < strip.minY + 1 ? 1 : -1;
                    }
                }
            }
        }
    }
    for (int i = 0; i < 6; ++i) {
        put(sim, i % 3 == 2 ? "UtilityPole" : "PowerPost", 1, 1);
    }
    for (const char* give : {"Copper", "Copper", "Copper", "Plastic", "CrudeOil", "Glider_Cloth", "Glider_Delta", "Parachute_Round", "Gun_AssaultRifle"}) {
        if (sim.defs().find("Things", give) != nullptr) {
            put(sim, give, 1, 1, give[0] == 'G' || give[1] == 'a' ? 1 : 50);
        }
    }
}

// One of the new orders.
void SoakSystems::meddleSky(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    const auto below = [&](size_t n) { return static_cast<size_t>(rng_.below(static_cast<uint32_t>(std::max<size_t>(n, 1)))); };
    const std::vector<Entity> people = colonists(sim);
    if (people.empty()) {
        return;
    }
    const Entity who = people[below(people.size())];
    const auto near = [&](CellPos c, int reach) {
        const int dx = static_cast<int>(below(static_cast<size_t>(2 * reach + 1))) - reach;
        return CellPos{c.x + dx, c.y + static_cast<int>(below(static_cast<size_t>(2 * reach + 1))) - reach, 0};
    };
    const auto rect = [&](CellPos c, int most) {
        const int w = 1 + static_cast<int>(below(static_cast<size_t>(most)));
        return CellRect{c.x, c.y, w, 1 + static_cast<int>(below(static_cast<size_t>(most))), 0};
    };
    const CellPos at = cellOf(reg.get<Position>(who));
    const SkyMain main = skyMain(sim);
    switch (below(25)) {
        case 0: {
            if (calm_ || rng_.below(3) != 0) {
                break;
            }
            std::vector<DevEventInfo> list = sim.devEventList();
            list.erase(std::remove_if(list.begin(), list.end(), [](const DevEventInfo& e) { return !e.why.empty(); }), list.end());
            if (list.empty()) {
                break;
            }
            const DevEventInfo& e = list[below(list.size())];
            DevEventCommand fire;
            fire.key = e.key;
            fire.points = e.points > 0.0f && rng_.below(2) == 0 ? e.points * (0.5f + rng_.unit()) : 0.0f;
            fire.start = e.canStart && rng_.below(2) == 0;
            if (!e.factions.empty() && rng_.below(2) == 0) {
                fire.wish.faction = e.factions[below(e.factions.size())].faction;
            }
            if (!e.ways.empty() && rng_.below(2) == 0) {
                fire.wish.way = e.ways[below(e.ways.size())].first;
            }
            if (e.edge && rng_.below(2) == 0) {
                fire.wish.edge = static_cast<int>(below(4));
            }
            if (e.spot && rng_.below(2) == 0) {
                fire.wish.hasCell = true;
                fire.wish.cell = near(landing_, 40);
            }
            ask("event " + e.key, std::move(fire));
            break;
        }
        case 1: {
            if (calm_) {
                break;
            }
            DevEventCommand clear;
            clear.action = rng_.below(4) == 0 ? DevEventAction::ClearEnemies : DevEventAction::Clear;
            clear.record = 1 + static_cast<uint32_t>(below(30));
            ask("event clear", std::move(clear));
            break;
        }
        case 2:
        case 3: {
            // A wire between two things that can hold one.
            std::vector<CellPos> ends;
            for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
                const Def& def = sim.defs().get(thing.def);
                const std::string& n = def.defName();
                if (n == "PowerPost" || n == "UtilityPole" || (def.has("power") && n != "PowerConduit")) {
                    ends.push_back(cellOf(pos));
                }
            }
            std::sort(ends.begin(), ends.end(), [](CellPos a, CellPos b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
            if (!sim.wires().all().empty() && rng_.below(4) == 0) {
                const auto& all = sim.wires().all();
                ask("wire down", WireCommand{rng_.below(3) == 0 ? WireAction::Keep : WireAction::Remove, CellPos{}, CellPos{}, all[below(all.size())].id});
                break;
            }
            for (int tries = 0; tries < 30 && ends.size() > 1; ++tries) {
                const CellPos a = ends[below(ends.size())];
                const CellPos b = ends[below(ends.size())];
                const int d = std::abs(a.x - b.x) + std::abs(a.y - b.y);
                if (d > 2 && d < 16) {
                    ask("wire", WireCommand{WireAction::Place, a, b, 0});
                    break;
                }
            }
            break;
        }
        case 4:
        case 5: {
            // A button on the oil works.
            std::vector<Entity> works;
            for (const auto [e, part] : reg.view<const OilPart>().each()) {
                (void)part;
                works.push_back(e);
            }
            std::sort(works.begin(), works.end());
            if (works.empty()) {
                break;
            }
            const Entity on = works[below(works.size())];
            const std::vector<FacilityAction> can = sim.oil().actions(on);
            if (!can.empty()) {
                ask("oil button " + can.front().id, FacilityCommand{on, can[below(can.size())].id, kNoEntity});
            } else if (rng_.below(6) == 0) {
                ask("oil damage", ExplodeCommand{reg.get<Position>(on).x, reg.get<Position>(on).y, 2.0f, 60.0f, "Bomb", 0.2f, std::string()});
            }
            break;
        }
        case 6: ask("reload", ReloadCommand{who}); break;
        case 7: {
            // Any building of the game, built by hand or standing there at once.
            const std::vector<DefId>& ids = sim.defs().idsOfKind("Things");
            for (int tries = 0; tries < 60; ++tries) {
                const Def& def = sim.defs().get(ids[below(ids.size())]);
                if (def.text("category") != "Building" || !def.has("visual")) {
                    continue;
                }
                const CellPos c = near(landing_, 45);
                if (rng_.below(2) == 0) {
                    std::string stuff;
                    if (def.has("stuffCategories")) {
                        stuff = rng_.below(2) == 0 ? "Steel" : "WoodLog";
                    }
                    ask("plan a building", PlaceBlueprintCommand{def.defName(), stuff, c, static_cast<Rot4>(below(4))});
                } else {
                    const int w = static_cast<int>(def.numberAt("size", 0, 1.0));
                    const int h = static_cast<int>(def.numberAt("size", 1, 1.0));
                    if (w <= 8 && h <= 8) {
                        put(sim, def.defName(), w, h);
                    }
                }
                break;
            }
            break;
        }
        case 8: ask("level earth", LevelEarthCommand{rect(near(landing_, 40), 6), static_cast<int>(below(200)) - 100}); break;
        case 9: ask("upper floor", PlaceUpperFloorCommand{CellRect{at.x, at.y, 3, 3, 1}, rng_.below(4) == 0}); break;
        case 10: {
            RoadCommand road;
            const char* kinds[] = {"Track", "Street", "Footpath"};
            road.kind = kinds[below(3)];
            const CellPos a = near(landing_, 40);
            const CellPos b = near(a, 20);
            road.points = {static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x), static_cast<float>(b.y)};
            ask("road", std::move(road));
            break;
        }
        case 11: ask("home area", SetHomeAreaCommand{rect(near(landing_, 40), 12), rng_.below(4) != 0}); break;
        case 12: ask("outing", OutingCommand{who, static_cast<float>(below(static_cast<size_t>(sim.map().width()))), -30.0f + static_cast<float>(below(60))}); break;
        case 13: ask("prioritize", PrioritizeWorkCommand{who, near(at, 15), std::string()}); break;
        case 14: {
            std::vector<Entity> down;
            for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
                (void)pos;
                if (health.downed && !health.dead) {
                    down.push_back(e);
                }
            }
            std::sort(down.begin(), down.end());
            if (!down.empty()) {
                ask("draft order", DraftCommand{who, true});
                ask("draft order", DraftOrderCommand{who, down[below(down.size())], static_cast<DraftOrder>(below(4))});
                standDown_[sim.time().seconds + 900].push_back(who);
            }
            break;
        }
        case 15: ask("weather", SetWeatherCommand{sim.defs().get(sim.defs().idsOfKind("Weathers")[below(sim.defs().idsOfKind("Weathers").size())]).defName(), 1.0f + static_cast<float>(below(6))}); break;
        case 16: ask("skip night", SkipNightCommand{}); break;
        case 17: {
            // Everything that nests here is to be destroyed.
            std::vector<Entity> nests;
            for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
                (void)pos;
                const std::string& n = sim.defs().get(thing.def).defName();
                if (n.rfind("Hive", 0) == 0 || n.find("Nest") != std::string::npos) {
                    nests.push_back(e);
                }
            }
            std::sort(nests.begin(), nests.end());
            if (!nests.empty()) {
                ask("destroy nest", ThingMarkCommand{nests[below(nests.size())], ThingMark::DestroyNest, rng_.below(4) != 0});
            }
            break;
        }
        case 18: {
            // Off to another map, and back later.
            if (main.pawn == kNoEntity || sim.world() == nullptr) {
                break;
            }
            if (main.tile >= 0) {
                ask("back home", TravelToPointCommand{0});
                break;
            }
            const auto& points = sim.fastTravel().points;
            if (!points.empty() && rng_.below(2) == 0) {
                ask("travel to a known place", TravelToPointCommand{points[below(points.size())].id});
            } else if (rng_.below(3) == 0 && !sim.world()->settlements().empty()) {
                const auto& all = sim.world()->settlements();
                GodModeCommand go;
                go.action = GodModeAction::Travel;
                go.recipe = std::to_string(all[below(all.size())].tile);
                ask("dev travel", std::move(go));
            }
            break;
        }
        case 23: {
            // A party goes down into the insect lair, to a chamber at random, and is let go there.
            const InsectLair& lair = sim.map().lair();
            if (lair.rooms().empty() || rng_.below(5) != 0 || std::getenv("SOAK_NOLAIR") != nullptr) {
                break;
            }
            const LairRoom& room = lair.rooms()[below(lair.rooms().size())];
            for (size_t i = 0; i < people.size() && i < 8; ++i) {
                ask("lair party", DraftCommand{people[i], true});
                ask("lair party", MoveOrderCommand{people[i], CellPos{static_cast<int>(room.x), static_cast<int>(room.y), Map::kDeepLevel}});
                standDown_[sim.time().seconds + 2400].push_back(people[i]);
            }
            break;
        }
        case 19:
        case 20:
        case 21:
        case 22:
            // Taken in hand for a while: the next minutes come from drive().
            if (driveUntil_ < sim.time().seconds && main.pawn != kNoEntity) {
                driveUntil_ = sim.time().seconds + 120 + static_cast<int64_t>(below(900));
                hand(sim, main.tile, "take control", ControlPawnCommand{main.pawn});
            }
            break;
        default:
            for (const Quest& quest : sim.quests().state().quests) {
                if (quest.state == QuestState::Active) {
                    ask("start a quest", QuestCommand{"start", quest.id, std::string()});
                    break;
                }
            }
            break;
    }
}

// An order on the map the main character is on.
void SoakSystems::hand(Sim&, int tile, const std::string& what, Command command) {
    if (tile < 0) {
        ask(what, std::move(command));
    } else {
        ask(what + " (away)", MapCommand{tile, commandToText(command)});
    }
}

// Every second the main character is in the player's hands.
void SoakSystems::drive(Sim& sim) {
    const int64_t now = sim.time().seconds;
    if (driveUntil_ < now) {
        return;
    }
    const SkyMain main = skyMain(sim);
    if (main.pawn == kNoEntity) {
        driveUntil_ = -1;
        return;
    }
    if (now == driveUntil_ || main.map->controlledPawn() != main.pawn) {
        if (now == driveUntil_) {
            hand(sim, main.tile, "let go", ControlPawnCommand{kNoEntity});
        }
        return;
    }
    if (now % 20 == 0) {
        const float a = rng_.unit() * 6.2831853f;
        driveX_ = std::cos(a);
        driveY_ = std::sin(a);
        drivePace_ = 0.3f + 2.7f * rng_.unit();
    }
    const Position& pos = main.map->things().registry().get<Position>(main.pawn);
    hand(sim, main.tile, "walk", DirectMoveCommand{main.pawn, pos.x + driveX_ * drivePace_, pos.y + driveY_ * drivePace_});
    if (now % 5 != 0) {
        if (now % 5 == 1) {
            hand(sim, main.tile, "glider open", GliderCommand{GliderAction::Open, main.pawn, 0.0f, 0.0f, 0.0f, {}});
        }
        return;
    }
    const float far = 5.0f + 30.0f * rng_.unit();
    switch (rng_.below(16)) {
        case 0: hand(sim, main.tile, "jump", JumpCommand{main.pawn, rng_.below(2) == 0 ? 0.0f : rng_.unit(), driveX_, driveY_, 3.0f}); break;
        case 1: hand(sim, main.tile, "glider jump", GliderCommand{GliderAction::Jump, main.pawn, driveX_ * 20.0f, driveY_ * 20.0f, rng_.below(4) == 0 ? 5.0f + 40.0f * rng_.unit() : 4.0f, rng_.below(2) == 0 ? "Glider_Cloth" : "Glider_Delta"}); break;
        case 2: hand(sim, main.tile, "glider open", GliderCommand{GliderAction::Open, main.pawn, 0.0f, 0.0f, 0.0f, {}}); break;
        case 3: hand(sim, main.tile, "glider steer", GliderCommand{GliderAction::Steer, main.pawn, driveY_, driveX_, 2.0f * rng_.unit() - 1.0f, {}}); break;
        case 4: hand(sim, main.tile, "glider fold", GliderCommand{GliderAction::Fold, main.pawn, 0.0f, 0.0f, 0.0f, {}}); break;
        case 5: hand(sim, main.tile, "roll", DodgeRollCommand{main.pawn, driveX_, driveY_}); break;
        case 6: hand(sim, main.tile, "slide", SlideCommand{main.pawn}); break;
        case 7: hand(sim, main.tile, "reload", ReloadCommand{main.pawn}); break;
        case 8: hand(sim, main.tile, "stairs", ClimbCommand{main.pawn, driveX_, driveY_}); break;
        case 9: hand(sim, main.tile, "throw", ThrowCommand{main.pawn, std::string(), kNoEntity, pos.x + driveX_ * far, pos.y + driveY_ * far, true}); break;
        case 10: hand(sim, main.tile, "jet jump", JetJumpCommand{main.pawn, pos.x + driveX_ * far, pos.y + driveY_ * far}); break;
        case 11:
        case 12: {
            const std::vector<DefId>& ids = sim.defs().idsOfKind("Talents");
            const std::string talent = sim.defs().get(ids[rng_.below(static_cast<uint32_t>(ids.size()))]).defName();
            hand(sim, main.tile, "talent xp", AddTalentXpCommand{main.pawn, 400});
            hand(sim, main.tile, "talent point", SpendTalentPointCommand{main.pawn, talent});
            hand(sim, main.tile, "talent move", UseTalentMoveCommand{main.pawn, talent});
            break;
        }
        case 13: hand(sim, main.tile, "swing", MeleeCommand{main.pawn, kNoEntity, MeleeMode::Attack, rng_.below(2) == 0}); break;
        case 14: hand(sim, main.tile, "patch", PatchCommand{main.pawn}); break;
        default: hand(sim, main.tile, "gait", SetGaitCommand{main.pawn, static_cast<Gait>(rng_.below(3))}); break;
    }
}

}  // namespace soaksystems
