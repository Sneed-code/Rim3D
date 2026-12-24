// Cloth (docs/design/cloth.md): the solver, the films, near and far, and the models' cloth.
#include "ColonySim/Cloth.h"
#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothPiece.h"
#include "ColonySim/ClothText.h"
#include "ColonySim/ClothVec.h"
#include "ColonySim/ClothDamageSum.h"
#include "ColonySim/ClothTorn.h"
#include "ColonySim/ClothWorn.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

using namespace colony::cloth;

#define CLOTH_REQUIRE(...)    \
    do {                      \
        CHECK((__VA_ARGS__)); \
        if (!(__VA_ARGS__)) { \
            return;           \
        }                     \
    } while (0)

namespace {

std::string clothText(const char* file) {
    std::ifstream in(std::string(COLONY_DATA_DIR) + file, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

const Rules& clothRules() {
    static const Rules rules = [] {
        Rules out;
        std::string error;
        readRules(clothText("/defs/Rules/ClothRules.json"), out, error);
        return out;
    }();
    return rules;
}

const Hang& clothHang(const char* name) { return clothRules().hangs[static_cast<size_t>(clothRules().hang(name))]; }

// A short coarse film of a few hangs, made once: enough to test the sums on.
const Motion& clothFilm() {
    static const Motion motion = [] {
        MotionShape shape;
        shape.cols = 10;
        shape.rows = 12;
        shape.frames = 24;
        shape.period = 2.0f;
        Motion out;
        for (const char* name : {"Flag", "Banner", "BannerTied", "Awning"}) {
            const Motion one = makeMotion(clothRules(), shape, clothRules().hang(name));
            if (out.film.empty()) {
                out = one;
            } else {
                for (size_t n = 0; n < out.film.size(); ++n) {
                    out.film[n] = out.film[n] + one.film[n];
                }
            }
        }
        return out;
    }();
    return motion;
}

Sheet clothRun(const Hang& hang, const Vec& wind, const Shapes& shapes, float wet, int frames, float& stretch) {
    Sheet sheet;
    sheet.hang(hang, *clothRules().fabric(hang.fabric), 16, 20, 3U);
    Wind air;
    air.velocity = wind;
    stretch = 1.0f;
    for (int k = 0; k < frames; ++k) {
        sheet.step(1.0f / 60.0f, static_cast<float>(k) / 60.0f, air, shapes, wet, 14);
        if (k > frames / 2) {
            stretch = std::max(stretch, sheet.worstStretch(0.98f));
        }
    }
    return sheet;
}

// Enough of HLSL to run ClothShader.hlsl as it is.
struct float2 {
    float x, y;
    float2(float a, float b) : x(a), y(b) {}
};
struct float3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float3() = default;
    float3(float a, float b, float c) : x(a), y(b), z(c) {}
};
struct float4 {
    float x, y, z, w;
    float4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
};
float3 operator+(const float3& a, const float3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
float3 operator-(const float3& a, const float3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float3 operator*(const float3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float3 lerp(const float3& a, const float3& b, float t) { return a + (b - a) * t; }
float3 cross(const float3& a, const float3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float3 normalize(const float3& a) { return a * (1.0f / std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z)); }

#define CLOTH_PART 1
#include "ColonySim/ClothShader.hlsl"
#undef CLOTH_PART
#define CLOTH_PART 2

struct ClothSum {
    const Motion& motion;
    const Live::Slot* near = nullptr;
    float CLOTH_COLS, CLOTH_ROWS, CLOTH_FRAMES, CLOTH_PERIOD, CLOTH_STRONG0, CLOTH_STRONG1, CLOTH_STRONG2, CLOTH_STRONG3;
    int CLOTH_LIVE_TOP = kLiveTop;

    explicit ClothSum(const Motion& m)
        : motion(m), CLOTH_COLS(static_cast<float>(m.shape.cols)), CLOTH_ROWS(static_cast<float>(m.shape.rows)), CLOTH_FRAMES(static_cast<float>(m.shape.frames)),
          CLOTH_PERIOD(m.shape.period), CLOTH_STRONG0(m.shape.strengths[0]), CLOTH_STRONG1(m.shape.strengths[1]), CLOTH_STRONG2(m.shape.strengths[2]),
          CLOTH_STRONG3(m.shape.strengths[3]) {}

    static float min(float a, float b) { return std::min(a, b); }
    static float max(float a, float b) { return std::max(a, b); }
    static float floor(float a) { return std::floor(a); }
    static float sin(float a) { return std::sin(a); }
    static float cos(float a) { return std::cos(a); }
    static float sqrt(float a) { return std::sqrt(a); }
    static float atan2(float a, float b) { return std::atan2(a, b); }
    static float3 ClothRow(float a, float b, float c) { return {a, b, c}; }
    static float4 ClothHang(int i) {
        const Hang& hang = clothRules().hangs[static_cast<size_t>(i)];
        return {hang.width, hang.height, static_cast<float>(hangKind(hang)), clothRules().fabric(hang.fabric)->soak};
    }
    static float2 ClothDrop(int i) {
        const Hang& hang = clothRules().hangs[static_cast<size_t>(i)];
        return {hang.drop, hang.valance};
    }
    // The graphics card's own blending between the four nearest points of a picture.
    float3 ClothFilm(float x, float y) const {
        const int i = std::min(static_cast<int>(x), motion.width() - 2), j = std::min(static_cast<int>(y), motion.height() - 2);
        const auto at = [&](int a, int b) { return motion.film[static_cast<size_t>(b) * static_cast<size_t>(motion.width()) + static_cast<size_t>(a)]; };
        const Vec p = mix(mix(at(i, j), at(i + 1, j), x - static_cast<float>(i)), mix(at(i, j + 1), at(i + 1, j + 1), x - static_cast<float>(i)), y - static_cast<float>(j));
        return {p.x, p.y, p.z};
    }
    float3 ClothNear(int x, int y) const {
        const Vec p = near->off[static_cast<size_t>((y - kLiveTop) * motion.shape.cols + x)];
        return {p.x, p.y, p.z};
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244)
#endif
#include "ColonySim/ClothShader.hlsl"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
};

ModelPart clothQuad(const char* slot, float width, float height, float y) {
    ModelPart part;
    part.slot = slot;
    for (const Vec& at : {Vec{-0.5f * width, y, 4.0f}, Vec{0.5f * width, y, 4.0f}, Vec{-0.5f * width, y, 4.0f - height}, Vec{0.5f * width, y, 4.0f - height}}) {
        ModelPoint p;
        p.at = at;
        p.normal = {0.0f, -1.0f, 0.0f};
        p.u = at.x / width + 0.5f;
        p.v = (4.0f - at.z) / height;
        part.points.push_back(p);
    }
    part.corners = {0, 2, 1, 1, 2, 3};
    return part;
}

}  // namespace

TEST_CASE("Cloth: the rules file reads, and every hang has its fabric") {
    Rules rules;
    std::string error;
    CLOTH_REQUIRE(readRules(clothText("/defs/Rules/ClothRules.json"), rules, error));
    CHECK(rules.fabrics.size() >= 7);
    CHECK(rules.hangs.size() >= 14);
    for (const Hang& hang : rules.hangs) {
        CHECK_MESSAGE(rules.fabric(hang.fabric) != nullptr, hang.name);
    }
    MotionShape shape;
    CHECK(readMotionShape(clothText("/defs/Rules/ClothRules.json"), shape));
    CHECK(shape.strengths.size() == 4);
    CHECK_FALSE(readRules("[{\"defName\": \"ClothRules\", \"fabrics\": [{\"name\": \"x\", \"weight\": 0}]}]", rules, error));
}

TEST_CASE("Cloth: every hang holds together from calm to storm and keeps where it is held") {
    for (const Hang& hang : clothRules().hangs) {
        if (hang.lie == Lie::Over) {
            continue;  // nothing holds a cover until it has fallen; the cloth tool's --stats has it
        }
        for (const float strength : {0.15f, 2.5f}) {
            float stretch = 1.0f;
            const Sheet sheet = clothRun(hang, filmWind(hang, strength), {}, 0.0f, 150, stretch);
            CHECK_MESSAGE(stretch < 1.12f, hang.name << " " << strength);
            for (size_t n = 0; n < sheet.points().size(); ++n) {
                const Vec& p = sheet.points()[n];
                CLOTH_REQUIRE(std::isfinite(p.x + p.y + p.z));
                if (sheet.held()[n]) {
                    CHECK(distance(p, sheet.flat()[n]) < 0.5f);
                }
            }
        }
    }
}

TEST_CASE("Cloth: a stronger wind takes it further, water holds it down, and nothing moves it indoors") {
    const Hang& hang = clothHang("Banner");
    const auto out = [&](float strength, float wet) {
        float stretch = 1.0f;
        const Sheet sheet = clothRun(hang, {0.0f, strength * kWindMetres, 0.0f}, {}, wet, 240, stretch);
        float far = 0.0f;
        for (int i = 0; i < sheet.cols(); ++i) {
            far += sheet.points()[static_cast<size_t>((sheet.rows() - 1) * sheet.cols() + i)].y / static_cast<float>(sheet.cols());
        }
        return far;
    };
    const float still = out(0.0f, 0.0f), breeze = out(0.8f, 0.0f), storm = out(2.2f, 0.0f), soaked = out(0.8f, 1.0f);
    CHECK(std::fabs(still) < 0.15f);
    CHECK(breeze > still + 0.2f);
    CHECK(storm > breeze + 0.3f);
    CHECK(soaked < breeze - 0.1f);

    WeatherNow weather;
    weather.strength = 2.0f;
    Piece piece;
    piece.hang = clothRules().hang("Banner");
    CHECK(pushOn(clothRules(), piece, weather) > 0.9f);
    piece.open = 0.0f;
    CHECK(pushOn(clothRules(), piece, weather) == 0.0f);
    // Dead still: the same at any moment.
    const Vec a = pose(clothRules(), clothFilm(), piece, weather, 0.4f, 0.9f);
    weather.clock = 1.234f;
    const Vec b = pose(clothRules(), clothFilm(), piece, weather, 0.4f, 0.9f);
    CHECK(distance(a, b) < 1e-5f);
}

TEST_CASE("Cloth: it goes round a body, a post and a wall, never through") {
    const Hang& hang = clothHang("Curtain");
    Shapes shapes;
    shapes.capsules.push_back({{0.0f, 0.35f, -2.2f}, {0.0f, 0.35f, -0.6f}, 0.22f, 0.18f});
    shapes.planes.push_back({{0.0f, -1.0f, 0.0f}, -0.75f});
    float stretch = 1.0f;
    const Sheet sheet = clothRun(hang, {0.0f, 6.0f, 0.0f}, shapes, 0.0f, 240, stretch);
    float deepest = 1.0f;
    for (const Vec& p : sheet.points()) {
        CHECK(p.y < 0.75f + 1e-3f);
        const float along = std::clamp((p.z + 2.2f) / 1.6f, 0.0f, 1.0f);
        deepest = std::min(deepest, distance(p, {0.0f, 0.35f, -2.2f + 1.6f * along}) - (0.22f - 0.04f * along));
    }
    CHECK(deepest > -0.004f);
}

TEST_CASE("Cloth: worn cloth follows the body and never leaves it further than it may") {
    std::vector<Vec> worn;
    std::vector<float> reach;
    const int cols = 12, rows = 14;
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            worn.push_back({(static_cast<float>(i) / 11.0f - 0.5f) * (0.5f + 0.03f * static_cast<float>(j)), 0.16f, 1.45f - 0.09f * static_cast<float>(j)});
            reach.push_back(j == 0 ? 0.0f : 0.05f * static_cast<float>(j));
        }
    }
    Sheet cape;
    cape.wear(worn, reach, *clothRules().fabric("wool"), cols, rows, false);
    Shapes body;
    body.capsules.push_back({{0.0f, 0.0f, 0.2f}, {0.0f, 0.0f, 1.4f}, 0.14f, 0.15f});
    Wind wind;
    for (int k = 0; k < 120; ++k) {
        // Walks forward (-y) at 1.6 m/s; the cape trails behind.
        for (Vec& p : worn) {
            p.y -= 1.6f / 60.0f;
        }
        body.capsules[0].a.y -= 1.6f / 60.0f;
        body.capsules[0].b.y -= 1.6f / 60.0f;
        cape.carry(worn);
        cape.step(1.0f / 60.0f, static_cast<float>(k) / 60.0f, wind, body, 0.0f, 10);
    }
    float trail = 0.0f;
    for (size_t n = 0; n < worn.size(); ++n) {
        CHECK(distance(cape.points()[n], worn[n]) < reach[n] + 0.01f);
        trail += (cape.points()[n].y - worn[n].y) / static_cast<float>(worn.size());
    }
    CHECK(trail > 0.01f);
}

TEST_CASE("Cloth: the film goes round without a jump") {
    const Motion& motion = clothFilm();
    const int hang = clothRules().hang("Flag");
    for (int level = 1; level < 4; ++level) {
        float usual = 0.0f, seam = 0.0f;
        for (int j = 0; j < motion.shape.rows; ++j) {
            for (int i = 0; i < motion.shape.cols; ++i) {
                for (int f = 0; f + 1 < motion.shape.frames; ++f) {
                    usual = std::max(usual, distance(motion.at(hang, level, f, i, j), motion.at(hang, level, f + 1, i, j)));
                }
                seam = std::max(seam, distance(motion.at(hang, level, motion.shape.frames - 1, i, j), motion.at(hang, level, 0, i, j)));
            }
        }
        CHECK(usual > 0.01f);
        CHECK(seam <= usual * 1.25f);
    }
}

TEST_CASE("Cloth: a near piece takes over from the film and gives it back with nothing to see") {
    Live live;
    live.start(clothRules(), clothFilm(), 2);
    Live::Want want;
    want.key = 7;
    want.piece.hang = clothRules().hang("Banner");
    want.piece.width = 1.0f;
    want.piece.height = 2.6f;
    WeatherNow weather;
    weather.strength = 0.9f;
    const auto shown = [&](const Live::Slot* slot) {
        std::vector<Vec> out;
        for (int j = 0; j < 12; ++j) {
            for (int i = 0; i < 10; ++i) {
                Vec p = pose(clothRules(), clothFilm(), want.piece, weather, static_cast<float>(i) / 9.0f, static_cast<float>(j) / 11.0f);
                if (slot && slot->key != 0) {
                    p = mix(p, slot->off[static_cast<size_t>(j * 10 + i)], slot->share);
                }
                out.push_back(p);
            }
        }
        return out;
    };
    std::vector<Vec> before = shown(nullptr);
    float worst = 0.0f;
    bool bFull = false;
    for (int k = 0; k < 240; ++k) {
        weather.clock += 1.0f / 60.0f;
        weather.gustPhase += 0.01f;
        live.update(k < 120 ? std::vector<Live::Want>{want} : std::vector<Live::Want>{}, {}, weather, 1.0f / 60.0f, 8);
        const std::vector<Vec> now = shown(&live.slots()[0]);
        for (size_t n = 0; n < now.size(); ++n) {
            worst = std::max(worst, distance(now[n], before[n]));
        }
        before = now;
        bFull = bFull || live.slots()[0].share >= 1.0f;
    }
    CHECK(bFull);
    CHECK(live.slots()[0].key == 0);
    CHECK(worst < 0.12f);  // no point goes faster than 7 m/s: a jump would
}

TEST_CASE("Cloth: a model's plain sheet becomes a fine one in the same place, with what is on it") {
    PieceRule rule;
    rule.slots = {"RED"};
    rule.along = {"EMBLEM"};
    rule.hang = "BannerTied";
    rule.fresh = true;
    std::vector<ModelPart> parts{clothQuad("RED", 1.4f, 3.2f, -0.2f), clothQuad("EMBLEM", 0.6f, 0.6f, -0.21f), clothQuad("POLE", 1.4f, 0.1f, 0.0f)};
    const std::vector<PieceFound> found = dressModel(rule, clothRules(), parts, 0);
    CLOTH_REQUIRE(found.size() == 1);
    CHECK(found[0].width == doctest::Approx(1.4f).epsilon(0.01));
    CHECK(found[0].height == doctest::Approx(3.2f).epsilon(0.01));
    CHECK(parts[0].points.size() > 2000);
    for (const ModelPoint& p : parts[0].points) {
        CHECK(p.cloth[2] >= kPieceMark);
        CHECK(std::fabs(p.at.y + 0.2f) < 0.01f);
        CHECK(std::fabs(p.at.x) < 0.72f);
        CHECK(p.u == doctest::Approx(p.at.x / 1.4f + 0.5f).epsilon(0.02));
    }
    for (const ModelPoint& p : parts[1].points) {
        CHECK(p.cloth[3] == doctest::Approx(0.1f).epsilon(0.05));  // a centimetre in front, times ten
        CHECK(p.cloth[4] == parts[0].points[0].cloth[4]);
    }
    CHECK(parts[2].points[0].cloth[2] == 0.0f);
    // Of a slot that is also a pole, only what borders the whole cloth goes with it.
    PieceRule bordered = rule;
    bordered.along.clear();
    bordered.trim = {"GOLD"};
    for (const float high : {3.2f, 0.1f}) {
        std::vector<ModelPart> gilded{clothQuad("RED", 1.4f, 3.2f, -0.2f), clothQuad("GOLD", 1.4f, high, -0.21f)};
        CHECK(dressModel(bordered, clothRules(), gilded, 0).size() == 1);
        CHECK((gilded[1].points[0].cloth[2] >= kPieceMark) == (high > 1.0f));
    }
    // The old sheet had folds, and an emblem that followed them: on the new sheet it lies flat on, clear of it everywhere, cut along the
    // lines of the points that are simulated.
    const auto folded = [](const char* slot, float width, float height, float ahead, int steps) {
        ModelPart part;
        part.slot = slot;
        for (int j = 0; j <= steps; ++j) {
            for (int i = 0; i <= steps; ++i) {
                ModelPoint p;
                const float x = width * (static_cast<float>(i) / static_cast<float>(steps) - 0.5f);
                p.at = {x, 0.03f * std::sin(x * 9.0f) - ahead, 4.0f - 1.6f - height * (static_cast<float>(j) / static_cast<float>(steps) - 0.5f)};
                p.normal = {0.0f, -1.0f, 0.0f};
                part.points.push_back(p);
                const int n = j * (steps + 1) + i;
                if (i < steps && j < steps) {
                    part.corners.insert(part.corners.end(), {n, n + steps + 1, n + 1, n + 1, n + steps + 1, n + steps + 2});
                }
            }
        }
        return part;
    };
    std::vector<ModelPart> waved{folded("RED", 1.4f, 3.2f, 0.0f, 40), folded("EMBLEM", 0.6f, 0.6f, 0.01f, 3)};
    CLOTH_REQUIRE(dressModel(rule, clothRules(), waved, 0).size() == 1);
    CHECK(waved[1].points.size() > 60);
    for (const ModelPoint& p : waved[1].points) {
        CHECK(p.at.y < waved[0].points[0].at.y - 0.003f);
        CHECK(p.at.y > waved[0].points[0].at.y - 0.05f);
        CHECK(p.cloth[3] > 0.03f);
    }
    for (size_t k = 0; k + 2 < waved[1].corners.size(); k += 3) {
        float low = 1.0f, high = 0.0f;
        for (size_t n = k; n < k + 3; ++n) {
            low = std::min(low, waved[1].points[static_cast<size_t>(waved[1].corners[n])].cloth[0]);
            high = std::max(high, waved[1].points[static_cast<size_t>(waved[1].corners[n])].cloth[0]);
        }
        CHECK(high - low < 1.1f / 23.0f);
    }
    // Two alike on one model still differ, so that each has its own moment.
    rule.fresh = false;
    rule.along.clear();
    ModelPart two = clothQuad("RED", 1.0f, 1.0f, 0.0f);
    const ModelPart other = clothQuad("RED", 1.0f, 1.0f, 3.0f);
    for (const ModelPoint& p : other.points) {
        two.points.push_back(p);
    }
    for (const int corner : other.corners) {
        two.corners.push_back(corner + 4);
    }
    std::vector<ModelPart> pair{two};
    const std::vector<PieceFound> both = dressModel(rule, clothRules(), pair, 0);
    CLOTH_REQUIRE(both.size() == 2);
    CHECK(both[0].width != both[1].width);
}

TEST_CASE("Cloth: the list of models reads and names hangs that exist") {
    std::vector<PieceRule> pieces;
    std::string error;
    CLOTH_REQUIRE(readPieceRules(clothText("/../assets/cloth_pieces.json"), pieces, error));
    CHECK(pieces.size() > 8);
    for (const PieceRule& piece : pieces) {
        CHECK_MESSAGE(clothRules().hang(piece.hang) >= 0, piece.mesh << " " << piece.hang);
    }
    size_t from = 0;
    CHECK(pieceRuleFor(pieces, "PR_Line_Wash_5", from) != nullptr);
    from = 0;
    CHECK(pieceRuleFor(pieces, "PR_Nothing", from) == nullptr);
}

TEST_CASE("Cloth: the material moves a point exactly as the plain sum does") {
    const Motion& motion = clothFilm();
    Live live;
    live.start(clothRules(), motion, 1);
    WeatherNow weather;
    weather.dirX = 0.6f;
    weather.dirY = 0.8f;
    weather.gustPhase = 1.7f;
    int tried = 0;
    for (const char* name : {"Flag", "Banner", "BannerTied", "Awning"}) {
        for (const float strength : {0.05f, 0.5f, 1.2f, 2.6f}) {
            for (const float kind : {0.02f, kPieceFolded}) {
                weather.strength = strength;
                weather.clock += 0.731f;
                weather.wet = kind > 1.0f ? 0.6f : 0.0f;
                Standing model;
                model.at = {12.5f, -7.25f, 0.5f};
                model.yaw = 0.8f;
                model.open = kind > 1.0f ? 0.7f : 1.0f;
                ModelPoint point;
                point.at = {0.1f, 0.0f, 3.0f};
                point.normal = {0.0f, -1.0f, 0.0f};
                const int code = clothRules().hang(name) * kPieceTurns + 9;
                const float cloth[6] = {0.37f, 0.81f, kPieceMark + static_cast<float>(code), kind, 1.125f, 2.5f};
                std::copy(cloth, cloth + 6, point.cloth);
                float ahead = 0.0f;
                bool bFolded = false;
                Live::Want want;
                want.key = 1;
                want.piece = pieceOf(point, model, ahead, bFolded);
                const bool bNear = strength > 1.0f;
                if (bNear) {
                    live.clear();
                    for (int k = 0; k < 20; ++k) {
                        live.update({want}, {}, weather, 1.0f / 60.0f, 6);
                    }
                }
                Vec normal;
                const Live::Slot* slot = bNear ? &live.slots()[0] : nullptr;
                const Vec plain = drape(clothRules(), motion, weather, slot, model, point, normal);

                // What the node round the shader does with the numbers it gets.
                ClothSum sum(motion);
                sum.near = slot;
                FClothPiece piece;
                piece.Hang = code / kPieceTurns;
                piece.Width = cloth[4];
                piece.Height = cloth[5];
                const float yaw = want.piece.yaw;
                piece.Along = weather.dirX * std::cos(yaw) + weather.dirY * std::sin(yaw);
                piece.Into = -weather.dirX * std::sin(yaw) + weather.dirY * std::cos(yaw);
                const float4 windA(weather.dirX, weather.dirY, weather.strength, weather.gustPhase), windB(weather.gustWave, weather.gustShare, 1.0f, 0.0f);
                piece.Push = sum.ClothPushOn(piece, windA, windB, float2(model.at.x, model.at.y), model.open, weather.wet);
                piece.Phase = sum.ClothPhase(piece, model.at.x, model.at.y, model.at.z);
                piece.Slot = slot ? 0 : -1;
                piece.Share = slot ? slot->share : 0.0f;
                const FClothMove move = sum.ClothMove(piece, weather.clock, cloth[0], cloth[1], ahead, bFolded);
                const float c = std::cos(yaw), s = std::sin(yaw);
                const float mc = std::cos(model.yaw), ms = std::sin(model.yaw);
                const Vec at{model.at.x + point.at.x * mc - point.at.y * ms, model.at.y + point.at.x * ms + point.at.y * mc, model.at.z + point.at.z};
                const Vec shown{at.x + move.Offset.x * c - move.Offset.y * s, at.y + move.Offset.x * s + move.Offset.y * c, at.z + move.Offset.z};
                CHECK_MESSAGE(distance(shown, plain) < 2e-3f, name << " " << strength << " " << kind);
                ++tried;
            }
        }
    }
    CHECK(tried == 32);
    // The tables the game writes into the material say the same as the rules.
    const std::string tables = shaderTables(clothRules());
    CHECK(tables.find("if (i == " + std::to_string(clothRules().hangs.size() - 1) + ")") != std::string::npos);
    CHECK(shaderDefines(motion.shape).find("#define CLOTH_COLS 10.000000f") != std::string::npos);
}

TEST_CASE("Cloth: the tile of small creases repeats and is not flat") {
    const std::vector<float> tile = creaseTile(128, 5U);
    CLOTH_REQUIRE(tile.size() == 128 * 128);
    float across = 0.0f, inside = 0.0f, low = 1.0f, high = 0.0f;
    for (size_t y = 0; y < 128; ++y) {
        across = std::max(across, std::fabs(tile[y * 128] - tile[y * 128 + 127]));
        for (size_t x = 0; x + 1 < 128; ++x) {
            inside = std::max(inside, std::fabs(tile[y * 128 + x] - tile[y * 128 + x + 1]));
        }
    }
    for (const float h : tile) {
        low = std::min(low, h);
        high = std::max(high, h);
    }
    CHECK(low == 0.0f);
    CHECK(high == 1.0f);
    CHECK(across <= inside);
}

TEST_CASE("Cloth: a coarser version of a model feels the same wind at the same moment as the fine one") {
    std::vector<PieceRule> pieces;
    std::string error;
    PieceRule rule;
    rule.mesh = "Thing";
    rule.slots = {"RED"};
    rule.hang = "Banner";
    rule.fresh = true;
    std::vector<ModelPart> fine{clothQuad("RED", 1.0f, 2.0f, 0.0f)}, coarse{clothQuad("RED", 1.02f, 1.97f, 0.0f)};
    const std::vector<PieceFound> first = dressModel(rule, clothRules(), fine, 0), second = dressModel(rule, clothRules(), coarse, 2);
    CLOTH_REQUIRE(first.size() == 1);
    CLOTH_REQUIRE(second.size() == 1);
    CHECK(first[0].width != second[0].width);
    samePieces(first, second, coarse);
    for (const ModelPoint& point : coarse[0].points) {
        CHECK(point.cloth[2] == fine[0].points[0].cloth[2]);
        CHECK(point.cloth[4] == first[0].width);
        CHECK(point.cloth[5] == first[0].height);
    }
}

namespace {
// A coat from the belt to the knees: a lining, a cloth outside it, and one slit down the front.
std::vector<WornPoint> clothCoat() {
    std::vector<WornPoint> out;
    for (int layer = 0; layer < 2; ++layer) {
        for (int i = 2; i < 98; ++i) {
            for (int j = 0; j <= 40; ++j) {
                const float turn = 6.2831853f * static_cast<float>(i) / 100.0f - 1.5707963f, down = static_cast<float>(j) / 40.0f;
                const float r = 0.17f + 0.08f * down + 0.02f * static_cast<float>(layer);
                WornPoint p;
                p.at = {r * std::cos(turn), r * std::sin(turn), 1.0f - 0.6f * down};
                p.bones[0] = 0;
                p.weights[0] = 1.0f - 0.5f * down;
                p.bones[1] = 1;
                p.weights[1] = 0.5f * down;
                out.push_back(p);
            }
        }
    }
    return out;
}
}  // namespace

TEST_CASE("Cloth: a coat's tails blow and swing over the legs, and stay sewn at the belt") {
    std::vector<WornRule> rules;
    std::string error;
    CLOTH_REQUIRE(readWornRules(clothText("/../assets/cloth_pieces.json"), rules, error));
    CLOTH_REQUIRE(wornRuleFor(rules, "SK_ConcordGuard_Cloth") != nullptr);
    CHECK(wornRuleFor(rules, "SK_MH_WinterCoat_CreatorMale") != nullptr);
    CHECK(wornRuleFor(rules, "SK_MH_JeansStraight") == nullptr);
    CHECK(clothRules().fabric(wornRuleFor(rules, "SK_ConcordGuard_Cloth")->fabric) != nullptr);
    CHECK_FALSE(readWornRules("{}", rules, error));

    WornRule rule;
    rule.fabric = "wool";
    const std::vector<WornPoint> coat = clothCoat();
    const WornShell shell = WornShell::make(coat, rule, 0.95f, 24, 32);
    CLOTH_REQUIRE(shell.cols == 24);
    CHECK(shell.top == doctest::Approx(1.0f));
    CHECK(shell.bottom == doctest::Approx(0.4f));
    // Nothing loose: too little of it is under the line.
    WornRule low = rule;
    low.all = false;
    low.below = -0.52f;
    CHECK(WornShell::make(coat, low, 0.95f, 24, 32).cols == 0);

    const std::vector<WornBone> still{WornBone{}, WornBone{}};
    std::vector<Vec> carried;
    shell.carry(still, carried);
    const auto run = [&](float speed, float& hem, float& belt) {
        Sheet sheet;
        sheet.wear(carried, shell.reach, *clothRules().fabric("wool"), shell.cols, shell.rows, true);
        Shapes legs;
        for (const float side : {-0.1f, 0.1f}) {
            legs.capsules.push_back({{side, 0.0f, 0.1f}, {side, 0.0f, 0.95f}, 0.07f, 0.09f});
        }
        Wind wind;
        wind.velocity = {speed, 0.0f, 0.0f};
        for (int k = 0; k < 150; ++k) {
            sheet.step(1.0f / 60.0f, static_cast<float>(k) / 60.0f, wind, legs, 0.0f, 10);
        }
        std::vector<Vec> off(carried.size());
        hem = belt = 0.0f;
        for (size_t n = 0; n < off.size(); ++n) {
            off[n] = sheet.points()[n] - carried[n];
            CLOTH_REQUIRE(std::isfinite(length(off[n])));
            if (n < 24) {
                belt = std::max(belt, length(off[n]));
            }
            if (n >= off.size() - 24) {
                hem += off[n].x / 24.0f;
            }
            for (const Capsule& leg : legs.capsules) {
                const Vec& p = sheet.points()[n];
                const float along = std::clamp((p.z - 0.1f) / 0.85f, 0.0f, 1.0f);
                if (shell.reach[n] > 0.0f) {
                    CHECK(distance(p, {leg.a.x, 0.0f, 0.1f + 0.85f * along}) > 0.07f + 0.02f * along - 0.012f);
                }
            }
        }
        // The lining never comes through the cloth over it: both move by the same, so their gap keeps.
        for (size_t n = 0; n < coat.size() / 2; n += 37) {
            const WornPoint &in = coat[n], &outside = coat[n + coat.size() / 2];
            float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
            const bool bIn = shell.where(in.at, u0, v0), bOut = shell.where(outside.at, u1, v1);
            CHECK(bIn == bOut);
            if (bIn) {
                CHECK(distance(in.at + wornAt(shell, off, u0, v0), outside.at + wornAt(shell, off, u1, v1)) == doctest::Approx(0.02f).epsilon(0.05));
            }
        }
        std::vector<Vec> turns;
        wornTurns(shell, carried, sheet.points(), turns);
        CHECK(length(turns[0]) < 0.5f);
    };
    float calmHem = 0.0f, stormHem = 0.0f, belt = 0.0f;
    run(0.0f, calmHem, belt);
    CHECK(belt < 1e-4f);
    CHECK(std::fabs(calmHem) < 0.04f);
    run(9.0f, stormHem, belt);
    CHECK(belt < 1e-4f);
    CHECK(stormHem > calmHem + 0.05f);
    // Three numbers in one, as the picture carries them.
    const int bits = static_cast<int>(wornPack({1.0f, -2.0f, 0.5f}));
    CHECK(static_cast<float>((bits & 255) - 128) / 63.5f == doctest::Approx(1.0f).epsilon(0.02));
    CHECK(static_cast<float>(((bits >> 8) & 255) - 128) / 63.5f == doctest::Approx(-2.0f).epsilon(0.02));
    CHECK(static_cast<float>(((bits >> 16) & 255) - 128) / 63.5f == doctest::Approx(0.5f).epsilon(0.02));
}

// ---- what people wear ---------------------------------------------------------------------------------------------------

namespace {

// A plain body: bone 0 the trunk, 1 and 2 the arms, 3 and 4 the legs, each a straight tube.
WornBody clothBody() {
    WornBody body;
    body.hips = 0.95f;
    body.limbs[0] = {{0.17f, 0.0f, 1.42f}, {0.45f, 0.0f, 0.95f}};
    body.limbs[1] = {{-0.17f, 0.0f, 1.42f}, {-0.45f, 0.0f, 0.95f}};
    body.limbs[2] = {{0.10f, 0.0f, 0.93f}, {0.12f, 0.0f, 0.10f}};
    body.limbs[3] = {{-0.10f, 0.0f, 0.93f}, {-0.12f, 0.0f, 0.10f}};
    body.part = {4, 0, 1, 2, 3};
    return body;
}

void clothTube(std::vector<WornPoint>& out, const Vec& from, const Vec& to, float radius, int bone) {
    const Vec along = unit(to - from), side = unit(cross(along, Vec{0.0f, 1.0f, 0.0f})), front = cross(side, along);
    for (int k = 0; k <= 40; ++k) {
        for (int n = 0; n < 28; ++n) {
            const float turn = 6.2831853f * static_cast<float>(n) / 28.0f;
            WornPoint point;
            point.at = mix(from, to, static_cast<float>(k) / 40.0f) + (side * std::cos(turn) + front * std::sin(turn)) * radius;
            point.bones[0] = bone;
            point.weights[0] = 1.0f;
            out.push_back(point);
        }
    }
}

std::vector<WornPoint> clothShirt() {
    std::vector<WornPoint> out;
    const WornBody body = clothBody();
    clothTube(out, {0.0f, 0.0f, 1.48f}, {0.0f, 0.0f, 0.90f}, 0.16f, 0);
    clothTube(out, body.limbs[0].from, body.limbs[0].to, 0.07f, 1);
    clothTube(out, body.limbs[1].from, body.limbs[1].to, 0.07f, 2);
    return out;
}

std::vector<WornPoint> clothTrousers() {
    std::vector<WornPoint> out;
    const WornBody body = clothBody();
    clothTube(out, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.90f}, 0.16f, 0);
    clothTube(out, body.limbs[2].from, body.limbs[2].to, 0.09f, 3);
    clothTube(out, body.limbs[3].from, body.limbs[3].to, 0.09f, 4);
    return out;
}

WornRule clothFitted(const char* fabric) {
    WornRule rule;
    rule.garment = "*";
    rule.fabric = fabric;
    rule.fitted = true;
    return rule;
}

// The body `along` metres on, its left arm swung by `swing` radians about the shoulder.
std::vector<WornBone> clothBones(float along, float swing) {
    std::vector<WornBone> bones(5);
    for (WornBone& bone : bones) {
        bone.at = {0.0f, -along, 0.0f};
    }
    const float c = std::cos(swing), s = std::sin(swing);
    const Vec shoulder = clothBody().limbs[0].from;
    bones[1].y = {0.0f, c, s};
    bones[1].z = {0.0f, -s, c};
    bones[1].at = shoulder - bones[1].y * shoulder.y - bones[1].z * shoulder.z - Vec{shoulder.x, 0.0f, 0.0f} + Vec{0.0f, -along, 0.0f};
    return bones;
}

float clothMost(const WornCloth& cloth) {
    float most = 0.0f;
    for (size_t k = 0; k < cloth.shells().size(); ++k) {
        for (const Vec& off : cloth.off(static_cast<int>(k))) {
            most = std::max(most, length(off));
        }
    }
    return most;
}

}  // namespace

TEST_CASE("Cloth: any garment is cut into shells by its own shape, and armour into none") {
    const WornBody body = clothBody();
    const std::vector<WornShell> shirt = WornShell::dress(clothShirt(), clothFitted("knit"), body, 24, 32);
    CLOTH_REQUIRE(shirt.size() == 3);
    CHECK(shirt[0].part == 0);
    CHECK(shirt[1].part == 1);
    CHECK(shirt[2].part == 4);
    const std::vector<WornShell> trousers = WornShell::dress(clothTrousers(), clothFitted("shirting"), body, 24, 32);
    CLOTH_REQUIRE(trousers.size() == 2);
    CHECK(trousers[0].part == 2);
    // A robe crosses from leg to leg: one shell that swings round both.
    std::vector<WornPoint> robe;
    clothTube(robe, {0.0f, 0.0f, 1.48f}, {0.0f, 0.0f, 0.95f}, 0.17f, 0);
    clothTube(robe, {0.0f, 0.0f, 0.95f}, {0.0f, 0.0f, 0.20f}, 0.22f, 3);
    for (WornPoint& point : robe) {
        if (point.bones[0] == 3) {  // hangs from both legs, more from the nearer
            point.bones[1] = 4;
            point.weights[0] = std::clamp(0.5f + 3.0f * point.at.x, 0.0f, 1.0f);
            point.weights[1] = 1.0f - point.weights[0];
        }
    }
    const std::vector<WornShell> robes = WornShell::dress(robe, clothFitted("wool"), body, 24, 32);
    CLOTH_REQUIRE(robes.size() == 1);
    CHECK(*std::max_element(robes[0].reach.begin(), robes[0].reach.end()) > 0.5f);
    WornRule plate = clothFitted("wool");
    plate.still = true;
    CHECK(WornShell::dress(clothShirt(), plate, body, 24, 32).empty());
    CHECK(fabricOfTear(4) == nullptr);
    CHECK(clothRules().fabric(fabricOfTear(1)) != nullptr);
    CHECK(clothRules().fabric(fabricOfTear(2)) != nullptr);
    CHECK(clothRules().fabric(fabricOfTear(3)) != nullptr);

    float u = 0.0f, v = 0.0f;
    CHECK(wornShellAt(shirt, {0.38f, 0.07f, 1.10f}, u, v) == 0);
    CHECK(wornShellAt(shirt, {-0.38f, 0.07f, 1.10f}, u, v) == 1);
    CHECK(wornShellAt(shirt, {0.0f, -0.16f, 1.10f}, u, v) == 2);
    CHECK(wornShellAt(shirt, {0.0f, -0.16f, 0.4f}, u, v) == 2);  // (threads under the hem go with it)
    CHECK(wornCovers(clothShirt(), body) == (1 | 2 | 16));
    // Room for all of them, and a garment's number holds both its places.
    CHECK(kWornSlots < 63);
    CHECK(kLiveSlots <= kLiveSides * 24);
}

TEST_CASE("Cloth: a shirt sleeps on somebody who stands still, wakes when they move and feels a bullet") {
    const WornBody body = clothBody();
    const std::vector<WornShell> shells = WornShell::dress(clothShirt(), clothFitted("knit"), body, 24, 32);
    CLOTH_REQUIRE(shells.size() == 3);
    const auto run = [&](WornCloth& cloth, float from, float speed, float swing, int frames, float clock) {
        for (int f = 0; f < frames; ++f) {
            const float t = static_cast<float>(f + 1) / 30.0f;
            cloth.step(clothBones(from + speed * t, swing * std::sin(5.0f * t)), Wind{}, {}, {}, 0.0f, 1.0f / 30.0f, clock + t, false);
        }
    };
    WornCloth shirt;
    shirt.start(&shells, *clothRules().fabric("knit"));
    run(shirt, 0.0f, 0.0f, 0.0f, 150, 0.0f);
    CHECK(shirt.asleep());
    const float rests = clothMost(shirt);
    CHECK(rests < 0.08f);
    run(shirt, 0.0f, 1.4f, 0.6f, 20, 5.0f);
    CHECK_FALSE(shirt.asleep());
    CHECK(clothMost(shirt) < 0.09f);  // it lags and folds, never leaves the body
    // The wrinkles: somewhere it is shorter than it was cut.
    float pushed = 0.0f;
    for (size_t k = 0; k < shells.size(); ++k) {
        for (const Vec& p : shirt.pushed(static_cast<int>(k))) {
            CHECK(std::isfinite(p.x + p.y + p.z));
            pushed = std::max(pushed, std::max(p.x, p.y));
        }
    }
    CHECK(pushed > 0.02f);

    // Asleep again, then hit in the chest: only there, and it settles.
    WornCloth hit;
    hit.start(&shells, *clothRules().fabric("knit"));
    run(hit, 0.0f, 0.0f, 0.0f, 150, 0.0f);
    const Vec chest{0.0f, -0.16f, 1.2f}, before = hit.moveOf(chest);
    hit.knock(chest, {0.0f, 6.0f, 0.0f}, 0.15f);
    float kicked = 0.0f;
    for (int f = 0; f < 6; ++f) {
        run(hit, 0.0f, 0.0f, 0.0f, 1, 6.0f + 0.034f * static_cast<float>(f));
        kicked = std::max(kicked, distance(hit.moveOf(chest), before));
    }
    CHECK(kicked > 0.004f);
    run(hit, 0.0f, 0.0f, 0.0f, 150, 7.0f);
    CHECK(hit.asleep());

    // Under a jacket the same blow hardly shows.
    WornCloth under;
    under.start(&shells, *clothRules().fabric("knit"), 1 | 2 | 16);
    run(under, 0.0f, 1.4f, 0.6f, 20, 0.0f);
    CHECK(clothMost(under) < 0.25f * clothMost(shirt) + 0.004f);

    // Put down somewhere else it starts again there instead of stretching across the map.
    run(shirt, 40.0f, 0.0f, 0.0f, 2, 9.0f);
    CHECK(clothMost(shirt) < 0.09f);
}

namespace {

// A cape on `clothBody`: closed round the neck but for a gap in front, over the shoulders, down to the shins behind.
std::vector<WornPoint> clothCape() {
    std::vector<WornPoint> out;
    for (int j = 0; j <= 120; ++j) {
        const float s = static_cast<float>(j) / 120.0f, over = std::min(s / 0.16f, 1.0f), down = std::max(0.0f, (s - 0.16f) / 0.84f);
        const float radius = 0.07f + 0.16f * over + 0.16f * down, z = 1.53f - 0.07f * over * over - 1.12f * down, half = 2.1f - 0.5f * over;
        for (int i = 0; i <= 120; ++i) {
            const float turn = half * (static_cast<float>(i) / 60.0f - 1.0f);  // 0 behind (+y)
            WornPoint point;
            point.at = {radius * std::sin(turn), radius * std::cos(turn), z};
            point.bones[0] = 0;
            point.weights[0] = 1.0f;
            out.push_back(point);
        }
    }
    return out;
}

struct ClothWearer {
    std::vector<WornBone> bones;
    std::vector<Capsule> own;
};

// The whole body turned over forwards by `turn` radians round its middle, and put `at`.
ClothWearer clothTumble(float turn, const Vec& at) {
    const float c = std::cos(turn), s = std::sin(turn);
    WornBone bone;
    bone.y = {0.0f, c, s};
    bone.z = {0.0f, -s, c};
    const Vec middle{0.0f, 0.0f, 0.9f};
    bone.at = middle + at - bone.y * middle.y - bone.z * middle.z;
    const auto goes = [&bone](const Vec& p) { return bone.at + bone.x * p.x + bone.y * p.y + bone.z * p.z; };
    const WornBody body = clothBody();
    ClothWearer out;
    out.bones.assign(5, bone);
    const auto bar = [&](const Vec& a, const Vec& b, float radius) { out.own.push_back({goes(a), goes(b), 0.92f * radius, 0.92f * radius}); };
    bar({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.32f}, 0.13f);
    bar({-0.13f, 0.0f, 1.38f}, {0.13f, 0.0f, 1.38f}, 0.05f);
    bar({0.0f, 0.0f, 1.42f}, {0.0f, 0.0f, 1.66f}, 0.045f);
    for (const auto& limb : body.limbs) {
        bar(limb.from, limb.to, 0.05f);
    }
    return out;
}

// How deep the cape is in the skin, and how far under the ground, metres.
Vec clothDeep(const WornCloth& cloth, const ClothWearer& wearer) {
    std::vector<Vec> carried;
    cloth.shells()[0].carry(wearer.bones, carried);
    Vec out;
    for (size_t n = 0; n < carried.size(); ++n) {
        const Vec p = carried[n] + cloth.off(0)[n];
        CHECK(std::isfinite(p.x + p.y + p.z));
        out.y = std::max(out.y, -p.z);
        for (const Capsule& one : wearer.own) {
            const Vec bone = one.b - one.a;
            const float t = std::clamp(dot(p - one.a, bone) / dot(bone, bone), 0.0f, 1.0f);
            out.x = std::max(out.x, one.ra / 0.92f - distance(p, one.a + bone * t));
        }
    }
    return out;
}

// Where the middle of its hem is, from the carried place.
Vec clothHem(const WornCloth& cloth, const ClothWearer& wearer) {
    std::vector<Vec> carried;
    const WornShell& shell = cloth.shells()[0];
    shell.carry(wearer.bones, carried);
    const size_t n = static_cast<size_t>((shell.rows - 1) * shell.cols + shell.cols / 2);
    return carried[n] + cloth.off(0)[n];
}

}  // namespace

TEST_CASE("Cloth: a cape is known by its name or by its shape, and is one open sheet") {
    const WornBody body = clothBody();
    std::vector<WornRule> rules;
    std::string error;
    CLOTH_REQUIRE(readWornRules(clothText("/../assets/cloth_pieces.json"), rules, error));
    const WornRule* const named = wornRuleFor(rules, "SK_MH_WoolCape_CreatorMale");
    CLOTH_REQUIRE(named != nullptr);
    CHECK(named->cape);
    for (const WornRule& rule : {*named, clothFitted("wool")}) {
        const std::vector<WornShell> shells = WornShell::dress(clothCape(), rule, body, 24, 32);
        CLOTH_REQUIRE(shells.size() == 1);
        CHECK(shells[0].cape);
        CHECK(shells[0].gap > 0.05f);
        // Sewn on round the neck; the hem goes where it likes.
        CHECK(shells[0].reach.front() == 0.0f);
        CHECK(shells[0].reach.back() > 1.0f);
        // Every point of it is found on the sheet where it is.
        for (const WornPoint& point : clothCape()) {
            float u = -1.0f, v = -1.0f;
            CHECK((wornShellAt(shells, point.at, u, v) == 0 || point.at.z > 1.52f));  // (but for the seam itself, which never moves)
        }
    }
    for (const std::vector<WornPoint>& other : {clothShirt(), clothTrousers()}) {
        for (const WornShell& shell : WornShell::dress(other, clothFitted("knit"), body, 24, 32)) {
            CHECK_FALSE(shell.cape);
        }
    }
}

TEST_CASE("Cloth: a cape hangs from the shoulders, trails a runner, and goes through a roll without going through anybody") {
    const std::vector<WornShell> shells = WornShell::dress(clothCape(), clothFitted("wool"), clothBody(), 24, 32);
    CLOTH_REQUIRE(shells.size() == 1);
    const Plane ground;
    for (const bool bCoarse : {false, true}) {
        CAPTURE(bCoarse);
        WornCloth cape;
        cape.start(&shells, *clothRules().fabric("wool"));
        float clock = 0.0f;
        ClothWearer wearer;
        const auto run = [&](int frames, const auto& where) {
            Vec worst;
            for (int f = 1; f <= frames; ++f) {
                wearer = where(static_cast<float>(f) / 30.0f);
                clock += 1.0f / 30.0f;
                cape.step(wearer.bones, Wind{}, wearer.own, {}, 0.0f, 1.0f / 30.0f, clock, bCoarse, &ground);
                const Vec now = clothDeep(cape, wearer);
                worst = {std::max(worst.x, now.x), std::max(worst.y, now.y), 0.0f};
            }
            return worst;
        };
        // Standing: straight down behind, and asleep before long.
        Vec worst = run(480, [](float) { return clothTumble(0.0f, {}); });
        CHECK(worst.x < 0.01f);
        CHECK(cape.asleep());
        const Vec stands = clothHem(cape, wearer);
        CHECK(stands.z > 0.25f);
        CHECK(stands.z < 0.62f);
        CHECK(stands.y > 0.05f);
        // Running (forwards is -y): the hem stays behind.
        worst = run(30, [](float t) { return clothTumble(0.0f, {0.0f, -4.0f * t, 0.0f}); });
        CHECK(worst.x < 0.01f);
        CHECK(clothHem(cape, wearer).y + 4.0f > stands.y + 0.1f);
        // Over the head and round once in a second, low over the ground.
        worst = run(30, [](float t) { return clothTumble(6.2831853f * t, {0.0f, -4.0f - 2.0f * t, 0.05f}); });
        CHECK(worst.x < 0.03f);
        CHECK(worst.y < 0.03f);
        // On its feet again it comes back down as it was, untangled.
        worst = run(480, [](float) { return clothTumble(6.2831853f, {0.0f, -6.0f, 0.0f}); });
        CHECK(worst.x < 0.03f);
        const Vec after = clothHem(cape, wearer) + Vec{0.0f, 6.0f, 0.0f};
        CHECK(distance(after, stands) < 0.25f);
        const Vec before = clothHem(cape, wearer);
        run(1, [](float) { return clothTumble(6.2831853f, {0.0f, -6.0f, 0.0f}); });
        CHECK(distance(clothHem(cape, wearer), before) < 0.003f);
        // Lying on its back it lies on the ground, not in it.
        worst = run(120, [](float) { return clothTumble(-1.5707963f, {0.0f, -6.0f, -0.70f}); });
        CHECK(clothDeep(cape, wearer).y < 0.01f);
        CHECK(clothHem(cape, wearer).z < 0.2f);
    }
}

TEST_CASE("Cloth: a blast throws an awning's loose front up, but never through its own roof") {
    const Hang& hang = clothHang("Awning");
    Sheet sheet;
    sheet.hang(hang, *clothRules().fabric(hang.fabric), 24, 32, 7U);
    const int bar = static_cast<int>(std::lround((1.0f - hang.valance) * 31.0f));
    Wind wind;
    float highest = -10.0f, worst = 0.0f;
    for (int k = 0; k < 150; ++k) {
        wind.gusts.clear();
        if (k > 30 && k < 45) {
            wind.gusts.push_back({{0.3f, -2.8f, -2.2f}, {}, 32.0f, 7.0f});
        }
        sheet.step(1.0f / 30.0f, static_cast<float>(k) / 30.0f, wind, {}, 0.0f, 8);
        const std::vector<Vec>& p = sheet.points();
        for (int i = 0; i < 24; ++i) {
            const auto at = [&p, i](int j) { return p[static_cast<size_t>(j * 24 + i)]; };
            for (int j = bar + 1; j < 32; ++j) {
                highest = std::max(highest, at(j).z - at(bar).z);
                for (int r = bar; r > 0; --r) {
                    const Vec low = at(r), high = at(r - 1);
                    if (at(j).y > low.y + 0.001f && at(j).y <= high.y) {
                        worst = std::max(worst, at(j).z - low.z - (high.z - low.z) * (at(j).y - low.y) / std::max(high.y - low.y, 1e-4f));
                        break;
                    }
                }
            }
        }
    }
    MESSAGE("front rises " << highest << " m over the bar, through the roof " << worst << " m");
    CHECK(highest > 0.05f);
    CHECK(worst < 0.02f);  // the bar itself is 2 cm thick and pushes the cloth off it
}

TEST_CASE("Cloth: a blast and a car going by stir what hangs, each only near it") {
    Wind wind;
    wind.eddies = 0.0f;
    wind.gusts.push_back({{0.0f, 0.0f, 0.0f}, {}, 20.0f, 4.0f});
    CHECK(windAt(wind, {1.0f, 0.0f, 0.0f}, 0.0f).x > 19.0f);
    CHECK(windAt(wind, {0.0f, -1.0f, 0.0f}, 0.0f).y < -19.0f);
    CHECK(length(windAt(wind, {4.5f, 0.0f, 0.0f}, 0.0f)) == 0.0f);
    Sheet flag, struck;
    const Hang& hang = clothHang("Banner");
    for (Sheet* sheet : {&flag, &struck}) {
        sheet->hang(hang, *clothRules().fabric(hang.fabric), 16, 20, 3U);
    }
    const Vec low{0.0f, 0.0f, -0.8f * hang.height};
    struck.knock(low, {0.0f, 8.0f, 0.0f}, 0.3f);
    float most = 0.0f;
    for (int k = 0; k < 10; ++k) {
        flag.step(1.0f / 60.0f, static_cast<float>(k) / 60.0f, Wind{}, Shapes{}, 0.0f, 10);
        struck.step(1.0f / 60.0f, static_cast<float>(k) / 60.0f, Wind{}, Shapes{}, 0.0f, 10);
    }
    for (size_t n = 0; n < flag.points().size(); ++n) {
        most = std::max(most, distance(flag.points()[n], struck.points()[n]));
    }
    CHECK(most > 0.05f);
    CHECK(struck.worstStretch() < 1.15f);
}

TEST_CASE("Cloth: the rag on a torn piece settles on it, its edges fall, and it comes to rest") {
    // A drum of flesh on its side with a sleeve of cloth that stands out past both ends.
    TornCloth::Start start;
    for (int k = 0; k <= 24; ++k) {
        for (int n = 0; n < 40; ++n) {
            const float turn = 6.2831853f * static_cast<float>(n) / 40.0f, along = -0.12f + 0.01f * static_cast<float>(k);
            start.body.push_back({along * 0.8f, 0.14f * std::cos(turn), 0.14f * std::sin(turn)});
            start.cloth.push_back({along, 0.15f * std::cos(turn), 0.15f * std::sin(turn)});
        }
    }
    for (int n = 0; n < 40; ++n) {
        const float turn = 6.2831853f * static_cast<float>(n) / 40.0f;
        start.edge.push_back({-0.12f, 0.15f * std::cos(turn), 0.15f * std::sin(turn)});
        start.edge.push_back({0.12f, 0.15f * std::cos(turn), 0.15f * std::sin(turn)});
    }
    start.up = {1.0f, 0.0f, 0.0f};
    start.front = {0.0f, 0.0f, 1.0f};
    start.fabric = *clothRules().fabric("shirting");
    TornCloth rag;
    CLOTH_REQUIRE(rag.start(start));
    const Plane ground{{0.0f, 0.0f, 1.0f}, -0.15f};
    int frames = 0;
    while (!rag.still() && frames < 180) {
        rag.step(1.0f / 30.0f, static_cast<float>(frames++) / 30.0f, {0.0f, 0.0f, -9.81f}, {}, &ground, 0.3f);
    }
    rag.finish();
    CHECK(rag.still());
    MESSAGE("still after " << frames << " frames");
    // The top edge past the flesh sank; the middle still lies on it; nothing went under the ground or far off.
    const Vec top{0.12f, 0.0f, 0.15f}, middle{0.0f, 0.0f, 0.15f};
    CHECK(rag.moveOf(top).z < -0.004f);
    CHECK((middle + rag.moveOf(middle)).z > 0.135f);
    for (const Vec& p : start.cloth) {
        const Vec now = p + rag.moveOf(p);
        CHECK(std::isfinite(now.x + now.y + now.z));
        CHECK(distance(now, p) < 0.2f);
        CHECK(now.z > -0.18f);
    }
    // Too little cloth hangs nowhere.
    start.cloth.resize(10);
    CHECK_FALSE(rag.start(start));
}

TEST_CASE("Cloth: holes, slashes and burns lie where the garment was hit, and wear frays it") {
    const WornBody body = clothBody();
    const std::vector<WornPoint> shirt = clothShirt();
    WornDamage damage;
    damage.seed = 9U;
    const std::vector<float> whole = damageTexels(shirt, body, damage);
    CHECK(*std::max_element(whole.begin(), whole.end()) == 0.0f);
    damage.marks.push_back({colony::ClothMarkKind::Hole, colony::ClothPlace::LeftArm, 9, 77});
    damage.marks.push_back({colony::ClothMarkKind::Slash, colony::ClothPlace::Torso, 60, 5});
    damage.marks.push_back({colony::ClothMarkKind::Hole, colony::ClothPlace::LeftLeg, 9, 5});  // a shirt has none
    const std::vector<float> row = damageTexels(shirt, body, damage);
    CLOTH_REQUIRE(row.size() == static_cast<size_t>(kDamageMarks) * 8U);
    CHECK(row == damageTexels(shirt, body, damage));
    CHECK(row[0] > 0.12f);   // on the left sleeve
    CHECK(row[3] > 0.0f);
    CHECK(row[8 + 2] > 0.99f);  // on the trunk, over the hips
    CHECK(row[8 + 2] < 1.5f);
    CHECK(row[16 + 3] == 0.0f);
    damagesum::tearsRow() = &row;
    const damagesum::float3 blue{0.10f, 0.20f, 0.45f};
    const auto shade = [&](float x, float y, float z, float kind) { return damagesum::ClothDamageAt(0, {x, y, z}, blue, kind, 0.0005f); };
    // The hole is dark in its middle and everything a hand away is as it was; the same for a knit and for hide.
    for (const float kind : {0.0f, 1.0f, 2.0f}) {
        float darkest = 1.0f;
        for (int n = 0; n < 60; ++n) {
            const float a = 0.0004f * static_cast<float>(n % 8), b = 0.8f * static_cast<float>(n);
            const damagesum::FClothDamage at = shade(row[0] + a * std::cos(b), row[1] + a * std::sin(b), row[2], kind);
            darkest = std::min(darkest, at.Colour.x + at.Colour.y + at.Colour.z);
        }
        CHECK(darkest < 0.4f * (blue.x + blue.y + blue.z));
        const damagesum::FClothDamage far = shade(0.0f, 0.16f, 1.45f, kind);
        CHECK(far.Colour.z == doctest::Approx(blue.z).epsilon(0.02));
    }
    // Known to be hit here: the mark goes there.
    damage.marks.resize(1);
    damage.spots.push_back(shirt[30].at);
    const std::vector<float> spotted = damageTexels(shirt, body, damage);
    CHECK(distance(Vec{spotted[0], spotted[1], spotted[2]}, shirt[30].at) < 0.03f);
    // Worn out: thin places and frayed hems come by themselves.
    WornDamage old;
    old.wear = 0.9f;
    const std::vector<float> rags = damageTexels(shirt, body, old);
    int many = 0;
    for (size_t n = 0; n < static_cast<size_t>(kDamageMarks); ++n) {
        many += rags[n * 8U + 3U] > 0.0f ? 1 : 0;
        CHECK((rags[n * 8U + 3U] <= 0.0f || rags[n * 8U + 7U] >= 64.0f));
    }
    CHECK(many >= 3);
}

TEST_CASE("Cloth: wrinkles stand up only where the cloth is pushed together, and stiff cloth folds wider") {
    const auto highest = [](float round, float down, float wave) {
        float most = 0.0f;
        for (int n = 0; n < 900; ++n) {
            most = std::max(most, damagesum::ClothFoldHeight(0.011f * static_cast<float>(n % 30), 0.013f * static_cast<float>(n / 30), round, down, 0.0f, wave));
        }
        return most;
    };
    CHECK(highest(0.0f, 0.0f, 0.03f) == 0.0f);
    CHECK(highest(-0.05f, -0.05f, 0.03f) == 0.0f);
    CHECK(highest(0.0f, 0.06f, 0.03f) > 0.001f);
    CHECK(highest(0.3f, 0.3f, 0.03f) < 0.015f);
    CHECK(highest(0.0f, 0.06f, 0.06f) > highest(0.0f, 0.06f, 0.03f));
    const WornBody body = clothBody();
    const std::vector<WornShell> shells = WornShell::dress(clothShirt(), clothFitted("knit"), body, 24, 32);
    WornCloth thin, stiff;
    thin.start(&shells, *clothRules().fabric("knit"));
    stiff.start(&shells, *clothRules().fabric("leather"));
    CHECK(stiff.wave() > 1.3f * thin.wave());
}

TEST_CASE("Cloth: a new model or garment is cloth by its name, without a rule of its own") {
    std::vector<PieceRule> pieces;
    std::string error;
    CLOTH_REQUIRE(readPieceRules(clothText("/../assets/cloth_pieces.json"), pieces, error));
    const auto has = [&pieces](const char* name) {
        size_t from = 0;
        const PieceRule* const rule = pieceRuleFor(pieces, name, from);
        return rule != nullptr && clothRules().hang(rule->hang) >= 0;
    };
    CHECK(has("SM_New_Curtain_07"));
    CHECK(has("SM_ClanWarFlag"));
    CHECK(has("MarketAwning_Red"));
    CHECK_FALSE(has("SM_SteelTable"));
    std::vector<WornRule> worn;
    CLOTH_REQUIRE(readWornRules(clothText("/../assets/cloth_pieces.json"), worn, error));
    CHECK(wornRuleFor(worn, "SK_Man_NewBlouse") == nullptr);  // no rule of its own: it goes by its stuff
    const WornRule* const vest = wornRuleFor(worn, "SK_Man_TacticalVest");
    CLOTH_REQUIRE(vest != nullptr);
    CHECK(vest->still);
}
