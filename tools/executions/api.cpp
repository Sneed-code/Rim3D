// The executions' fit (ColonySim/ExecutionFit.h) for the previews: the same code the game runs, plain arrays in and out.
#include "ColonySim/ExecutionFit.h"

#include "ColonySim/Defs.h"

#include <cstdio>

using namespace colony;
using namespace colony::execfit;

namespace {
Book gBook;

V3 get(const double* p) { return {p[0], p[1], p[2]}; }

Frame frameOf(const double* f) { return {get(f), get(f + 3), get(f + 6), get(f + 9), f[12], f[13]}; }

std::vector<V3> jointsOf(const double* p) {
    std::vector<V3> out;
    for (size_t i = 0; i < gBook.bones.size(); ++i) {
        out.push_back(get(p + 3 * i));
    }
    return out;
}
}  // namespace

extern "C" {

int ef_load(const char* data) {
    DefDatabase db;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(data, db, errors);
    gBook = Book::read(db);
    for (size_t i = 0; i < errors.size() && i < 20; ++i) {
        std::printf("%s\n", errors[i].c_str());
    }
    return static_cast<int>(gBook.tracks.size());
}

// frame: origin, ahead, right, up, unit, size. out: grip, way, two, touching; then for each hand its weight and wrist; the slide.
int ef_at(const char* motion, double time, const double* frame, const double* joints, double reach, double behind, double* out) {
    const Track* t = gBook.find(motion);
    if (t == nullptr) {
        return 0;
    }
    const Frame f = frameOf(frame);
    const std::vector<V3> j = jointsOf(joints);
    const Weapon w = weaponAt(*t, time, f, j, reach);
    const double head[] = {w.grip.x, w.grip.y, w.grip.z, w.way.x, w.way.y, w.way.z, w.two, w.touching};
    for (int i = 0; i < 8; ++i) {
        out[i] = head[i];
    }
    for (int h = 0; h < 2; ++h) {
        V3 at;
        out[8 + 4 * h] = handAt(*t, h, time, f, j, at);
        out[9 + 4 * h] = at.x;
        out[10 + 4 * h] = at.y;
        out[11 + 4 * h] = at.z;
    }
    out[16] = slide(*t, f, reach, behind);
    return w.on ? 2 : 1;
}

// weapon: grip and way, changed in place. tubes: n of a, b, ra, rb.
void ef_clear(double* weapon, double reach, double behind, double thick, const double* tubes, int n, double share) {
    std::vector<unclip::Tube> list;
    for (int i = 0; i < n; ++i) {
        const double* t = tubes + 8 * i;
        list.push_back({get(t), get(t + 3), t[6], t[7]});
    }
    Weapon w;
    w.on = true;
    w.grip = get(weapon);
    w.way = get(weapon + 3);
    clearOf(w, reach, behind, thick, list, share, 1.0);
    const double out[] = {w.grip.x, w.grip.y, w.grip.z, w.way.x, w.way.y, w.way.z};
    for (int i = 0; i < 6; ++i) {
        weapon[i] = out[i];
    }
}
}
