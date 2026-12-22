// Where the pieces of a district stand in the way: the exporter's measured shapes, turned and moved to each placed piece.
#include <cmath>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "CityDistrictEmit.h"

namespace colony::district {

bool readPieceBook(const std::string& text, PieceBook& book) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("pieces") || !j["pieces"].is_object()) {
        return false;
    }
    for (const auto& [name, row] : j["pieces"].items()) {
        PieceInfo info;
        if (row.contains("box") && row["box"].is_array() && row["box"].size() == 6) {
            for (std::size_t i = 0; i < 6; ++i) {
                info.box[i] = row["box"][i].get<float>();
            }
        }
        info.nanite = row.value("nanite", false);
        if (row.contains("solid")) {
            for (const nlohmann::json& hull : row["solid"]) {
                std::vector<float> xyz;
                for (const nlohmann::json& v : hull) {
                    xyz.push_back(v.get<float>());
                }
                if (xyz.size() >= 12 && xyz.size() % 3 == 0) {
                    info.solids.push_back(std::move(xyz));
                }
            }
        }
        book[name] = std::move(info);
    }
    return !book.empty();
}

std::vector<SolidPlate> placedSolids(const Output& out, const PieceBook& book, Vec2 at, double radius) {
    std::vector<SolidPlate> plates;
    std::vector<float> world;
    for (const auto& [mesh, list] : out.pieces) {
        const auto found = book.find(mesh.substr(0, mesh.find('@')));
        if (found == book.end() || found->second.solids.empty()) {
            continue;
        }
        const PieceInfo& info = found->second;
        const double reach = std::hypot(std::max(-info.box[0], info.box[3]), std::max(-info.box[1], info.box[4]));
        for (const Instance& i : list) {
            const double widest = std::max(std::fabs(i.sx), std::fabs(i.sy));
            if (std::hypot(i.x - at.x, i.y - at.y) > radius + reach * widest) {
                continue;
            }
            const double c = std::cos(i.yaw / kDeg);
            const double s = std::sin(i.yaw / kDeg);
            for (const std::vector<float>& hull : info.solids) {
                world.clear();
                for (std::size_t k = 0; k + 2 < hull.size(); k += 3) {
                    const double x = hull[k] * i.sx;
                    const double y = hull[k + 1] * i.sy;
                    world.push_back(static_cast<float>(i.x + x * c - y * s));
                    world.push_back(static_cast<float>(i.y + x * s + y * c));
                    world.push_back(static_cast<float>(i.z + hull[k + 2] * i.sz));
                }
                SolidPlate plate;
                if (solidPlateFromPoints(world.data(), world.size() / 3, plate) && plate.blocksWalkers()) {
                    plates.push_back(plate);
                }
            }
        }
    }
    return plates;
}

}  // namespace colony::district
