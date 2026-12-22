#include "ColonySim/BuildStages.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {
namespace stages {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kStagesTallM = 2.4f;      // from this height on a builder needs scaffolding
constexpr float kStagesPlatformM = 2.05f;
constexpr float kStagesMemberM = 0.09f;

const char* const kStagesNames[kPieces] = {
    "Stake", "Line", "PileTimber", "PileSteel", "PileStone", "PileParts", "SillTimber", "SillSteel", "SillMasonry", "ArmTimber",
    "ArmSteel", "ArmMasonry", "JoistTimber", "JoistSteel", "PostTimber", "PostSteel", "RailTimber", "RailSteel", "Base", "Scaffold",
    "Ladder", "CableCoil", "Toolbox", "OffcutsTimber", "OffcutsSteel", "OffcutsStone", "Dust"};

struct StagesSide {
    int bit;
    float nx, ny;  // outwards
    float yaw;     // turns a piece's +y outwards
};
constexpr StagesSide kStagesSides[4] = {{kNorth, 0.0f, 1.0f, 0.0f}, {kEast, 1.0f, 0.0f, -90.0f}, {kSouth, 0.0f, -1.0f, 180.0f}, {kWest, -1.0f, 0.0f, 90.0f}};

float stagesUnit(uint32_t seed, uint32_t salt) {
    uint32_t h = seed * 2654435761u + salt * 40503u + 0x9E3779B9u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    h *= 3266489917u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFu) / 65535.0f;
}

template <typename T>
T stagesPick(Kind kind, T timber, T steel, T masonry) {
    return kind == Kind::Timber ? timber : (kind == Kind::Steel ? steel : masonry);
}

struct StagesYard {
    const Subject& s;
    std::vector<Placed>& out;
    float hx;
    float hy;

    // A place `out` metres outside a side and `along` metres along it (to the left seen from outside).
    Placed& beside(const StagesSide& side, Piece piece, float away, float along) {
        Placed p;
        p.piece = piece;
        const float reachX = s.shape == Shape::Wall ? 0.13f : hx;
        const float reachY = s.shape == Shape::Wall ? 0.13f : hy;
        p.x = side.nx * (reachX + away) + side.ny * along;
        p.y = side.ny * (reachY + away) - side.nx * along;
        p.yaw = side.yaw;
        out.push_back(p);
        return out.back();
    }
};

// The free sides, the longest first; a wall's are only the two along its run.
std::vector<StagesSide> stagesFree(const Subject& s) {
    std::vector<StagesSide> sides;
    const bool alongX = (s.arms & (kEast | kWest)) != 0;
    const bool alongY = (s.arms & (kNorth | kSouth)) != 0;
    for (const StagesSide& side : kStagesSides) {
        const bool faces = side.nx == 0.0f ? (alongX || !alongY) : (alongY || !alongX);
        if ((s.freeSides & side.bit) != 0 && (s.shape != Shape::Wall || (faces && (s.arms & side.bit) == 0))) {
            sides.push_back(side);
        }
    }
    std::stable_sort(sides.begin(), sides.end(), [&s](const StagesSide& a, const StagesSide& b) {
        return (a.nx == 0.0f ? s.sizeX : s.sizeY) > (b.nx == 0.0f ? s.sizeX : s.sizeY);
    });
    return sides;
}

void stagesMarks(StagesYard& yard) {
    const Subject& s = yard.s;
    const auto stake = [&yard](float x, float y) {
        Placed p;
        p.piece = Piece::Stake;
        p.x = x;
        p.y = y;
        p.yaw = stagesUnit(yard.s.seed, static_cast<uint32_t>(yard.out.size())) * 40.0f - 20.0f;
        yard.out.push_back(p);
    };
    const auto line = [&yard](float x, float y, float yaw, float length) {
        Placed p;
        p.piece = Piece::Line;
        p.x = x;
        p.y = y;
        p.yaw = yaw;
        p.sx = length;
        yard.out.push_back(p);
    };
    if (s.shape == Shape::Wall) {
        // Two strings along the run, as far apart as the wall is thick and a hand over.
        const bool alongY = (s.arms & (kNorth | kSouth)) != 0 && (s.arms & (kEast | kWest)) == 0;
        for (const float side : {-0.18f, 0.18f}) {
            for (const float end : {-0.5f, 0.5f}) {
                stake(alongY ? side : end, alongY ? end : side);
            }
            line(alongY ? side : 0.0f, alongY ? 0.0f : side, alongY ? 90.0f : 0.0f, 1.0f);
        }
        return;
    }
    const float x = yard.hx - 0.06f;
    const float y = yard.hy - 0.06f;
    for (const float sy : {-1.0f, 1.0f}) {
        for (const float sx : {-1.0f, 1.0f}) {
            stake(sx * x, sy * y);
        }
        line(0.0f, sy * y, 0.0f, 2.0f * x);
    }
    line(-x, 0.0f, 90.0f, 2.0f * y);
    line(x, 0.0f, 90.0f, 2.0f * y);
}

