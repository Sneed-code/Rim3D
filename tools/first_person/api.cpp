// The first person rule (FirstPersonView.h) for look.py: plain numbers in and out. Built by fp.py.
#include "ColonySim/Defs.h"
#include "ColonySim/FirstPersonView.h"

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

struct Session {
    fp::GunHold hold;
    fp::Rest rest;
    fp::State state;
    std::vector<fp::ReloadStep> steps;
};
std::unique_ptr<DefDatabase> gDefs;
std::string gErrors;

fp::V3 v3(const double*& p) {
    const fp::V3 v{p[0], p[1], p[2]};
    p += 3;
    return v;
}
void put(double*& o, const fp::V3& v) {
    *o++ = v.x;
    *o++ = v.y;
    *o++ = v.z;
}
void put(double*& o, const fp::Mat& m) {
    put(o, m.x);
    put(o, m.y);
    put(o, m.z);
}

}  // namespace

extern "C" {

const char* fp_defs(const char* path, const char* text) {
    DefSource source;
    source.kind = "FirstPerson";
    source.name = path;
    source.text = text;
    gDefs = std::make_unique<DefDatabase>();
    std::vector<std::string> errors;
    gErrors.clear();
    if (!DefDatabase::build({source}, "", *gDefs, errors)) {
        for (const std::string& e : errors) {
            gErrors += e + "\n";
        }
    }
    return gErrors.c_str();
}

void* fp_open(const char* gun, const char* family, int twoHanded) {
    auto s = std::make_unique<Session>();
    if (!gDefs || !fp::gunHoldFor(*gDefs, gun, family, twoHanded != 0, s->hold)) {
        return nullptr;
    }
    return s.release();
}
void fp_close(void* h) { delete static_cast<Session*>(h); }
const char* fp_name(void* h) { return static_cast<Session*>(h)->hold.name.c_str(); }
int fp_one(void* h) { return static_cast<Session*>(h)->hold.oneHand ? 1 : 0; }
double fp_draw(void* h) { return static_cast<Session*>(h)->hold.draw; }
void fp_dot(void* h, double* o) { const auto d = static_cast<Session*>(h)->hold.dot; o[0] = d.x; o[1] = d.y; o[2] = d.z; }
double fp_eye_back(void* h) { return static_cast<Session*>(h)->hold.eyeBack; }

// Tries another place for the off hand: at, fingers, palm, the elbow's swing (without what its shape adds).
void fp_off(void* h, const double* p) {
    fp::GunHold& g = static_cast<Session*>(h)->hold;
    g.off.at = v3(p);
    g.off.fingers = v3(p);
    g.off.palm = v3(p);
    g.off.swing = *p;
    for (auto& [name, all] : g.shapes) {
        for (auto& s : all) {
            s.move = {};
        }
    }
}

void fp_rest(void* h, const double* p, double size) {
    fp::Rest& r = static_cast<Session*>(h)->rest;
    r.size = size;
    r.neck = v3(p);
    for (int s = 0; s < 2; ++s) {
        r.clavicle[s] = v3(p);
        r.shoulder[s] = v3(p);
        r.elbow[s] = v3(p);
        r.wrist[s] = v3(p);
        for (auto& finger : r.finger[s]) {
            for (auto& joint : finger) {
                joint = v3(p);
            }
        }
        for (auto& joint : r.thumb[s]) {
            joint = v3(p);
        }
    }
}

void fp_reload(void* h, int count, const char* const* hands, const double* seconds, const int* moves, const int* source, const int* bolt) {
    Session& s = *static_cast<Session*>(h);
    s.steps.clear();
    for (int i = 0; i < count; ++i) {
        s.steps.push_back({hands[i], seconds[i], moves[i] != 0, source[i], bolt[i] != 0});
    }
}

// in: seconds aim yawRate pitchRate pitch speed strafe sprint fall landed drawn room motion shots kick, grip off sight muzzle
// stock, plan step share handAt boltAt, pull. out: gun(12) chest(9) neck(3) offOn offInGun(12) offSpot(12) rise wall, then per arm
// clavicle upper lower hand fingers thumb (19 turns) shoulder elbow wrist shortBy bent.
void fp_step(void* h, const double* in, double* o) {
    Session& s = *static_cast<Session*>(h);
    fp::Input i;
    i.seconds = in[0];
    i.aim = in[1];
    i.yawRate = in[2];
    i.pitchRate = in[3];
    i.pitch = in[4];
    i.speed = in[5];
    i.strafe = in[6];
    i.sprint = in[7] > 0.5;
    i.fall = in[8];
    i.landed = in[9];
    i.drawn = in[10];
    i.room = in[11];
    i.motion = in[12];
    i.shots = static_cast<int>(in[13]);
    i.kick = in[14];
    const double* p = in + 15;
    i.grip = v3(p);
    i.offAt = v3(p);
    i.sight = v3(p);
    i.muzzle = v3(p);
    i.stock = v3(p);
    i.reload.plan = static_cast<int>(*p++);
    i.reload.step = static_cast<int>(*p++);
    i.reload.share = *p++;
    i.reload.handAt = v3(p);
    i.reload.boltAt = v3(p);
    i.pull = *p++;
    i.reload.steps = &s.steps;
    fp::Drawn d;
    fp::step(s.hold, s.rest, i, s.state, d);
    put(o, d.gun.at);
    put(o, d.gun.turn);
    put(o, d.chest);
    put(o, d.neck);
    *o++ = d.offOn;
    put(o, d.offInGun.at);
    put(o, d.offInGun.turn);
    put(o, d.offSpotInGun.at);
    put(o, d.offSpotInGun.turn);
    *o++ = d.recoilRise;
    *o++ = d.wall;
    for (const fp::Arm& a : d.arm) {
        put(o, a.clavicle);
        put(o, a.upper);
        put(o, a.lower);
        put(o, a.hand);
        for (const auto& finger : a.finger) {
            for (const auto& joint : finger) {
                put(o, joint);
            }
        }
        for (const auto& joint : a.thumb) {
            put(o, joint);
        }
        put(o, a.shoulder);
        put(o, a.elbow);
        put(o, a.wrist);
        *o++ = a.shortBy;
        *o++ = a.bent;
    }
}

}  // extern "C"
