// The city one can walk through from district to district (docs/design/city-seams.md), and into (docs/design/city-rooms.md): the
// boulevards between two tiles, the open shops and bars, the pre-made buildings.
#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/CityVenues.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using namespace colony::district;

#define ROOMS_NEED(...)                  \
    {                                    \
        const bool holds = __VA_ARGS__;  \
        CHECK(holds);                    \
        if (!holds) {                    \
            return;                      \
        }                                \
    }

namespace {

std::string roomsText(const std::string& path) {
    std::ifstream file(std::string(COLONY_DATA_DIR) + path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

const colony::DefDatabase& roomsDefs() {
    static const std::unique_ptr<colony::DefDatabase> defs = [] {
        auto d = std::make_unique<colony::DefDatabase>();
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *d, errors);
        return d;
    }();
    return *defs;
}

struct RoomsScene {
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    std::string text;
    bool good = false;
};

RoomsScene roomsRead(const std::string& name) {
    RoomsScene s;
    s.text = roomsText("/city/scenes/" + name + ".json");
    s.good = readScene(s.text, s.in, s.rules, s.seed) && readDistricts(roomsText("/city/districts.json"), s.rules);
    return s;
}

const std::vector<std::string>& roomsDistricts() {
    static const std::vector<std::string> names{"harbourside", "crown_centre", "stacks", "palatine", "highgarden", "furnace", "docks", "drowned_coast", "greenbelt"};
    return names;
}

std::size_t roomsCount(const Output& o) {
    std::size_t n = 0;
    for (const auto& [mesh, list] : o.pieces) {
        n += list.size();
    }
    return n;
}

Vec2 roomsPoint(const Room& r, double x, double y) {
    const double a = r.yaw * 3.14159265358979 / 180.0;
    return {r.x + x * std::cos(a) - y * std::sin(a), r.y + x * std::sin(a) + y * std::cos(a)};
}

// Seen from the room: x along its front, y into it.
Vec2 roomsInside(const Room& r, double x, double y) {
    const double a = r.yaw * 3.14159265358979 / 180.0;
    return {(x - r.x) * std::cos(a) + (y - r.y) * std::sin(a), -(x - r.x) * std::sin(a) + (y - r.y) * std::cos(a)};
}

colony::CellPos roomsCell(const Vec2& p) { return {static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0}; }

}  // namespace

TEST_CASE("the districts of the city know each other, from both sides") {
    const colony::DefDatabase& defs = roomsDefs();
    const colony::World world = colony::World::generate(defs, 42, 0, 0, colony::World::kHomeGenerator);
    const int middle = colony::cityTile(world, defs);
    ROOMS_NEED(middle >= 0)
    const double size = colony::CityRules::read(defs).mapSize;
    std::set<int> known{middle};
    std::vector<int> open{middle};
    while (!open.empty()) {
        const int tile = open.back();
        open.pop_back();
        for (const LinkAsk::Next& n : colony::cityNeighbours(world, defs, tile)) {
            CHECK(colony::cityDistrictAt(world, defs, n.tile).any());
            CHECK((std::fabs(n.y) < 1.0 ? std::fabs(std::fabs(n.x) - size) < 1.0 : std::fabs(std::fabs(n.y) - size) < 1.0));  // tile beside tile, no gap
            const std::vector<LinkAsk::Next> back = colony::cityNeighbours(world, defs, n.tile);
            const auto me = std::find_if(back.begin(), back.end(), [&](const LinkAsk::Next& b) { return b.tile == tile; });
            ROOMS_NEED(me != back.end())
            CHECK(me->x == doctest::Approx(-n.x));
            CHECK(me->y == doctest::Approx(-n.y));
            if (known.insert(n.tile).second) {
                open.push_back(n.tile);
            }
        }
    }
    CHECK(known.size() == 10);  // one walks from any of them to any other
}

TEST_CASE("a boulevard runs along the line between two districts, and nobody builds on it") {
    PieceBook book;
    ROOMS_NEED(readPieceBook(roomsText("/city/district_pieces.json"), book))
    for (const char* const name : {"crown_centre", "stacks"}) {
        CAPTURE(name);
        RoomsScene s = roomsRead(name);
        ROOMS_NEED(s.good)
        LinkAsk ask;
        ask.size = 1000.0;
        ask.next = {{1, 1000.0, 0.0}, {2, 500.0, 1000.0}};
        const Vec2 focus = s.rules.focus;
        const Links links = planLinks(s.in, s.rules, ask, book);
        addLinks(s.in, s.rules, links);
        const Output out = build(s.in, s.rules, s.seed);
        for (const Lot& l : out.lots) {
            const double a = l.yaw * 3.14159265358979 / 180.0;
            for (const Vec2& q : {Vec2{0.0, 0.0}, Vec2{1.0, 0.0}, Vec2{1.0, 1.0}, Vec2{0.0, 1.0}, Vec2{0.5, 0.5}}) {
                const double x = l.x + q.x * l.w * std::cos(a) - q.y * l.d * std::sin(a) - focus.x;
                const double y = l.y + q.x * l.w * std::sin(a) + q.y * l.d * std::cos(a) - focus.y;
                CHECK_FALSE((std::fabs(x - 500.0) < 6.5 && std::fabs(y) < 480.0));
                CHECK_FALSE((std::fabs(y - 500.0) < 6.5 && x > 20.0 && x < 480.0));
            }
        }
        // The road itself is there all along the line, and at least one street of the district comes to it.
        for (double y = -470.0; y <= 470.0; y += 20.0) {
            CAPTURE(y);
            bool road = false;
            for (const Ribbon& r : out.ribbons) {
                for (std::size_t i = 1; i < r.points.size() && !road; ++i) {
                    const Vec2 a = r.points[i - 1];
                    const Vec2 b = r.points[i];
                    road = r.width > 9.0f && std::fabs(a.x - focus.x - 500.0) < 1.0 && std::fabs(b.x - focus.x - 500.0) < 1.0 &&
                           std::min(a.y, b.y) - focus.y <= y + 1.0 && std::max(a.y, b.y) - focus.y >= y - 1.0;
                }
            }
            CHECK(road);
        }
        int comers = 0;
        for (const Ribbon& r : out.ribbons) {
            if (r.points.size() < 2 || r.width < 3.0f) {
                continue;
            }
            for (std::size_t i = 1; i < r.points.size(); ++i) {  // up to the road or over it, not along it
                const double a = r.points[i - 1].x - focus.x - 492.0;
                const double b = r.points[i].x - focus.x - 492.0;
                comers += (a < 0.0) != (b < 0.0) && std::fabs(r.points[i].y - focus.y) < 480.0 && std::fabs(b - a) > 1.0 ? 1 : 0;
            }
        }
        CHECK(comers >= 1);
    }
}

TEST_CASE("what a district shows of its neighbours comes out whole: every piece once, here or there") {
    PieceBook book;
    ROOMS_NEED(readPieceBook(roomsText("/city/district_pieces.json"), book))
    RoomsScene s = roomsRead("palatine");
    ROOMS_NEED(s.good)
    LinkAsk ask;
    ask.size = 1000.0;
    ask.next = {{1, 1000.0, 0.0}, {2, 500.0, 1000.0}};
    const Vec2 focus = s.rules.focus;
    const Links links = planLinks(s.in, s.rules, ask, book);
    addLinks(s.in, s.rules, links);
    Output here = build(s.in, s.rules, s.seed);
    const std::size_t all = roomsCount(here);
    const std::size_t people = here.people.size();
    std::size_t theirs = 0;
    std::size_t away = 0;
    for (const LinkAsk::Next& n : links.next) {
        const Output there = takeBeyond(here, links, n, focus);
        theirs += roomsCount(there);
        away += there.people.size();
        for (const auto& [mesh, list] : there.pieces) {
            for (const Instance& i : list) {
                CHECK(std::fabs(static_cast<double>(i.x) - focus.x - n.x) <= 501.0);
                CHECK(std::fabs(static_cast<double>(i.y) - focus.y - n.y) <= 501.0);
            }
        }
    }
    CHECK(theirs > 100);
    CHECK(theirs + roomsCount(here) == all);
    CHECK(away + here.people.size() <= people);
}

TEST_CASE("shops, bars and surgeries stand open near the middle of the districts, furnished and clear of the house round them") {
    std::map<std::string, int> trades;
    for (const std::string& name : roomsDistricts()) {
        CAPTURE(name);
        const RoomsScene s = roomsRead(name);
        ROOMS_NEED(s.good)
        const Output out = build(s.in, s.rules, s.seed);
        const Output twin = build(s.in, s.rules, s.seed);
        CHECK(out.rooms.size() == twin.rooms.size());
        CHECK(out.rooms.size() >= 12);  // the quiet ones too: huts and barns
        for (const Room& r : out.rooms) {
            CAPTURE(r.trade);
            CAPTURE(r.house);
            ++trades[r.trade];
            CHECK(std::fabs(r.doorX) + r.halfDoor < r.w * 0.5 + 0.3);
            int keepers = 0;
            for (const Person& p : out.people) {
                const Vec2 q = roomsInside(r, p.x, p.y);
                if (std::fabs(q.x) < r.w * 0.5 && q.y > 0.0 && q.y < r.d && p.z < 1.0f) {
                    keepers += p.action == "keeper" || p.action == "work" || p.action == "home" || p.action.rfind("cast:", 0) == 0 ? 1 : 0;
                }
            }
            CHECK(keepers >= 1);
            int things = 0;
            for (const auto& [mesh, list] : out.pieces) {
                // VN_GB_: a government office's own things, set by hand (`place`).
                const bool own = mesh.rfind("RM_", 0) == 0 || mesh.rfind("VN_GB_", 0) == 0 || mesh.find("Open") != std::string::npos;  // a whole house is its own room
                const bool core = mesh.rfind("DX_Shell", 0) == 0;
                for (const Instance& i : list) {
                    const Vec2 q = roomsInside(r, i.x, i.y);
                    if (static_cast<double>(i.z) > r.h - 0.3) {
                        continue;
                    }
                    if (std::fabs(q.x) < r.w * 0.5 - 0.3 && q.y > 0.3 && q.y < r.d - 0.3) {
                        INFO(mesh);
                        CHECK(own);  // nothing of the house or the street sticks up in there
                    }
                    things += mesh.rfind("RM_", 0) == 0 && std::fabs(q.x) < r.w * 0.5 + 0.1 && q.y > 0.0 && q.y < r.d + 0.1 ? 1 : 0;
                    if (core) {  // the blank cores were cut open
                        const double a = (static_cast<double>(i.yaw) - r.yaw) * 3.14159265358979 / 180.0;
                        const double c = std::cos(a);
                        const double b = std::sin(a);
                        const double my = q.y - r.d * 0.5;
                        const double hx = 0.5 * (std::fabs(c) * i.sx + std::fabs(b) * i.sy);
                        const double hy = 0.5 * (std::fabs(b) * i.sx + std::fabs(c) * i.sy);
                        const double wide = 0.5 * (std::fabs(c) * r.w + std::fabs(b) * r.d);
                        const double deep = 0.5 * (std::fabs(b) * r.w + std::fabs(c) * r.d);
                        const bool clear = std::fabs(q.x) > hx + r.w * 0.5 - 0.05 || std::fabs(my) > hy + r.d * 0.5 - 0.05 ||
                                           std::fabs(q.x * c + my * b) > i.sx * 0.5 + wide - 0.05 || std::fabs(-q.x * b + my * c) > i.sy * 0.5 + deep - 0.05;
                        CHECK(clear);
                    }
                }
            }
            CHECK(things >= 3);  // the smallest: a shelf, a counter, what lies on the floor
        }
    }
    for (const char* const t : {"bar", "shop", "cookshop", "clinic", "tailor", "home", "villa", "hut", "office", "workshop", "barn"}) {
        INFO(t);
        CHECK(trades[t] >= 3);
    }
    for (const char* const t : {"petition", "audience", "morgue"}) {  // the main quest's seventh chapter plays in these
        INFO(t);
        CHECK(trades[t] == 1);
    }
}

TEST_CASE("the railway climbs from the big station onto its viaduct and leaves the city at one height") {
    PieceBook book;
    ROOMS_NEED(readPieceBook(roomsText("/city/district_pieces.json"), book))
    RoomsScene s = roomsRead("harbourside");
    ROOMS_NEED(s.good)
    LinkAsk ask;
    ask.size = 1000.0;
    ask.lean = true;
    ask.next = {{1, 500.0, 1000.0}, {2, -500.0, 1000.0}};
    const auto station = std::find_if(s.in.venues.begin(), s.in.venues.end(), [](const Venue& v) { return v.type == "Station"; });
    ROOMS_NEED(station != s.in.venues.end())
    for (const auto& [side, cross] : {std::pair{4, 0.35}, std::pair{3, 0.85}}) {
        LinkAsk::Line line;
        line.to = side;
        line.toCross = cross;
        line.station = true;
        line.middle = {station->x, station->y};
        line.yaw = station->yaw;
        ask.rails.push_back(line);
    }
    const Links links = planLinks(s.in, s.rules, ask, book);
    CHECK(links.lines.size() == 2);
    addLinks(s.in, s.rules, links);
    const Output out = build(s.in, s.rules, s.seed);
    for (const Links::Line& l : links.lines) {
        CAPTURE(l.to);
        ROOMS_NEED(l.points.size() > 100 && l.z.size() == l.points.size())
        CHECK(l.z.front() < 0.5);
        CHECK(l.z.back() == doctest::Approx(ask.railHigh).epsilon(0.01));  // where the next district's begins
        CHECK(std::fabs(l.points.back().y - s.rules.focus.y - 500.0) < 0.1);
        for (std::size_t i = 1; i < l.points.size(); ++i) {
            CHECK(std::fabs(l.z[i] - l.z[i - 1]) <= ask.railSlope * 2.1);
        }
        for (const Lot& lot : out.lots) {  // no house stands in its way
            const double a = lot.yaw * 3.14159265358979 / 180.0;
            for (std::size_t i = 0; i < l.points.size(); i += 2) {
                const double dx = l.points[i].x - lot.x;
                const double dy = l.points[i].y - lot.y;
                const double x = dx * std::cos(a) + dy * std::sin(a);
                const double y = -dx * std::sin(a) + dy * std::cos(a);
                CHECK_FALSE((x > 0.0 && x < lot.w && y > 0.0 && y < lot.d));
            }
        }
    }
}

TEST_CASE("one can walk from the square into every open room of the city, and somebody works or lives in each") {
    const colony::DefDatabase& defs = roomsDefs();
    const int size = colony::CityRules::read(defs).mapSize;
    for (const char* const name : {"", "crown_centre", "palatine", "docks", "drowned_coast"}) {
        CAPTURE(name);
        colony::MapSettings settings;
        settings.width = size;
        settings.height = size;
        settings.flat = true;
        colony::Map map(settings);
        colony::CityGround city;
        std::string error;
        const auto start = std::chrono::steady_clock::now();
        const bool stamped = colony::stampCity(defs, map, city, error, name);
        INFO(error);
        ROOMS_NEED(stamped)
        MESSAGE(name << ": " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, " << city.rooms.size() << " rooms, "
                     << city.posts.size() << " posts");
        CHECK(city.rooms.size() >= 4);
        for (const Room& r : city.rooms) {
            CAPTURE(r.trade);
            CAPTURE(r.house);
            const colony::CellPos in = roomsCell(roomsPoint(r, r.doorX, 1.5));
            CHECK(map.walkable(in));
            CHECK(map.regions().canReach(city.arrival, in));
            CHECK(map.covered(in));
            CHECK((map.roof(in) != colony::Roof::None));
            CHECK_FALSE(map.covered(roomsCell(roomsPoint(r, r.doorX, -r.front - 3.0))));
            int posts = 0;
            std::vector<colony::CrowdPlace> places = city.posts;
            places.insert(places.end(), city.homes.begin(), city.homes.end());
            places.insert(places.end(), city.cast.begin(), city.cast.end());  // the story's own people
            for (const colony::CrowdPlace& p : places) {
                const Vec2 q = roomsInside(r, p.x, p.y);
                if (std::fabs(q.x) < r.w * 0.5 && q.y > 0.0 && q.y < r.d) {
                    ++posts;
                    CHECK(map.walkable(p.cell));
                    CHECK(map.regions().canReach(city.arrival, p.cell));  // round the end of the counter
                }
            }
            CHECK(posts >= 1);
        }
    }
}

TEST_CASE("a pre-made building keeps its ground free, and without its blueprint the city builds as if it had never been named") {
    RoomsScene s = roomsRead("crown_centre");
    ROOMS_NEED(s.good && !s.in.venues.empty())
    const Venue hospital = s.in.venues.front();
    CHECK(hospital.type == "Preset");
    VenueInfo info;
    ROOMS_NEED(venueGround(hospital, info))
    CHECK(info.halfWidth > hospital.wide * 0.5);
    CHECK(info.halfDepth > (hospital.deep + hospital.street) * 0.5);
    CHECK(std::fabs(hospital.yaw / 90.0 - std::round(hospital.yaw / 90.0)) < 1.0e-9);  // its walls stand on the map's cells
    Input kept = s.in;
    keepPresets(kept, {hospital.preset});
    CHECK(kept.venues.size() == s.in.venues.size());
    const Output with = build(kept, s.rules, s.seed);
    for (const Lot& l : with.lots) {
        CHECK_FALSE(onVenue(hospital, l.x, l.y));
    }
    for (const auto& [mesh, list] : with.pieces) {
        if (mesh.rfind("CC_", 0) == 0 || mesh.rfind("DX_Shell", 0) == 0) {
            for (const Instance& i : list) {
                INFO(mesh);
                CHECK_FALSE(onVenue(hospital, i.x, i.y, -1.0));
            }
        }
    }
    Input gone = s.in;
    keepPresets(gone, {});
    CHECK(gone.venues.empty());
}

TEST_CASE("whoever is steered over the line between two districts comes out on the same boulevard in the next one") {
    auto shared = std::make_shared<colony::DefDatabase>();
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *shared, errors);
    const std::shared_ptr<const colony::DefDatabase> defs = shared;
    colony::SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    settings.world.generator = colony::World::kHomeGenerator;
    colony::Sim sim(settings, defs);
    ROOMS_NEED(sim.world() != nullptr)
    const int tile = colony::cityTile(*sim.world(), *defs);
    ROOMS_NEED(tile >= 0)
    for (const auto& [action, text] : std::vector<std::pair<colony::GodModeAction, std::string>>{
             {colony::GodModeAction::SafeOn, ""}, {colony::GodModeAction::PeaceOn, ""}, {colony::GodModeAction::Travel, std::to_string(tile)}}) {
        colony::GodModeCommand c;
        c.action = action;
        c.recipe = text;
        sim.submit(c);
        sim.step();
    }
    colony::Sim* map = sim.otherMap(tile);
    ROOMS_NEED(map != nullptr && map->city() != nullptr && !map->city()->links.next.empty())
    const auto heroOf = [](const colony::Sim& at) {
        for (const auto [e, colonist, pos] : at.things().registry().view<const colony::Colonist, const colony::Position>().each()) {
            (void)pos;
            if (colonist.protagonist) {
                return e;
            }
        }
        return colony::kNoEntity;
    };
    const colony::Entity hero = heroOf(*map);
    ROOMS_NEED(hero != colony::kNoEntity)
    const LinkAsk::Next next = map->city()->links.next.front();
    const float size = static_cast<float>(map->map().width());
    // A place on the boulevard, half a step before the line.
    const bool upright = std::fabs(next.y) < 1.0;
    const float side = (upright ? next.x : next.y) > 0.0 ? size - 0.7f : 0.7f;
    float along = -1.0f;
    for (float a = 60.0f; a < size - 60.0f && along < 0.0f; a += 1.0f) {
        const colony::CellPos c{static_cast<int>(upright ? side : a), static_cast<int>(upright ? a : side), 0};
        const bool facing = upright || std::fabs(a - size * 0.5f - static_cast<float>(next.x)) < size * 0.5f - 60.0f;
        along = facing && map->map().walkable(c) && map->regions().canReach(map->city()->arrival, c) ? a + 0.5f : along;
    }
    ROOMS_NEED(along > 0.0f)
    sim.submit(colony::MapCommand{tile, colony::commandToText(colony::ControlPawnCommand{hero})});
    sim.step();
    colony::Position& at = map->things().registry().get<colony::Position>(hero);
    at.x = upright ? side : along;
    at.y = upright ? along : side;
    for (int i = 0; i < 12 && sim.otherMap(next.tile) == nullptr; ++i) {
        sim.step();
    }
    const colony::Sim* there = sim.otherMap(next.tile);
    ROOMS_NEED(there != nullptr)
    const colony::Entity arrived = heroOf(*there);
    ROOMS_NEED(arrived != colony::kNoEntity)
    const colony::Position now = there->things().registry().get<colony::Position>(arrived);
    const float half = size * 0.5f;
    const float wantX = (upright ? side : along) - half - static_cast<float>(next.x) + half;
    const float wantY = (upright ? along : side) - half - static_cast<float>(next.y) + half;
    CHECK(std::hypot(now.x - wantX, now.y - wantY) < 9.0f);
    CHECK(there->things().registry().all_of<colony::PlayerControl>(arrived));  // the player walks on
    CHECK(there->map().walkable(colony::cellOf(now)));
    // And it doesn't fall straight back over the line.
    for (int i = 0; i < 30; ++i) {
        sim.step();
    }
    CHECK(sim.otherMap(next.tile) != nullptr);
    CHECK(heroOf(*sim.otherMap(next.tile)) == arrived);
}

