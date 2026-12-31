#pragma once

#include "ColonySim/ClothMotion.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony::cloth {

// Dresses a model's cloth for the wind (docs/design/cloth.md "Models"): finds each hanging piece in the model's triangles,
// tells every point of it where on the cloth it lies, and where the model only has a plain sheet, puts a fine one with a
// hem and its rips in its place. The numbers go into the model's spare texture coordinates, so any drawer can show it:
//   1: u across the top, v down (0 to 1)
//   2: x kPieceMark + hang * kPieceTurns + turn (what the shader looks the film up by; anything under the mark is not cloth),
//      y ten times how far in front of the cloth the point lies in metres, or 2 for a model that has its own folds
//   3: width and height in metres, in steps of 1/128 (never the same for two pieces of one model, which tells them apart)
// All small enough whole numbers or fractions to survive half precision.
constexpr float kPieceMark = 1024.0f;
constexpr int kPieceTurns = 64;
constexpr float kPieceFolded = 2.0f;

struct PieceRule {
    std::string mesh;                 // the model's name; '*' stands for anything
    std::vector<std::string> slots;   // material slots that are the cloth ('*' stands for anything)
    std::vector<std::string> along;   // slots that ride on it: emblems, ropes sewn on
    std::vector<std::string> trim;    // slots that are also poles or fittings: only a loose part that borders the whole cloth rides on it
    std::string hang;
    bool fresh = false;               // put a fine sheet in place of what is there (a flat rectangle); else keep its own folds
    bool split = true;                // every loose part of the slots is a piece of its own; false: one piece
    bool backwards = false;           // a flag held by the end further from the model's middle
    bool any = false;                 // a general rule for models nobody named: only where no rule above it fits
    float smallest = 0.12f;           // parts smaller than this (metres, longest side) are left alone
};
COLONY_API bool readPieceRules(const std::string& json, std::vector<PieceRule>& out, std::string& error);
COLONY_API const PieceRule* pieceRuleFor(const std::vector<PieceRule>& rules, const std::string& mesh, size_t& from);

// A model's triangles, metres, z up. Points are not shared between slots.
struct ModelPoint {
    Vec at, normal;
    float u = 0.0f, v = 0.0f;         // its own picture's
    float cloth[6] = {};              // the three pairs above; all 0: not cloth
    float colour[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};
struct ModelPart {
    std::string slot;
    std::vector<ModelPoint> points;
    std::vector<int> corners;         // three a triangle
};

struct PieceFound {
    int hang = -1;
    float width = 0.0f, height = 0.0f, yaw = 0.0f;
    Vec top;                          // the middle of its top edge
    bool fresh = false;
};
// Changes the parts as `rule` says. `detail` 0 finest; each step halves a fresh sheet's points.
COLONY_API std::vector<PieceFound> dressModel(const PieceRule& rule, const Rules& rules, std::vector<ModelPart>& parts, int detail);

// A coarser version of the same model: its pieces take the finest one's sizes and turns, so they feel the same wind at the same moment
// and nothing jumps when the version changes.
COLONY_API void samePieces(const std::vector<PieceFound>& finest, const std::vector<PieceFound>& here, std::vector<ModelPart>& parts);

// A model as it stands in the world.
struct Standing {
    Vec at;
    float yaw = 0.0f, scale = 1.0f;
    float open = 1.0f;
};
// Tells the pieces of one model apart; the shader and UClothSubsystem work out the same.
inline float pieceSeed(float width, float height) { return width * 79.1f + height * 48.9f; }
// What the shader reads out of a point's numbers. Its `origin` is left at the model's; only live cloth needs the piece's own.
COLONY_API Piece pieceOf(const ModelPoint& point, const Standing& model, float& ahead, bool& folded);
// Where a dressed model's point is now, and its normal: what ClothShader.hlsl does. `near`: the live slot that has this piece.
COLONY_API Vec drape(const Rules& rules, const Motion& motion, const WeatherNow& weather, const Live::Slot* near, const Standing& model, const ModelPoint& point, Vec& normal);

// Small creases and crumples that repeat every `size` pixels each way: heights 0 to 1, for the material's close-up bumps.
COLONY_API std::vector<float> creaseTile(int size, uint32_t seed);

}  // namespace colony::cloth
