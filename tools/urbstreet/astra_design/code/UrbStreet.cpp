#include "UrbStreet.h"
#include "ColonySim/Random.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace colony::urbstreet {
namespace {

using UsColour = Vec3;
struct UsSpec {
    const char* name_;
    Vec3 size_;
    int hp_;
};
enum class UsKind {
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
    Bin,
    Skip,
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
    Bags,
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
constexpr UsSpec kUsKit[] = {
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
    {"UR_Bin", {.62, .66, 1.08}, 60},
    {"UR_Skip", {1.46, .85, 1.35}, 150},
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
    {"UR_Bags", {.81, .65, .58}, 60},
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

using enum UsKind;
constexpr UsColour kUsIvory{.69, .635, .50}, kUsCoal{.054, .065, .069}, kUsSteel{.135, .17, .175},
    kUsGlass{.048, .105, .14}, kUsGold{.78, .395, .075}, kUsCream{.78, .72, .56}, kUsGrey{.34, .325, .28},
    kUsLeaf{.046, .145, .067}, kUsLight{1, .455, .121};
constexpr UsColour kUsPaint[] = {
    {.50, .305, .215}, {.28, .42, .405}, {.51, .465, .36}, {.56, .41, .235}, {.34, .405, .295}};
constexpr UsColour kUsCloth[] = {
    {.55, .086, .039}, {.028, .225, .237}, {.79, .37, .071}, {.55, .23, .14}, {.11, .19, .305}};
UsColour usFade(UsColour c, int percent) {
    const double f = percent * .01;
    return {c.x_ * f, c.y_ * f, c.z_ * f};
}
int usRoll(Rng& rng, int n) {
    return static_cast<int>(rng.below(static_cast<std::uint32_t>(n)));
}
const UsSpec& usSpec(UsKind kind) {
    return kUsKit[static_cast<unsigned>(kind)];
}

struct UsBuilder {
    Building& b_;
    int& next_;
    int side_;
    Rng rng_;
    // Local building coordinates are measured from the left front corner.
    int put(UsKind kind, double x, double y, double z, int yaw, UsColour colour, int level = 0,
            Layer layer = Layer::Dressing, int parent = -1, int other = -1) {
        const UsSpec& spec = usSpec(kind);
        if (side_ != 0) {
            x = b_.originX_ + (side_ > 0 ? x : b_.width_ - x);
            y = side_ * (10 + b_.setback_ + y);
            if (side_ < 0) yaw = (yaw + 180) % 360;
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
    void site();
    void occupy(int level, bool tower, bool office, bool civic, UsColour paint);
    void stack(bool tower, bool office, UsColour paint);
};

void UsBuilder::site() {
    for (int i = 0; i < 95; ++i) {
        const double x = i + .5;
        const bool cross = std::abs(i - 2) <= 1 || std::abs(i - 44) <= 1 || std::abs(i - 92) <= 1;
        for (int s : {-1, 1}) {
            const int yaw = s > 0 ? 0 : 180;
            const bool cover = (i + 4 * s) % 23 == 0 && !cross;
            const UsKind surface = cover ? Access : (usRoll(rng_, 12) == 0 ? Patch : Lane);
            int road = put(surface, x, 1.75 * s, -.33, yaw,
                           usFade(kUsCoal, surface == Patch ? 72 : 94 + usRoll(rng_, 10)), 0, Layer::Site);
            bool drain = (i + 3 * s) % 8 == 0 && !cross;
            put(drain ? Inlet : Channel, x, 3.75 * s, -.33, yaw, drain ? kUsSteel : kUsGrey, 0, Layer::Site);
            put(cross ? Drop : Kerb, x, 4.5 * s, -.33, yaw, cross ? kUsGold : kUsGrey, 0, Layer::Site);
            if (!cross) put(Edge, x, 3.39 * s, -.15, 0, usFade(kUsCream, 78), 0, Layer::Dressing, road);
            for (int j = 5; j < 10; ++j) {
                bool plate = j == 5 && i % 7 == 4;
                put(plate ? Duct : Paver, x, s * (j + .5), -.2, yaw,
                    usFade(plate ? kUsSteel : kUsGrey, 87 + usRoll(rng_, 14)), 0, Layer::Site);
            }
            if (i == 2 || i == 44 || i == 92) {
                for (int j = 0; j < 4; ++j)
                    put(Stripe, x, s * (.5 + .79 * j), -.15, 0, kUsCream, 0, Layer::Dressing, road);
            }
            if (i == 2 + 2 * s || i == 44 + 2 * s || i == 92 + 2 * s)
                put(StopBar, x, s * 1.75, -.15, 0, kUsCream, 0, Layer::Dressing, road);
            if (s > 0 && i % 6 == 1 && i > 5 && i < 89 && std::abs(i - 44) > 3)
                put(Dash, x, 0, -.15, 0, kUsGold, 0, Layer::Dressing, road);
        }
    }
    int previous[2] = {-1, -1};
    for (int bay = 0; bay <= 6; ++bay) {
        const double x = 5.5 + 14 * bay;
        int first = -1;
        for (int s : {-1, 1}) {
            const int yaw = s > 0 ? 0 : 180;
            const int slot = (s + 1) / 2;
            int pole = put(Pole, x, 5.5 * s, 0, yaw, kUsSteel);
            if (bay > 0)
                put(Wire, x - 7, 5.5 * s, 6.04, 0, kUsCoal, 0, Layer::Dressing, previous[slot], pole);
            previous[slot] = pole;
            if (s < 0)
                first = pole;
            else if (bay % 2 == 0) {
                int loom = put(CrossWire, x, 0, 5.98, 0, kUsCoal, 0, Layer::Dressing, pole, first);
                put(Lantern, x, 0, 5.67, 0, kUsLight, 0, Layer::Dressing, loom);
            }
            if (bay == 6) continue;
            double lx = x + (s > 0 ? 2 : 8);
            int stem = put(LampPost, lx, 5.48 * s, 0, yaw, kUsSteel);
            int arm = put(Arm, lx, 4.77 * s, 5.1, yaw, kUsSteel, 0, Layer::Dressing, stem);
            put(Lamp, lx, 4.25 * s, 4.94, yaw, kUsLight, 0, Layer::Dressing, arm);
            // Reserve a 2 m through path behind all trading and service furniture.
            const double tx = x + (s > 0 ? 8 : 2);
            if (bay != 2 || s < 0) {
                int base = put(Pit, tx, 7 * s, 0, yaw, kUsSteel);
                int trunk = put(Trunk, tx, 7 * s, .12, yaw, usFade(kUsGrey, 53), 0, Layer::Dressing, base);
                int fan = put(Palm, tx, 7 * s, 3.77, yaw, usFade(kUsLeaf, 78 + usRoll(rng_, 42)), 0,
                              Layer::Dressing, trunk);
                put(Palm, tx, 7 * s, 4.83, 90 + yaw, kUsLeaf, 0, Layer::Dressing, fan);
            }
            const double market = x + 5;
            if (bay == 0 || bay == 3 || usRoll(rng_, 4) != 0) {
                int bench = put(Counter, market, 6.65 * s, 0, 180 - yaw, {.28, .134, .067});
                int frame = -1;
                for (int a : {-1, 1})
                    for (int b : {-1, 1})
                        frame = put(Tent, market + 1.34 * a, 6.65 * s + .615 * b, .92, 180 - yaw, kUsSteel, 0,
                                    Layer::Dressing, bench);
                int fly = put(Fly, market, 6.65 * s, 2.30, 180 - yaw, kUsCloth[usRoll(rng_, 5)], 0,
                              Layer::Dressing, frame);
                auto& canopy = b_.pieces_.back();
                canopy.otherSupport_ = frame - 1;
                canopy.thirdSupport_ = frame - 2;
                canopy.fourthSupport_ = frame - 3;
                put(Lantern, market + .83, 7.17 * s, 1.99, 0, kUsLight, 0, Layer::Dressing, fly);
                put(Crates, market + 1.91, 6.86 * s, 0, yaw, kUsCloth[usRoll(rng_, 5)]);
                put(Pots, market - 1.97, 6.4 * s, 0, yaw, kUsLeaf);
            } else {
                put(Bench, market, 6 * s, 0, yaw, kUsGrey);
                put(Pillar, market + 1.7, 6 * s, 0, 180 - yaw, kUsIvory);
            }
            if (bay != 2) {
                put(bay % 2 == 0 ? Bin : Skip, x + 11, 5.85 * s, 0, yaw,
                    bay % 2 == 0 ? UsColour{.059, .25, .177} : UsColour{.136, .207, .24});
                put(Bags, x + 12.23, 5.85 * s, 0, yaw, kUsCoal);
            }
        }
    }
    for (double x : {2.5, 44.5, 92.5}) {
        for (int s : {-1, 1}) {
            put(Bollard, x - 1.75, 5.34 * s, 0, 0, kUsGold);
            put(Bollard, x + 1.75, 5.34 * s, 0, 0, kUsGold);
            int post = put(Marker, x + 1.75 * s, 6.4 * s, 0, 0, kUsSteel);
            put(Sign, x + 1.75 * s, 6.4 * s, 2.65, s > 0 ? 90 : 270, kUsGold, 0, Layer::Dressing, post);
        }
    }
}

void UsBuilder::occupy(int level, bool tower, bool office, bool civic, UsColour paint) {
    const int w = b_.width_, d = b_.depth_;
    const double z = 3 * level;
    const bool ground = level == 0;
    const int runs = std::min(b_.storeys_, 4);
    const int prev = level % 2 == 1 ? 2 : 4;
    const int flight = 6 - prev;
    for (int j = 0; j < d; ++j) {
        for (int i = 0; i < w; ++i) {
            if (!ground && (i == prev || i == w - 1 - prev) && j >= d - 6 && j <= d - 4) continue;
            put(Deck, i + .5, j + .5, z - .2, 0, kUsGrey, level, Layer::Floor);
        }
    }
    for (int side : {0, 1}) {
        if (level + 1 < runs)
            put(Stair, (side == 0 ? flight : w - 1 - flight) + .5, d - 4.5, z, 0, kUsGrey, level,
                Layer::Flight);
        if (!ground) {
            const double x = (side == 0 ? prev : w - 1 - prev) + .5;
            for (int j = 0; j < 3; ++j)
                for (int dir : {-1, 1}) put(Guard, x + dir * .54, d - 5.5 + j, z, 90, kUsSteel, level);
            put(Guard, x, d - 6.04, z, 0, kUsSteel, level);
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
                    put(door ? FireDoor : Partition, x, y, z, 90, door ? kUsSteel : paint, level,
                        Layer::Cell);
                } else if ((tower || w == 18) && i == w / 2 && j % 5 == 2 && j < d - 2)
                    put(Column, x, y, z, 0, kUsGrey, level, Layer::Cell);
                continue;
            }
            if ((front || back) && (left || right)) {
                put(Turn, x, y, z, front ? (left ? 0 : 90) : (left ? 270 : 180), paint, level, Layer::Cell);
                continue;
            }
            const int yaw = front ? 0 : (back ? 180 : (left ? 270 : 90));
            const int u = front || back ? i : j;
            const int phase = (u - 1) % 4;
            UsKind kind = usRoll(rng_, 7) == 0 ? Repair : Render;
            UsColour tint = usFade(paint, 94 + usRoll(rng_, 7));
            if (phase == 0) {
                kind = civic ? Ashlar : Pier;
                tint = civic ? kUsCream : (tower ? kUsIvory : usFade(paint, 81));
            } else if (tower || office || phase != 3) {
                kind = tower || office ? Curtain : Window;
                tint = usFade(kUsGlass, 75 + usRoll(rng_, 60));
            }
            if (ground && front && phase != 0) {
                bool opening = phase == 2 && (i == 3 || i == w - 3 || (tower && (i == 11 || i == 23)));
                kind = opening ? (office || tower || civic ? Entry : Roller) : Shop;
                tint = kind == Roller ? kUsSteel : usFade(kUsGlass, 135);
            } else if (ground && back && i == w / 2 - 1) {
                kind = FireDoor;
                tint = kUsSteel;
            }
            if (ground && !civic) tint = usFade(tint, 100 - static_cast<int>(32 * b_.grime_));
            const int wall = put(kind, x, y, z, yaw, tint, level, Layer::Cell);
            if (tower && back && i == 13)
                put(Lift, 14, d - .715, z, 0, kUsSteel, level, Layer::Dressing, wall);
            if (!front) continue;
            if (phase == 0) {
                if (i == 1 || i == w - 5)
                    put(Pipe, x, .26, z, 0, kUsSteel, level, Layer::Dressing, wall);
                else if (civic && level == 1)
                    put(Banner, x, .295, z + .22, 0, {.032, .094, .27}, level, Layer::Dressing, wall);
                else if ((i + 3) % 8 == 0 && level == 1)
                    put(Blade, x, -.195, z + .56, 0, kUsGold, level, Layer::Dressing, wall);
                else if (level > 0 && !office && usRoll(rng_, 3) != 0)
                    put(AC, x, .145, z + .34, 0, kUsGrey, level, Layer::Dressing, wall);
            } else if (phase == 2) {
                if (ground) {
                    auto cloth = kUsCloth[(i / 8 + b_.originX_) % 5];
                    int shade =
                        put(Shade, x, -.4, 2.41, 0, tower ? kUsIvory : cloth, 0, Layer::Dressing, wall);
                    put(Lantern, x + 1.15, -.91, 2.10, 0, kUsLight, 0, Layer::Dressing, shade);
                } else if (level == 1 && (tower || office || civic)) {
                    put(Fascia, x, .315, z + .06, 0, civic ? kUsGold : kUsSteel, level, Layer::Dressing,
                        wall);
                } else if (!office && (!tower || level == 2) && usRoll(rng_, 5) != 0) {
                    int base = put(Balcony, x, -.165, z, 0, kUsGrey, level, Layer::Dressing, wall);
                    put(Rail, x, -.655, z + .18, 0, kUsSteel, level, Layer::Dressing, base);
                    if (usRoll(rng_, 3) != 0)
                        put(Laundry, x, -.22, z + .18, 0, kUsCloth[(i / 4 + level) % 5], level,
                            Layer::Dressing, base);
                }
            }
        }
    }
    if (ground || office || tower) {
        put(Desk, 3.25, 3, z, 0, {.31, .17, .088}, level);
        put(Rack, w - 3.3, 3.4, z, 0, kUsSteel, level);
    }
}

void UsBuilder::stack(bool tower, bool office, UsColour paint) {
    const int w = b_.width_, d = b_.depth_, top = b_.storeys_;
    auto inset = [tower](int level) { return !tower || level < 6 ? 0 : (level < 10 ? 4 : 8); };
    // Full transfer slab over the playable ring, then only the exposed terraces and final lid.
    for (int l = std::min(top, 4); l <= top; ++l) {
        const int rim = inset(l), old = inset(l - 1);
        const double z = 3 * l;
        const bool end = l == top;
        if (l == 4 || end || old != rim) {
            for (int j = old; j < d - old; ++j) {
                for (int i = old; i < w - old; ++i) {
                    const int edge = std::min({i, j, w - i - 1, d - j - 1});
                    if (l > 4 && !end && (edge >= rim || edge == old)) continue;
                    // A bay already closes the outer metre of a shoulder.
                    int cap = put(Cap, i + .5, j + .5, z - (l <= 4 || !end ? .2 : 0), 0,
                                  usFade(kUsGrey, 60 + usRoll(rng_, 9)), l, Layer::Roof);
                    if (edge == old && (top <= 4))
                        put(Coping, i + .5, j + .5, z + (l <= 4 ? 0 : .2), 0, kUsGrey, l, Layer::Roof, cap);
                }
            }
        }
        if (end) break;
        const bool summit = l + 1 == top;
        for (int face = 0; face < 4; ++face) {
            const int count = ((face % 2 == 0 ? w : d) - 2 * rim - 2) / 4;
            const int yaw = 90 * face;
            auto mount = [&](UsKind kind, double u, double v, double dz, UsColour tint, Layer layer,
                             int parent = -1) {
                const double a = rim + u, b = rim + v;
                const double x = face == 0 ? a : (face == 1 ? w - b : (face == 2 ? w - a : b));
                const double y = face == 0 ? b : (face == 1 ? a : (face == 2 ? d - b : d - a));
                return put(kind, x, y, z + dz, yaw, tint, l, layer, parent);
            };
            int corner =
                mount(office ? GlassJoint : Joint, .5, .5, 0, office ? kUsGlass : paint, Layer::Shell);
            b_.pieces_.back().fireRate_ = office ? .4 : (tower ? .2 : .5);
            if (summit) mount(tower ? Tooth : Coping, .5, .5, 3.2, paint, Layer::Roof, corner);
            for (int n = 0; n < count; ++n) {
                const double u = 3 + 4 * n;
                bool bare = tower && l >= 10 && usRoll(rng_, 5) < 2;
                UsKind style = tower ? (bare ? Stripped : Spire) : (office ? Office : Walkup);
                auto tint = tower || office ? kUsGlass : usFade(paint, 75);
                int bay =
                    mount(style, u, .5, 0, usFade(tint, bare ? 40 : 66 + usRoll(rng_, 65)), Layer::Shell);
                b_.pieces_.back().fireRate_ = office ? .4 : (tower ? .2 : .5);
                if (summit) mount(Crown, u, .5, 3.2, paint, Layer::Roof, bay);
                if (tower) {
                    // Paired buttresses change their projection at the shoulder and the split crown.
                    bool heavy = n == 0 || n + 1 == count;
                    UsKind rib = Fin;
                    if (heavy && l >= 6) {
                        if (l == 6 || l == 10 || summit)
                            rib = Haunch;
                        else if (l == 7 || l == 11 || l == top - 2)
                            rib = Knee;
                        else if (l == 8 || l == 12 || l == top - 3)
                            rib = Spur;
                    }
                    for (int sign : {-1, 1}) {
                        UsKind blade = (n == 0 ? sign == -1 : sign == 1) ? rib : Fin;
                        mount(blade, u + 1.39 * sign, -.5 * usSpec(blade).size_.y_, 0, kUsIvory,
                              Layer::Dressing, bay);
                    }
                }
                if (tower && (l % 4 == 1 || summit))
                    mount(Lintel, u, -.14, 2.64, kUsIvory, Layer::Dressing, bay);
                if (office) {
                    mount(Fin, u - 1.55, -.34, 0, paint, Layer::Dressing, bay);
                    mount(Lintel, u, -.14, 0, kUsSteel, Layer::Dressing, bay);
                }
                if (!tower && !office && (l % 5 == 0 || summit))
                    mount(Belt, u, -.24, 2.64, paint, Layer::Dressing, bay);
                if (!office && (summit || l == 9 || usRoll(rng_, 13) == 0)) {
                    auto group = splitMix64(b_.seed_ + static_cast<std::uint64_t>(bay));
                    if (group % 5 != 0) {
                        double drop = .48 + .11 * static_cast<int>(group % 6);
                        mount(Weed, u, -.225, drop, usFade(kUsLeaf, 69 + static_cast<int>(group % 54)),
                              Layer::Dressing, bay);
                    }
                }
            }
        }
    }
    const int r = inset(top - 1);
    double h = 3 * top + (top > 4 ? .2 : 0);
    bool swap = usRoll(rng_, 2) == 0;
    put(Plant, swap ? w - r - 3 : r + 3, r + 3, h, 0, kUsSteel, top, Layer::Roof);
    put(Tank, w - r - 3, d - r - 3, h, 0, kUsCoal, top, Layer::Roof);
    put(Vent, r + 3, d - r - 3, h, 0, kUsGrey, top, Layer::Roof);
    put(tower ? Thicket : Screen, swap ? r + 4 : w - r - 4, r + 3, h, 0, tower ? kUsLeaf : paint, top,
        Layer::Roof);
    if (tower) {
        put(Thicket, w * .5, r + 2.5, h, 0, kUsLeaf, top, Layer::Roof);
        put(Thicket, w * .5, d - r - 2.5, h, 0, kUsLeaf, top, Layer::Roof);
    }
    if (tower || office) put(Mast, w * .5, d * .5, h, 0, kUsSteel, top, Layer::Roof);
}

bool usIs(const Piece& p, UsKind kind) {
    return std::string_view(p.part_) == usSpec(kind).name_;
}

void usBreak(Piece& p) {
    p.hp_ = 0;
    if (p.layer_ == Layer::Shell) {
        UsKind replacement = usIs(p, Joint) || usIs(p, GlassJoint) ? Ruin : (usIs(p, Office) ? Melt : Burnt);
        p.mesh_ = usSpec(replacement).name_;
        p.tint_ = kUsCoal;
    }
}

void usCascade(Street& street) {
    std::vector<unsigned char> gone;
    for (auto& b : street.buildings_) {
        for (auto& p : b.pieces_) {
            auto lost = [&](int i) { return i >= 0 && gone[static_cast<std::size_t>(i)] != 0; };
            if (p.hp_ > 0 &&
                (lost(p.parent_) || lost(p.otherSupport_) || lost(p.thirdSupport_) || lost(p.fourthSupport_)))
                usBreak(p);
            gone.push_back(static_cast<unsigned char>(p.hp_ == 0));
        }
    }
}

template <class T>
void usNumber(std::string& out, T value) {
    char buf[64];
    auto result = std::to_chars(buf, buf + sizeof(buf), value);
    out.append(buf, result.ptr);
}
void usTriple(std::string& out, Vec3 vector) {
    out += '[';
    usNumber(out, vector.x_);
    out += ',';
    usNumber(out, vector.y_);
    out += ',';
    usNumber(out, vector.z_);
    out += ']';
}

}  // namespace

Street generate(std::uint64_t seed) {
    Street result{seed, {}};
    auto& list = result.buildings_;
    list.reserve(10);
    int next = 0;
    list.push_back({seed, 0, 95, 20, 1, 0, .76, {}});
    UsBuilder road{list.back(), next, 0, Rng(splitMix64(seed))};
    road.site();
    Rng plan(splitMix64(seed + 1));
    int sunny = usRoll(plan, 2) == 0 ? 1 : -1;
    for (int s : {1, -1}) {
        std::array<int, 5> widths{18, 14, 18, 14, 18};
        int count = s == sunny ? 4 : 5;
        if (count == 4) widths[3] = 34;
        for (int i = count - 1; i > 0; --i) std::swap(widths[i], widths[usRoll(plan, i + 1)]);
        if (count == 4) {
            int slot = 1 + usRoll(plan, 2);
            for (int i = 0; i < count; ++i)
                if (widths[i] == 34) {
                    std::swap(widths[slot], widths[i]);
                    break;
                }
        }
        int origin = count == 4 ? 1 : 0;
        for (int lot = 0; lot < count; ++lot) {
            auto key = splitMix64(seed + static_cast<std::uint64_t>(list.size() + 1));
            Rng profile(key);
            int w = widths[lot];
            bool tower = w == 34, office = lot == 0 || (lot == count - 1 && usRoll(profile, 2) == 0);
            bool civic = s != sunny && lot == 2;
            int depth = tower ? 30 : 14 + 4 * usRoll(profile, 2);
            int height = tower ? 25 + usRoll(profile, 12)
                               : (office ? 7 + usRoll(profile, 5) : (civic ? 4 : 3 + usRoll(profile, 5)));
            int setback = tower ? 2 : usRoll(profile, 3);
            double grime = civic ? .09 : (office ? .35 : .55 + .01 * usRoll(profile, 36));
            list.push_back({key, origin, w, depth, height, setback, grime, {}});
            UsBuilder builder{list.back(), next, s, Rng(splitMix64(key))};
            UsColour paint =
                tower || civic ? kUsIvory : (office ? UsColour{.29, .35, .37} : kUsPaint[usRoll(profile, 5)]);
            // Flush paving continues along both alleys to the back exit.
            for (int j = -setback; j <= depth; ++j)
                for (int i = 0; i < w + std::min(3, 95 - origin - w); ++i)
                    if (j < 0 || j == depth || i >= w) {
                        double x = s > 0 ? i + .5 : w - i - .5;
                        builder.put(Paver, x, j + .5, -.2, 0, kUsGrey, 0, Layer::Site);
                    }
            for (int l = 0; l < std::min(height, 4); ++l) builder.occupy(l, tower, office, civic, paint);
            builder.stack(tower, office, paint);
            origin += w + 3;
        }
    }
    return result;
}

bool hit(Street& street, int index, int amount) {
    if (index < 0 || amount <= 0) return false;
    for (auto& b : street.buildings_) {
        if (index >= static_cast<int>(b.pieces_.size())) {
            index -= static_cast<int>(b.pieces_.size());
            continue;
        }
        auto& p = b.pieces_[static_cast<std::size_t>(index)];
        if (p.hp_ == 0) return false;
        if (amount < p.hp_)
            p.hp_ -= amount;
        else {
            usBreak(p);
            usCascade(street);
        }
        return true;
    }
    return false;
}

Save save(const Street& street) {
    Save data{street.seed_, {}};
    int index = 0;
    for (const auto& b : street.buildings_)
        for (const auto& p : b.pieces_) {
            if (p.hp_ < p.maxHp_) data.damage_.push_back({index, p.hp_});
            ++index;
        }
    return data;
}

bool restore(const Save& data, Street& output) {
    auto rebuilt = generate(data.seed_);
    std::size_t cursor = 0;
    int index = 0;
    for (auto& b : rebuilt.buildings_)
        for (auto& p : b.pieces_) {
            if (cursor < data.damage_.size() && data.damage_[cursor].index_ == index) {
                int hp = data.damage_[cursor++].hp_;
                if (hp < 0 || hp >= p.maxHp_) return false;
                if (hp == 0)
                    usBreak(p);
                else
                    p.hp_ = hp;
            }
            ++index;
        }
    if (cursor != data.damage_.size()) return false;
    usCascade(rebuilt);
    output = std::move(rebuilt);
    return true;
}

double flammability(const Piece& p) {
    return p.fireRate_;
}

bool burntOut(const Building& b) {
    int total = 0, dead = 0;
    for (const auto& p : b.pieces_)
        if (p.layer_ == Layer::Shell) {
            ++total;
            if (!p.hp_) ++dead;
        }
    return total > 0 && 5 * dead >= 3 * total;
}

std::vector<int> fireTargets(const Street& street, int index) {
    int offset = 0;
    for (const auto& b : street.buildings_) {
        const int end = offset + static_cast<int>(b.pieces_.size());
        if (index >= offset && index < end) {
            const auto& p = b.pieces_[static_cast<std::size_t>(index - offset)];
            std::vector<int> targets;
            if (p.layer_ != Layer::Shell) return targets;
            for (int dz : {1, 0, -1}) {
                int i = offset;
                for (const auto& q : b.pieces_) {
                    if (i != index && q.layer_ == Layer::Shell && q.hp_ > 0 && q.level_ == p.level_ + dz) {
                        double dx = std::abs(p.position_.x_ - q.position_.x_);
                        double dy = std::abs(p.position_.y_ - q.position_.y_);
                        const double normal = p.yaw_ % 180 == 0 ? dy : dx;
                        const double along = p.yaw_ % 180 == 0 ? dx : dy;
                        if ((dz == 0 && dx + dy <= 4 && (dx == 0 || dy == 0)) ||
                            (dz != 0 && p.yaw_ == q.yaw_ && (normal == 0 || normal == 4) && along == 0))
                            targets.push_back(i);
                    }
                    ++i;
                }
            }
            return targets;
        }
        offset = end;
    }
    return {};
}

std::string toJson(const Street& street) {
    std::string out = "{\"buildings\":[";
    for (const auto& b : street.buildings_) {
        if (&b != &street.buildings_.front()) out += ',';
        out += "{\"seed\":";
        usNumber(out, b.seed_);
        out += ",\"originX\":";
        usNumber(out, b.originX_);
        out += ",\"width\":";
        usNumber(out, b.width_);
        out += ",\"depth\":";
        usNumber(out, b.depth_);
        out += ",\"storeys\":";
        usNumber(out, b.storeys_);
        out += ",\"setback\":";
        usNumber(out, b.setback_);
        out += ",\"grime\":";
        usNumber(out, b.grime_);
        out += ",\"pieces\":[";
        for (const auto& p : b.pieces_) {
            if (&p != &b.pieces_.front()) out += ',';
            out += "{\"mesh\":\"";
            out += p.mesh_;
            out += "\",\"part\":\"";
            out += p.part_;
            out += "\",\"level\":";
            usNumber(out, p.level_);
            out += ",\"x\":";
            usNumber(out, p.position_.x_);
            out += ",\"y\":";
            usNumber(out, p.position_.y_);
            out += ",\"z\":";
            usNumber(out, p.position_.z_);
            out += ",\"yaw\":";
            usNumber(out, p.yaw_);
            out += ",\"tint\":";
            usTriple(out, p.tint_);
            out += ",\"hp\":";
            usNumber(out, p.hp_);
            out += ",\"maxHp\":";
            usNumber(out, p.maxHp_);
            out += ",\"parent\":";
            usNumber(out, p.parent_);
            out += ",\"size\":";
            usTriple(out, p.size_);
            out += '}';
        }
        out += "]}";
    }
    out += "]}";
    return out;
}
std::string toJson(std::uint64_t seed) {
    return toJson(generate(seed));
}

}  // namespace colony::urbstreet
