#include "ColonySim/TalkScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kTalkFilmWide = 36.0f;    // mm
constexpr float kTalkHeadShare = 0.13f;   // a head's height, of the body's
constexpr float kTalkFail = 1000.0f;      // a shot that can't be used costs at least this much
constexpr float kTalkGoodView = 6.0f;     // a technique is only for where there is a good view for it: no dearer than this

// ---- Vectors ---------------------------------------------------------------------------------------

FilmVec operator+(const FilmVec& a, const FilmVec& b) { return FilmVec{a.x + b.x, a.y + b.y, a.z + b.z}; }
FilmVec operator-(const FilmVec& a, const FilmVec& b) { return FilmVec{a.x - b.x, a.y - b.y, a.z - b.z}; }
FilmVec operator*(const FilmVec& a, float k) { return FilmVec{a.x * k, a.y * k, a.z * k}; }
float talkDot(const FilmVec& a, const FilmVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float talkLength(const FilmVec& a) { return std::sqrt(talkDot(a, a)); }
FilmVec talkUnit(const FilmVec& a, const FilmVec& otherwise = FilmVec{1.0f, 0.0f, 0.0f}) {
    const float far = talkLength(a);
    return far > 1.0e-5f ? a * (1.0f / far) : otherwise;
}
FilmVec talkFlat(const FilmVec& a) { return FilmVec{a.x, a.y, 0.0f}; }
FilmVec talkMix(const FilmVec& a, const FilmVec& b, float t) { return a + (b - a) * t; }

// Cosine and sine of every 5 degrees up to 90: the same bits on every machine.
constexpr float kTalkTurns[19][2] = {{1.0f, 0.0f},
                                     {0.99619470f, 0.08715574f},
                                     {0.98480775f, 0.17364818f},
                                     {0.96592583f, 0.25881905f},
                                     {0.93969262f, 0.34202014f},
                                     {0.90630779f, 0.42261826f},
                                     {0.86602540f, 0.5f},
                                     {0.81915204f, 0.57357644f},
                                     {0.76604444f, 0.64278761f},
                                     {0.70710678f, 0.70710678f},
                                     {0.64278761f, 0.76604444f},
                                     {0.57357644f, 0.81915204f},
                                     {0.5f, 0.86602540f},
                                     {0.42261826f, 0.90630779f},
                                     {0.34202014f, 0.93969262f},
                                     {0.25881905f, 0.96592583f},
                                     {0.17364818f, 0.98480775f},
                                     {0.08715574f, 0.99619470f},
                                     {0.0f, 1.0f}};

// `v` turned about the upright by a multiple of 5 degrees, towards `side` (+1 or -1).
FilmVec talkTurn(const FilmVec& v, int degrees, float side) {
    int d = ((degrees % 360) + 360) % 360;
    float c = 1.0f;
    float s = 0.0f;
    const auto at = [](int deg) { return static_cast<size_t>(deg / 5); };
    if (d <= 90) {
        c = kTalkTurns[at(d)][0];
        s = kTalkTurns[at(d)][1];
    } else if (d <= 180) {
        c = -kTalkTurns[at(180 - d)][0];
        s = kTalkTurns[at(180 - d)][1];
    } else if (d <= 270) {
        c = -kTalkTurns[at(d - 180)][0];
        s = -kTalkTurns[at(d - 180)][1];
    } else {
        c = kTalkTurns[at(360 - d)][0];
        s = -kTalkTurns[at(360 - d)][1];
    }
    s *= side;
    return FilmVec{v.x * c - v.y * s, v.x * s + v.y * c, v.z};
}

// ---- What is in the way ---------------------------------------------------------------------------

// The square of the distance between two stretches p-q and a-b (Ericson).
float talkApartSq(const FilmVec& p, const FilmVec& q, const FilmVec& a, const FilmVec& b) {
    const FilmVec d1 = q - p;
    const FilmVec d2 = b - a;
    const FilmVec r = p - a;
    const float la = talkDot(d1, d1);
    const float le = talkDot(d2, d2);
    const float f = talkDot(d2, r);
    float s = 0.0f;
    float t = 0.0f;
    if (la <= 1.0e-9f && le <= 1.0e-9f) {
        return talkDot(r, r);
    }
    if (la <= 1.0e-9f) {
        t = std::clamp(f / le, 0.0f, 1.0f);
    } else {
        const float c = talkDot(d1, r);
        if (le <= 1.0e-9f) {
            s = std::clamp(-c / la, 0.0f, 1.0f);
        } else {
            const float e = talkDot(d1, d2);
            const float bottom = la * le - e * e;
            s = bottom > 1.0e-9f ? std::clamp((e * f - c * le) / bottom, 0.0f, 1.0f) : 0.0f;
            t = (e * s + f) / le;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / la, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((e - c) / la, 0.0f, 1.0f);
            }
        }
    }
    const FilmVec gap = (p + d1 * s) - (a + d2 * t);
    return talkDot(gap, gap);
}

enum class TalkShot : uint8_t { Over, Medium, Close, Two, Wide, Any };
const char* talkShotName(TalkShot s) {
    switch (s) {
        case TalkShot::Over: return "over";
        case TalkShot::Medium: return "medium";
        case TalkShot::Close: return "close";
        case TalkShot::Two: return "two";
        case TalkShot::Wide: return "wide";
        default: return "any";
    }
}

struct TalkCamera {
    FilmVec at;
    FilmVec to;    // where it has gone by the end
    FilmVec look;
    FilmVec lookTo;
    float lens = 50.0f;
    float lensTo = 0.0f;  // 0: the same
    float cost = kTalkFail * 10.0f;
    bool ok = false;
};

// Everything a choice of shots needs to know about the place.
class TalkCrew {
public:
    TalkCrew(const std::vector<TalkBody>& bodies, const FilmSight& sight, const TalkRules& rules, float aspect)
        : bodies_(bodies), sight_(sight), rules_(rules), shapes_(talkShapes(bodies)), high_(kTalkFilmWide / std::max(1.0f, aspect)) {}

    // The best camera for a shot of `who` with `other` (-1: nobody), which looks at `gaze`.
    TalkCamera find(TalkShot shot, int who, int other, const FilmVec* entry = nullptr, int technique = -1) {
        const std::tuple<int, int, int, bool, int> key{static_cast<int>(shot), who, other, entry != nullptr, technique};
        const auto known = found_.find(key);
        if (known != found_.end()) {
            return known->second;
        }
        TalkCamera best;
        if (sideOf(who, other) == 0.0f) {
            // The side of the line between them the camera stays on, for good: the one that shows both of them better.
            float least = 0.0f;
            float side = 1.0f;
            for (const float one : {1.0f, -1.0f}) {
                setSide(who, other, one);
                float cost = search(TalkShot::Over, who, other, nullptr).cost + search(TalkShot::Medium, who, other, nullptr).cost;
                if (other >= 0) {
                    cost += search(TalkShot::Over, other, who, nullptr).cost + search(TalkShot::Medium, other, who, nullptr).cost + search(TalkShot::Two, who, other, nullptr).cost;
                }
                if (one > 0.0f || cost < least - 0.01f) {
                    least = cost;
                    side = one;
                }
            }
            setSide(who, other, side);
        }
        best = search(shot, who, other, entry, technique < 0 ? nullptr : &rules_.techniques[static_cast<size_t>(technique)]);
        found_[key] = best;
        return best;
    }

private:
    const TalkBody& body(int i) const { return bodies_[static_cast<size_t>(i)]; }
    static float headOf(const TalkBody& b) { return kTalkHeadShare * b.height; }

    // Which way +1 is for two people doesn't depend on who of them speaks.
    float sideOf(int a, int b) const {
        const auto it = sides_.find({std::min(a, b), std::max(a, b)});
        return it == sides_.end() ? 0.0f : a < b || b < 0 ? it->second : -it->second;
    }
    void setSide(int a, int b, float side) { sides_[{std::min(a, b), std::max(a, b)}] = a < b || b < 0 ? side : -side; }

    FilmVec gazeOf(int who, int other) const {
        const TalkBody& b = body(who);
        if (other >= 0) {
            return talkUnit(talkFlat(body(other).face - b.face), FilmVec{b.toX, b.toY, 0.0f});
        }
        return FilmVec{b.toX, b.toY, 0.0f};
    }

