// Recipes 1 and 2. Occupied floors, transfer and bay assembly adapted from UR_0.
#include "CityGen.h"
#include "ColonySim/Random.h"
#include "ColonySim/ShopRow.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace colony::citygen {
namespace {
struct CgVec3 {
    double x_, y_, z_;
};

enum class CgLayer { Site, Floor, Cell, Flight, Dressing, Shell, Roof };

struct CgPiece {
    const char *mesh_;
    const char *part_;
    CgLayer layer_;
    int level_;
    CgVec3 position_;
    int yaw_;
    CgVec3 tint_;
    int hp_, maxHp_, parent_;
    CgVec3 size_;
    int otherSupport_ = -1;
    int thirdSupport_ = -1;
    int fourthSupport_ = -1;
    double fireRate_ = 0;
};

struct CgBuilding {
    std::uint64_t seed_;
    int originX_, width_, depth_, storeys_, setback_;
    double grime_;
    std::vector<CgPiece> pieces_;
};

using CgColour = CgVec3;
struct CgSpec {
    const char *name_;
    CgVec3 size_;
    int hp_;
};
enum class CgKind {
    Lane,
    Patch,
    Access,
    Channel,
    Inlet,
    Kerb,
    Drop,
    Paver,
    Duct,
    Dash,
    Edge,
    Stripe,
    StopBar,
    Bollard,
    Marker,
    Sign,
    Pole,
    Wire,
    CrossWire,
    LampPost,
    Arm,
    Lamp,
    Pit,
    Trunk,
    Palm,
    Counter,
    Tent,
    Fly,
    Lantern,
    Crates,
    Pots,
    Bench,
    Pillar,
    Deck,
    Turn,
    Render,
    Repair,
    Window,
    Pier,
    Curtain,
    Shop,
    Ashlar,
    Partition,
    Entry,
    Roller,
    FireDoor,
    Stair,
    Guard,
    Column,
    Lift,
    Desk,
    Rack,
    Shade,
    Fascia,
    Blade,
    Banner,
    Balcony,
    Rail,
    Laundry,
    AC,
    Pipe,
    Spire,
    Stripped,
    Office,
    Walkup,
    Joint,
    GlassJoint,
    Burnt,
    Melt,
    Ruin,
    Lintel,
    Fin,
    Haunch,
    Knee,
    Spur,
    Belt,
    Crown,
    Tooth,
    Weed,
    Cap,
    Coping,
    Tank,
    Plant,
    Mast,
    Screen,
    Vent,
    Thicket,
};
constexpr CgSpec kCgKit[] = {
    {"UR_Lane", {1, 3.5, .18}, 300},
    {"UR_Patch", {1, 3.5, .18}, 300},
    {"UR_Access", {1, 3.5, .18}, 150},
    {"UR_Channel", {1, .5, .18}, 300},
    {"UR_Inlet", {1, .5, .18}, 150},
    {"UR_Kerb", {1, 1, .33}, 300},
    {"UR_Drop", {1, 1, .33}, 300},
    {"UR_Paver", {1, 1, .2}, 300},
    {"UR_Duct", {1, 1, .2}, 150},
    {"UR_Dash", {2.6, .12, .003}, 60},
    {"UR_Edge", {1, .09, .003}, 60},
    {"UR_Stripe", {3, .48, .003}, 60},
    {"UR_StopBar", {0.32, 3.16, 0.003}, 60},
    {"UR_Bollard", {.32, .32, .94}, 150},
    {"UR_Marker", {.14, .14, 2.65}, 150},
    {"UR_Sign", {.74, .09, .72}, 150},
    {"UR_Pole", {.24, .24, 6.2}, 150},
    {"UR_Wire", {13.76, 0.12, 0.16}, 60},
    {"UR_CrossWire", {0.12, 10.76, 0.22}, 60},
    {"UR_LampPost", {.18, .18, 5.1}, 150},
    {"UR_Arm", {.16, 1.6, .14}, 150},
    {"UR_Lamp", {.38, .56, .16}, 60},
    {"UR_Pit", {1, 1, .12}, 150},
    {"UR_Trunk", {.34, .34, 3.65}, 100},
    {"UR_Palm", {3.2, 1.05, 1.06}, 100},
    {"UR_Counter", {2.8, 1.35, .92}, 100},
    {"UR_Tent", {0.065, 0.065, 1.38}, 150},
    {"UR_Fly", {3, 1.8, .32}, 60},
    {"UR_Lantern", {0.28, 0.28, 0.31}, 60},
    {"UR_Crates", {.66, .54, .81}, 60},
    {"UR_Pots", {.78, .63, .92}, 300},
    {"UR_Bench", {1.8, .65, .88}, 100},
    {"UR_Pillar", {.66, .46, 2.45}, 150},
    {"UR_Deck", {1, 1, .2}, 300},
    {"UR_Turn", {.625, .625, 2.8}, 300},
    {"UR_Render", {1, .25, 2.8}, 240},
    {"UR_Repair", {1, .25, 2.8}, 240},
    {"UR_Window", {1, .25, 2.8}, 240},
    {"UR_Pier", {1, .25, 2.8}, 300},
    {"UR_Curtain", {1, .25, 2.8}, 300},
    {"UR_Shop", {1, .25, 2.8}, 300},
    {"UR_Ashlar", {1, .25, 2.8}, 300},
    {"UR_Partition", {1, .25, 2.8}, 240},
    {"UR_Entry", {1, .25, 2.8}, 160},
    {"UR_Roller", {1, .25, 2.8}, 160},
    {"UR_FireDoor", {1, .25, 2.8}, 160},
    {"UR_Stair", {1, 3, 3}, 300},
    {"UR_Guard", {1, .08, 1.05}, 150},
    {"UR_Column", {.55, .55, 2.8}, 300},
    {"UR_Lift", {1.9, .18, 2.46}, 150},
    {"UR_Desk", {2.6, .82, 1.14}, 100},
    {"UR_Rack", {1.7, .74, 1.85}, 150},
    {"UR_Shade", {3, 1.55, .34}, 60},
    {"UR_Fascia", {3, .12, .46}, 150},
    {"UR_Blade", {.18, 1.14, 1.65}, 150},
    {"UR_Banner", {.82, .16, 2.3}, 60},
    {"UR_Balcony", {3, 1.08, .18}, 300},
    {"UR_Rail", {3, .1, 1.05}, 150},
    {"UR_Laundry", {2.6, .5, 1.54}, 60},
    {"UR_AC", {.85, .46, .62}, 150},
    {"UR_Pipe", {.16, .23, 2.8}, 150},
    {"UR_Spire", {4, 1, 3}, 600},
    {"UR_Stripped", {4, 1, 3}, 600},
    {"UR_Office", {4, 1, 3}, 300},
    {"UR_Walkup", {4, 1, 3}, 600},
    {"UR_Joint", {1, 1, 3}, 600},
    {"UR_GlassJoint", {1, 1, 3}, 300},
    {"UR_Burnt", {4, 1, 3}, 600},
    {"UR_Melt", {4, 1, 3}, 300},
    {"UR_Ruin", {1, 1, 3}, 600},
    {"UR_Lintel", {1.9, .28, .36}, 300},
    {"UR_Fin", {.42, .68, 3}, 300},
    {"UR_Haunch", {.8, 3.6, 3}, 300},
    {"UR_Knee", {.8, 2.3, 3}, 300},
    {"UR_Spur", {.8, 1.25, 3}, 300},
    {"UR_Belt", {4, .48, .36}, 300},
    {"UR_Crown", {4, 1, 1.4}, 300},
    {"UR_Tooth", {1, 1, 3.6}, 300},
    {"UR_Weed", {1.6, .45, 1.55}, 100},
    {"UR_Cap", {1, 1, .2}, 300},
    {"UR_Coping", {1, 1, .88}, 300},
    {"UR_Tank", {2, 2, 2.55}, 150},
    {"UR_Plant", {2.8, 1.6, 1.42}, 150},
    {"UR_Mast", {1.4, 1.4, 7}, 150},
    {"UR_Screen", {4, .42, 2.55}, 150},
    {"UR_Vent", {1.3, 1.3, 1.75}, 150},
    {"UR_Thicket", {2.4, 1.8, 1.6}, 100},
};

using enum CgKind;
constexpr CgColour kCgIvory{.69, .635, .50}, kCgCoal{.054, .065, .069}, kCgSteel{.135, .17, .175},
    kCgGlass{.048, .105, .14}, kCgGold{.78, .395, .075}, kCgCream{.78, .72, .56}, kCgGrey{.34, .325, .28},
    kCgLeaf{.046, .145, .067}, kCgLight{1, .455, .121};
constexpr CgColour kCgPaint[] = {
    {.50, .305, .215}, {.28, .42, .405}, {.51, .465, .36}, {.56, .41, .235}, {.34, .405, .295}};
constexpr CgColour kCgCloth[] = {
    {.55, .086, .039}, {.028, .225, .237}, {.79, .37, .071}, {.55, .23, .14}, {.11, .19, .305}};
CgColour cgFade(CgColour c, int percent) {
    const double f = percent * .01;
    return {c.x_ * f, c.y_ * f, c.z_ * f};
}
int cgRoll(Rng &rng, int n) { return static_cast<int>(rng.below(static_cast<std::uint32_t>(n))); }
const CgSpec &cgSpec(CgKind kind) { return kCgKit[static_cast<unsigned>(kind)]; }

struct CgBuilder {
    CgBuilding &b_;
    int &next_;
    int side_;
    Rng rng_;
    // Local building coordinates are measured from the left front corner.
    int put(CgKind kind, double x, double y, double z, int yaw, CgColour colour, int level = 0,
            CgLayer layer = CgLayer::Dressing, int parent = -1, int other = -1) {
        const CgSpec &spec = cgSpec(kind);
        if (side_ != 0) {
            x = b_.originX_ + (side_ > 0 ? x : b_.width_ - x);
            y = side_ * (10 + b_.setback_ + y);
            if (side_ < 0)
                yaw = (yaw + 180) % 360;
        }
        b_.pieces_.push_back({spec.name_,
                              spec.name_,
                              layer,
                              level,
                              {x, y, z},
                              yaw,
                              colour,
                              spec.hp_,
                              spec.hp_,
                              parent,
                              spec.size_,
                              other});
        return next_++;
    }

