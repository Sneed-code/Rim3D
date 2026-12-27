// What hands hold and weapons meet in an execution (docs/design/executions.md).
#include "ColonySim/ExecutionFit.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony::execfit {

using namespace arm;

namespace {

constexpr double kExecFitUnit = 1.2132;  // the places below are measured on the clips' own man
constexpr double kExecFitMostHeld = 0.28;    // metres: further than that the clip is left alone rather than an arm stretched
constexpr double kExecFitMostWeapon = 0.18;

const char* const kExecFitNames[] = {"None", "Neck", "Nape", "Throat", "Hair", "HeadSide", "Face", "Shoulder", "UpperArm", "Back", "Chest", "Ribs"};

double execFitEase(double from, double to, double t) {
    const double u = std::clamp((t - from) / (to - from), 0.0, 1.0);
    return u * u * u * (u * (6.0 * u - 15.0) + 10.0);
}

V3 execFitMix(const V3& a, const V3& b, double t) { return add(mul(a, 1.0 - t), mul(b, t)); }

V3 execFitFlat(const V3& v, const V3& n) { return sub(v, mul(n, dot(v, n))); }

V3 execFitPalm(const pairfit::Body& body, int side) { return execFitMix(body.wrist[side], body.knuckle[side], 0.85); }

// No further than `most`, and eased up to it, so that nothing stops dead.
V3 execFitWithin(const V3& v, double most) {
    const double l = length(v);
    return l < 1.0e-6 ? v : mul(v, most * std::tanh(l / most) / l);
}

}  // namespace

Mark markFrom(const std::string& name) {
    for (size_t i = 1; i < std::size(kExecFitNames); ++i) {
        if (name == kExecFitNames[i]) {
            return static_cast<Mark>(i);
        }
    }
    return Mark::None;
}

bool markOn(const pairfit::Body& body, Mark mark, const V3& by, const V3& up, V3& at) {
    const double k = body.size * kExecFitUnit;
    const V3 spine = normal(sub(body.neck, body.pelvis));
    const V3 top = normal(sub(body.head, body.neck));
    const V3 face = normal(execFitFlat(body.front, top));
    const V3 toKiller = normal(execFitFlat(sub(by, body.chest), up));
    const auto off = [&](const V3& from, const V3& way, double metres) { return add(from, mul(way, metres * k)); };
    switch (mark) {
        case Mark::Neck:
            at = execFitMix(body.neck, body.head, 0.4);
            return true;
        case Mark::Nape:
            at = off(execFitMix(body.neck, body.chest, 0.25), body.front, -0.074);
            return true;
        case Mark::Throat:
            at = off(execFitMix(body.neck, body.head, 0.5), face, 0.06);
            return true;
        case Mark::Hair:
            at = off(off(body.head, top, 0.12), face, -0.075);
            return true;
        case Mark::HeadSide:
            at = off(off(body.head, top, 0.06), up, 0.085);
            return true;
        case Mark::Face:
            at = off(off(body.head, top, 0.05), face, 0.10);
            return true;
        case Mark::Shoulder: {
            const int near = dot(sub(body.shoulder[1], body.shoulder[0]), toKiller) > 0.0 ? 1 : 0;
            at = off(body.shoulder[near], up, 0.058);
            return true;
        }
        case Mark::UpperArm: {
            const int near = dot(sub(body.shoulder[1], body.shoulder[0]), toKiller) > 0.0 ? 1 : 0;
            at = off(off(body.shoulder[near], spine, -0.14), up, 0.066);
            return true;
        }
        case Mark::Back:
            at = off(execFitMix(body.neck, body.chest, 0.5), up, 0.15);
            return true;
        case Mark::Chest:
            at = off(off(execFitMix(body.chest, body.neck, 0.45), up, 0.14), toKiller, 0.08);
            return true;
        case Mark::Ribs:
            at = off(off(execFitMix(body.pelvis, body.neck, 0.32), toKiller, 0.075), up, 0.08);
            return true;
        case Mark::None:
            break;
    }
    return false;
}