    // What is wrong with a camera there, looking there: from kTalkFail on it can't be used.
    float judge(TalkShot shot, const FilmVec& at, const FilmVec& look, float lens, int who, int other, const FilmVec* entry, bool grid, float roll = 0.0f) const {
        if (sight_.blocked(at, rules_.cameraClearM)) {
            return kTalkFail * 3.0f;
        }
        const bool pair = (shot == TalkShot::Two || shot == TalkShot::Wide) && other >= 0;
        for (const TalkShape& s : shapes_) {
            const float clear = s.r + rules_.bodyClearM;
            if (talkApartSq(at, at, s.a, s.b) < clear * clear) {
                return kTalkFail * 2.5f;
            }
        }
        const FilmVec ahead = talkUnit(look - at);
        const FilmVec level = talkUnit(FilmVec{ahead.y, -ahead.x, 0.0f});
        const FilmVec upright{level.y * ahead.z - level.z * ahead.y, level.z * ahead.x - level.x * ahead.z, level.x * ahead.y - level.y * ahead.x};
        // The picture leans only a little: the first terms of the sine and cosine do.
        const float lean = roll * 0.0174532925f;
        const float leanSin = lean - lean * lean * lean / 6.0f;
        const float leanCos = 1.0f - lean * lean * 0.5f;
        const FilmVec right = level * leanCos + upright * leanSin;
        const FilmVec up = upright * leanCos - level * leanSin;
        const float wideTan = 0.5f * kTalkFilmWide / lens;
        const float highTan = 0.5f * high_ / lens;
        const auto framed = [&](const FilmVec& p, float edge) {
            const FilmVec d = p - at;
            const float deep = talkDot(d, ahead);
            return deep > 0.05f && std::fabs(talkDot(d, right)) <= deep * wideTan * edge && std::fabs(talkDot(d, up)) <= deep * highTan * edge;
        };
        float cost = 0.0f;
        const auto seen = [&](int i, const FilmVec& face, bool real) {
            const TalkBody& b = body(i);
            const float head = headOf(b);
            const FilmVec to = talkUnit(talkFlat(at - face));
            const FilmVec across{-to.y, to.x, 0.0f};
            // The eyes, both cheeks, the brow and the chin, on the side the camera sees.
            const FilmVec front = face + to * (head * 0.35f);
            const std::array<FilmVec, 5> points{front, front + across * (head * 0.3f) + FilmVec{0.0f, 0.0f, -head * 0.15f}, front - across * (head * 0.3f) + FilmVec{0.0f, 0.0f, -head * 0.15f},
                                                front + FilmVec{0.0f, 0.0f, head * 0.35f}, front + FilmVec{0.0f, 0.0f, -head * 0.45f}};
            for (const FilmVec& p : points) {
                if (!framed(p, 0.94f)) {
                    return false;
                }
                for (const TalkShape& s : shapes_) {
                    if ((s.body == i && (s.head || !real)) || (!real && s.body == 0)) {
                        continue;
                    }
                    const float r = s.r + 0.015f;
                    if (talkApartSq(at, p, s.a, s.b) < r * r) {
                        return false;
                    }
                }
                if (!sight_.clear(at, p, 0.03f)) {
                    return false;
                }
            }
            return true;
        };
        if (!seen(who, body(who).face, true) || (pair && !seen(other, body(other).face, true))) {
            return kTalkFail * 2.0f;
        }
        if (entry != nullptr && !seen(0, *entry, false)) {
            cost += 4.0f;  // the way in isn't seen from its first step
        }
        // From where the face looks: not its back.
        const auto facing = [&](int i, int whom) {
            const FilmVec to = talkUnit(talkFlat(at - body(i).face));
            return talkDot(to, gazeOf(i, whom));
        };
        const float turned = facing(who, other);
        const float least = shot == TalkShot::Any ? 0.0f : shot == TalkShot::Wide || shot == TalkShot::Two ? -0.35f : 0.2f;
        if (turned < least) {
            return kTalkFail * 1.5f;
        }
        cost += shot == TalkShot::Wide || shot == TalkShot::Two ? 0.0f : std::max(0.0f, 0.8f - turned) * 2.0f;
        if (!grid) {
            return cost;
        }
        // And nothing of the place fills the picture before them.
        const float deep = std::max(0.3f, talkDot(body(who).face - at, ahead) - 0.45f * body(who).girth);
        int shut = 0;
        int covered = 0;
        constexpr int kTalkAcross = 7;
        constexpr int kTalkDown = 3;
        for (int i = 0; i < kTalkAcross; ++i) {
            for (int j = 0; j < kTalkDown; ++j) {
                const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(kTalkAcross) * 2.0f - 1.0f;
                const float v = (static_cast<float>(j) + 0.5f) / static_cast<float>(kTalkDown) * 2.0f - 1.0f;
                const FilmVec p = at + (ahead + right * (u * wideTan) + up * (v * highTan)) * deep;
                // Lower than the chest, a table or the grass may be in the picture.
                if (!sight_.clear(at, p, 0.0f)) {
                    shut += j == 0 ? 1 : 2;
                } else {
                    for (const TalkShape& s : shapes_) {
                        if (s.body != who && !(pair && s.body == other) && talkApartSq(at, p, s.a, s.b) < s.r * s.r) {
                            covered += s.body == other && shot == TalkShot::Over ? 1 : 3;
                            break;
                        }
                    }
                }
            }
        }
        const float share = static_cast<float>(shut) / static_cast<float>(kTalkAcross * (1 + 2 * (kTalkDown - 1)));
        if (share > rules_.blockedShare) {
            return kTalkFail + share * 100.0f;
        }
        const float bodies = static_cast<float>(covered) / static_cast<float>(kTalkAcross * kTalkDown);
        if (bodies > 0.5f) {
            return kTalkFail + bodies * 100.0f;
        }
        return cost + share * 12.0f + bodies * 3.0f;
    }

    void consider(TalkShot shot, const TalkCamera& tried, int who, int other, const FilmVec* entry, TalkCamera& best, const TalkTechnique* how = nullptr) const {
        const float own = tried.cost;
        if (own >= best.cost) {
            return;
        }
        const float roll = how != nullptr ? how->roll : 0.0f;
        float spoilt = judge(shot, tried.at, tried.look, tried.lens, who, other, entry, true, roll);
        TalkCamera one = tried;
        if (spoilt < kTalkFail) {
            // The far end of its move too, and every 25 cm of the way; else half the move, else it stands still.
            const auto wayClear = [&](const TalkCamera& c) {
                const float end = c.lensTo > 0.0f ? c.lensTo : c.lens;
                if (judge(shot, c.to, c.lookTo, end, who, other, nullptr, true, roll) >= kTalkFail) {
                    return false;
                }
                const int steps = std::max(2, static_cast<int>(talkLength(c.to - c.at) / 0.25f) + 1);
                for (int i = 1; i < steps; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(steps);
                    if (judge(shot, talkMix(c.at, c.to, t), talkMix(c.look, c.lookTo, t), c.lens + (end - c.lens) * t, who, other, nullptr, false, roll) >= kTalkFail) {
                        return false;
                    }
                }
                return true;
            };
            bool moves = wayClear(one);
            if (!moves && how != nullptr && how->push != 0.0f) {
                one.to = talkMix(one.at, one.to, 0.5f);
                one.lookTo = talkMix(one.look, one.lookTo, 0.5f);
                one.lensTo = one.lensTo > 0.0f ? 0.5f * (one.lens + one.lensTo) : 0.0f;
                spoilt += 0.3f;
                moves = wayClear(one);
                if (!moves && std::fabs(how->push) > 0.1f) {
                    return;  // the move is what it is for
                }
            }
            if (!moves) {
                one.to = one.at;
                one.lookTo = one.look;
                one.lensTo = 0.0f;
                spoilt += 0.3f;
            }
        }
        one.cost = own + spoilt;
        one.ok = spoilt < kTalkFail;
        if (one.cost < best.cost) {
            best = one;
        }
    }

