// The feet rule (ColonySim/FootPlant.h) for stage.py: plain arrays in and out.
#include "ColonySim/FootPlant.h"

using namespace colony;

extern "C" {
void* plant_new() { return new FootPlant(); }

// p: ankles, balls, hips, knees (left then right), xyz each. out: both ankles, the hips' drop, active, feet held (bits),
// steps, the ways the knees point.
void plant_step(void* self, const float* p, const float* leg, const float* flat, float size, float dt, int on, const float* shown, float* out) {
    FootPlant& f = *static_cast<FootPlant*>(self);
    FootPlantIn in;
    for (int s = 0; s < 2; ++s) {
        in.ankle[s] = {p[3 * s], p[3 * s + 1], p[3 * s + 2]};
        in.ball[s] = {p[6 + 3 * s], p[7 + 3 * s], p[8 + 3 * s]};
        in.hip[s] = {p[12 + 3 * s], p[13 + 3 * s], p[14 + 3 * s]};
        in.knee[s] = {p[18 + 3 * s], p[19 + 3 * s], p[20 + 3 * s]};
        in.leg[s] = leg[s];
        in.flatAnkle[s] = flat[s];
        in.flatBall[s] = flat[2 + s];
    }
    in.size = size;
    if (!f.active()) {
        LegVec at[2];
        for (int s = 0; s < 2 && shown != nullptr; ++s) {
            at[s] = {shown[3 * s], shown[3 * s + 1], shown[3 * s + 2]};
        }
        f.begin(in, shown != nullptr ? at : nullptr);
    }
    f.step(in, dt, on != 0);
    for (int s = 0; s < 2; ++s) {
        out[3 * s] = f.ankle(s).x;
        out[3 * s + 1] = f.ankle(s).y;
        out[3 * s + 2] = f.ankle(s).z;
    }
    for (int s = 0; s < 2; ++s) {
        out[10 + 3 * s] = f.knee(s).x;
        out[11 + 3 * s] = f.knee(s).y;
        out[12 + 3 * s] = f.knee(s).z;
    }
    out[6] = f.drop();
    out[7] = f.active() ? 1.0f : 0.0f;
    out[8] = static_cast<float>((f.held(0) ? 1 : 0) + (f.held(1) ? 2 : 0));
    out[9] = static_cast<float>(f.steps());
}
}