std::vector<Contacts> contactsFrom(const DefDatabase& defs) {
    std::vector<Contacts> out;
    const Def* def = defs.find("Rules", "ExecutionMoves");
    if (def == nullptr) {
        return out;
    }
    const auto num = [&](const std::string& path) { return static_cast<float>(def->number(path.c_str(), 0.0)); };
    for (size_t i = 0; i < def->count("moves"); ++i) {
        const std::string at = "moves." + std::to_string(i);
        Contacts c;
        c.aim = markFrom(def->text((at + ".aim").c_str()));
        c.reach = num(at + ".reach");
        c.duringFrom = num(at + ".during.0");
        c.duringTo = num(at + ".during.1");
        c.headFrom = num(at + ".head.0");
        c.headTo = num(at + ".head.1");
        for (size_t b = 0; b < def->count((at + ".beats").c_str()); ++b) {
            const std::string one = at + ".beats." + std::to_string(b);
            const std::string cue = def->text((one + ".cue").c_str());
            if (cue == "sever" || cue == "crush" || cue == "chop" || cue == "bash" || cue == "punch" || cue == "stab") {
                c.lands.push_back(num(one + ".at"));
            }
        }
        for (size_t h = 0; h < def->count((at + ".held").c_str()); ++h) {
            const std::string one = at + ".held." + std::to_string(h);
            c.held.push_back({def->text((one + ".hand").c_str()) == "r" ? 1 : 0, markFrom(def->text((one + ".on").c_str())), num(one + ".from"), num(one + ".to")});
        }
        out.push_back(std::move(c));
    }
    return out;
}

Shift shiftFor(const Contacts& contacts, float time, const pairfit::Body& mine, const pairfit::Body& victim, const V3& way, bool bothOnIt, const V3& up, double metre) {
    Shift out;
    const double t = static_cast<double>(time);
    // The weapon.
    double on = 0.0;
    for (const float at : contacts.lands) {
        const double b = static_cast<double>(at);
        on = std::max(on, execFitEase(b - 0.28, b - 0.02, t) * (1.0 - execFitEase(b + 0.10, b + 0.40, t)));
    }
    double during = 0.0;
    if (contacts.duringTo > contacts.duringFrom) {
        during = execFitEase(static_cast<double>(contacts.duringFrom) - 0.4, static_cast<double>(contacts.duringFrom), t) *
                 (1.0 - execFitEase(static_cast<double>(contacts.duringTo), static_cast<double>(contacts.duringTo) + 0.3, t));
        on = std::max(on, during);
    }
    V3 spot;
    if (on > 0.0 && markOn(victim, contacts.aim, mine.pelvis, up, spot)) {
        const V3 out0 = normal(way);
        V3 miss = sub(spot, add(execFitPalm(mine, 1), mul(out0, static_cast<double>(contacts.reach) * metre)));
        if (during > 0.0) {
            // How far along itself it lies in the body is the clip's: it saws, it is driven in.
            miss = execFitMix(miss, execFitFlat(miss, out0), during);
        }
        out.hand[1] = execFitWithin(miss, kExecFitMostWeapon * metre);
        out.weight[1] = on;
        if (bothOnIt) {
            out.hand[0] = out.hand[1];
            out.weight[0] = on;
        }
    }
    for (const Held& h : contacts.held) {
        const double w = execFitEase(static_cast<double>(h.from) - 0.35, static_cast<double>(h.from) - 0.02, t) *
                         (1.0 - execFitEase(static_cast<double>(h.to), static_cast<double>(h.to) + 0.35, t));
        if (w <= 0.0 || !markOn(victim, h.on, mine.pelvis, up, spot)) {
            continue;
        }
        // From one thing to the next (off the weapon, onto the body) it goes over smoothly.
        const double had = out.weight[h.hand];
        const V3 there = execFitWithin(sub(spot, execFitPalm(mine, h.hand)), kExecFitMostHeld * metre);
        out.hand[h.hand] = execFitMix(out.hand[h.hand], there, w / (w + had));
        out.weight[h.hand] = std::max(w, had);
    }
    return out;
}

}  // namespace colony::execfit
