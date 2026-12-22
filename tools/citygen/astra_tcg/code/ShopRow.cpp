// Shop row tenements from the Shop Row kit (ShopRow.h, docs/design/shop-row.md).

#include "ColonySim/ShopRow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "ColonySim/Random.h"

namespace colony {
namespace shoprow {

namespace {

struct SrPartInfo {
    const char* name;
    int variants;
    Material material;
    const char* baseDef;
};

// Same order as Part.
const SrPartInfo kSrParts[kParts] = {
    {"SR_Wall", 3, Material::Block, "Wall"},
    {"SR_Window", 3, Material::Block, "Wall"},
    {"SR_Corner", 2, Material::Block, "Wall"},
    {"SR_PartyWall", 1, Material::Block, "Wall"},
    {"SR_Shop", 3, Material::Steel, "Wall"},
    {"SR_Door_Stair", 1, Material::Steel, "Door"},
    {"SR_Door_Back", 1, Material::Steel, "Door"},
    {"SR_Plinth", 2, Material::Block, "Wall"},
    {"SR_SignBand", 2, Material::Steel, ""},
    {"SR_Slab", 1, Material::Concrete, ""},
    {"SR_SlabEdge", 2, Material::Concrete, ""},
    {"SR_Roof", 2, Material::Concrete, ""},
    {"SR_Parapet", 2, Material::Block, "Wall"},
    {"SR_ParapetCorner", 1, Material::Block, "Wall"},
    {"SR_RoofHut", 1, Material::Block, ""},
    {"SR_WaterTank", 1, Material::Plastic, ""},
    {"SR_Aerial", 1, Material::Steel, ""},
    {"SR_Gutter", 1, Material::Plastic, ""},
    {"SR_GutterOutlet", 1, Material::Plastic, ""},
    {"SR_Downpipe", 1, Material::Steel, ""},
    {"SR_DownpipeShoe", 1, Material::Steel, ""},
    {"SR_Sill", 2, Material::Concrete, ""},
    {"SR_Grille", 2, Material::Steel, ""},
    {"SR_Balcony", 2, Material::Concrete, ""},
    {"SR_AC", 2, Material::Steel, ""},
    {"SR_AC_Window", 1, Material::Steel, ""},
    {"SR_Blade", 2, Material::Steel, ""},
    {"SR_CableRun", 1, Material::Plastic, ""},
    {"SR_CableDrop", 1, Material::Plastic, ""},
    {"SR_PipeRun", 1, Material::Plastic, ""},
    {"SR_MeterBank", 1, Material::Steel, ""},
    {"SR_Bin", 2, Material::Plastic, ""},
    {"SR_BagPile", 1, Material::Fabric, ""},
    {"SR_Crates", 1, Material::Plastic, ""},
    {"SR_GasCage", 1, Material::Steel, ""},
    {"SR_Bollard", 1, Material::Steel, ""},
    {"SR_PotGroup", 1, Material::Fabric, ""},
    {"SR_Scooter", 1, Material::Steel, ""},
};

// Faded tropical render and paint (linear RGB albedo, so pastel paint stays near 0.3-0.55): mint, salmon, sun-bleached yellow, powder blue, lilac, sea green,
// ochre, cream, pale pink, grey-white, terracotta, teal.
const float kSrPalette[kPaletteSize][3] = {
    {0.34f, 0.46f, 0.38f}, {0.53f, 0.34f, 0.28f}, {0.56f, 0.50f, 0.30f}, {0.34f, 0.42f, 0.51f},
    {0.42f, 0.37f, 0.48f}, {0.26f, 0.41f, 0.37f}, {0.48f, 0.37f, 0.20f}, {0.56f, 0.53f, 0.46f},
    {0.55f, 0.41f, 0.41f}, {0.50f, 0.50f, 0.48f}, {0.43f, 0.25f, 0.19f}, {0.19f, 0.34f, 0.36f},
};

// Each pass draws from its own stream, so a change to one pass leaves the others' choices alone.
enum SrPass : uint64_t { kSrMass = 1, kSrFacade, kSrTrim, kSrClutter, kSrWear, kSrRow };

Rng srStream(uint64_t seed, uint64_t pass) { return Rng(splitMix64(seed ^ (pass * 0x9E3779B97F4A7C15ULL)), pass); }

int srRange(Rng& rng, int lo, int hi) {  // inclusive
    return hi <= lo ? lo : lo + static_cast<int>(rng.below(static_cast<uint32_t>(hi - lo + 1)));
}

bool srChance(Rng& rng, float p) { return rng.unit() < p; }

// Wall faces sit 0.125 m out from the wall cell's centre line: the outside face of a perimeter cell.
constexpr float kSrHalfWall = 0.125f;
constexpr float kSrStorey = 3.0f;

// A builder that keeps the pieces and the building's facts.
class SrBuilder {
public:
    explicit SrBuilder(Building& b) : b_(b), w_(b.lot.width), d_(b.lot.depth), s_(b.lot.storeys) {}