void stagesFrame(StagesYard& yard, float share) {
    const Subject& s = yard.s;
    if (s.shape == Shape::Wall) {
        const Piece piece = share < 0.5f ? stagesPick(s.kind, Piece::SillTimber, Piece::SillSteel, Piece::SillMasonry)
                                         : stagesPick(s.kind, Piece::ArmTimber, Piece::ArmSteel, Piece::ArmMasonry);
        const int arms = (s.arms & 15) != 0 ? s.arms : kEast | kWest;
        for (const StagesSide& side : kStagesSides) {
            if ((arms & side.bit) == 0) {
                continue;
            }
            Placed p;
            p.piece = piece;
            p.yaw = side.bit == kEast ? 0.0f : side.bit == kNorth ? 90.0f : side.bit == kWest ? 180.0f : -90.0f;
            p.sz = piece == Piece::SillTimber || piece == Piece::SillSteel || piece == Piece::SillMasonry ? 1.0f : std::max(0.2f, s.height / 3.0f);
            yard.out.push_back(p);
        }
        return;
    }
    if (s.shape == Shape::Slab) {
        const int cells = s.sizeX * s.sizeY;
        const int laid = std::max(1, static_cast<int>(std::ceil(share * static_cast<float>(cells))));
        for (int i = 0; i < laid; ++i) {
            Placed p;
            p.piece = stagesPick(s.kind, Piece::JoistTimber, Piece::JoistSteel, Piece::JoistTimber);
            p.x = static_cast<float>(i % s.sizeX) + 0.5f - yard.hx;
            p.y = static_cast<float>(i / s.sizeX) + 0.5f - yard.hy;
            p.z = s.foot;
            yard.out.push_back(p);
        }
        return;
    }
    if (s.shape == Shape::Low) {
        return;
    }
    const float ground = s.foot + (s.machine ? 0.1f : 0.0f);
    if (s.machine) {
        for (int y = 0; y < s.sizeY; ++y) {
            for (int x = 0; x < s.sizeX; ++x) {
                Placed p;
                p.piece = Piece::Base;
                p.x = static_cast<float>(x) + 0.5f - yard.hx;
                p.y = static_cast<float>(y) + 0.5f - yard.hy;
                p.z = s.foot;
                yard.out.push_back(p);
            }
        }
    }
    if (s.ownFrame) {
        return;
    }
    // Posts at the corners and every 2 m or so between, a rail round the top, and half way up when it is tall.
    const float top = std::max(0.3f, s.height - (s.machine ? 0.1f : 0.0f)) * 0.94f;
    const float x = yard.hx - 0.12f;
    const float y = yard.hy - 0.12f;
    const Piece post = s.kind == Kind::Steel ? Piece::PostSteel : Piece::PostTimber;
    const Piece rail = s.kind == Kind::Steel ? Piece::RailSteel : Piece::RailTimber;
    const int spansX = std::max(1, (s.sizeX + 1) / 2);
    const int spansY = std::max(1, (s.sizeY + 1) / 2);
    if (share >= 0.4f || !s.machine) {
        for (int j = 0; j <= spansY; ++j) {
            for (int i = 0; i <= spansX; ++i) {
                if (i != 0 && i != spansX && j != 0 && j != spansY) {
                    continue;
                }
                Placed p;
                p.piece = post;
                p.x = -x + 2.0f * x * static_cast<float>(i) / static_cast<float>(spansX);
                p.y = -y + 2.0f * y * static_cast<float>(j) / static_cast<float>(spansY);
                p.z = ground;
                p.sz = top;
                yard.out.push_back(p);
            }
        }
    }
    const auto ring = [&](float z) {
        for (const float side : {-1.0f, 1.0f}) {
            Placed p;
            p.piece = rail;
            p.z = ground + z;
            p.y = side * y;
            p.sx = 2.0f * x;
            yard.out.push_back(p);
            p.y = 0.0f;
            p.x = side * x;
            p.yaw = 90.0f;
            p.sx = 2.0f * y;
            yard.out.push_back(p);
        }
    };
    if (share >= 0.6f && top > 1.4f) {
        ring(top * 0.5f);
    }
    if (share >= 0.8f) {
        ring(top - kStagesMemberM);
    }
}

}  // namespace