    void occupy(int level, bool tower, bool office, bool civic, CgColour paint);
    void stack(bool tower, bool office, CgColour paint, const Json &bands);
};

void CgBuilder::occupy(int level, bool tower, bool office, bool civic, CgColour paint) {
    const int w = b_.width_, d = b_.depth_;
    const double z = 3 * level;
    const bool ground = level == 0;
    const int runs = std::min(b_.storeys_, 4);
    const int prev = level % 2 == 1 ? 2 : 4;
    const int flight = 6 - prev;
    for (int j = 0; j < d; ++j) {
        for (int i = 0; i < w; ++i) {
            if (!ground && (i == prev || i == w - 1 - prev) && j >= d - 6 && j <= d - 4)
                continue;
            put(Deck, i + .5, j + .5, z - .2, 0, kCgGrey, level, CgLayer::Floor);
        }
    }
    for (int side : {0, 1}) {
        if (level + 1 < runs)
            put(Stair, (side == 0 ? flight : w - 1 - flight) + .5, d - 4.5, z, 0, kCgGrey, level,
                CgLayer::Flight);
        if (!ground) {
            const double x = (side == 0 ? prev : w - 1 - prev) + .5;
            for (int j = 0; j < 3; ++j)
                for (int dir : {-1, 1})
                    put(Guard, x + dir * .54, d - 5.5 + j, z, 90, kCgSteel, level);
            put(Guard, x, d - 6.04, z, 0, kCgSteel, level);
        }
    }
    // White shell below the tower, patched masonry elsewhere. Door cells own the whole opening.
    for (int j = 0; j < d; ++j) {
        for (int i = 0; i < w; ++i) {
            const bool front = j == 0, back = j == d - 1, left = i == 0, right = i == w - 1;
            const double x = i + .5, y = j + .5;
            if (!front && !back && !left && !right) {
                const int edge = std::min(i, w - 1 - i);
                if ((edge == 5 || (tower && edge == 11)) && j >= 2 && j <= d - 3) {
                    bool door = j == 4 || j == d - 8 || (tower && j == d / 2);
                    put(door ? FireDoor : Partition, x, y, z, 90, door ? kCgSteel : paint, level,
                        CgLayer::Cell);
                } else if ((tower || w == 18) && i == w / 2 && j % 5 == 2 && j < d - 2)
                    put(Column, x, y, z, 0, kCgGrey, level, CgLayer::Cell);
                continue;
            }
            if ((front || back) && (left || right)) {
                put(Turn, x, y, z, front ? (left ? 0 : 90) : (left ? 270 : 180), paint, level,
                    CgLayer::Cell);
                continue;
            }
            const int yaw = front ? 0 : (back ? 180 : (left ? 270 : 90));
            const int u = front || back ? i : j;
            const int phase = (u - 1) % 4;
            CgKind kind = cgRoll(rng_, 7) == 0 ? Repair : Render;
            CgColour tint = cgFade(paint, 94 + cgRoll(rng_, 7));
            if (phase == 0) {
                kind = civic ? Ashlar : Pier;
                tint = civic ? kCgCream : (tower ? kCgIvory : cgFade(paint, 81));
            } else if (tower || office || phase != 3) {
                kind = tower || office ? Curtain : Window;
                tint = cgFade(kCgGlass, 75 + cgRoll(rng_, 60));
            }
            if (ground && front && phase != 0) {
                bool opening = phase == 2 && (i == 3 || i == w - 3 || (tower && (i == 11 || i == 23)));
                kind = opening ? (office || tower || civic ? Entry : Roller) : Shop;
                tint = kind == Roller ? kCgSteel : cgFade(kCgGlass, 135);
            } else if (ground && back && i == w / 2 - 1) {
                kind = FireDoor;
                tint = kCgSteel;
            }
            if (ground && !civic)
                tint = cgFade(tint, 100 - static_cast<int>(32 * b_.grime_));
            const int wall = put(kind, x, y, z, yaw, tint, level, CgLayer::Cell);
            if (tower && back && i == 13)
                put(Lift, 14, d - .715, z, 0, kCgSteel, level, CgLayer::Dressing, wall);
            if (!front)
                continue;
            if (phase == 0) {
                if (i == 1 || i == w - 5)
                    put(Pipe, x, .26, z, 0, kCgSteel, level, CgLayer::Dressing, wall);
                else if (civic && level == 1)
                    put(Banner, x, .295, z + .22, 0, {.032, .094, .27}, level, CgLayer::Dressing, wall);
                else if ((i + 3) % 8 == 0 && level == 1)
                    put(Blade, x, -.195, z + .56, 0, kCgGold, level, CgLayer::Dressing, wall);
                else if (level > 0 && !office && cgRoll(rng_, 3) != 0)
                    put(AC, x, .145, z + .34, 0, kCgGrey, level, CgLayer::Dressing, wall);
            } else if (phase == 2) {
                if (ground) {
                    auto cloth = kCgCloth[(i / 8 + b_.originX_) % 5];
                    int shade =
                        put(Shade, x, -.4, 2.41, 0, tower ? kCgIvory : cloth, 0, CgLayer::Dressing, wall);
                    put(Lantern, x + 1.15, -.91, 2.10, 0, kCgLight, 0, CgLayer::Dressing, shade);
                } else if (level == 1 && (tower || office || civic)) {
                    put(Fascia, x, .315, z + .06, 0, civic ? kCgGold : kCgSteel, level, CgLayer::Dressing,
                        wall);
                } else if (!office && (!tower || level == 2) && cgRoll(rng_, 5) != 0) {
                    int base = put(Balcony, x, -.165, z, 0, kCgGrey, level, CgLayer::Dressing, wall);
                    put(Rail, x, -.655, z + .18, 0, kCgSteel, level, CgLayer::Dressing, base);
                    if (cgRoll(rng_, 3) != 0)
                        put(Laundry, x, -.22, z + .18, 0, kCgCloth[(i / 4 + level) % 5], level,
                            CgLayer::Dressing, base);
                }
            }
        }
    }
    if (ground || office || tower) {
        put(Desk, 3.25, 3, z, 0, {.31, .17, .088}, level);
        put(Rack, w - 3.3, 3.4, z, 0, kCgSteel, level);
    }
}

void CgBuilder::stack(bool tower, bool office, CgColour paint, const Json &bands) {
    const int w = b_.width_, d = b_.depth_, top = b_.storeys_;
    auto inset = [&bands, top](int level) {
        int rim = 0;
        for (auto &band : bands)
            if (band[0] <= std::min(level, top - 1))
                rim = band[1];
        return rim;
    };
    // Full transfer slab over the playable ring, then only the exposed terraces and final lid.
    for (int l = std::min(top, 4); l <= top; ++l) {
        const int rim = inset(l), old = inset(l - 1);
        const double z = 3 * l;
        const bool end = l == top;
        if (l == 4 || end || old != rim) {
            for (int j = old; j < d - old; ++j) {
                for (int i = old; i < w - old; ++i) {
                    const int edge = std::min({i, j, w - i - 1, d - j - 1});
                    if (l > 4 && !end && (edge >= rim || edge == old))
                        continue;
                    // A bay already closes the outer metre of a shoulder.
                    int cap = put(Cap, i + .5, j + .5, z - (l <= 4 || !end ? .2 : 0), 0,
                                  cgFade(kCgGrey, 60 + cgRoll(rng_, 9)), l, CgLayer::Roof);
                    if (edge == old && (top <= 4))
                        put(Coping, i + .5, j + .5, z + (l <= 4 ? 0 : .2), 0, kCgGrey, l, CgLayer::Roof,
                            cap);
                }
            }
        }
        if (end)
            break;
        const bool summit = l + 1 == top;
        for (int face = 0; face < 4; ++face) {
            const int count = ((face % 2 == 0 ? w : d) - 2 * rim - 2) / 4;
            const int yaw = 90 * face;
            auto mount = [&](CgKind kind, double u, double v, double dz, CgColour tint, CgLayer layer,
                             int parent = -1) {
                const double a = rim + u, b = rim + v;
                const double x = face == 0 ? a : (face == 1 ? w - b : (face == 2 ? w - a : b));
                const double y = face == 0 ? b : (face == 1 ? a : (face == 2 ? d - b : d - a));
                return put(kind, x, y, z + dz, yaw, tint, l, layer, parent);
            };
            int corner =
                mount(office ? GlassJoint : Joint, .5, .5, 0, office ? kCgGlass : paint, CgLayer::Shell);
            b_.pieces_.back().fireRate_ = office ? .4 : (tower ? .2 : .5);
            if (summit)
                mount(tower ? Tooth : Coping, .5, .5, 3.2, paint, CgLayer::Roof, corner);
            for (int n = 0; n < count; ++n) {
                const double u = 3 + 4 * n;
                bool bare = tower && l >= 10 && cgRoll(rng_, 5) < 2;
                CgKind style = tower ? (bare ? Stripped : Spire) : (office ? Office : Walkup);
                auto tint = tower || office ? kCgGlass : cgFade(paint, 75);
                int bay =
                    mount(style, u, .5, 0, cgFade(tint, bare ? 40 : 66 + cgRoll(rng_, 65)), CgLayer::Shell);
                b_.pieces_.back().fireRate_ = office ? .4 : (tower ? .2 : .5);
                if (summit)
                    mount(Crown, u, .5, 3.2, paint, CgLayer::Roof, bay);
                if (tower) {
                    // Paired buttresses change their projection at the shoulder and the split crown.
                    bool heavy = n == 0 || n + 1 == count;
                    CgKind rib = Fin;
                    if (heavy && l >= 6) {
                        if (l == 6 || l == 10 || summit)
                            rib = Haunch;
                        else if (l == 7 || l == 11 || l == top - 2)
                            rib = Knee;
                        else if (l == 8 || l == 12 || l == top - 3)
                            rib = Spur;
                    }
                    for (int sign : {-1, 1}) {
                        CgKind blade = (n == 0 ? sign == -1 : sign == 1) ? rib : Fin;
                        mount(blade, u + 1.39 * sign, -.5 * cgSpec(blade).size_.y_, 0, kCgIvory,
                              CgLayer::Dressing, bay);
                    }
                }
                if (tower && (l % 4 == 1 || summit))
                    mount(Lintel, u, -.14, 2.64, kCgIvory, CgLayer::Dressing, bay);
                if (office) {
                    mount(Fin, u - 1.55, -.34, 0, paint, CgLayer::Dressing, bay);
                    mount(Lintel, u, -.14, 0, kCgSteel, CgLayer::Dressing, bay);
                }
                if (!tower && !office && (l % 5 == 0 || summit))
                    mount(Belt, u, -.24, 2.64, paint, CgLayer::Dressing, bay);
                if (!office && (summit || l == 9 || cgRoll(rng_, 13) == 0)) {
                    auto group = splitMix64(b_.seed_ + static_cast<std::uint64_t>(bay));
                    if (group % 5 != 0) {
                        double drop = .48 + .11 * static_cast<int>(group % 6);
                        mount(Weed, u, -.225, drop, cgFade(kCgLeaf, 69 + static_cast<int>(group % 54)),
                              CgLayer::Dressing, bay);
                    }
                }
            }
        }
    }
    const int r = inset(top - 1);
    double h = 3 * top + (top > 4 ? .2 : 0);
    bool swap = cgRoll(rng_, 2) == 0;
    put(Plant, swap ? w - r - 3 : r + 3, r + 3, h, 0, kCgSteel, top, CgLayer::Roof);
    put(Tank, w - r - 3, d - r - 3, h, 0, kCgCoal, top, CgLayer::Roof);
    put(Vent, r + 3, d - r - 3, h, 0, kCgGrey, top, CgLayer::Roof);
    put(tower ? Thicket : Screen, swap ? r + 4 : w - r - 4, r + 3, h, 0, tower ? kCgLeaf : paint, top,
        CgLayer::Roof);
    if (tower) {
        put(Thicket, w * .5, r + 2.5, h, 0, kCgLeaf, top, CgLayer::Roof);
        put(Thicket, w * .5, d - r - 2.5, h, 0, kCgLeaf, top, CgLayer::Roof);
    }
    if (tower || office)
        put(Mast, w * .5, d * .5, h, 0, kCgSteel, top, CgLayer::Roof);
}

using std::string;
Json cgRecipe(const Json &p) {
    Json list = Json::array();
    int w = p["w"], d = p["d"], f = p["storeys"];
    string t = p["type"];
    auto emit = [&](string mesh, double x, double y, double z, int yaw, int hp, int parent = -1,
                    double fire = 0) {
        list.push_back(Json::array({mesh, x, y, z, yaw, hp, parent, hp, fire}));
    };
    const bool installed = p.value("recipe", 1) >= 2;
    auto seed = p["variant"].get<std::uint64_t>();
    if (!f) {
        if (t == "Park")
            for (int i = 1; i < w - 2; i += 6) {
                emit("UR_Trunk", i, 3, 0, 0, 100);
                emit("UR_Palm", i, 3, 3.65, 0, 100, static_cast<int>(list.size()) - 1);
            }
        return list;
    }
    if (t == "Shack" || t == "Stilt" || t == "Wharf") {
        for (int i = 1; i < w; i += 4)
            for (int j = 1; j < d; j += 4)
                emit("TC_Pile", i, j, -4, 0, 100);
        for (int i = 2; i < w; i += 4)
            for (int j = 1; j < d; j += 2)
                emit("TC_Plank", i, j, -.25, 0, 100);
        for (int i = 2; i <= w - 8; i += 9) {
            for (int j = 0; j < 3; j++) {
                if (j != 1)
                    emit("TC_Tin", i + 2 * j, 4, 0, 0, 150);
                emit("TC_Tin", i + 2 * j, 10, 0, 180, 150);
                emit("TC_Tin", i - 1, 5 + 2 * j, 0, 270, 150);
                emit("TC_Tin", i + 5, 5 + 2 * j, 0, 90, 150);
            }
            emit("TC_Roof", i + 2, 7, 3, 0, 150);
        }
        return list;
    }
    if (t == "Sunhouse") {
        for (int i = 0; i < 6; i++) {
            double x = w * .5 + (i % 3 - 1) * 80, y = d * .5 + (i / 3 - .5) * 80;
            for (int a = 0; a < 360; a += 30) {
                emit("TC_Skirt", x, y, 0, a, 600);
                emit("TC_Reactor", x, y, 18, a, 600);
            }
            emit("TC_Stack", x + 33, y + 29, 0, 0, 600);
        }
        return list;
    }
    if (t == "ShopRow" || t == "NightMarket") {
        int rows = t == "NightMarket" ? 2 : 1, length = rows == 1 ? w : d;
        int n = (length + 15) / 16;
        for (int side = 0; side < rows; side++)
            for (int i = 0; i < n; i++) {
                int start = i * length / n;
                auto b = shoprow::generate(
                    {(i + 1) * length / n - start, std::min(d, 14), std::min(4, f), i == 0, i + 1 == n},
                    splitMix64(seed + side * n + i));
                std::vector<int> map;
                for (auto &m : b.pieces) {
                    // The two counter runs own the verge, including all storage.
                    const bool vendorStrip =
                        installed && rows == 2 && m.y < 0 &&
                        (m.part == shoprow::Part::Scooter || m.part == shoprow::Part::Crates ||
                         m.part == shoprow::Part::Bollard || m.part == shoprow::Part::GasCage ||
                         m.part == shoprow::Part::PotGroup);
                    if (vendorStrip || m.part == shoprow::Part::Bin || m.part == shoprow::Part::BagPile) {
                        map.push_back(-1);
                        continue;
                    }
                    map.push_back(static_cast<int>(list.size()));
                    double x = start + m.x, y = m.y;
                    int yaw = static_cast<int>(m.face) % 4 * 90;
                    if (rows == 2) {
                        y = side ? d - x : x;
                        // At yaw +90, depth extends west. Only the legacy
                        // reflected bank sends positive depth to the east.
                        x = (static_cast<bool>(side) != installed) ? w * .5 - 6 - m.y : w * .5 + 6 + m.y;
                        yaw = (yaw + (side ? 270 : 90)) % 360;
                    }
                    emit(shoprow::meshName(m.part, m.variant), x, y, m.z, yaw, static_cast<int>(m.maxHp),
                         m.parent < 0 ? -1 : map[m.parent]);
                }
            }
        if (installed && rows == 2) {
            double mid = w * .5;
            for (int j = 4; j < d; j += 8) {
                int bay = j / 8;
                emit("CT_P_LanternString", mid, j, 4.3 + .31 * (bay % 4), 90, 60);
                list.back().push_back({{"scaleY", 1.5}});
                if (bay % 2 == 0)
                    emit("TC_Umbilical", mid, j + 1.15, 7.8, 0, 100);
                for (int side : {-1, 1}) {
                    int yaw = side > 0 ? 270 : 90;
                    int phase = (bay + (side == 1 ? 1 : 0)) % 3;
                    double u = mid + side * 4.32, v = j + (side == 1 ? 2 : -2);
                    // The stocked display is wider than a cart slot. Give it
                    // its own 920 mm table, linked to all three portions.
                    int base = static_cast<int>(list.size());
                    emit("UR_Counter", u, v, 0, yaw, 150);
                    emit("TC_Catch", u, v - side * .68, .92, yaw, 60, base);
                    emit("TC_Produce", u, v + side * .33, .92, yaw, 60, base);
                    emit("TC_Stockpot", u, v + side * 1.05, .92, yaw, 100, base);
                    emit("TC_Awning", mid + side * 6, v, 3.1 + .09 * phase, yaw, 100);
                    emit("TC_Stool", mid + side * 3.25, v + side * .7, 0, yaw, 100);
                    v = j - (side == 1 ? 2 : -2);
                    if (phase == 2) {
                        emit("CT_P_FishCrates", u, v, 0, yaw, 100);
                        emit("TC_Awning", mid + side * 6, v, 3.05, yaw, 100);
                    } else
                        emit(phase ? "CT_P_NoodleBar" : "CT_P_FoodCart", u, v, 0, yaw, 150);
                    if ((bay + side + 3) % 3 != 1 && side == (bay % 2 ? 1 : -1))
                        // Keep the 340 mm blade clear of the lantern cable and its end fitting.
                        emit("CT_P_BladeSign", mid + side * 5.55, j + .8, 3.35, yaw, 60);
                }
            }
        } else if (rows == 2)
            for (int j = 4; j < d; j += 8) {
                emit("CT_P_LanternString", w * .5, j, 5, 90, 60);
                emit("CT_P_FoodCart", w * .5 + 4, j, 0, 270, 150);
                emit("CT_P_NoodleBar", w * .5 - 4, j, 0, 90, 150);
                emit("CT_P_BladeSign", w * .5 - 6, j, 3, 90, 60);
                emit("CT_P_FishCrates", w * .5 + 4, j + 2, 0, 0, 60);
            }
        return list;
    }
    if (t == "Commons") {
        emit("19_townhall", w * .5, d - 10, installed ? .5 : 0, 0, 300);
        if (installed) {
            for (const auto &part : p["instances"]) {
                const auto &q = part["xyz"];
                emit(part["id"], w * .5 + q[0].get<double>(), d * .5 + q[1].get<double>(), q[2],
                     part["rotZ"], 300);
            }
            for (int i : {6, 64})
                emit("CT_P_Statue", i, 28, 0, 0, 300);
            return list;
        }
        emit("TC_Fountain", w * .5, 12, 0, 0, 300);
        for (int j = 3; j < 43; j += 6)
            emit("TC_Arcade", 16, j, 0, 90, 300);
        for (int i : {6, 64})
            emit("CT_P_Statue", i, 28, 0, 0, 300);
        return list;
    }
    if (t == "Checkpoint") {
        emit("CT_P_BoomBarrier", w * .5, d * .5 - 6, 0, 0, 150);
        emit("CT_P_ScannerArch", w * .5 + (installed ? 4.5 : 0.), d * .5, 0, 0, 300);
        for (int side : {-1, 1}) {
            int x = w / 2 + side * 8;
            emit("CT_P_GuardBooth", x, d * .5, 0, 0, 300);
            emit("CT_P_Floodlight", x, d * .5 + 4, 0, 0, 150);
            for (int i = 0; i < 3; i++)
                emit("CT_P_BlastBlock", x + side * 3, i * 4 + 4, 0, 90, 300);
        }
        return list;
    }
    if (t == "FishMarket" || t == "Bazaar") {
        for (int j = 4; j < d - 2; j += 8)
            for (int i = 4; i < w - 3; i += 6) {
                if (!installed)
                    emit("CT_P_LanternString", i, j, 5, 0, 60);
                else {
                    for (int side : {-1, 1})
                        emit("UR_Pole", i + side * 2, j + 1, 0, 0, 150);
                    emit("CT_P_LanternString", i, j + 1, 4.76, 90, 60);
                    list.back().push_back({{"scaleY", .5}});
                }
                emit("CT_P_FoodCart", i, j, 0, 0, 150);
                emit(t == "FishMarket" ? "CT_P_FishCrates" : "UR_Crates", i + 2, j, 0, 0, 60);
            }
        return list;
    }
    bool tower = (t == "SuperTower" || t == "HighRise") && w >= 30 && d >= 30 && f >= 12;
    bool office = t == "Office" || t == "Exchange";
    bool civic = p["era"] == "Concord";
    w = 2 + 4 * ((w - 2) / 4);
    d = 2 + 4 * ((d - 2) / 4);
    CgBuilding b{seed, 0, w, d, f, 0, p["wear"]["grime"].get<double>() / 100., {}};
    int idx = 0;
    CgBuilder builder{b, idx, 0, Rng(splitMix64(seed))};
    CgColour tint = tower || civic ? kCgIvory : kCgPaint[seed % 5];
    for (int l = 0; l < std::min(4, f); l++)
        builder.occupy(l, tower, office, civic, tint);
    if (installed && t == "SuperTower") {
        // Transfer slab, then a service shaft kept within the R19.32 nursery bore.
        builder.stack(false, false, tint, Json::array({{0, 0}, {4, (w - 26) / 2}}));
    } else
        builder.stack(tower, office, tint, p["bands"]);
    for (auto &m : b.pieces_) {
        string mesh = m.mesh_;
        if (installed && civic) {
            if (mesh == "UR_Window" || mesh == "UR_Curtain" || mesh == "UR_Shop")
                mesh = "CT_W_MarbleArch";
            if (mesh == "UR_Render" || mesh == "UR_Repair")
                mesh = "CT_W_Marble";
            if (mesh == "UR_Deck" && m.level_ == 0) {
                constexpr int turns[4][4] = {{0, 1, 2, 1}, {3, 2, 3, 0}, {3, 3, 1, 1}, {2, 0, 0, 2}};
                m.yaw_ =
                    90 * turns[static_cast<int>(m.position_.y_) % 4][static_cast<int>(m.position_.x_) % 4];
                m.position_.z_ = 0;
                mesh = "CT_F_Mosaic";
            }
        }
        if (civic && mesh == "UR_Ashlar")
            mesh = "CT_W_Marble";
        if (civic && mesh == "UR_Entry")
            mesh = "CT_D_Concord";
        if (mesh == "UR_Tank" && p["roof"] == "CT_P_WaterTower")
            mesh = "CT_P_WaterTower";
        emit(mesh, m.position_.x_, m.position_.y_, m.position_.z_, m.yaw_, m.hp_, m.parent_,
             t == "Hospital" && m.fireRate_ > 0 ? .2 : m.fireRate_);
    }
    if (installed && t == "SuperTower") {
        const double radius = w * .5;
        auto profile = [radius, f](int l) {
            double foot = std::max(0, 46 - l) / 40., head = std::max(0, l - f + 24) / 24.;
            return 24 + (radius - 26) * foot * foot + 10 * head * head;
        };
        for (int a = 0; a < 360; a += 30) {
            auto radial = [&](string mesh, double r, double z, int heading, int hp, int parent = -1) {
                const double angle = a * 3.141592653589793 / 180;
                emit(mesh, radius + r * std::cos(angle), d * .5 + r * std::sin(angle), z, heading, hp,
                     parent);
            };
            int pad = static_cast<int>(list.size());
            radial("TC_Podium", 0, 12, a, 600);
            list.back().push_back({{"radialShift", radius - 51}});
            radial("TC_Spring", 0, 15, a, 600, pad);
            list.back().push_back({{"radialShift", radius - 51}});
            int support = pad + 1;
            for (int j = 6; j < f; j++) {
                radial("TC_Rib", profile(j), 3 * j, a, 600, support);
                list.back().push_back({profile(j), profile(j + 1)});
                support = static_cast<int>(list.size()) - 1;
                radial("TC_Web", 18.78, 3 * j, (a + 90) % 360, 300);
                if (j % 15 == 0 && j >= 46 && j <= f - 24)
                    radial("TC_Nursery", 0, 3 * j, a, 300);
            }
            radial("TC_" + p["roof"].get<string>(), 0, 3 * f, a, 600, support);
        }
    } else if (t == "SuperTower") {
        // Each radial sector has its pivot on the stack axis. Rib endpoints are full metres in the sector
        // frame.
        for (int a = 0; a < 360; a += 30) {
            emit("TC_Podium", w * .5, d * .5, 12, a, 600);
            emit("TC_Spring", w * .5, d * .5, 15, a, 600);
            for (int j = 6; j < f; j++) {
                auto radius = [&](int l) {
                    int u = std::max(0, 46 - l);
                    int v = std::max(0, l - f + 24);
                    return 24 + (w / 2 - 24) * u * u / 1600 + 10 * v * v / 576;
                };
                emit("TC_Rib", w * .5, d * .5, j * 3, a, 600);
                list.back().push_back({radius(j), radius(j + 1)});
                if (j % 15 == 0)
                    emit("TC_Nursery", w * .5, d * .5, j * 3, a, 300);
            }
            emit("TC_" + p["roof"].get<string>(), w * .5, d * .5, 3 * f + .2, a, 600);
        }
    }
    if (t == "Relay")
        emit("TC_Relay", w * .5, d * .5, f * 3 + (installed && f <= 4 ? 0 : .2), 0, 150);
    if (t == "Hospital")
        emit("TC_Canopy", w * .5, 0, 3, 0, 150);
    if (t == "TitheCourt" || t == "Garrison")
        for (int i = 6; i < w - 2; i += 8)
            emit("CT_P_Banner", i, installed ? -.6 : .12, installed ? 0 : 4, 0, 60);
    if (installed && (t == "Arcology" || t == "Megablock" || t == "VertFarm")) {
        for (int l = 5; l < f; l += 5)
            for (int i = 5; i <= w - 4; i += 8) {
                int base = static_cast<int>(list.size());
                emit("TC_Garden", i, -1.5, 3 * l, 0, 300);
                list.back().push_back({{"weepsX", (i / 8 + l) % 2 ? .42 : -.42}});
                for (int side : {-1, 1}) {
                    emit("TC_Tree", i + side * 2, -1.5, 3 * l + 1.014, 0, 100, base);
                    emit("TC_GrowBay", i + side * 2, -.5, 3 * l - 3, 0, 300);
                }
                emit("TC_Vine", i, -3.35, 3 * l + 1.1, 0, 100, base);
            }
        double lid = 3 * f + (f > 4 ? .2 : 0);
        emit("TC_Cistern", w * .5, d * .5, lid, 0, 150);
        for (int i = 6; i <= w - 6; i += 4)
            emit("TC_Solar", i, d * .5 + 3, lid, 0, 150);
    } else if (t == "Arcology" || t == "Megablock" || t == "VertFarm")
        for (int l = 5; l < f; l += 5)
            for (int i = 5; i < w - 3; i += 8)
                emit("TC_Garden", i, 0, l * 3, 0, 300);
    if (installed && (t == "Palace" || t == "Chapel")) {
        double lid = f * 3 + (f > 4 ? .2 : 0);
        for (int a = 0; a < 360; a += 15) {
            int seat = static_cast<int>(list.size());
            emit("TC_Drum", w * .5, d * .5, lid, a, 600);
            emit("TC_Dome", w * .5, d * .5, lid + 9, a, 600, seat);
            if (t == "Palace")
                emit("TC_Shield", w * .5, d * .5, 0, a, 600);
        }
        emit("TC_Finial", w * .5, d * .5, lid + 29, 0, 150);
        for (int i = 9; i <= w - 9; i += 8) {
            emit("TC_Apse", i, -2.5, 0, 0, 300);
            if (std::abs(i - w / 2) > 30)
                emit("TC_PalaceRoof", i, 9, lid, 0, 300);
        }
    } else if (t == "Palace" || t == "Chapel") {
        for (int a = 0; a < 360; a += 15) {
            emit("TC_Drum", w * .5, d * .5, f * 3 + .2, a, 600);
            emit("TC_Dome", w * .5, d * .5, f * 3 + 9.2, a, 600);
        }
        emit("TC_Finial", w * .5, d * .5, f * 3 + 29.2, 0, 150);
    }
    if (t == "Factory" || t == "Refinery" || t == "PowerPlant")
        emit("TC_Stack", w * .5, d * .5, f * 3 + .2, 0, 600);
    if (t == "Resort")
        for (int j = 3; j < f; j++)
            for (int i = 4; i <= w - 4; i += 8)
                emit("TC_Hotel", i, 0, j * 3, 0, 600);
    return list;
}
void cgBroken(Json &row) {
    string m = row[0];
    if (row[8] > 0)
        row[0] = m == "UR_Joint" || m == "UR_GlassJoint" ? "UR_Ruin"
                 : row[8] == .4                          ? "UR_Melt"
                                                         : "UR_Burnt";
}
} // namespace
Json pieces(const Json &t, const std::string &block, const Json &damage) {
    Json result = Json::object();
    for (auto &[id, p] : t["plots"].items())
        if (p["block"] == block) {
            auto &list = result[id] = cgRecipe(p);
            if (damage.contains(id))
                for (std::size_t i = 0; i < list.size(); i++) {
                    auto j = std::to_string(i);
                    if (damage[id].contains(j)) {
                        list[i][5] = damage[id][j];
                        if (list[i][5] == 0)
                            cgBroken(list[i]);
                    }
                }
        }
    return result;
}
bool hit(Json &lists, Json &damage, const std::string &id, int index, int amount) {
    if (amount <= 0 || index < 0 || !lists.contains(id) ||
        static_cast<std::size_t>(index) >= lists[id].size())
        return false;
    auto &list = lists[id];
    for (int j = index; j < static_cast<int>(list.size()); j++) {
        auto &row = list[j];
        int parent = row[6];
        if (j != index && (parent < 0 || list[parent][5] != 0))
            continue;
        int hp = j == index ? std::max(0, row[5].get<int>() - amount) : 0;
        row[5] = hp;
        damage[id][std::to_string(j)] = hp;
        if (!hp)
            cgBroken(row);
    }
    return true;
}
} // namespace colony::citygen
