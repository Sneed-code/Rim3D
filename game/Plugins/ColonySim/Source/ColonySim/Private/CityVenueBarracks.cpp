// The inside of the garrison's barracks and what its people do where (docs/design/garrison.md). Metres of the garrison's own frame.
#include "CityVenueKit.h"

#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony::district {

namespace {

constexpr double kBarracksHigh = 4.24;

struct BarracksRoom {
    double x0, x1, y0, y1;
    int nx, ny;
};

}  // namespace

void dressBarracks(VenueSite& s) {
    Rng rng = s.stream("inside");
    const auto put = [&](const std::string& what, double x, double y, double yaw = 0.0, double wide = 1.0) { s.e.piece(what, x, y, 0.0, rng, yaw, wide).lit = 2.0f; };
    // A wall from a to b along x (facing up or down the y axis) or along y, cut into pieces about four metres wide.
    const auto alongX = [&](double y, double a, double b, bool up, std::vector<std::string> kinds) {
        const double w = (b - a) / static_cast<double>(kinds.size());
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            put("VN_GB_Wall" + kinds[i], a + w * (static_cast<double>(i) + 0.5), y, up ? 180.0 : 0.0, w / 4.0);
        }
    };
    const auto alongY = [&](double x, double a, double b, bool right, std::vector<std::string> kinds) {
        const double w = (b - a) / static_cast<double>(kinds.size());
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            put("VN_GB_Wall" + kinds[i], x, a + w * (static_cast<double>(i) + 0.5), right ? 90.0 : -90.0, w / 4.0);
        }
    };

    // ---- Walls ------------------------------------------------------------------------------------------------------------
    alongX(12.42, -19.88, -16.0, true, {"Window"});  // the mess, in the left wing
    alongX(12.42, -16.0, -12.0, true, {"Door"});
    alongX(12.42, -12.0, -7.12, true, {"Window"});
    alongX(23.6, -19.88, -7.12, false, {"Plain", "Window", "Plain"});
    alongY(-21.55, 14.12, 21.88, true, {"Board", "Window"});
    alongY(-7.12, 12.4, 16.4, false, {"Door"});
    alongY(-7.12, 16.4, 23.6, false, {"Plain", "Plain"});
    alongX(12.42, 7.12, 12.0, true, {"Window"});  // the bunk room, in the right one
    alongX(12.42, 12.0, 16.0, true, {"Door"});
    alongX(12.42, 16.0, 19.88, true, {"Plain"});
    alongX(23.6, 7.12, 19.88, false, {"Window", "Plain", "Window"});
    alongY(21.55, 14.12, 21.88, false, {"Plain", "Window"});
    for (const double k : {-1.0, 1.0}) {  // round the solid towers at the house's corners
        for (const double back : {0.0, 1.0}) {
            put("VN_GB_WallPlain", k * 20.71, back > 0.0 ? 21.88 : 14.12, back > 0.0 ? 0.0 : 180.0, 0.42);
            put("VN_GB_WallPlain", k * 19.88, back > 0.0 ? 22.74 : 13.27, k > 0.0 ? -90.0 : 90.0, 0.43);
        }
    }
    alongY(7.12, 12.4, 16.4, true, {"Door"});
    alongY(7.12, 16.4, 23.6, true, {"Plain", "Plain"});
    alongX(10.92, -5.5, -2.0, true, {"Plain"});  // the guard room under the command block
    alongX(10.92, -2.0, 2.0, true, {"Out"});
    alongX(10.92, 2.0, 5.5, true, {"Plain"});
    put("VN_GB_WallPlain", 6.05, 11.61, -128.5, 0.44);
    put("VN_GB_WallPlain", -6.05, 11.61, 128.5, 0.44);
    alongY(-6.6, 12.4, 16.4, true, {"Door"});
    alongY(6.6, 12.4, 16.4, false, {"Door"});
    alongX(16.65, -6.6, -2.6, false, {"Door"});
    alongX(16.65, -2.6, 1.0, false, {"Plain"});
    alongX(16.95, -6.6, -2.6, true, {"Door"});  // the command room behind it
    alongX(16.95, -2.6, 0.88, true, {"Board"});
    alongY(-6.6, 16.95, 23.6, true, {"Plain", "Plain"});
    alongY(0.88, 16.95, 20.85, false, {"Plain"});
    alongY(0.88, 20.85, 23.6, false, {"Door"});
    alongX(23.6, -6.6, 0.88, false, {"Window", "Window"});
    alongY(1.12, 20.85, 23.6, true, {"Door"});  // the captain's office
    alongX(20.85, 1.12, 6.6, true, {"Plain", "Board"});
    alongX(23.6, 1.12, 6.6, false, {"Window", "Plain"});
    alongY(6.6, 16.95, 23.6, false, {"Plain", "Plain"});
    alongY(1.12, 16.95, 20.6, true, {"Plain"});  // two cells, open to the guard room but for their bars
    alongY(3.68, 16.95, 20.6, false, {"Plain"});
    alongY(3.92, 16.95, 20.6, true, {"Plain"});
    alongX(20.6, 1.12, 6.6, false, {"Plain", "Plain"});

    for (const BarracksRoom& r : {BarracksRoom{-21.55, -7.0, 12.3, 23.6, 4, 3}, {7.0, 21.55, 12.3, 23.6, 4, 3}, {-5.5, 5.5, 10.6, 11.65, 3, 1}, {-6.1, 6.1, 11.65, 12.35, 3, 1},
                                  {-7.0, 7.0, 12.35, 16.8, 3, 1}, {-6.7, 1.0, 16.8, 23.7, 2, 2}, {1.0, 6.7, 16.8, 23.7, 2, 2}}) {
        const double w = (r.x1 - r.x0) / r.nx;
        const double d = (r.y1 - r.y0) / r.ny;
        for (int i = 0; i < r.nx; ++i) {
            for (int j = 0; j < r.ny; ++j) {
                const double x = r.x0 + w * (i + 0.5);
                const double y = r.y0 + d * (j + 0.5);
                s.e.piece("VN_GB_Floor", x, y, 0.0, rng, 0.0, w / 4.0, d / 4.0).lit = 2.0f;
                s.e.piece("VN_GB_Ceiling", x, y, kBarracksHigh, rng, 0.0, w / 4.0, d / 4.0).lit = 2.0f;
                if (d > 2.0) {
                    s.e.light("indoor", x, y, kBarracksHigh - 0.45, 4000.0, 60.0);
                }
            }
        }
    }

    // ---- What stands in them, and who does what there ------------------------------------------------------------------------
    const auto who = [&](const char* action, const char* act, double x, double y, double yaw, float seat = 0.0f) {
        s.e.person(action, x, y, 0.02, yaw, rng);
        s.out.people.back().act = act;
        s.out.people.back().seat = seat;
    };
    for (const double x : {-17.2, -12.4}) {
        put("VN_GB_Mess", x, 18.6);
        for (int i = 0; i < 4; ++i) {
            for (const int k : {-1, 1}) {
                who("mess", "Sup", x - 1.26 + 0.84 * i, 18.6 + 0.72 * k, k > 0 ? 0.0 : 180.0, 0.46f);
            }
        }
    }
    put("VN_GB_Servery", -12.7, 23.6);
    put("RM_GoodsCrates", -9.0, 23.6);
    put("RM_GoodsBench", -7.12, 20.2, -90.0);
    put("RM_HomeSettee", -21.55, 18.4, 90.0);
    who("rest", "Sit", -21.05, 18.1, 90.0, 0.46f);
    put("RM_HomeSettee", -17.9, 23.6);
    who("rest", "Sit", -18.2, 23.1, 0.0, 0.46f);
    for (const Vec2 at : {Vec2{-18.1, 14.5}, Vec2{-19.7, 20.9}}) {  // cards
        put("RM_TableHome", at.x, at.y);
        who("rest", "Sit", at.x - 0.98, at.y, 90.0, 0.46f);
        who("rest", "Sit", at.x + 0.98, at.y, -90.0, 0.46f);
    }
    who("rest", "", 3.6, 8.2, 90.0);  // two who talk on the steps, one at the roster
    who("rest", "", 5.0, 8.2, -90.0);
    who("rest", "Look", -20.6, 16.1, -90.0);

    for (int i = 0; i < 6; ++i) {  // heads to the back wall
        const double x = 8.9 + 2.2 * i;
        put("VN_GB_Bunk", x, 22.46, -90.0);
        who("bunk", "Sleep", x - 0.5, 22.46, 0.0, 0.55f);
    }
    for (int i = 0; i < 3; ++i) {
        const double y = 15.7 + 2.25 * i;
        put("VN_GB_Bunk", 21.5, y, -90.0);
        who("bunk", "Sleep", 21.0, y, 0.0, 0.55f);
    }
    for (const Vec2 at : {Vec2{-14.8, 16.4}, Vec2{-14.8, 20.8}, Vec2{10.4, 18.0}, Vec2{17.9, 18.0}}) {
        put("VN_GB_Column", at.x, at.y);
    }
    put("VN_GB_Banner", -7.2, 18.0, -90.0);
    put("VN_GB_Banner", 7.2, 21.4, 90.0);
    put("VN_GB_Banner", 5.0, 10.99, 180.0, 0.8);
    put("VN_GB_Banner", 2.4, 23.52);
    put("RM_HangArt0", -9.6, 12.5, 180.0);
    put("RM_HangArt4", -21.46, 17.9, 90.0);
    for (const double x : {12.6, 15.7}) {  // back to back in the middle of the bunk room
        put("VN_GB_Lockers", x, 17.98, 0.0);
        put("VN_GB_Lockers", x, 18.02, 180.0);
    }
    put("VN_GB_Lockers", 7.12, 18.4, 90.0);
    put("VN_GB_Lockers", 18.3, 12.42, 180.0);

    // The posts, in the order the slots of a watch fill them (CityLife); whoever is left goes on patrol.
    who("post", "", -3.3, -29.6, 0.0);
    who("post", "", 3.3, -29.6, 0.0);
    put("VN_GB_Desk", 0.0, 14.6);
    who("post", "Type", 0.0, 15.2, 0.0, 0.47f);
    put("VN_GB_Guns", -0.8, 16.65);
    put("VN_GB_Map", -2.9, 20.9);
    who("post", "Look", -2.9, 22.1, 0.0);
    put("VN_GB_Screens", -6.6, 20.9, 90.0);
    who("post", "", -18.3, -6.0, 90.0);  // behind the armoury's counter
    put("RM_OfficeDesk", 3.7, 21.75);
    who("post", "Type", 3.7, 22.57, 0.0, 0.47f);
    put("RM_OfficeFiles", 6.6, 22.22, -90.0, 0.9);
    who("post", "", 2.6, 8.8, 0.0);  // at the door
    for (const double x : {2.36, 5.2}) {
        put("VN_GB_BarsWay", x + 0.04, 16.8);
        put("VN_GB_CellBed", x, 20.6, 0.0, 0.92);
    }
    for (const auto& p : std::vector<Vec2>{{4.0, -14.0}, {12.8, -7.5}, {9.0, 7.6}, {0.0, 9.2}, {-9.0, 7.6}, {-12.8, -1.0}, {-9.0, -17.5}, {0.0, -24.0}, {0.0, -31.0}}) {
        who("patrol", "", p.x, p.y, 0.0);
    }
    // Drill: three at the dummies, five on the ground before their instructor.
    for (int i = 0; i < 3; ++i) {
        who("drill", "Fence", 7.4 + 2.6 * i, 3.4, 180.0);
    }
    for (int i = 0; i < 5; ++i) {
        who("drill", "PushUps", -11.0 + 2.0 * i, i % 2 == 0 ? -7.4 : -5.4, 0.0);
    }
    who("drill", "Speak", -7.0, -11.0, 180.0);

    const auto closed = [&](const char* name, double x, double y, double w, double d) {
        s.out.guarded.push_back({name, 0.0, 0.0, w, d, 0.0});
        // In the scene's frame: a person's place gives the way from the garrison's own.
        s.e.person("post", x, y, 0.0, 0.0, rng);
        const Person p = s.out.people.back();
        s.out.people.pop_back();
        s.out.guarded.back().x = p.x;
        s.out.guarded.back().y = p.y;
        s.out.guarded.back().yaw = p.yaw;
    };
    closed("command room", -2.86, 20.27, 7.4, 6.6);
    closed("captain's office", 3.86, 22.22, 5.4, 2.7);
    closed("cell block", 3.86, 18.8, 5.4, 3.5);
    closed("armoury", -19.1, -6.0, 2.6, 27.0);
}

}  // namespace colony::district