    TalkCamera search(TalkShot shot, int who, int other, const FilmVec* entry, const TalkTechnique* how = nullptr) const {
        TalkCamera best;
        if (how != nullptr) {
            best.cost = kTalkGoodView;
        }
        const float tight = how != nullptr ? how->tight : 1.0f;
        const float lead = how != nullptr ? how->lead : 1.0f;
        const float lensLeast = how != nullptr ? how->lens : 0.0f;
        const float lensMost = how != nullptr ? how->lensMost : 300.0f;
        const float rise = how != nullptr ? how->rise : 0.0f;
        const TalkBody& a = body(who);
        const float side = sideOf(who, other);
        const float head = headOf(a);
        const FilmVec gaze = gazeOf(who, other);
        const FilmVec across{-gaze.y * side, gaze.x * side, 0.0f};
        const auto pushed = [&](TalkCamera& c, float usual) {
            const float share = how != nullptr && how->push != 0.0f ? how->push : usual;
            c.to = c.at + (c.look - c.at) * share;
            c.lookTo = c.look;
            c.lensTo = how != nullptr && how->stretch ? std::clamp(c.lens * (1.0f - share), 18.0f, 135.0f) : 0.0f;
        };
        if (shot == TalkShot::Over) {
            if (other < 0) {
                return best;  // nobody's shoulder to look over
            }
            const TalkBody& o = body(other);
            const float size = o.height / 1.8f;
            static constexpr float kBack[] = {0.7f, 0.95f, 0.5f, 1.3f, 1.8f};
            static constexpr float kOff[] = {0.42f, 0.56f, 0.3f, 0.75f, 1.0f};
            static constexpr float kUp[] = {0.04f, 0.2f, 0.38f, -0.1f, 0.6f};
            static constexpr float kHeads[] = {3.3f, 4.4f, 2.6f};
            for (size_t i = 0; i < std::size(kBack); ++i) {
                for (size_t j = 0; j < std::size(kOff); ++j) {
                    for (size_t k = 0; k < std::size(kUp); ++k) {
                        for (size_t h = 0; h < std::size(kHeads); ++h) {
                            TalkCamera c;
                            c.cost = 0.5f * static_cast<float>(i) + 0.5f * static_cast<float>(j) + 0.4f * static_cast<float>(k) + 0.8f * static_cast<float>(h);
                            if (c.cost >= best.cost) {
                                continue;
                            }
                            const float wide = (o.girth - 1.0f) * 0.12f * size;
                            c.at = o.face + gaze * (kBack[i] * size) + across * (kOff[j] * size + wide) + FilmVec{0.0f, 0.0f, kUp[k] * size + rise * talkLength(a.face - o.face)};
                            const float far = talkLength(a.face - c.at);
                            const float want = far * high_ / (kHeads[h] * tight * head);
                            c.lens = std::clamp(want, 26.0f, 85.0f);
                            c.cost += std::fabs(want - c.lens) * 0.02f;
                            // The face a third in from the side it looks away from, and above the middle.
                            const float tall = far * high_ / c.lens;
                            c.look = a.face - across * (tall * 0.16f) + FilmVec{0.0f, 0.0f, -0.1f * tall};
                            pushed(c, 0.03f);
                            consider(shot, c, who, other, entry, best, how);
                        }
                    }
                }
            }
            return best;
        }
        if (shot == TalkShot::Close || shot == TalkShot::Medium) {
            const float heads = (shot == TalkShot::Close ? 2.1f : 4.2f) * tight;
            static constexpr int kAngles[] = {30, 40, 20, 50, 60, 10, 70};
            static constexpr float kLenses[] = {65.0f, 50.0f, 85.0f, 40.0f, 32.0f};
            static constexpr float kUp[] = {0.02f, 0.18f, -0.12f, 0.4f, -0.3f};
            for (const bool crossed : {false, true}) {
                for (size_t i = 0; i < std::size(kAngles); ++i) {
                    for (size_t j = 0; j < std::size(kLenses); ++j) {
                        for (size_t k = 0; k < std::size(kUp); ++k) {
                            TalkCamera c;
                            // Over the line between them only when there is no other way.
                            c.cost = (crossed ? 9.0f : 0.0f) + 0.35f * static_cast<float>(i) + 0.45f * static_cast<float>(j) + 0.5f * static_cast<float>(k);
                            if (c.cost >= best.cost) {
                                continue;
                            }
                            c.lens = std::min(std::max(kLenses[j], lensLeast), lensMost);
                            const float tall = heads * head;
                            const float far = tall * c.lens / high_;
                            const FilmVec way = talkTurn(gaze, kAngles[i], crossed ? -side : side);
                            c.at = a.face + way * far + FilmVec{0.0f, 0.0f, kUp[k] * a.height / 1.8f + rise * far};
                            c.look = a.face + gaze * (tall * 0.14f * lead) + FilmVec{0.0f, 0.0f, (shot == TalkShot::Close ? -0.06f : -0.2f) * tall};
                            pushed(c, shot == TalkShot::Close ? 0.07f : 0.05f);
                            consider(shot, c, who, other, entry, best, how);
                        }
                    }
                }
            }
            return best;
        }
        if (shot == TalkShot::Two || shot == TalkShot::Wide) {
            const bool wide = shot == TalkShot::Wide;
            if (other < 0 && !wide) {
                return best;
            }
            const TalkBody& o = other >= 0 ? body(other) : a;
            const FilmVec middle = talkMix(a.face, o.face, 0.5f);
            const float between = talkLength(talkFlat(o.face - a.face));
            const float faceGap = std::fabs(a.face.z - o.face.z);
            const float most = std::max(head, headOf(o));
            const float bodyTall = std::max(a.face.z, o.face.z) + 0.7f * most - std::min(a.feet.z, o.feet.z);
            // For the wide one the height of the frame is varied: all of them, or as much as the room allows.
            static constexpr float kShares[] = {1.3f, 1.0f, 0.75f, 0.55f};
            static constexpr int kAngles[] = {0, 20, -20, 35, -35, 50, -50, 65, -65};
            static constexpr float kLenses[] = {40.0f, 32.0f, 50.0f, 26.0f, 65.0f};
            static constexpr float kUp[] = {0.05f, 0.35f, -0.25f, 0.8f};
            for (const bool crossed : {false, true}) {
                for (size_t h = 0; h < (wide ? std::size(kShares) : size_t{1}); ++h) {
                    for (size_t i = 0; i < std::size(kAngles); ++i) {
                        // Seen from so far round, they stand closer together in the picture.
                        const FilmVec start = other >= 0 ? across * (crossed ? -1.0f : 1.0f) : talkTurn(gaze, 35, crossed ? -side : side);
                        const FilmVec way = talkTurn(start, kAngles[i], 1.0f);
                        const float apart = std::fabs(talkDot(FilmVec{-way.y, way.x, 0.0f}, gaze)) * between;
                        const float needWide = apart + (wide ? 1.2f : 3.4f * most * std::max(a.girth, o.girth));
                        const float needTall = wide ? bodyTall * kShares[h] : faceGap + 3.0f * most;
                        const float tall = std::max(needTall, needWide * high_ / kTalkFilmWide);
                        for (size_t j = 0; j < std::size(kLenses); ++j) {
                            for (size_t k = 0; k < std::size(kUp); ++k) {
                                TalkCamera c;
                                c.cost = (crossed ? 6.0f : 0.0f) + 1.2f * static_cast<float>(h) + 0.4f * static_cast<float>(i) + 0.4f * static_cast<float>(j) + 0.5f * static_cast<float>(k);
                                if (c.cost >= best.cost) {
                                    continue;
                                }
                                c.lens = kLenses[j];
                                const float far = tall * c.lens / high_ + 0.5f * (between - apart);
                                c.look = wide ? FilmVec{middle.x, middle.y, std::max(a.face.z, o.face.z) + 0.9f * most - 0.5f * tall + (tall > needTall ? 0.0f : 0.02f)}
                                              : middle + FilmVec{0.0f, 0.0f, -0.12f * tall};
                                if (wide && tall > 1.35f * bodyTall) {
                                    c.look.z = middle.z - 0.15f * tall;  // with the frame that high, their faces a little over its middle
                                }
                                c.at = FilmVec{middle.x + way.x * far, middle.y + way.y * far, middle.z + kUp[k]};
                                pushed(c, wide ? 0.14f : 0.05f);
                                consider(shot, c, who, other, entry, best, how);
                            }
                        }
                    }
                }
            }
            return best;
        }
        // Anything from which the face is seen.
        static constexpr int kRound[] = {0, 20, 340, 40, 320, 60, 300, 80, 280};
        static constexpr float kLenses[] = {50.0f, 35.0f, 24.0f, 70.0f};
        static constexpr float kUp[] = {0.05f, 0.4f, -0.3f, 0.9f};
        static constexpr float kHeads[] = {4.0f, 2.4f, 6.5f};
        for (size_t h = 0; h < std::size(kHeads); ++h) {
            for (size_t i = 0; i < std::size(kRound); ++i) {
                for (size_t j = 0; j < std::size(kLenses); ++j) {
                    for (size_t k = 0; k < std::size(kUp); ++k) {
                        TalkCamera c;
                        c.cost = 0.6f * static_cast<float>(h) + 0.3f * static_cast<float>(i) + 0.4f * static_cast<float>(j) + 0.5f * static_cast<float>(k);
                        if (c.cost >= best.cost) {
                            continue;
                        }
                        c.lens = kLenses[j];
                        const float tall = kHeads[h] * head;
                        const FilmVec way = talkTurn(gaze, kRound[i], side == 0.0f ? 1.0f : side);
                        c.at = a.face + way * (tall * c.lens / high_) + FilmVec{0.0f, 0.0f, kUp[k] * a.height / 1.8f};
                        c.look = a.face + FilmVec{0.0f, 0.0f, -0.12f * tall};
                        pushed(c, 0.03f);
                        consider(shot, c, who, other, entry, best, how);
                    }
                }
            }
        }
        return best;
    }

