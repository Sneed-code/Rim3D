// The game's own roots (ColonySim/RootShape.h) for rootfx.py. No sim, no Unreal.
#include "ColonySim/RootShape.h"

#include <algorithm>

using namespace colony::roots;

namespace {
struct Held {
    Bundle bundle;
    Mesh mesh;
    std::vector<Piece> pieces;
};
std::vector<Move> movesOf(int bones, const float* m) {
    std::vector<Move> out(static_cast<size_t>(bones));
    for (Move& to : out) {
        to.x = {m[0], m[1], m[2]};
        to.y = {m[3], m[4], m[5]};
        to.z = {m[6], m[7], m[8]};
        to.by = {m[9], m[10], m[11]};
        m += 12;
    }
    return out;
}
void put(const Mesh& mesh, float* v, uint32_t* t) {
    for (const Vertex& a : mesh.vertices) {
        for (const float f : {a.at.x, a.at.y, a.at.z, a.normal.x, a.normal.y, a.normal.z, a.round, a.along, a.young, a.earth}) {
            *v++ = f;
        }
    }
    std::copy(mesh.triangles.begin(), mesh.triangles.end(), t);
}
}  // namespace

extern "C" {
void* roots_wrap(int n, const float* at, const int* bone, unsigned seed, float fine) {
    std::vector<Skin> skin(static_cast<size_t>(n));
    for (Skin& s : skin) {
        s.at = {at[0], at[1], at[2]};
        s.bone = *bone++;
        at += 3;
    }
    Numbers numbers;
    numbers.seed = seed;
    numbers.fine = fine;
    return new Held{Bundle::wrap(numbers, skin, Ground{}), {}, {}};
}
void roots_free(void* h) { delete static_cast<Held*>(h); }
void roots_about(void* h, float* size, float* bound, int* strands, int* bursts) {
    const Bundle& b = static_cast<Held*>(h)->bundle;
    *size = b.size();
    *bound = b.bound();
    *strands = static_cast<int>(b.strands().size());
    *bursts = static_cast<int>(b.bursts().size());
}
void roots_bursts(void* h, float* out) {
    for (const Burst& b : static_cast<Held*>(h)->bundle.bursts()) {
        for (const float f : {b.at.x, b.at.y, b.at.z, b.way.x, b.way.y, b.way.z, b.fat, b.when}) {
            *out++ = f;
        }
    }
}
// Every place along every strand: where, how thick, which order, how held.
int roots_knots(void* h, float* out) {
    int n = 0;
    for (const Strand& s : static_cast<Held*>(h)->bundle.strands()) {
        for (const Knot& k : s.knots) {
            if (out != nullptr) {
                for (const float f : {k.at.x, k.at.y, k.at.z, k.fat, static_cast<float>(s.order), k.hold, k.when, k.along}) {
                    *out++ = f;
                }
            }
            ++n;
        }
    }
    return n;
}
void roots_mesh(void* h, float age, float wither, float strain, int bones, const float* moves, int* vertices, int* triangles) {
    Held& held = *static_cast<Held*>(h);
    held.bundle.mesh({age, wither, strain}, movesOf(bones, moves), held.mesh);
    *vertices = static_cast<int>(held.mesh.vertices.size());
    *triangles = static_cast<int>(held.mesh.triangles.size() / 3);
}
void roots_get(void* h, float* v, uint32_t* t) { put(static_cast<Held*>(h)->mesh, v, t); }
int roots_tear(void* h, float age, float strain, int bones, const float* moves) {
    Held& held = *static_cast<Held*>(h);
    held.pieces = held.bundle.tear({age, 0.0f, strain}, movesOf(bones, moves));
    return static_cast<int>(held.pieces.size());
}
void roots_piece(void* h, int i, float* middle, float* litres, int* vertices, int* triangles) {
    const Piece& p = static_cast<Held*>(h)->pieces[static_cast<size_t>(i)];
    middle[0] = p.middle.x;
    middle[1] = p.middle.y;
    middle[2] = p.middle.z;
    *litres = p.litres;
    *vertices = static_cast<int>(p.mesh.vertices.size());
    *triangles = static_cast<int>(p.mesh.triangles.size() / 3);
}
void roots_piece_get(void* h, int i, float* v, uint32_t* t) { put(static_cast<Held*>(h)->pieces[static_cast<size_t>(i)].mesh, v, t); }
}