TEST_CASE("people live in every district of the city, the quiet ones too") {
    auto defs = std::make_shared<colony::DefDatabase>();
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors);
    colony::SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    settings.world.generator = colony::World::kHomeGenerator;
    const colony::World world = colony::World::generate(*defs, settings.seed, 0, 0, colony::World::kHomeGenerator);
    int districts = 0;
    for (int tile = 0; tile < world.tileCount(); ++tile) {
        if (!colony::cityDistrictAt(world, *defs, tile).any()) {
            continue;
        }
        ++districts;
        colony::Sim sim(settings, defs);
        for (const auto& [action, text] : std::vector<std::pair<colony::GodModeAction, std::string>>{
                 {colony::GodModeAction::SafeOn, ""}, {colony::GodModeAction::PeaceOn, ""}, {colony::GodModeAction::Travel, std::to_string(tile)}}) {
            colony::GodModeCommand c;
            c.action = action;
            c.recipe = text;
            sim.submit(c);
            sim.step();
        }
        const colony::Sim* map = sim.otherMap(tile);
        ROOMS_NEED(map != nullptr)
        int people = 0;
        for (const auto [e, v] : map->things().registry().view<const colony::Visitor>().each()) {
            (void)e;
            (void)v;
            ++people;
        }
        INFO(colony::cityDistrictAt(world, *defs, tile).scene);
        CHECK(people >= colony::CityRules::read(*defs).people / 2);
    }
    CHECK(districts == 10);
}