    int add(Part part, int variant, Face face, int level, float x, float y, float z, int parent, uint8_t tint) {
        Piece p;
        p.part = part;
        p.variant = static_cast<uint8_t>(std::clamp(variant, 0, partVariants(part) - 1));
        p.face = face;
        p.level = static_cast<int16_t>(level);
        p.x = x;
        p.y = y;
        p.z = z;
        p.parent = parent;
        p.tint = tint;
        p.maxHp = partHitPoints(part);
        p.hp = p.maxHp;
        b_.pieces.push_back(p);
        return static_cast<int>(b_.pieces.size()) - 1;
    }

    // The point on a side's outside face, `along` metres along that side (left to right seen from outside).
    void facePoint(Face face, float along, int frontRow, float& x, float& y) const {
        const float fw = static_cast<float>(w_);
        const float fd = static_cast<float>(d_);
        switch (face) {
            case Face::Front: x = along; y = static_cast<float>(frontRow) + 0.5f - kSrHalfWall; break;
            case Face::Right: x = fw - 0.5f + kSrHalfWall; y = static_cast<float>(frontRow) + along; break;
            case Face::Back: x = fw - along; y = fd - 0.5f + kSrHalfWall; break;
            case Face::Left: x = 0.5f - kSrHalfWall; y = fd - along; break;
            case Face::Up: x = along; y = 0; break;
        }
    }