    const std::vector<TalkBody>& bodies_;
    const FilmSight& sight_;
    const TalkRules& rules_;
    std::vector<TalkShape> shapes_;
    float high_ = 15.06f;  // the film's height between the black bars, mm
    std::map<std::pair<int, int>, float> sides_;
    std::map<std::tuple<int, int, int, bool, int>, TalkCamera> found_;
};

int talkIndex(const std::vector<TalkBody>& bodies, const std::string& key) {
    for (size_t i = 0; !key.empty() && i < bodies.size(); ++i) {
        if (bodies[i].key == key) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Gestures go round, so the same mood twice running isn't the same movement twice.
std::string talkGesture(const TalkLine& line, const TalkMood& mood, std::map<std::string, size_t>& used) {
    if (line.gesture == "none") {
        return {};
    }
    if (!line.gesture.empty() || mood.gestures.empty()) {
        return line.gesture;
    }
    return mood.gestures[used[mood.name]++ % mood.gestures.size()];
}

bool talkForced(const std::string& name, TalkShot& shot) {
    static constexpr std::pair<const char*, TalkShot> kForced[] = {
        {"over", TalkShot::Over}, {"close", TalkShot::Close}, {"medium", TalkShot::Medium}, {"two", TalkShot::Two}, {"wide", TalkShot::Wide}};
    for (const auto& [known, kind] : kForced) {
        if (name == known) {
            shot = kind;
            return true;
        }
    }
    return false;
}

int talkTechnique(const TalkRules& rules, const std::string& name) {
    for (size_t i = 0; !name.empty() && i < rules.techniques.size(); ++i) {
        if (rules.techniques[i].name == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// What a line is in its talk, for the techniques: the words of their `when`.
struct TalkMoment {
    bool last = false;      // nobody says anything after it
    bool turn = false;      // whoever says it said the one before in another mood
    bool peak = false;      // the strongest line of the talk
    bool question = false;
    bool toYou = false;     // said to the player's character, who answers only with her face
    std::string mood;       // never empty
    std::string before;     // the mood of the line before it, of somebody who stands there
};

bool talkListed(const std::vector<std::string>& list, const std::string& word) { return std::find(list.begin(), list.end(), word) != list.end(); }

std::vector<TalkMoment> talkMoments(const TalkScript& script, const TalkRules& rules, const std::vector<TalkBody>& bodies) {
    std::vector<TalkMoment> out(script.lines.size());
    const auto weight = [&](const std::string& name) {
        const TalkMood& m = rules.mood(name);
        return m.amount * (m.strong ? 1.5f : 1.0f);
    };
    std::map<std::string, std::string> moodOf;
    std::string before;
    float most = 1.2f;  // a talk in which nothing happens has no peak
    size_t peak = out.size();
    for (size_t i = 0; i < out.size(); ++i) {
        const TalkLine& said = script.lines[i];
        TalkMoment& m = out[i];
        m.mood = said.mood.empty() ? "plain" : said.mood;
        m.last = i + 1 == out.size();
        const auto known = moodOf.find(said.who);
        m.turn = known != moodOf.end() && known->second != m.mood;
        moodOf[said.who] = m.mood;
        const size_t end = said.text.find_last_not_of(" \"'");
        m.question = end != std::string::npos && said.text[end] == '?';
        m.toYou = !script.people.empty() && said.who != script.people.front() && (said.to.empty() || said.to == script.people.front());
        m.before = before;
        if (talkIndex(bodies, said.who) >= 0) {
            before = m.mood;
        }
        const float strength = weight(m.mood) + 0.7f * (said.answer.empty() ? 0.0f : weight(said.answer));
        if (out.size() >= 4 && strength >= most) {
            most = strength;
            peak = i;
        }
    }
    if (peak < out.size()) {
        out[peak].peak = true;
    }
    return out;
}

bool talkFits(const TalkTechnique& t, const TalkLine& said, const TalkMoment& m) {
    if ((!t.moods.empty() && !talkListed(t.moods, m.mood)) || (!t.answers.empty() && !talkListed(t.answers, said.answer))) {
        return false;
    }
    return std::all_of(t.when.begin(), t.when.end(), [&](const std::string& w) {
        return w == "last" ? m.last : w == "turn" ? m.turn : w == "peak" ? m.peak : w == "question" ? m.question : w == "toyou" ? m.toYou : w == "again" && talkListed(t.moods, m.before);
    });
}

}  // namespace

// ---- Bodies -----------------------------------------------------------------------------------------

void poseTalkBody(TalkBody& b) {
    const float lost = b.seated ? 0.5f * b.height - 0.5f : 0.0f;  // the legs of it, less the seat's height
    const float ahead = 0.045f * b.height;
    b.face = FilmVec{b.feet.x + b.toX * ahead, b.feet.y + b.toY * ahead, b.feet.z + 0.93f * b.height - lost};
    b.chest = FilmVec{b.feet.x, b.feet.y, b.feet.z + 0.72f * b.height - lost};
}

float talkBodyRadius(const TalkBody& b) { return 0.14f * b.height * b.girth + (b.wings ? 0.1f * b.height : 0.0f); }

std::vector<TalkShape> talkShapes(const std::vector<TalkBody>& bodies) {
    std::vector<TalkShape> out;
    for (size_t i = 0; i < bodies.size(); ++i) {
        const TalkBody& b = bodies[i];
        const int id = static_cast<int>(i);
        const float h = b.height;
        const FilmVec to{b.toX, b.toY, 0.0f};
        const FilmVec across{-b.toY, b.toX, 0.0f};
        const FilmVec head = b.face - to * (0.03f * h);
        const FilmVec under{b.chest.x, b.chest.y, 0.0f};
        const auto at = [&](float z) { return FilmVec{under.x, under.y, z}; };
        const float hips = b.seated ? b.feet.z + 0.55f : b.feet.z + 0.5f * h;
        out.push_back(TalkShape{head, head + FilmVec{0.0f, 0.0f, (b.horns ? 0.13f : 0.025f) * h}, 0.072f * h, id, true});
        // The trunk, and the shoulders across it.
        out.push_back(TalkShape{at(hips), at(b.chest.z), 0.085f * h * b.girth, id, false});
        out.push_back(TalkShape{at(b.chest.z + 0.06f * h) + across * (0.09f * h * b.girth), at(b.chest.z + 0.06f * h) - across * (0.09f * h * b.girth), 0.055f * h, id, false});
        out.push_back(TalkShape{at(b.feet.z + 0.1f) + to * (b.seated ? 0.35f : 0.0f), at(hips), 0.08f * h * b.girth, id, false});
        if (b.wings) {  // folded: from over the shoulders down the back
            for (const float side : {1.0f, -1.0f}) {
                const FilmVec back = at(0.0f) - to * (0.17f * h) + across * (0.11f * h * side);
                out.push_back(TalkShape{FilmVec{back.x, back.y, b.chest.z + 0.14f * h}, FilmVec{back.x, back.y, std::max(b.feet.z + 0.2f, b.chest.z - 0.45f * h)}, 0.08f * h, id, false});
            }
        }
        if (b.tail) {
            const FilmVec end = at(b.feet.z + 0.12f * h) - to * (0.5f * h);
            out.push_back(TalkShape{at(hips) - to * (0.08f * h), end, 0.05f * h, id, false});
        }
    }
    return out;
}

// ---- Reading ----------------------------------------------------------------------------------------

const TalkMood& TalkRules::mood(const std::string& name) const {
    static const TalkMood kPlain{"plain", "neutral", 0.0f, std::string(), false, {}};
    const auto named = [&](const std::string& n) { return std::find_if(moods.begin(), moods.end(), [&](const TalkMood& m) { return m.name == n; }); };
    auto it = named(name.empty() ? "plain" : name);
    if (it == moods.end()) {
        it = named("plain");
    }
    return it == moods.end() ? kPlain : *it;
}

bool hasTalk(const Def& def) { return def.count("talk.lines") > 0; }

TalkScript readTalk(const Def& def) {
    TalkScript out;
    for (size_t i = 0; i < def.count("talk.people"); ++i) {
        out.people.push_back(def.text(("talk.people." + std::to_string(i)).c_str()));
    }
    if (out.people.empty()) {
        out.people.push_back("you");
    }
    out.enter = def.flag("talk.enter");
    out.opening = def.flag("talk.opening", true);
    for (size_t i = 0; i < def.count("talk.lines"); ++i) {
        const std::string at = "talk.lines." + std::to_string(i) + ".";
        const auto text = [&](const char* field) { return def.text((at + field).c_str()); };
        TalkLine line;
        line.who = text("who");
        line.to = text("to");
        line.text = text("text");
        line.voice = text("voice");
        line.mood = text("mood");
        line.answer = text("answer");
        line.gesture = text("gesture");
        line.shot = text("shot");
        line.seconds = static_cast<float>(def.number((at + "for").c_str(), 0.0));
        line.pause = static_cast<float>(def.number((at + "pause").c_str(), -1.0));
        out.lines.push_back(std::move(line));
    }
    return out;
}

TalkRules readTalkRules(const DefDatabase& defs) {
    TalkRules r;
    const Def* def = defs.find("Rules", "TalkScenes");
    if (def == nullptr) {
        return r;
    }
    const auto set = [&](float& value, const char* field) { value = static_cast<float>(def->number(field, static_cast<double>(value))); };
    set(r.lettersPerSecond, "lettersPerSecond");
    set(r.lineMinSeconds, "lineMinSeconds");
    set(r.lineExtraSeconds, "lineExtraSeconds");
    set(r.pauseSeconds, "pauseSeconds");
    set(r.openingSeconds, "openingSeconds");
    set(r.longLineSeconds, "longLineSeconds");
    set(r.listenSeconds, "listenSeconds");
    set(r.holdSeconds, "holdSeconds");
    set(r.fadeSeconds, "fadeSeconds");
    set(r.gestureSeconds, "gestureSeconds");
    r.twoEvery = static_cast<int>(def->number("twoEvery", r.twoEvery));
    set(r.walkSpeed, "walkSpeed");
    set(r.personalM, "personalM");
    set(r.cameraClearM, "cameraClearM");
    set(r.bodyClearM, "bodyClearM");
    set(r.blockedShare, "blockedShare");
    set(r.moveMaxM, "moveMaxM");
    set(r.cutMinSeconds, "cutMinSeconds");
    set(r.moveSpeed, "moveSpeed");
    for (size_t i = 0; i < def->count("techniques"); ++i) {
        const std::string at = "techniques." + std::to_string(i) + ".";
        const auto words = [&](std::vector<std::string>& to, const char* field) {
            for (size_t k = 0; k < def->count((at + field).c_str()); ++k) {
                to.push_back(def->text((at + field + "." + std::to_string(k)).c_str()));
            }
        };
        const auto number = [&](float& to, const char* field) { to = static_cast<float>(def->number((at + field).c_str(), static_cast<double>(to))); };
        TalkTechnique t;
        t.name = def->text((at + "name").c_str());
        t.listener = def->flag((at + "listener").c_str());
        words(t.moods, "moods");
        words(t.answers, "answers");
        words(t.when, "when");
        t.voice = def->flag((at + "voice").c_str());
        t.shot = def->text((at + "shot").c_str());
        number(t.tight, "tight");
        number(t.push, "push");
        number(t.rise, "rise");
        number(t.roll, "roll");
        number(t.shake, "shake");
        number(t.lead, "lead");
        number(t.lens, "lens");
        number(t.lensMost, "lensMost");
        number(t.fstop, "fstop");
        t.stretch = def->flag((at + "stretch").c_str());
        number(t.seconds, "seconds");
        number(t.early, "early");
        number(t.hold, "hold");
        t.gap = static_cast<int>(def->number((at + "gap").c_str(), t.gap));
        t.most = static_cast<int>(def->number((at + "most").c_str(), t.most));
        r.techniques.push_back(std::move(t));
    }
    for (const std::string& name : def->keys("moods")) {
        const std::string at = "moods." + name + ".";
        TalkMood m;
        m.name = name;
        m.face = def->text((at + "face").c_str(), "neutral");
        m.amount = static_cast<float>(def->number((at + "amount").c_str(), 0.5));
        m.feel = def->text((at + "feel").c_str());
        m.strong = def->flag((at + "strong").c_str());
        for (size_t i = 0; i < def->count((at + "gestures").c_str()); ++i) {
            m.gestures.push_back(def->text((at + "gestures." + std::to_string(i)).c_str()));
        }
        r.moods.push_back(std::move(m));
    }
    return r;
}

float talkLineSeconds(const TalkLine& line, const TalkRules& rules) {
    return line.seconds > 0.0f ? line.seconds : std::max(rules.lineMinSeconds, static_cast<float>(line.text.size()) / std::max(1.0f, rules.lettersPerSecond) + rules.lineExtraSeconds);
}

std::vector<std::string> talkProblems(const Film& base, const TalkScript& script, const TalkRules& rules) {
    std::vector<std::string> out;
    const auto person = [&](const std::string& key) { return std::find(script.people.begin(), script.people.end(), key) != script.people.end(); };
    for (const TalkLine& line : script.lines) {
        const auto tell = [&](const std::string& what) { out.push_back("\"" + line.text.substr(0, 24) + "\" " + what); };
        if (base.speaker(line.who) == nullptr) {
            tell("is said by \"" + line.who + "\", who isn't one of the speakers");
        }
        if (!script.people.empty() && line.who == script.people.front()) {
            tell("is said by the player's character, who never speaks");
        }
        if (!line.to.empty() && !person(line.to)) {
            tell("is said to \"" + line.to + "\", who doesn't stand there");
        }
        for (const std::string* mood : {&line.mood, &line.answer}) {
            if (!mood->empty() && std::none_of(rules.moods.begin(), rules.moods.end(), [&](const TalkMood& m) { return m.name == *mood; })) {
                tell("has the mood \"" + *mood + "\", which Rules/TalkScenes doesn't know");
            }
        }
        TalkShot shot = TalkShot::Any;
        if (!line.shot.empty() && line.shot != "listener" && !talkForced(line.shot, shot) && talkTechnique(rules, line.shot) < 0 &&
            std::none_of(base.shots.begin(), base.shots.end(), [&](const FilmShot& s) { return s.name == line.shot; })) {
            tell("asks for the shot \"" + line.shot + "\", which there isn't");
        }
        if (line.seconds > 0.0f && static_cast<float>(line.text.size()) > line.seconds * 19.0f) {
            tell("is too long to read in the time it has");
        }
    }
    return out;
}

// ---- The film ---------------------------------------------------------------------------------------

TalkPlan planTalk(const Film& base, const TalkScript& script, const std::vector<TalkBody>& bodies, const FilmSight& sight, const TalkRules& rules, const FilmVec* from) {
    TalkPlan plan;
    Film& film = plan.film;
    film = base;
    film.shots.clear();
    film.seconds = 0.0f;
    film.loose = true;
    const int cast = static_cast<int>(std::count_if(bodies.begin(), bodies.end(), [](const TalkBody& b) { return !b.key.empty(); }));
    if (bodies.empty() || cast == 0 || script.lines.empty()) {
        return plan;
    }
    TalkCrew crew(bodies, sight, rules, base.aspect > 0.1f ? base.aspect : 1.78f);
    const int second = cast > 1 ? 1 : -1;

    FilmVec entry;
    if (from != nullptr) {
        entry = *from + (bodies.front().face - bodies.front().feet);
    }

    // A camera for the shot, or the next best kind of shot that has one.
    const auto cameraFor = [&](TalkShot& shot, int& who, int& other, bool entering) {
        std::vector<std::tuple<TalkShot, int, int>> tries{{shot, who, other}};
        for (const TalkShot next : {TalkShot::Over, TalkShot::Medium, TalkShot::Close, TalkShot::Two, TalkShot::Any}) {
            if (next != shot) {
                tries.emplace_back(next, who, other);
            }
        }
        if (other >= 0) {  // or the other one, listening
            tries.emplace_back(TalkShot::Medium, other, who);
            tries.emplace_back(TalkShot::Any, other, who);
        }
        TalkCamera best;
        std::tuple<TalkShot, int, int> taken = tries.front();
        for (const auto& one : tries) {
            const TalkCamera found = crew.find(std::get<0>(one), std::get<1>(one), std::get<2>(one), entering ? &entry : nullptr);
            if (found.cost < best.cost) {
                best = found;
                taken = one;
            }
            if (best.ok) {
                break;
            }
        }
        std::tie(shot, who, other) = taken;
        return best;
    };

    struct Now {
        TalkShot shot = TalkShot::Any;
        int who = -2;
        bool named = false;
        float since = 0.0f;  // seconds into it already filled
        int technique = -1;
    } now;
    // When each technique was last used (as a number of shots), and how often.
    std::vector<std::pair<int, int>> spent(rules.techniques.size(), {-1000, 0});
    bool open = false;
    const auto close = [&] {
        if (open) {
            FilmShot& shot = film.shots.back();
            shot.seconds = std::max(0.5f, now.since);
            // A short shot goes only part of its move: never hurried.
            const float way = talkLength(shot.cameraTo.at - shot.camera.at);
            if (now.technique >= 0 && way > rules.moveSpeed * shot.seconds) {
                const float part = rules.moveSpeed * shot.seconds / way;
                shot.cameraTo.at = talkMix(shot.camera.at, shot.cameraTo.at, part);
                shot.lookTo.at = talkMix(shot.look.at, shot.lookTo.at, part);
                shot.lensTo = shot.lens + (shot.lensTo - shot.lens) * part;
            }
            film.seconds = shot.start + shot.seconds;
        }
        open = false;
    };
    // False: the picture would be the one there is, so it stays.
    const auto begin = [&](TalkShot shot, int who, int other, bool entering, int technique = -1) {
        const TalkShot asked = shot;
        const TalkTechnique* how = technique < 0 ? nullptr : &rules.techniques[static_cast<size_t>(technique)];
        const TalkCamera c = how != nullptr ? crew.find(shot, who, other, nullptr, technique) : cameraFor(shot, who, other, entering);
        if (open && !now.named && now.shot == shot && now.who == who && (technique < 0 || technique == now.technique)) {
            return false;
        }
        close();
        FilmShot made;
        made.name = std::to_string(film.shots.size() + 1) + " " + talkShotName(shot) + " " + (how != nullptr ? how->name + " " : std::string()) + bodies[static_cast<size_t>(who)].key;
        made.start = film.seconds;
        made.sure = true;
        made.any = true;
        made.camera.at = c.at;
        made.cameraTo.at = c.to;
        made.look.at = c.look;
        made.lookTo.at = c.lookTo;
        made.lens = c.lens;
        made.lensTo = c.lensTo > 0.0f ? c.lensTo : c.lens;
        made.ease = how != nullptr ? "soft" : "even";
        made.fstop = shot == TalkShot::Wide ? 5.6f : shot == TalkShot::Two ? 4.0f : 2.4f;
        made.focus = shot == TalkShot::Wide || shot == TalkShot::Two ? "" : "face:" + bodies[static_cast<size_t>(who)].key;
        made.shake = 0.25f;
        if (how != nullptr) {
            made.shake = how->shake;
            made.roll = 0.35f * how->roll;
            made.rollTo = how->roll;
            made.fstop = how->fstop > 0.0f ? how->fstop : made.fstop;
            spent[static_cast<size_t>(technique)] = {static_cast<int>(film.shots.size()), spent[static_cast<size_t>(technique)].second + 1};
            plan.used.push_back(how->name);
        }
        plan.cost += c.ok ? c.cost : 60.0f;
        if (!c.ok) {
            ++plan.unsure;
            plan.notes.push_back("shot " + made.name + ": no clear view from anywhere");
        } else if (shot != asked) {
            plan.cost += 2.0f;
            plan.notes.push_back("shot " + made.name + ": instead of " + talkShotName(asked));
        }
        film.shots.push_back(std::move(made));
        now = Now{shot, who, false, 0.0f, technique};
        open = true;
        return true;
    };
    // The first technique that fits a line, may be used again by now and has a clear view; -1: none. `shot`: the kind it would be without.
    const auto techniqueFor = [&](bool listener, const TalkLine& said, const TalkMoment& moment, bool seen, int who, int other, TalkShot& shot) {
        const int asked = talkTechnique(rules, said.shot);
        for (int i = 0; i < static_cast<int>(rules.techniques.size()); ++i) {
            const TalkTechnique& t = rules.techniques[static_cast<size_t>(i)];
            const auto& [last, times] = spent[static_cast<size_t>(i)];
            if (t.listener != listener || (i != asked && (!talkFits(t, said, moment) || (!seen && !t.voice)))) {
                continue;
            }
            TalkShot kind = shot;
            talkForced(t.shot, kind);
            const bool goesOn = open && now.technique == i && now.who == who;
            if (goesOn) {
                kind = now.shot;
                if (now.since + talkLineSeconds(said, rules) > rules.holdSeconds) {
                    continue;  // held long enough
                }
            } else {
                if (i != asked && (static_cast<int>(film.shots.size()) - last <= t.gap || (t.most > 0 && times >= t.most))) {
                    continue;
                }
                // The same picture but for a little is a jump, not a cut: nearer or further off, then. Much nearer is a cut.
                if (open && now.who == who && now.shot == kind && t.tight > 0.8f) {
                    if (kind != TalkShot::Close && kind != TalkShot::Medium) {
                        continue;
                    }
                    kind = kind == TalkShot::Close ? TalkShot::Medium : TalkShot::Close;
                }
            }
            if (crew.find(kind, who, other, nullptr, i).ok) {
                shot = kind;
                return i;
            }
        }
        return -1;
    };
    const auto cue = [&](float at, const char* what, const std::string& who, const std::string& value) {
        film.shots.back().cues.push_back(FilmCue{at, what, value, who});
    };

    // Everybody in the picture first; the player walks in.
    std::vector<std::string> looks(static_cast<size_t>(cast));
    const auto lookAt = [&](int who, int whom, float at) {
        if (who < 0 || who >= cast) {
            return;
        }
        const std::string& key = whom >= 0 ? bodies[static_cast<size_t>(whom)].key : std::string();
        std::string& before = looks[static_cast<size_t>(who)];
        if (before != key) {
            before = key;
            cue(at, "look", bodies[static_cast<size_t>(who)].key, key);
        }
    };
    if (script.opening || from != nullptr) {
        begin(TalkShot::Wide, 0, second, from != nullptr);
        now.since = rules.openingSeconds;
        if (from != nullptr) {
            film.shots.back().walk = true;
            now.since = std::max(now.since, talkLength(talkFlat(bodies.front().feet - *from)) / std::max(0.3f, rules.walkSpeed) + 0.9f);
        }
        lookAt(0, second, 0.0f);
        for (int i = 1; i < cast; ++i) {
            lookAt(i, 0, 0.0f);
        }
    }

    std::map<std::string, size_t> used;
    std::vector<std::string> faces(static_cast<size_t>(cast), "");
    int lastBody = second >= 0 ? second : 0;
    int cuts = 0;
    const std::vector<TalkMoment> moments = talkMoments(script, rules, bodies);
    for (size_t i = 0; i < script.lines.size(); ++i) {
        const TalkLine& said = script.lines[i];
        const TalkMoment& moment = moments[i];
        const int speaker = talkIndex(bodies, said.who);
        const int asked = talkIndex(bodies, said.to);
        // Said to whoever it says, else to the one who spoke before, else to the first who isn't the speaker.
        int listener = asked;
        if (listener < 0 || listener == speaker) {
            listener = speaker < 0 ? 0 : lastBody != speaker && lastBody >= 0 && lastBody < cast ? lastBody : speaker == 0 ? second : 0;
        }
        const float seconds = talkLineSeconds(said, rules);
        float quiet = said.pause >= 0.0f ? said.pause : rules.pauseSeconds;
        const TalkMood& mood = rules.mood(said.mood);
        // Nobody speaks with an unseen mouth: for a voice from elsewhere, the picture is of the one who hears it.
        const int shown = speaker >= 0 ? speaker : listener;
        const int beside = speaker >= 0 ? listener : (shown == 0 ? second : 0);

        TalkShot want = TalkShot::Over;
        bool cut = true;
        const auto own = std::find_if(base.shots.begin(), base.shots.end(), [&](const FilmShot& s) { return s.name == said.shot; });
        const bool named = !said.shot.empty() && own != base.shots.end();
        int subject = shown;
        int partner = beside;
        if (named) {
            close();
            FilmShot made = *own;
            made.start = film.seconds;
            made.any = true;
            film.shots.push_back(std::move(made));
            now = Now{TalkShot::Any, shown, true, 0.0f, -1};
            open = true;
            cut = false;
        } else if (talkForced(said.shot, want)) {
            cut = !(open && now.who == shown && now.shot == want);
        } else if (said.shot == "listener" && listener >= 0) {
            want = TalkShot::Medium;
            subject = listener;
            partner = speaker >= 0 ? speaker : partner;
        } else if (open && !now.named && now.who == shown && now.shot != TalkShot::Wide && now.shot != TalkShot::Two && now.since + seconds <= rules.holdSeconds && !(mood.strong && now.shot != TalkShot::Close && now.technique < 0) &&
                   !(moment.turn && now.since >= rules.cutMinSeconds)) {
            cut = false;  // it goes on speaking: the picture stays
        } else if (partner < 0 && rules.twoEvery > 0 && cuts % rules.twoEvery == rules.twoEvery - 1 && now.shot != TalkShot::Wide && !moment.peak) {
            want = TalkShot::Wide;  // one person and a voice: now and then how alone that is
        } else if (mood.strong) {
            want = TalkShot::Close;
        } else if (open && now.who == shown && !now.named && (now.shot == TalkShot::Over || now.shot == TalkShot::Medium)) {
            want = now.shot == TalkShot::Over ? TalkShot::Medium : TalkShot::Close;  // the same one still: nearer
        } else if (partner >= 0 && rules.twoEvery > 0 && cuts > 0 && cuts % rules.twoEvery == 0) {
            want = TalkShot::Two;
        } else if (partner < 0) {
            want = cuts % 2 == 0 ? TalkShot::Medium : TalkShot::Close;
        } else {
            want = cuts < 3 || cuts % 3 != 0 ? TalkShot::Over : TalkShot::Medium;
        }
        int technique = -1;
        if (!named && (said.shot.empty() || talkTechnique(rules, said.shot) >= 0) && (cut || !open || now.since >= (moment.peak ? 1.2f : rules.cutMinSeconds))) {
            TalkShot kind = want;
            technique = techniqueFor(false, said, moment, speaker >= 0, subject, partner, kind);
            if (technique >= 0) {
                cut = !(now.technique == technique && now.who == subject && now.shot == kind);
                want = kind;
                quiet += said.pause >= 0.0f ? 0.0f : rules.techniques[static_cast<size_t>(technique)].hold;
            }
        }
        if (cut && technique < 0 && open && !now.named && said.shot.empty() && now.who == subject && now.shot == want && now.since + seconds > rules.holdSeconds) {
            want = want == TalkShot::Close ? TalkShot::Medium : TalkShot::Close;  // held long enough: another picture of the same face
        }
        if (cut) {
            cuts += begin(want, subject, partner, false, technique) ? 1 : 0;
        }

        // What they do with it.
        const float at = now.since;
        lookAt(speaker, asked >= 0 || speaker >= 0 ? listener : -1, at);
        for (int k = 0; k < cast; ++k) {
            if (k != speaker) {
                lookAt(k, speaker >= 0 ? speaker : (k == 0 ? second : 0), at + 0.15f * static_cast<float>(k));
            }
        }
        const auto feel = [&](int who, const TalkMood& how, float when) {
            if (who < 0) {
                return;
            }
            std::string& before = faces[static_cast<size_t>(who)];
            if (before != how.name) {
                before = how.name;
                cue(when, "feel", bodies[static_cast<size_t>(who)].key, how.name);
            }
        };
        if (speaker >= 0) {
            feel(speaker, mood, at);
            cue(at, "talk", said.who, mood.name);
            if (const std::string gesture = talkGesture(said, mood, used); !gesture.empty()) {
                cue(at, "gesture", said.who, gesture);
                if (seconds > rules.gestureSeconds + 0.3f) {
                    cue(at + rules.gestureSeconds, "gesture", said.who, "none");  // once, not all through a long speech
                }
            }
        }
        if (!said.answer.empty()) {
            feel(listener, rules.mood(said.answer), at + std::min(1.0f, seconds * 0.4f));
        }

        FilmLine line;
        line.at = at;
        line.seconds = seconds;
        line.who = said.who;
        line.text = said.text;
        line.voice = said.voice;
        // A long speech: away to the one who listens, and back.
        const int hears = speaker >= 0 ? listener : -1;
        // (A slow move that has begun is not broken off, unless the speech is very long.)
        const bool creeping = technique >= 0 && std::fabs(rules.techniques[static_cast<size_t>(technique)].push) > 0.1f && seconds < 1.7f * rules.longLineSeconds;
        if (!named && !creeping && said.shot.empty() && hears >= 0 && seconds > rules.longLineSeconds) {
            const float first = seconds * 0.45f;
            const TalkShot talking = now.shot;
            line.carried = true;
            film.shots.back().lines.push_back(line);
            now.since += first;
            line.voice.clear();
            if (begin(TalkShot::Medium, hears, speaker, false)) {
                line.at = -first;
                film.shots.back().lines.push_back(line);
                ++cuts;
            }
            now.since += rules.listenSeconds;
            if (begin(talking == TalkShot::Close ? TalkShot::Medium : TalkShot::Close, speaker, hears, false)) {
                line.at = -first - rules.listenSeconds;
                film.shots.back().lines.push_back(line);
                ++cuts;
            }
            now.since += seconds - first - rules.listenSeconds;
        } else {
            film.shots.back().lines.push_back(line);
            now.since += seconds;
        }
        // And how it is taken: the listener's face, from just before the last word.
        if (!named && said.shot.empty() && listener >= 0) {
            TalkShot kind = TalkShot::Medium;
            const int reaction = techniqueFor(true, said, moment, speaker >= 0, listener, speaker >= 0 ? speaker : (listener == 0 ? second : 0), kind);
            const TalkTechnique* how = reaction < 0 ? nullptr : &rules.techniques[static_cast<size_t>(reaction)];
            const float early = how != nullptr ? std::min(how->early, 0.3f * seconds) : 0.0f;
            if (how != nullptr && now.since - early >= 1.2f) {
                now.since -= early;
                film.shots.back().lines.back().carried = true;
                if (begin(kind, listener, speaker >= 0 ? speaker : (listener == 0 ? second : 0), false, reaction)) {
                    ++cuts;
                    line.carried = true;
                    line.voice.clear();
                    line.at = early - seconds;
                    film.shots.back().lines.push_back(line);
                    quiet = std::max(quiet, how->seconds - early);
                }
                now.since += early;
            }
        }
        if (speaker >= 0) {
            cue(now.since, "hush", said.who, "");
            lastBody = speaker;
        }
        now.since += quiet;
        if (named) {
            now.since = std::max(now.since, own->seconds);
        }
    }
    now.since += rules.fadeSeconds;
    close();
    // Out of black and back into it.
    const float fade = rules.fadeSeconds;
    const auto fadeOf = [&](FilmShot& shot) -> FilmTrack& {
        for (FilmTrack& t : shot.tracks) {
            if (t.name == "fade") {
                return t;
            }
        }
        shot.tracks.push_back(FilmTrack{"fade", {}});
        return shot.tracks.back();
    };
    if (film.shots.size() == 1) {
        FilmTrack& t = fadeOf(film.shots.front());
        t.keys = {{0.0f, 1.0f}, {fade, 0.0f}, {std::max(fade, film.seconds - fade), 0.0f}, {film.seconds, 1.0f}};
    } else {
        fadeOf(film.shots.front()).keys = {{0.0f, 1.0f}, {fade, 0.0f}};
        const float end = film.shots.back().seconds;
        fadeOf(film.shots.back()).keys = {{std::max(0.0f, end - fade), 0.0f}, {end, 1.0f}};
    }
    return plan;
}

// ---- Where they stand ------------------------------------------------------------------------------

namespace {

// Turned to each other; a seated one stays as it is.
void talkFaceEachOther(std::vector<TalkBody>& bodies, int cast) {
    for (int i = 0; i < cast; ++i) {
        TalkBody& b = bodies[static_cast<size_t>(i)];
        if (!b.seated && cast > 1) {
            const FilmVec to = talkUnit(talkFlat(bodies[i == 0 ? size_t{1} : size_t{0}].feet - b.feet), FilmVec{b.toX, b.toY, 0.0f});
            b.toX = to.x;
            b.toY = to.y;
        }
        poseTalkBody(b);
    }
}

// How far apart two of them stand, middle to middle: their own room, more for a great difference in height, so that nobody
// talks to a belt.
float talkGap(const TalkBody& a, const TalkBody& b, const TalkRules& rules) {
    const float usual = 2.0f * 0.14f * 1.8f;
    return rules.personalM - usual + talkBodyRadius(a) + talkBodyRadius(b) + 0.5f * std::fabs(a.height - b.height);
}

// A quick look at a spot: for the better side of the line, how many of six cameras would see their face.
int talkQuick(const std::vector<TalkBody>& bodies, const FilmSight& sight) {
    const TalkBody& a = bodies[0];
    const TalkBody& b = bodies[1];
    const FilmVec line = talkUnit(talkFlat(b.face - a.face));
    int best = 0;
    for (const float side : {1.0f, -1.0f}) {
        const FilmVec across{-line.y * side, line.x * side, 0.0f};
        const FilmVec middle = talkMix(a.face, b.face, 0.5f);
        int seen = 0;
        const auto look = [&](const FilmVec& camera, const FilmVec& face, int worth) {
            seen += !sight.blocked(camera, 0.18f) && sight.clear(camera, face, 0.04f) ? worth : 0;
        };
        look(b.face + line * (0.7f * b.height / 1.8f) + across * 0.42f, a.face, 3);
        look(a.face - line * (0.7f * a.height / 1.8f) + across * 0.42f, b.face, 3);
        look(a.face + talkTurn(line, 30, side) * 1.9f, a.face, 2);
        look(b.face + talkTurn(line * -1.0f, 30, -side) * 1.9f, b.face, 2);
        look(middle + across * 2.6f, middle, 3);
        look(middle + across * 3.6f + FilmVec{0.0f, 0.0f, 0.3f}, middle, 2);
        best = std::max(best, seen);
    }
    return best;
}
constexpr int kTalkQuickMost = 15;

}  // namespace

TalkStaged stageTalk(const Film& base, const TalkScript& script, std::vector<TalkBody> bodies, const FilmSight& sight, const TalkStand& stand, const TalkRules& rules) {
    TalkStaged out;
    TalkRules plainly = rules;  // the techniques fall back on these views where they have none of their own
    plainly.techniques.clear();
    const int cast = static_cast<int>(std::count_if(bodies.begin(), bodies.end(), [](const TalkBody& b) { return !b.key.empty(); }));
    if (cast == 0) {
        return out;
    }
    const auto free = [&](const std::vector<TalkBody>& all, int self, const FilmVec& at) {
        const float own = talkBodyRadius(all[static_cast<size_t>(self)]);
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            const TalkBody& o = all[static_cast<size_t>(i)];
            // Those of the cast after it find their place later.
            if (i == self || (i > self && i < cast && !o.fixed)) {
                continue;
            }
            const float gap = own + talkBodyRadius(o) + 0.05f;
            const FilmVec d = talkFlat(o.feet - at);
            if (talkDot(d, d) < gap * gap) {
                return false;
            }
        }
        return true;
    };
    struct Spot {
        std::vector<TalkBody> bodies;
        float cost = 0.0f;
    };
    std::vector<Spot> spots;
    if (cast == 1) {
        // Alone: she stays; the camera finds its way, or she turns until it does.
        for (int turn = 0; turn < 360; turn += 45) {
            Spot s{bodies, 0.4f * static_cast<float>(std::min(turn, 360 - turn)) / 45.0f};
            TalkBody& me = s.bodies.front();
            const FilmVec to = talkTurn(FilmVec{me.toX, me.toY, 0.0f}, turn, 1.0f);
            me.toX = to.x;
            me.toY = to.y;
            poseTalkBody(me);
            spots.push_back(std::move(s));
            if (me.seated) {
                break;
            }
        }
    } else {
        const TalkBody them = bodies[1];
        const FilmVec home = them.feet;
        std::vector<FilmVec> middles{home};
        if (!them.fixed && !them.seated) {
            for (const float far : {1.5f, 3.0f, 4.5f, 6.0f, 8.0f}) {
                if (far > rules.moveMaxM) {
                    break;
                }
                for (int turn = 0; turn < 360; turn += far < 2.0f ? 60 : 30) {
                    middles.push_back(home + talkTurn(FilmVec{far, 0.0f, 0.0f}, turn, 1.0f));
                }
            }
        }
        const FilmVec came = talkUnit(talkFlat(bodies[0].feet - home), FilmVec{them.toX, them.toY, 0.0f});
        const float gap = talkGap(bodies[0], them, rules);
        for (size_t m = 0; m < middles.size(); ++m) {
            FilmVec theirs = middles[m];
            if (m > 0 && (!stand(theirs, talkBodyRadius(them)) || !free(bodies, 1, theirs))) {
                continue;
            }
            const float moved = talkLength(talkFlat(theirs - home));
            for (int turn = 0; turn < 360; turn += 20) {
                for (const float more : {0.0f, 0.35f, 0.8f, 1.3f, 1.9f}) {  // further off, over a desk
                    const float round = static_cast<float>(std::min(turn, 360 - turn));
                    const FilmVec way = talkTurn(came, turn, 1.0f);
                    // Somebody who can't turn is talked to from the front or the side.
                    if (them.seated && talkDot(way, FilmVec{them.toX, them.toY, 0.0f}) < 0.25f) {
                        continue;
                    }
                    Spot s{bodies, 0.15f * moved + round * 0.006f + more * 2.0f};
                    s.bodies[1].feet = theirs;
                    FilmVec mine = theirs + way * (gap + more);
                    if (!stand(mine, talkBodyRadius(bodies[0])) || !free(s.bodies, 0, mine)) {
                        continue;
                    }
                    if (std::fabs(mine.z - theirs.z) > 0.6f) {
                        continue;
                    }
                    s.bodies[0].feet = mine;
                    // The others beside the two, on either side, where there is room.
                    bool placed = true;
                    for (int k = 2; k < cast && placed; ++k) {
                        TalkBody& o = s.bodies[static_cast<size_t>(k)];
                        const FilmVec middle = talkMix(mine, theirs, 0.5f);
                        const float off = talkLength(talkFlat(o.feet - middle));
                        if (o.fixed || o.seated || (off > 1.2f && off < 3.0f && free(s.bodies, k, o.feet))) {
                            continue;
                        }
                        placed = false;
                        for (const int at : {90, 270, 60, 300, 120, 240, 150, 210}) {
                            FilmVec spot = theirs + talkTurn(way, at, 1.0f) * talkGap(o, them, rules);
                            if (stand(spot, talkBodyRadius(o)) && free(s.bodies, k, spot)) {
                                o.feet = spot;
                                placed = true;
                                break;
                            }
                        }
                    }
                    if (!placed) {
                        continue;
                    }
                    talkFaceEachOther(s.bodies, cast);
                    if (!sight.clear(s.bodies[0].face, s.bodies[1].face, 0.06f)) {
                        continue;  // through a wall, or a door's frame
                    }
                    s.cost += 0.8f * static_cast<float>(kTalkQuickMost - talkQuick(s.bodies, sight));
                    spots.push_back(std::move(s));
                    break;
                }
            }
        }
    }
    if (spots.empty()) {  // no better spot anywhere: as they stand, and the camera does what it can
        spots.push_back(Spot{bodies, 0.0f});
        talkFaceEachOther(spots.back().bodies, cast);
    }
    std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.cost < b.cost; });
    // The real thing for the best few, until one is without fault.
    constexpr size_t kTalkTries = 6;
    float least = 1.0e9f;
    for (size_t i = 0; i < spots.size() && i < kTalkTries; ++i) {
        const TalkPlan plan = planTalk(base, script, spots[i].bodies, sight, plainly);
        const float cost = spots[i].cost + plan.cost / static_cast<float>(std::max<size_t>(1, plan.film.shots.size())) + 40.0f * static_cast<float>(plan.unsure);
        if (cost < least) {
            least = cost;
            out.ok = true;
            out.bodies = spots[i].bodies;
            out.unsure = plan.unsure;
        }
        if (plan.unsure == 0 && plan.notes.empty()) {
            break;
        }
    }
    if (!out.ok || !script.enter || cast < 2) {
        return out;
    }
    // Walking in: from behind her mark, where nothing is between there and it.
    const TalkBody& me = out.bodies.front();
    const FilmVec back = FilmVec{-me.toX, -me.toY, 0.0f};
    int looks = 0;
    for (const float far : {3.0f, 2.4f, 1.8f}) {
        for (const int turn : {0, 20, 340, 40, 320, 60, 300}) {
            FilmVec start = me.feet + talkTurn(back, turn, 1.0f) * far;
            if (!stand(start, talkBodyRadius(me)) || !free(out.bodies, 0, start)) {
                continue;
            }
            bool way = true;
            for (float t = 0.15f; t < 1.0f && way; t += 0.15f) {
                FilmVec step = talkMix(start, me.feet, t);
                way = stand(step, talkBodyRadius(me)) && free(out.bodies, 0, step);
            }
            if (!way) {
                continue;
            }
            if (++looks > 5) {
                return out;  // no way in that a camera can follow: she stands there when it begins
            }
            if (planTalk(base, script, out.bodies, sight, plainly, &start).unsure <= out.unsure) {
                out.walk = true;
                out.from = start;
                return out;
            }
        }
    }
    return out;
}

}  // namespace colony