TEST_CASE("the city's pre-made building stands there as a real one, its shops have their keepers, and both are there after a save") {
    // The hospital's own blueprint comes with its models; any other that fits its ground does for the rule.
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "rim3d_city_presets";
    std::error_code trouble;
    fs::remove_all(root, trouble);
    fs::copy(fs::path(COLONY_DATA_DIR), root, fs::copy_options::recursive, trouble);
    ROOMS_NEED(!trouble)
    fs::copy_file(root / "blueprints" / "VehicleWorkshop.json", root / "blueprints" / "FT_Hospital.json", fs::copy_options::skip_existing, trouble);
    ROOMS_NEED(!trouble)
    std::shared_ptr<const colony::DefDatabase> defs;
    {
        auto d = std::make_shared<colony::DefDatabase>();
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(root.string(), *d, errors);
        defs = d;
    }
    {  // whoever works in such a building stands at the desk and looks at it, whichever way the building is turned
        std::ofstream(root / "blueprints" / "PostTry.json") << R"({"format": "rim3d-blueprint", "version": 2, "name": "Post", "sizeX": 9, "sizeY": 7,
            "research": "", "style": "", "plinth": [], "zones": [],
            "parts": [{"def": "DeskComputer", "x": 3, "y": 2, "rot": "N", "sizeX": 2, "sizeY": 1}, {"def": "FT_H_NurseDesk", "x": 1, "y": 5, "rot": "N", "sizeX": 3, "sizeY": 1}]})";
        colony::MapSettings flat;
        flat.width = flat.height = 64;
        flat.flat = true;
        const colony::Map ground(flat);
        for (int turns = 0; turns < 4; ++turns) {
            colony::CityGround city;
            city.presets.push_back({"try", "PostTry", colony::CellPos{20, 20, 0}, turns, turns % 2 == 0 ? 9 : 7, turns % 2 == 0 ? 7 : 9});
            colony::cityPresetPosts(*defs, ground, city);
            CAPTURE(turns);
            ROOMS_NEED(city.posts.size() == 2)
            if (turns == 0) {
                CHECK(city.posts[0].cell == colony::CellPos{24, 23, 0});  // before the screen
                CHECK(city.posts[1].cell == colony::CellPos{22, 24, 0});  // behind the counter
            }
            const float look = (city.posts[1].yaw - 90.0f) / 57.29578f;
            const colony::CellPos seen{static_cast<int>(std::floor(city.posts[1].x + std::cos(look))), static_cast<int>(std::floor(city.posts[1].y + std::sin(look))), 0};
            const int across = turns % 2 == 0 ? seen.y - city.posts[1].cell.y : seen.x - city.posts[1].cell.x;
            CHECK(std::abs(across) == 1);
        }
    }
    colony::SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    settings.world.generator = colony::World::kHomeGenerator;
    colony::Sim sim(settings, defs);
    ROOMS_NEED(sim.world() != nullptr)
    int tile = -1;
    for (const LinkAsk::Next& n : colony::cityNeighbours(*sim.world(), *defs, colony::cityTile(*sim.world(), *defs))) {
        tile = colony::cityDistrictAt(*sim.world(), *defs, n.tile).scene == "crown_centre" ? n.tile : tile;
    }
    ROOMS_NEED(tile >= 0)
    for (const auto& [action, text] : std::vector<std::pair<colony::GodModeAction, std::string>>{
             {colony::GodModeAction::SafeOn, ""}, {colony::GodModeAction::PeaceOn, ""}, {colony::GodModeAction::Travel, std::to_string(tile)}}) {
        colony::GodModeCommand c;
        c.action = action;
        c.recipe = text;
        sim.submit(c);
        sim.step();
    }
    const colony::Sim* map = sim.otherMap(tile);
    ROOMS_NEED(map != nullptr && map->city() != nullptr)
    ROOMS_NEED(map->city()->presets.size() == 1)
    const colony::CityPreset& p = map->city()->presets.front();
    CHECK(p.sizeX == 23);  // turned a quarter: its front looks west
    CHECK(p.sizeY == 32);
    int roofed = 0;
    int blocked = 0;
    for (int y = p.corner.y; y < p.corner.y + p.sizeY; ++y) {
        for (int x = p.corner.x; x < p.corner.x + p.sizeX; ++x) {
            const colony::CellPos c{x, y, 0};
            roofed += map->map().roof(c) != colony::Roof::None ? 1 : 0;
            blocked += map->map().walkable(c) ? 0 : 1;
        }
    }
    MESSAGE("the building: " << blocked << " cells of walls and things, " << roofed << " under a roof");
    CHECK(blocked > 40);

    // Those who work in the open rooms are at their posts, and stay there.
    for (int i = 0; i < 1200; ++i) {
        sim.step();
    }
    map = sim.otherMap(tile);
    ROOMS_NEED(map != nullptr)
    std::size_t now = 0;  // places somebody should be at this hour
    const auto manned = [&now](const colony::Sim& at) {
        now = 0;
        std::size_t n = 0;
        std::vector<colony::CrowdPlace> places = at.city()->posts;  // at work or at home, as the hour says
        places.insert(places.end(), at.city()->homes.begin(), at.city()->homes.end());
        const int hour = at.time().hourOfDay();
        for (const colony::CrowdPlace& post : places) {
            const bool open = post.from == post.to || (post.from < post.to ? hour >= post.from && hour < post.to : hour >= post.from || hour < post.to);
            if (!open) {
                continue;
            }
            ++now;
            bool there = false;
            for (const auto [e, pos] : at.things().registry().view<const colony::Position>().each()) {
                (void)e;
                there = there || (std::hypot(pos.x - post.x, pos.y - post.y) < 1.5f && at.things().registry().all_of<colony::Colonist>(e));
            }
            n += there ? 1 : 0;
        }
        return n;
    };
    const std::size_t who = map->cityLife().state().people.size();
    const std::size_t filled = manned(*map);
    MESSAGE(filled << " of " << now << " places filled, " << who << " people, hour " << map->time().hourOfDay());
    CHECK(who >= 20);
    CHECK(map->city()->posts.size() >= 4);
    CHECK(now >= 4);
    CHECK(filled + 1 >= std::min(now, who));

    const colony::SaveLoadResult loaded = colony::loadSim(colony::saveSim(sim), defs);
    INFO(loaded.error);
    ROOMS_NEED(loaded.sim != nullptr)
    const colony::Sim* again = loaded.sim->otherMap(tile);
    ROOMS_NEED(again != nullptr)
    CHECK(again->stateHash() == map->stateHash());
    sim.step();
    loaded.sim->step();
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    fs::remove_all(root, trouble);
}
