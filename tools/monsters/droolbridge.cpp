// The game's own drool (ColonySim/Drool.h) for the film tool: see drool.py.
#include "ColonySim/Drool.h"

using namespace colony::drool;

namespace {
struct Held {
    Mouth mouth;
    Mesh mesh;
    std::vector<Landing> landed;
};
std::vector<V> droolbridgeRead(const float* p, int n) {
    std::vector<V> out;
    for (int i = 0; i < n; ++i) out.push_back({p[i * 3], p[i * 3 + 1], p[i * 3 + 2]});
    return out;
}
}  // namespace

extern "C" {
void* drool_new(int n, const float* wet, const float* free_, const int* with, float size, int seed) {
    std::vector<Place> places;
    for (int i = 0; i < n; ++i) places.push_back({wet[i], free_[i], with[i]});
    Held* h = new Held();
    h->mouth.begin(places, size, static_cast<uint64_t>(seed));
    return h;
}
void drool_free(void* h) { delete static_cast<Held*>(h); }
void drool_step(void* handle, float seconds, int n, const float* at, const float* out, float wet) {
    Held* h = static_cast<Held*>(handle);
    h->mouth.step({}, seconds, droolbridgeRead(at, n), droolbridgeRead(out, n), wet, {}, [](const V&) { return 0.0f; });
}
int drool_landed(void* handle, float* out, int most) {
    Held* h = static_cast<Held*>(handle);
    int k = 0;
    for (const Landing& l : h->mouth.landed()) {
        if (k < most) {
            out[k * 4] = l.at.x, out[k * 4 + 1] = l.at.y, out[k * 4 + 2] = l.at.z, out[k * 4 + 3] = l.radius;
            ++k;
        }
    }
    return k;
}
void drool_draw(void* handle, int sides, int* points, int* triangles) {
    Held* h = static_cast<Held*>(handle);
    h->mesh = {};
    h->mouth.draw(h->mesh, sides);
    *points = static_cast<int>(h->mesh.points.size());
    *triangles = static_cast<int>(h->mesh.triangles.size() / 3);
}
const float* drool_points(void* h) { return &static_cast<Held*>(h)->mesh.points.data()->x; }
const int* drool_triangles(void* h) { return static_cast<Held*>(h)->mesh.triangles.data(); }
void drool_count(void* handle, int* out) {
    const Mouth::Count c = static_cast<Held*>(handle)->mouth.count();
    out[0] = c.hanging, out[1] = c.between, out[2] = c.falling, out[3] = c.broke, out[4] = c.fell, out[5] = c.thrown;
}
}
