// One pre-made building, built up by the real sim and written out as the game would draw it (docs/design/preset-buildings.md,
// "Look at one as the game draws it"): every thing with its place and yaw, the floors, and the roofs' own triangles.
//
//   built <data dir> <blueprint file name> <out.json> [hours of the day]

#include "ColonySim/Blueprints.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/RoofShell.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

using namespace colony;

int main(int argc, char** argv) {
    if (argc < 4) {
        return 1;
    }
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *db, errors);
    std::ifstream in(std::string(argv[1]) + "/blueprints/" + argv[2]);
    std::stringstream text;
    text << in.rdbuf();
    SavedBlueprint bp;
    std::string error;
    if (!blueprintFromJson(text.str(), bp, error)) {
        std::printf("%s\n", error.c_str());
        return 1;
    }
    Sim sim(SimSettings{11, 64, 0, 0, true}, std::shared_ptr<const DefDatabase>(db));
    const CellPos corner{16, 16, 0};
    sim.submit(GodModeCommand{GodModeAction::On, kNoEntity, kNoEntity, {}});
    sim.step();
    for (const LevelEarthCommand& c : blueprintGroundCommands(sim, bp, corner)) {
        sim.submit(c);
    }
    for (const PlaceBlueprintCommand& c : blueprintCommands(bp, corner)) {
        sim.submit(c);
    }
    for (int i = 0; i < 2500; ++i) {
        sim.step();
    }
    std::ofstream out(argv[3]);
    const Map& map = sim.map();
    const PitchedRoofs& roofs = sim.pitchedRoofs();
    out << "{\"things\": [";
    bool first = true;
    for (const auto [e, thing, foot, pos] : sim.things().registry().view<const Thing, const Footprint, const Position>().each()) {
        const Def& d = db->get(thing.def);
        if (thing.category != ThingCategory::Building || sim.things().registry().all_of<ConstructionSite>(e)) {
            continue;
        }
        const Rot4 r = foot.rotation;
        const bool turn = d.flag("visual.turnEastWest");
        const int yaw = r == Rot4::East ? (turn ? 270 : 90) : r == Rot4::South ? 180 : r == Rot4::West ? (turn ? 90 : 270) : 0;
        const CellRect rect = foot.rect();
        float low = 1.0e9f;
        for (int y = rect.minY; y <= rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x <= rect.minX + rect.sizeX; ++x) {
                low = std::min(low, map.groundHeight(CellPos{x, y, rect.level}));
            }
        }
        float leanX = 0.0f;
        float leanY = 0.0f;
        if (roofs.isRoofFitting(thing.def)) {
            low += roofs.surfaceAt(pos.x, pos.y, rect.level);
            if (!d.flag("visual.roofUpright")) {
                leanX = (roofs.surfaceAt(pos.x + 0.3f, pos.y, rect.level) - roofs.surfaceAt(pos.x - 0.3f, pos.y, rect.level)) / 0.6f;
                leanY = (roofs.surfaceAt(pos.x, pos.y + 0.3f, rect.level) - roofs.surfaceAt(pos.x, pos.y - 0.3f, rect.level)) / 0.6f;
            }
        }
        out << (first ? "" : ",\n") << "{\"def\": \"" << d.defName() << "\", \"at\": [" << pos.x << ", " << pos.y << ", " << low << "], \"yaw\": " << yaw
            << ", \"lean\": [" << leanX << ", " << leanY << "], \"level\": " << rect.level << "}";
        first = false;
    }
    out << "],\n\"floors\": [";
    first = true;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const CellPos c{x, y, 0};
            if (const DefId f = sim.floors().at(c); f.valid()) {
                out << (first ? "" : ",\n") << "{\"def\": \"" << db->get(f).defName() << "\", \"at\": [" << x << ", " << y << ", " << map.groundHeight(c) << "]}";
                first = false;
            }
        }
    }
    out << "],\n\"uppers\": [";
    first = true;
    for (const CellPos& c : map.upperFloorCells()) {
        const DefId style = map.upperFloorStyle(c);
        out << (first ? "" : ",\n") << "{\"def\": \"" << (style.valid() ? db->get(style).defName() : std::string("UpperFloor")) << "\", \"at\": [" << c.x << ", "
            << c.y << ", " << map.groundHeight(c) << "], \"level\": " << c.level << "}";
        first = false;
    }
    out << "],\n\"ground\": [" << map.width() << ", " << map.height();
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            out << ", " << map.groundHeight(CellPos{x, y, 0});
        }
    }
    out << "],\n\"roofs\": [";
    first = true;
    for (const PitchedRoof& roof : roofs.roofs()) {
        RoofMesh mesh;
        const int level = roof.rect.level;
        buildPitchedRoof(roofs.shellOf(roof), [&](float x, float y) { return map.heightAt(x, y, level) + 0.01f; }, mesh);
        for (int part = 0; part < 2; ++part) {
            const auto& set = part == 0 ? mesh.body : mesh.trim;
            for (int slot = 0; slot < kRoofSlots; ++slot) {
                const RoofSurface& s = set[static_cast<size_t>(slot)];
                if (s.indices.empty()) {
                    continue;
                }
                out << (first ? "" : ",\n") << "{\"slot\": " << slot << ", \"level\": " << level << ", \"v\": [";
                for (size_t i = 0; i < s.vertices.size(); ++i) {
                    const RoofVertex& v = s.vertices[i];
                    out << (i ? "," : "") << v.x << "," << v.y << "," << v.z << "," << v.u << "," << v.v;
                }
                out << "], \"i\": [";
                for (size_t i = 0; i < s.indices.size(); ++i) {
                    out << (i ? "," : "") << s.indices[i];
                }
                out << "]}";
                first = false;
            }
        }
    }
    out << "]}\n";
    return 0;
}