const char* pieceName(Piece piece) {
    const int i = static_cast<int>(piece);
    return i >= 0 && i < kPieces ? kStagesNames[i] : "";
}

float stepped(float work) {
    // The last step is only the finished thing: a frame at 99% still misses something.
    return std::floor(std::clamp(work, 0.0f, 1.0f) * static_cast<float>(kLookSteps) + 1.0e-4f) / static_cast<float>(kLookSteps);
}

Look lookOf(float materials, float work) {
    const float have = stepped(materials);
    const float done = stepped(work);
    Look look;
    if (work >= 1.0f) {
        look.stage = Stage::Done;
        look.frame = 1.0f;
        look.cover = 1.0f;
        return look;
    }
    // Before the first blow only the marks and the materials; from it on, frame.
    look.pile = std::clamp((materials > 0.0f ? std::max(have, 1.0f / static_cast<float>(kLookSteps)) : 0.0f) * (1.0f - done), 0.0f, 1.0f);
    if (work <= 0.0f) {
        return look;
    }
    look.frame = std::clamp((done + 1.0f / static_cast<float>(kLookSteps)) / kFrameShare, 0.0f, 1.0f);
    look.cover = std::clamp((done - kFrameShare) / (1.0f - kFrameShare), 0.0f, 1.0f);
    look.stage = look.cover > 0.0f ? Stage::Cover : Stage::Frame;
    return look;
}

Look takenDownLook(float taken) {
    if (taken <= 0.0f) {
        return lookOf(1.0f, 1.0f);
    }
    // Never quite the bare marks: the last of it goes with the last blow.
    return lookOf(1.0f, std::clamp(1.0f - taken, 0.01f, 0.999f));
}

Kind kindOf(const DefDatabase& defs, DefId mainMaterial) {
    if (!mainMaterial.valid()) {
        return Kind::Timber;
    }
    const Def& def = defs.get(mainMaterial);
    for (size_t i = 0; i < def.count("stuffProps.categories"); ++i) {
        const std::string category = def.textAt("stuffProps.categories", i);
        if (category == "Stony") {
            return Kind::Masonry;
        }
        if (category == "Woody" || category == "Fabric" || category == "Leathery") {
            return Kind::Timber;
        }
    }
    return Kind::Steel;
}

Shape shapeOf(const Def& def, float height) {
    if (def.has("visual.link") || def.text("thingClass") == "Building_Door") {
        return Shape::Wall;
    }
    if (def.flag("building.upperFloor") || def.flag("building.floorPlan") || height < 0.12f) {
        return Shape::Slab;
    }
    return height >= 0.75f || isMachine(def) ? Shape::Block : Shape::Low;
}

bool isMachine(const Def& def) {
    return def.has("power") || def.flag("interactionCell");
}