    Building& b_;
    int w_, d_, s_;
};

struct SrCell {
    Part part = Part::Wall;
    int variant = 0;
    bool window = false;
    bool balcony = false;
    int piece = -1;
};

// Upper-floor window columns over `n` inner cells: symmetric, chosen once per building so storeys line up.
std::vector<bool> srRhythm(int n, int style) {
    std::vector<bool> m(static_cast<size_t>(std::max(n, 0)), false);
    for (int i = 0; i < n; ++i) {
        const int k = std::min(i, n - 1 - i);  // distance from the nearer end
        switch (style) {
            case 0: m[static_cast<size_t>(i)] = (k % 2) == 1; break;           // wall, window, wall, window...
            case 1: m[static_cast<size_t>(i)] = (k % 3) != 0; break;           // pairs of windows
            case 2: m[static_cast<size_t>(i)] = k >= 1; break;                 // a band of windows
            default: m[static_cast<size_t>(i)] = (k % 2) == 0 && k > 0; break;  // sparse
        }
    }
    if (n > 0 && std::none_of(m.begin(), m.end(), [](bool v) { return v; })) {
        m[static_cast<size_t>(n / 2)] = true;
    }
    return m;
}

int srWeighted(Rng& rng, const float* weights, int count) {
    float total = 0;
    for (int i = 0; i < count; ++i) {
        total += weights[i];
    }
    float r = rng.unit() * total;
    for (int i = 0; i < count; ++i) {
        if (r < weights[i]) {
            return i;
        }
        r -= weights[i];
    }
    return count - 1;
}

// A wall look by grime: clean buildings mostly A, dirty ones B and C.
int srWallLook(Rng& rng, float grime) {
    const float wts[3] = {1.6f - 1.2f * grime, 0.3f + 1.2f * grime, 0.5f + 0.4f * grime};
    return srWeighted(rng, wts, 3);
}

}  // namespace

const char* partName(Part part) { return kSrParts[static_cast<int>(part)].name; }
int partVariants(Part part) { return kSrParts[static_cast<int>(part)].variants; }
Material partMaterial(Part part) { return kSrParts[static_cast<int>(part)].material; }
const char* partBaseDef(Part part) { return kSrParts[static_cast<int>(part)].baseDef; }

std::string meshName(Part part, int variant) {
    std::string s = partName(part);
    if (partVariants(part) > 1) {
        s += '_';
        s += static_cast<char>('A' + std::clamp(variant, 0, partVariants(part) - 1));
    }
    return s;
}

float partHitPoints(Part part, const HitPoints& hp) {
    const std::string base = partBaseDef(part);
    switch (partMaterial(part)) {
        case Material::Block:
        case Material::Concrete: return (base == "Door" ? hp.door : hp.wall) * hp.stuffFactor;
        case Material::Steel: return base == "Door" ? hp.door : hp.steel;
        case Material::Glass: return hp.glass;
        case Material::Timber: return hp.timber;
        case Material::Plastic: return hp.plastic;
        case Material::Fabric: return hp.fabric;
    }
    return hp.wall;
}

const float* paletteColour(int index) { return kSrPalette[((index % kPaletteSize) + kPaletteSize) % kPaletteSize]; }

Building generate(const Lot& lotIn, uint64_t seed, float grimeBias) {
    Building b;
    b.lot = lotIn;
    b.lot.width = std::clamp(b.lot.width, 6, 16);
    b.lot.depth = std::clamp(b.lot.depth, 8, 14);
    b.lot.storeys = std::clamp(b.lot.storeys, 2, 5);
    b.seed = seed;
    SrBuilder sb(b);
    const int w = sb.w_, d = sb.d_, s = sb.s_;
    const float fw = static_cast<float>(w), fd = static_cast<float>(d);

    // 1. Mass and wear facts (the wear pass picks the building's dirt and colours first: the facade uses them).
    Rng mass = srStream(seed, kSrMass);
    b.setback = (s >= 3 && srChance(mass, 0.35f)) ? srRange(mass, 2, 3) : 0;
    Rng wear = srStream(seed, kSrWear);
    b.grime = std::clamp(grimeBias + wear.range(-0.25f, 0.25f), 0.0f, 1.0f);
    b.tint = static_cast<uint8_t>(wear.below(kPaletteSize));
    b.trimTint = static_cast<uint8_t>(wear.below(kPaletteSize));
    std::vector<uint8_t> storeyTint(static_cast<size_t>(s), b.tint);
    for (int k = 1; k < s; ++k) {  // owners repaint their own floor
        if (srChance(wear, 0.22f)) {
            storeyTint[static_cast<size_t>(k)] = static_cast<uint8_t>(wear.below(kPaletteSize));
        }
    }
    const float g = b.grime;
    auto frontRow = [&](int level) { return (b.setback > 0 && level == s - 1) ? b.setback : 0; };

    // 2. Facades.
    Rng fac = srStream(seed, kSrFacade);
    const bool stairLeft = srChance(fac, 0.5f);
    const int inner = w - 2;
    const int rhythmStyle = static_cast<int>(fac.below(4));
    const std::vector<bool> frontWin = srRhythm(inner, rhythmStyle);
    const std::vector<bool> backWin = srRhythm(inner, 3);
    const std::vector<bool> sideWin = srRhythm(d - 2, 3);
    const int windowLook = srChance(fac, 0.5f) ? 0 : 1;  // the building's usual window: sash or louvre
    // Balcony columns: one or two symmetric window columns.
    std::vector<bool> balconyCol(static_cast<size_t>(std::max(inner, 0)), false);
    if (srChance(fac, 0.6f)) {
        std::vector<int> cols;
        for (int i = 0; i < inner; ++i) {
            if (frontWin[static_cast<size_t>(i)] && i <= (inner - 1) / 2) {
                cols.push_back(i);
            }
        }
        if (!cols.empty()) {
            const int c = cols[fac.below(static_cast<uint32_t>(cols.size()))];
            balconyCol[static_cast<size_t>(c)] = true;
            balconyCol[static_cast<size_t>(inner - 1 - c)] = true;
        }
    }
    const bool cagedBalconies = srChance(fac, 0.3f + 0.4f * g);

    // Ground floor front: stair door at one end, shops of 2-4 cells in the rest.
    const int stairCell = stairLeft ? 1 : w - 2;
    std::vector<int> shopOf(static_cast<size_t>(w), -1);
    std::vector<int> shopLook;
    {
        int i = 1;
        int shop = 0;
        while (i <= w - 2) {
            if (i == stairCell) {
                ++i;
                continue;
            }
            int len = srRange(fac, 2, 4);
            int run = 0;
            while (run < len && i + run <= w - 2 && i + run != stairCell) {
                ++run;
            }
            const float wts[3] = {0.9f - 0.4f * g, 0.5f + 0.6f * g, 0.5f};  // up, shut, stall
            shopLook.push_back(srWeighted(fac, wts, 3));
            for (int k = 0; k < run; ++k) {
                shopOf[static_cast<size_t>(i + k)] = shop;
            }
            ++shop;
            i += run;
        }
    }
    const int backDoorCell = srRange(fac, 1, w - 2);

    // Lay the shell, storey by storey. wallAt[level][face][i] keeps the piece index of each perimeter cell.
    struct SrFaceCells {
        std::vector<int> cells[4];
    };
    std::vector<SrFaceCells> wallAt(static_cast<size_t>(s));
    std::vector<std::vector<int>> frontWinPiece(static_cast<size_t>(s), std::vector<int>(static_cast<size_t>(w), -1));
    std::vector<std::vector<int>> backWinPiece(static_cast<size_t>(s), std::vector<int>(static_cast<size_t>(w), -1));
    for (int k = 0; k < s; ++k) {
        const float z = kSrStorey * static_cast<float>(k);
        const int fr = frontRow(k);
        const uint8_t tint = storeyTint[static_cast<size_t>(k)];
        const bool top = k == s - 1;
        auto windowLookAt = [&](Rng& rng) {
            const float bricked = 0.04f + 0.12f * g + (top ? 0.1f : 0.0f);
            if (srChance(rng, bricked)) {
                return 2;
            }
            return srChance(rng, 0.8f) ? windowLook : 1 - windowLook;
        };
        // Corners (yaw by face: Front = front-left, Right = front-right, Back = back-right, Left = back-left).
        sb.add(Part::Corner, srChance(fac, g) ? 1 : 0, Face::Front, k, 0.5f, static_cast<float>(fr) + 0.5f, z, -1, tint);
        sb.add(Part::Corner, srChance(fac, g) ? 1 : 0, Face::Right, k, fw - 0.5f, static_cast<float>(fr) + 0.5f, z, -1, tint);
        sb.add(Part::Corner, srChance(fac, g) ? 1 : 0, Face::Back, k, fw - 0.5f, fd - 0.5f, z, -1, tint);
        sb.add(Part::Corner, srChance(fac, g) ? 1 : 0, Face::Left, k, 0.5f, fd - 0.5f, z, -1, tint);
        // Front.
        auto& front = wallAt[static_cast<size_t>(k)].cells[0];
        front.assign(static_cast<size_t>(w), -1);
        for (int i = 1; i <= w - 2; ++i) {
            const float x = static_cast<float>(i) + 0.5f;
            const float y = static_cast<float>(fr) + 0.5f;
            int idx;
            if (k == 0) {
                if (i == stairCell) {
                    idx = sb.add(Part::DoorStair, 0, Face::Front, k, x, y, z, -1, b.trimTint);
                } else {
                    idx = sb.add(Part::Shop, shopLook[static_cast<size_t>(shopOf[static_cast<size_t>(i)])], Face::Front, k, x,
                                 y, z, -1, b.trimTint);
                }
            } else if (frontWin[static_cast<size_t>(i - 1)]) {
                idx = sb.add(Part::Window, windowLookAt(fac), Face::Front, k, x, y, z, -1, tint);
                frontWinPiece[static_cast<size_t>(k)][static_cast<size_t>(i)] = idx;
            } else {
                idx = sb.add(Part::Wall, srWallLook(fac, g), Face::Front, k, x, y, z, -1, tint);
            }
            front[static_cast<size_t>(i)] = idx;
        }
        // Back.
        auto& back = wallAt[static_cast<size_t>(k)].cells[2];
        back.assign(static_cast<size_t>(w), -1);
        for (int i = 1; i <= w - 2; ++i) {
            const float x = static_cast<float>(i) + 0.5f;
            const float y = fd - 0.5f;
            int idx;
            if (k == 0) {
                idx = i == backDoorCell ? sb.add(Part::DoorBack, 0, Face::Back, k, x, y, z, -1, b.trimTint)
                                        : sb.add(Part::Plinth, srChance(fac, 0.5f) ? 1 : 0, Face::Back, k, x, y, z, -1, tint);
            } else if (backWin[static_cast<size_t>(i - 1)]) {
                idx = sb.add(Part::Window, windowLookAt(fac), Face::Back, k, x, y, z, -1, tint);
                backWinPiece[static_cast<size_t>(k)][static_cast<size_t>(i)] = idx;
            } else {
                idx = sb.add(Part::Wall, srWallLook(fac, g), Face::Back, k, x, y, z, -1, tint);
            }
            back[static_cast<size_t>(i)] = idx;
        }
        // Sides: windows where the side is open, a party wall where it touches a neighbour.
        for (int side = 0; side < 2; ++side) {
            const bool open = side == 0 ? b.lot.openLeft : b.lot.openRight;
            const Face face = side == 0 ? Face::Left : Face::Right;
            auto& cells = wallAt[static_cast<size_t>(k)].cells[side == 0 ? 3 : 1];
            cells.assign(static_cast<size_t>(d), -1);
            for (int j = fr + 1; j <= d - 2; ++j) {
                const float x = side == 0 ? 0.5f : fw - 0.5f;
                const float y = static_cast<float>(j) + 0.5f;
                int idx;
                if (!open) {
                    idx = sb.add(Part::PartyWall, 0, face, k, x, y, z, -1, tint);
                } else if (k == 0) {
                    idx = sb.add(Part::Plinth, srChance(fac, 0.5f) ? 1 : 0, face, k, x, y, z, -1, tint);
                } else if (sideWin[static_cast<size_t>(j - 1)]) {
                    idx = sb.add(Part::Window, windowLookAt(fac), face, k, x, y, z, -1, tint);
                } else {
                    idx = sb.add(Part::Wall, srWallLook(fac, g), face, k, x, y, z, -1, tint);
                }
                cells[static_cast<size_t>(j)] = idx;
            }
        }
        // Floor slabs over the storey below (inner cells).
        if (k > 0) {
            for (int j = fr + 1; j <= d - 2; ++j) {
                for (int i = 1; i <= w - 2; ++i) {
                    sb.add(Part::Slab, 0, Face::Up, k, static_cast<float>(i) + 0.5f, static_cast<float>(j) + 0.5f, z, -1, 0);
                }
            }
        }
    }

    // 3. Trim.
    Rng trim = srStream(seed, kSrTrim);
    const int sillLook = static_cast<int>(trim.below(3));  // 0 concrete, 1 flower box, 2 none
    const float grilleChance = 0.15f + 0.5f * g;
    const int grilleLook = srChance(trim, 0.6f) ? 0 : 1;
    auto dressWindow = [&](int idx, Face face, float along, int k, int fr, bool allowGrille) {
        const Piece wp = b.pieces[static_cast<size_t>(idx)];
        if (wp.variant == 2) {
            return;  // bricked up
        }
        float x, y;
        sb.facePoint(face, along, fr, x, y);
        const float zs = kSrStorey * static_cast<float>(k) + 0.9f;
        if (sillLook < 2) {
            sb.add(Part::Sill, sillLook, face, k, x, y, zs, idx, sillLook == 1 ? b.trimTint : wp.tint);
        }
        if (allowGrille && srChance(trim, k == 1 ? grilleChance + 0.2f : grilleChance)) {
            sb.add(Part::Grille, srChance(trim, 0.8f) ? grilleLook : 1 - grilleLook, face, k, x, y, zs, idx, b.trimTint);
        }
    };
    for (int k = 1; k < s; ++k) {
        const int fr = frontRow(k);
        for (int i = 1; i <= w - 2; ++i) {
            const int widx = frontWinPiece[static_cast<size_t>(k)][static_cast<size_t>(i)];
            if (widx < 0) {
                continue;
            }
            const float along = static_cast<float>(i) + 0.5f;
            const bool balc = balconyCol[static_cast<size_t>(i - 1)] && fr == 0 &&
                              b.pieces[static_cast<size_t>(widx)].variant != 2;
            if (balc) {
                float x, y;
                sb.facePoint(Face::Front, along, fr, x, y);
                sb.add(Part::Balcony, cagedBalconies ? 1 : 0, Face::Front, k, x, y, kSrStorey * static_cast<float>(k), widx,
                       b.trimTint);
            } else {
                dressWindow(widx, Face::Front, along, k, fr, true);
            }
            const int bidx = backWinPiece[static_cast<size_t>(k)][static_cast<size_t>(i)];
            if (bidx >= 0) {
                dressWindow(bidx, Face::Back, fw - along, k, 0, true);
            }
        }
    }
    // Setback terrace: the storey below's roof in front of the top storey, with parapets round its open edges.
    if (b.setback > 0) {
        const int k = s - 1;
        const float z = kSrStorey * static_cast<float>(k);
        const uint8_t tint = storeyTint[static_cast<size_t>(k - 1)];
        for (int j = 0; j < b.setback; ++j) {
            const float y = static_cast<float>(j) + 0.5f;
            for (int i = 1; i <= w - 2; ++i) {
                const float x = static_cast<float>(i) + 0.5f;
                if (j == 0) {
                    sb.add(Part::Parapet, srChance(trim, g * 0.6f) ? 1 : 0, Face::Front, k, x, y, z, -1, tint);
                } else {
                    sb.add(Part::Slab, 0, Face::Up, k, x, y, z, -1, 0);
                    sb.add(Part::Roof, srChance(trim, g) ? 1 : 0, Face::Up, k, x, y, z, -1, 0);
                }
            }
            if (j > 0) {
                sb.add(Part::Parapet, 0, Face::Left, k, 0.5f, y, z, -1, tint);
                sb.add(Part::Parapet, 0, Face::Right, k, fw - 0.5f, y, z, -1, tint);
            }
        }
        sb.add(Part::ParapetCorner, 0, Face::Front, k, 0.5f, 0.5f, z, -1, tint);
        sb.add(Part::ParapetCorner, 0, Face::Right, k, fw - 0.5f, 0.5f, z, -1, tint);
    }
    // Roof: slab and membrane on the inner cells, parapets round the edge, corner caps.
    const float roofZ = kSrStorey * static_cast<float>(s);
    const int roofFront = frontRow(s - 1);
    const bool backEaves = srChance(trim, 0.4f);  // the back drains to a gutter instead of a parapet
    for (int j = roofFront + 1; j <= d - 2; ++j) {
        for (int i = 1; i <= w - 2; ++i) {
            const float x = static_cast<float>(i) + 0.5f, y = static_cast<float>(j) + 0.5f;
            sb.add(Part::Slab, 0, Face::Up, s, x, y, roofZ, -1, 0);
            sb.add(Part::Roof, srChance(trim, 0.2f + 0.6f * g) ? 1 : 0, Face::Up, s, x, y, roofZ, -1, 0);
        }
    }
    const uint8_t topTint = storeyTint[static_cast<size_t>(s - 1)];
    for (int i = 1; i <= w - 2; ++i) {
        const float x = static_cast<float>(i) + 0.5f;
        sb.add(Part::Parapet, srChance(trim, g * 0.6f) ? 1 : 0, Face::Front, s, x, static_cast<float>(roofFront) + 0.5f, roofZ,
               wallAt[static_cast<size_t>(s - 1)].cells[0][static_cast<size_t>(i)], topTint);
        if (!backEaves) {
            sb.add(Part::Parapet, srChance(trim, g * 0.6f) ? 1 : 0, Face::Back, s, x, fd - 0.5f, roofZ,
                   wallAt[static_cast<size_t>(s - 1)].cells[2][static_cast<size_t>(i)], topTint);
        }
    }
    for (int j = roofFront + 1; j <= d - 2; ++j) {
        const float y = static_cast<float>(j) + 0.5f;
        sb.add(Part::Parapet, 0, Face::Left, s, 0.5f, y, roofZ, wallAt[static_cast<size_t>(s - 1)].cells[3][static_cast<size_t>(j)],
               topTint);
        sb.add(Part::Parapet, 0, Face::Right, s, fw - 0.5f, y, roofZ,
               wallAt[static_cast<size_t>(s - 1)].cells[1][static_cast<size_t>(j)], topTint);
    }
    sb.add(Part::ParapetCorner, 0, Face::Front, s, 0.5f, static_cast<float>(roofFront) + 0.5f, roofZ, -1, topTint);
    sb.add(Part::ParapetCorner, 0, Face::Right, s, fw - 0.5f, static_cast<float>(roofFront) + 0.5f, roofZ, -1, topTint);
    if (!backEaves) {
        sb.add(Part::ParapetCorner, 0, Face::Back, s, fw - 0.5f, fd - 0.5f, roofZ, -1, topTint);
        sb.add(Part::ParapetCorner, 0, Face::Left, s, 0.5f, fd - 0.5f, roofZ, -1, topTint);
    } else {
        // Eaves gutter along the back with an outlet at one end and a downpipe to the yard.
        float x, y;
        for (int i = 1; i <= w - 2; ++i) {
            sb.facePoint(Face::Back, static_cast<float>(i) + 0.5f, 0, x, y);
            sb.add(Part::Gutter, 0, Face::Back, s, x, y, roofZ, wallAt[static_cast<size_t>(s - 1)].cells[2][static_cast<size_t>(i)], 0);
        }
        sb.facePoint(Face::Back, 1.1f, 0, x, y);
        sb.add(Part::GutterOutlet, 0, Face::Back, s, x, y, roofZ, -1, 0);
        sb.add(Part::DownpipeShoe, 0, Face::Back, 0, x, y, 0.0f, -1, b.trimTint);
        for (int k = 0; k < s; ++k) {
            sb.add(Part::Downpipe, 0, Face::Back, k, x, y, 1.0f + kSrStorey * static_cast<float>(k), -1, b.trimTint);
        }
    }
    // Front rainwater: a hopper through the parapet and a downpipe beside the corner the stair is not at.
    if (b.setback == 0) {
        float x, y;
        sb.facePoint(Face::Front, stairLeft ? fw - 0.9f : 0.9f, 0, x, y);
        sb.add(Part::GutterOutlet, 0, Face::Front, s, x, y, roofZ, -1, 0);
        sb.add(Part::DownpipeShoe, 0, Face::Front, 0, x, y, 0.0f, -1, b.trimTint);
        for (int k = 0; k < s; ++k) {
            sb.add(Part::Downpipe, 0, Face::Front, k, x, y, 1.0f + kSrStorey * static_cast<float>(k), -1, b.trimTint);
        }
    }

    // 4. Clutter.
    Rng clu = srStream(seed, kSrClutter);
    // Sign bands over every shop cell (one look per shop), blade signs at some shops' ends.
    {
        float x, y;
        int lastShop = -1;
        int bandLook = 0;
        bool bandMissing = false;
        for (int i = 1; i <= w - 2; ++i) {
            const int shop = shopOf[static_cast<size_t>(i)];
            if (shop < 0) {
                continue;
            }
            if (shop != lastShop) {
                lastShop = shop;
                bandLook = srChance(clu, 0.3f + 0.5f * g) ? 1 : 0;
                bandMissing = srChance(clu, 0.1f);
                if (srChance(clu, 0.45f) && s > 1) {
                    sb.facePoint(Face::Front, static_cast<float>(i) + 0.15f, 0, x, y);
                    const int host = wallAt[1].cells[0][static_cast<size_t>(i)];
                    // Draw tint first to preserve the original GCC survey on all compilers.
                    const auto bladeTint = static_cast<uint8_t>(clu.below(kPaletteSize));
                    sb.add(Part::Blade, srChance(clu, 0.5f) ? 0 : 1, Face::Front, 1, x, y, kSrStorey + 0.4f, host,
                           bladeTint);
                }
            }
            if (!bandMissing) {
                sb.facePoint(Face::Front, static_cast<float>(i) + 0.5f, 0, x, y);
                sb.add(Part::SignBand, bandLook, Face::Front, 0, x, y, 2.85f, wallAt[0].cells[0][static_cast<size_t>(i)],
                       static_cast<uint8_t>((b.trimTint + shop * 5) % kPaletteSize));
            }
        }
    }
    // AC units: on plain wall cells of the front and back, a few in windows.
    for (int k = 1; k < s; ++k) {
        for (int face = 0; face < 3; face += 2) {
            const Face f = static_cast<Face>(face);
            const int fr = face == 0 ? frontRow(k) : 0;
            for (int i = 1; i <= w - 2; ++i) {
                const int idx = wallAt[static_cast<size_t>(k)].cells[face][static_cast<size_t>(i)];
                if (idx < 0) {
                    continue;
                }
                const Piece wp = b.pieces[static_cast<size_t>(idx)];
                const float along = face == 0 ? static_cast<float>(i) + 0.5f : fw - (static_cast<float>(i) + 0.5f);
                float x, y;
                sb.facePoint(f, along, fr, x, y);
                if (wp.part == Part::Wall && srChance(clu, face == 0 ? 0.35f : 0.5f)) {
                    const float height = srChance(clu, 0.5f) ? 1.9f : 0.3f;
                    sb.add(Part::AC, srChance(clu, 0.3f + 0.5f * g) ? 1 : 0, f, k, x, y,
                           kSrStorey * static_cast<float>(k) + height, idx, 0);
                } else if (wp.part == Part::Window && wp.variant != 2 && srChance(clu, 0.07f)) {
                    sb.add(Part::ACWindow, 0, f, k, x, y, kSrStorey * static_cast<float>(k) + 0.9f, idx, 0);
                }
            }
        }
    }
    // Cables: a bundle along the front at the first-floor line, dropping to a meter bank by the stair door.
    if (s > 1) {
        float x, y;
        for (int i = 0; i < w; ++i) {
            sb.facePoint(Face::Front, static_cast<float>(i) + 0.5f, 0, x, y);
            sb.add(Part::CableRun, 0, Face::Front, 1, x, y - 0.12f, kSrStorey + 0.15f, -1, 0);
        }
        const float dropAt = static_cast<float>(stairCell) + (stairLeft ? 0.85f : 0.15f);
        sb.facePoint(Face::Front, dropAt, 0, x, y);
        sb.add(Part::CableDrop, 0, Face::Front, 0, x, y, 0.0f, wallAt[0].cells[0][static_cast<size_t>(stairCell)], 0);
        sb.facePoint(Face::Back, fw - (static_cast<float>(backDoorCell) + (backDoorCell + 2 <= w - 2 ? 1.5f : -0.5f)), 0, x, y);
        sb.add(Part::MeterBank, 0, Face::Back, 0, x, y, 0.6f, -1, b.trimTint);
        for (int i = 1; i <= w - 2; ++i) {  // water pipes along the back at 2.4 m
            sb.facePoint(Face::Back, static_cast<float>(i) + 0.5f, 0, x, y);
            sb.add(Part::PipeRun, 0, Face::Back, 0, x, y, 2.4f, wallAt[0].cells[2][static_cast<size_t>(i)], 0);
        }
    }
    // Roof clutter: stair hut over the stair, tanks, aerials, on free roof cells.
    {
        const int rw = w;
        std::vector<char> used(static_cast<size_t>(rw * d), 0);
        auto freeRect = [&](int x0, int y0, int sx, int sy) {
            if (x0 < 1 || y0 < roofFront + 1 || x0 + sx > w - 1 || y0 + sy > d - 1) {
                return false;
            }
            for (int yy = y0; yy < y0 + sy; ++yy) {
                for (int xx = x0; xx < x0 + sx; ++xx) {
                    if (used[static_cast<size_t>(yy * rw + xx)]) {
                        return false;
                    }
                }
            }
            for (int yy = y0; yy < y0 + sy; ++yy) {
                for (int xx = x0; xx < x0 + sx; ++xx) {
                    used[static_cast<size_t>(yy * rw + xx)] = 1;
                }
            }
            return true;
        };
        const int hx = stairLeft ? 1 : w - 3;
        const int hy = std::max(roofFront + 1, d / 2 - 1);
        if (freeRect(hx, hy, 2, 3)) {
            sb.add(Part::RoofHut, 0, Face::Up, s, static_cast<float>(hx) + 1.0f, static_cast<float>(hy) + 1.5f, roofZ, -1,
                   topTint);
        }
        const int tanks = srRange(clu, 1, w >= 10 ? 3 : 2);
        for (int t = 0, tries = 0; t < tanks && tries < 40; ++tries) {
            const int tx = srRange(clu, 1, w - 3), ty = srRange(clu, roofFront + 1, d - 3);
            if (freeRect(tx, ty, 2, 2)) {
                sb.add(Part::WaterTank, 0, Face::Up, s, static_cast<float>(tx) + 1.0f, static_cast<float>(ty) + 1.0f, roofZ, -1, 0);
                ++t;
            }
        }
        const int aerials = srRange(clu, 0, 3);
        for (int a = 0, tries = 0; a < aerials && tries < 40; ++tries) {
            const int ax = srRange(clu, 1, w - 2), ay = srRange(clu, roofFront + 1, d - 2);
            if (freeRect(ax, ay, 1, 1)) {
                sb.add(Part::Aerial, 0, Face::Up, s, static_cast<float>(ax) + 0.5f, static_cast<float>(ay) + 0.5f, roofZ, -1, 0);
                ++a;
            }
        }
    }
    // Street props: on the pavement in front (y < 0) and in the back yard (y > depth). One prop per metre strip.
    {
        std::vector<char> frontUsed(static_cast<size_t>(w), 0), backUsed(static_cast<size_t>(w), 0);
        auto put = [&](std::vector<char>& used, int at, Part part, int variant, Face face, float y) {
            if (at < 0 || at >= w || used[static_cast<size_t>(at)]) {
                return;
            }
            used[static_cast<size_t>(at)] = 1;
            sb.add(part, variant, face, 0, static_cast<float>(at) + 0.5f, y, 0.0f, -1,
                   static_cast<uint8_t>(clu.below(kPaletteSize)));
        };
        put(frontUsed, stairLeft ? 0 : w - 1, Part::Bin, 0, Face::Front, -0.7f);
        if (srChance(clu, 0.3f + 0.6f * g)) {
            put(frontUsed, stairLeft ? 0 : w - 1, Part::BagPile, 0, Face::Front, -0.9f);
            put(frontUsed, stairLeft ? w - 1 : 0, Part::BagPile, 0, Face::Front, -0.9f);
        }
        for (int i = 1; i <= w - 2; ++i) {
            const int shop = shopOf[static_cast<size_t>(i)];
            if (shop >= 0 && shopLook[static_cast<size_t>(shop)] != 1 && srChance(clu, 0.35f)) {
                put(frontUsed, i, Part::Crates, 0, Face::Front, -0.6f);
            } else if (srChance(clu, 0.12f)) {
                put(frontUsed, i, Part::Scooter, 0, Face::Right, -1.8f);
            } else if (srChance(clu, 0.08f)) {
                put(frontUsed, i, Part::PotGroup, 0, Face::Front, -0.45f);
            }
        }
        if (b.lot.openLeft) {
            put(frontUsed, 0, Part::Bollard, 0, Face::Front, -2.2f);
        }
        if (b.lot.openRight) {
            put(frontUsed, w - 1, Part::Bollard, 0, Face::Front, -2.2f);
        }
        put(backUsed, backDoorCell + (backDoorCell + 2 < w ? 2 : -2), Part::Bin, 1, Face::Back, fd + 0.8f);
        if (srChance(clu, 0.6f)) {
            put(backUsed, backDoorCell + (backDoorCell - 2 >= 0 ? -2 : 3), Part::GasCage, 0, Face::Back, fd + 0.5f);
        }
        if (srChance(clu, 0.5f + 0.4f * g)) {
            put(backUsed, srRange(clu, 0, w - 1), Part::BagPile, 0, Face::Back, fd + 0.9f);
        }
    }
    return b;
}

std::vector<Building> generateRow(const RowSpec& spec, uint64_t seed) {
    std::vector<Building> row;
    Rng rng = srStream(seed, kSrRow);
    float x = 0;
    const int lots = std::max(spec.lots, 1);
    for (int n = 0; n < lots; ++n) {
        Lot lot;
        lot.width = srRange(rng, spec.minWidth, spec.maxWidth);
        lot.depth = srRange(rng, spec.minDepth, spec.maxDepth);
        lot.storeys = srRange(rng, spec.minStoreys, spec.maxStoreys);
        lot.openLeft = n == 0 && spec.openLeftEnd;
        lot.openRight = n == lots - 1 && spec.openRightEnd;
        Building b = generate(lot, splitMix64(seed + static_cast<uint64_t>(n) + 1), spec.grime);
        b.originX = x;
        x += static_cast<float>(b.lot.width);
        row.push_back(std::move(b));
    }
    return row;
}

std::vector<uint32_t> hit(Building& b, uint32_t piece, float amount) {
    std::vector<uint32_t> broken;
    if (piece >= b.pieces.size() || b.pieces[piece].hp <= 0 || amount <= 0) {
        return broken;
    }
    Piece& p = b.pieces[piece];
    p.hp = std::max(0.0f, p.hp - amount);
    if (p.hp > 0) {
        return broken;
    }
    // Break it and, in turn, everything hanging on anything broken (children come after their parent in the list).
    broken.push_back(piece);
    for (size_t i = piece + 1; i < b.pieces.size(); ++i) {
        Piece& c = b.pieces[i];
        if (c.parent < 0 || c.hp <= 0) {
            continue;
        }
        if (std::find(broken.begin(), broken.end(), static_cast<uint32_t>(c.parent)) != broken.end()) {
            c.hp = 0;
            broken.push_back(static_cast<uint32_t>(i));
        }
    }
    return broken;
}

std::vector<Damage> damageList(const Building& b) {
    std::vector<Damage> out;
    for (size_t i = 0; i < b.pieces.size(); ++i) {
        if (b.pieces[i].hp < b.pieces[i].maxHp) {
            out.push_back(Damage{static_cast<uint32_t>(i), b.pieces[i].hp});
        }
    }
    return out;
}

void restoreDamage(Building& b, const std::vector<Damage>& damage) {
    for (const Damage& dmg : damage) {
        if (dmg.piece < b.pieces.size()) {
            b.pieces[dmg.piece].hp = std::clamp(dmg.hp, 0.0f, b.pieces[dmg.piece].maxHp);
        }
    }
}

std::string toJson(const std::vector<Building>& row) {
    std::string out = "{\"buildings\":[";
    char buf[512];
    for (size_t bi = 0; bi < row.size(); ++bi) {
        const Building& b = row[bi];
        std::snprintf(buf, sizeof(buf),
                      "%s{\"seed\":%llu,\"originX\":%.3f,\"width\":%d,\"depth\":%d,\"storeys\":%d,\"setback\":%d,\"grime\":%.3f,"
                      "\"pieces\":[",
                      bi ? "," : "", static_cast<unsigned long long>(b.seed), static_cast<double>(b.originX), b.lot.width,
                      b.lot.depth, b.lot.storeys, b.setback, static_cast<double>(b.grime));
        out += buf;
        for (size_t i = 0; i < b.pieces.size(); ++i) {
            const Piece& p = b.pieces[i];
            const float* c = paletteColour(p.tint);
            const int yaw = p.face == Face::Up ? 0 : static_cast<int>(p.face) * 90;
            std::snprintf(buf, sizeof(buf),
                          "%s{\"mesh\":\"%s\",\"part\":\"%s\",\"level\":%d,\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,\"yaw\":%d,"
                          "\"tint\":[%.3f,%.3f,%.3f],\"hp\":%.1f,\"maxHp\":%.1f,\"parent\":%d}",
                          i ? "," : "", meshName(p.part, p.variant).c_str(), partName(p.part), p.level,
                          static_cast<double>(b.originX + p.x), static_cast<double>(p.y), static_cast<double>(p.z), yaw,
                          static_cast<double>(c[0]), static_cast<double>(c[1]), static_cast<double>(c[2]),
                          static_cast<double>(p.hp), static_cast<double>(p.maxHp), p.parent);
            out += buf;
        }
        out += "]}";
    }
    out += "]}";
    return out;
}

}  // namespace shoprow
}  // namespace colony