std::vector<Placed> dress(const Subject& subject, const Look& look) {
    std::vector<Placed> out;
    if (look.stage == Stage::Done) {
        return out;
    }
    StagesYard yard{subject, out, 0.5f * static_cast<float>(subject.sizeX), 0.5f * static_cast<float>(subject.sizeY)};
    const std::vector<StagesSide> sides = stagesFree(subject);
    const bool onGround = subject.foot < 0.5f;
    if (onGround && look.cover <= 0.0f) {
        stagesMarks(yard);
    }
    if (look.pile > 0.0f && onGround) {
        const Piece pile = stagesPick(subject.kind, Piece::PileTimber, Piece::PileSteel, Piece::PileStone);
        const float size = 0.55f + 0.45f * std::min(1.0f, look.pile);
        if (!sides.empty()) {
            // On the last free side, out of the way of the scaffolding on the first.
            const StagesSide& side = sides.back();
            const float half = 0.5f * static_cast<float>(side.nx == 0.0f ? subject.sizeX : subject.sizeY);
            Placed& p = yard.beside(side, pile, 0.3f, subject.shape == Shape::Wall ? 0.0f : 0.55f - half);
            p.yaw += stagesUnit(subject.seed, 1) * 12.0f - 6.0f;
            p.sy = size;
            p.sz = std::max(0.35f, look.pile);
            if (subject.machine && half >= 1.0f) {
                yard.beside(side, Piece::PileParts, 0.35f, half - 0.55f);
            }
        } else if (look.stage == Stage::Marked) {
            Placed p;
            p.piece = pile;
            p.sy = size;
            p.sz = std::max(0.35f, look.pile);
            out.push_back(p);
        }
    }
    if (look.frame > 0.0f && !(subject.ownFrame && (subject.shape == Shape::Wall || subject.shape == Shape::Slab))) {
        stagesFrame(yard, look.frame);
    }
    if (look.stage == Stage::Marked) {
        return out;
    }
    if (onGround && !sides.empty()) {
        const StagesSide& side = sides.front();
        const float half = 0.5f * static_cast<float>(side.nx == 0.0f ? subject.sizeX : subject.sizeY);
        const bool tall = subject.height >= kStagesTallM && (subject.shape == Shape::Wall || subject.shape == Shape::Block);
        if (tall && look.stage == Stage::Cover && look.cover > 0.15f) {
            // A bay a metre along the side; a second lift where the first platform still leaves the top out of reach.
            const int bays = std::max(1, static_cast<int>(std::lround(2.0f * half)));
            const int lifts = std::clamp(static_cast<int>(std::ceil((subject.height - 2.0f) / kStagesPlatformM)), 1, 4);
            for (int lift = 0; lift < lifts; ++lift) {
                for (int i = 0; i < bays; ++i) {
                    yard.beside(side, Piece::Scaffold, 0.05f, static_cast<float>(i) + 0.5f - half).z = static_cast<float>(lift) * kStagesPlatformM;
                }
            }
            if (subject.shape == Shape::Block || subject.seed % 3u == 0u) {
                yard.beside(side, Piece::Ladder, 1.45f, 0.3f - half);
            }
        }
        if (subject.shape != Shape::Wall || subject.seed % 4u == 0u) {
            Placed& box = yard.beside(side, Piece::Toolbox, 0.3f, half - 0.3f);
            box.yaw += stagesUnit(subject.seed, 2) * 60.0f - 30.0f;
        }
        if (subject.machine && look.cover > 0.4f) {
            Placed& coil = yard.beside(sides.back(), Piece::CableCoil, 0.35f, 0.0f);
            coil.yaw += stagesUnit(subject.seed, 3) * 360.0f;
        }
    }
    return out;
}

std::vector<Placed> leftovers(const Subject& subject, float age) {
    std::vector<Placed> out;
    if (age >= 1.0f || subject.foot >= 0.5f) {
        return out;
    }
    // Whole for the first half, then smaller and flatter until the ground is clean.
    const float left = std::clamp((1.0f - std::max(0.0f, age)) * 2.0f, 0.0f, 1.0f);
    StagesYard yard{subject, out, 0.5f * static_cast<float>(subject.sizeX), 0.5f * static_cast<float>(subject.sizeY)};
    uint32_t salt = 10;
    for (const StagesSide& side : stagesFree(subject)) {
        const float half = 0.5f * static_cast<float>(side.nx == 0.0f ? subject.sizeX : subject.sizeY);
        const float along = (stagesUnit(subject.seed, salt) - 0.5f) * std::max(0.3f, 2.0f * half - 0.6f);
        Placed& dust = yard.beside(side, Piece::Dust, 0.32f, along);
        dust.yaw = stagesUnit(subject.seed, salt + 1) * 360.0f;
        dust.sx = dust.sy = 0.4f + 0.6f * left;
        dust.sz = left;
        Placed& bits = yard.beside(side, stagesPick(subject.kind, Piece::OffcutsTimber, Piece::OffcutsSteel, Piece::OffcutsStone), 0.3f, -along);
        bits.yaw = stagesUnit(subject.seed, salt + 2) * 360.0f;
        bits.sx = bits.sy = bits.sz = left;
        salt += 3;
    }
    return out;
}

}  // namespace stages
}  // namespace colony
