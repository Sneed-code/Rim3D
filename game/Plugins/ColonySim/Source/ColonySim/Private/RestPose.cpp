// Wings and tails out of the way when their owner rests (docs/design/wings-tails-rest.md).
#include "ColonySim/RestPose.h"

#include "PoseMath.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace colony {

namespace {

constexpr float kRestLongestStep = 0.05f;
constexpr float kRestFastest = 4.0f;  // radians a second any part of it turns
constexpr float kSeatCell = 0.025f;    // SeatShape's own grid
constexpr float kSeatHighest = 1.7f;
constexpr float kLyingHighest = 1.1f;  // over this it is a canopy, not something to lie on
constexpr float kSeatLook = 0.62f;     // no wider than this to a side: a bench goes on, its sitter's place doesn't
constexpr float kWayOpen = 9.0f;
constexpr float kRestWeight = 0.06f;  // how far under its place its own weight takes it, where nothing is there to lie on
constexpr float kRestStill = 0.0015f;

// A spring that ends on its aim: `speed` in radians a second, `damp` 1 without swinging past it.
float restSpring(float& at, float& speed, float aim, float quick, float damp, float dt) {
    speed += ((aim - at) * quick * quick - speed * 2.0f * damp * quick) * dt;
    at += speed * dt;
    return std::abs(aim - at) + std::abs(speed) * 0.2f;
}

unclip::V3 restV3(const PoseVec& v) { return unclip::V3{static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)}; }
PoseVec restVec(const unclip::V3& v) { return PoseVec{static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)}; }
PoseVec restMix(const PoseVec& a, const PoseVec& b, float t) { return a + (b - a) * t; }
PoseVec restLevel(const PoseVec& v, const PoseVec& otherwise) {
    const PoseVec flat{v.x, v.y, 0.0f};
    return poseLen(flat) > 0.05f ? poseUnit(flat) : otherwise;
}

struct RestBox {
    PoseVec low;
    PoseVec high;
};

// Out of a box by the nearest side, `r` clear of it. Only sideways and up: a tail never goes in under a seat.
bool restOutOfBox(PoseVec& p, const RestBox& box, float r) {
    if (p.x <= box.low.x - r || p.x >= box.high.x + r || p.y <= box.low.y - r || p.y >= box.high.y + r || p.z <= box.low.z - r || p.z >= box.high.z + r) {
        return false;
    }
    const float left = box.high.x + r - p.x;
    const float right = p.x - box.low.x + r;
    const float behind = box.high.y + r - p.y;
    const float before = p.y - box.low.y + r;
    const float up = box.high.z + r - p.z;
    const float least = std::min({left, right, behind, before, up});
    if (least == up) {
        p.z += up;
    } else if (least == left) {
        p.x += left;
    } else if (least == right) {
        p.x -= right;
    } else if (least == behind) {
        p.y += behind;
    } else {
        p.y -= before;
    }
    return true;
}

std::vector<RestBox> restBoxes(const RestSeat& seat) {
    std::vector<RestBox> out;
    if (seat.kind != RestSeat::Kind::Seat) {
        return out;
    }
    const float left = seat.middleX + seat.halfWide;
    const float right = seat.middleX - seat.halfWide;
    const float under = seat.armTop > 0.0f ? 0.35f : 0.07f;  // an armchair is solid nearly to the floor
    out.push_back({{right, seat.front, seat.top - under}, {left, seat.back, seat.top}});
    if (seat.backTop > seat.top) {
        out.push_back({{right, seat.back, seat.top - under}, {left, seat.back + 0.06f, seat.backTop}});
    }
    if (seat.armTop > seat.top) {
        // Far wider outwards than the arm is: a tail that comes down across it is let back in, never left hanging through it.
        const float wide = seat.armThick + 0.6f;
        out.push_back({{left, seat.front + 0.04f, seat.top - under}, {left + wide, seat.back, seat.armTop}});
        out.push_back({{right - wide, seat.front + 0.04f, seat.top - under}, {right, seat.back, seat.armTop}});
    }
    return out;
}

// Points along a way at the tail's own joints. A tail longer than the way goes on as the way ended.
struct RestWay {
    std::vector<PoseVec> at;
    void go(const PoseVec& p) { at.push_back(p); }
    // The way as a smooth line through its points.
    std::vector<PoseVec> smooth() const {
        std::vector<PoseVec> line;
        const size_t n = at.size();
        for (size_t i = 0; i + 1 < n; ++i) {
            const PoseVec& b = at[i];
            const PoseVec& c = at[i + 1];
            const PoseVec a = i > 0 ? at[i - 1] : b;
            const PoseVec d = i + 2 < n ? at[i + 2] : c;
            for (int k = 0; k < 6; ++k) {
                const float t = static_cast<float>(k) / 6.0f;
                const float u = t * t;
                const float w = u * t;
                line.push_back((b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * u + (b * 3.0f - a - c * 3.0f + d) * w) * 0.5f);
            }
        }
        line.push_back(at.back());
        return line;
    }
};

// The joints of `tail`, as far from each other as they are, along a way.
std::array<PoseVec, kTailPoints> restAlong(const RestWay& way, const std::array<PoseVec, kTailPoints>& tail) {
    const std::vector<PoseVec> line = way.smooth();
    std::array<PoseVec, kTailPoints> out{};
    size_t on = 0;
    float used = 0.0f;
    out[0] = way.at.front();
    for (size_t i = 1; i < out.size(); ++i) {
        const float whole = poseLen(tail[i] - tail[i - 1]);
        float length = whole;
        while (on + 1 < line.size()) {
            const float piece = poseLen(line[on + 1] - line[on]) - used;
            if (piece >= length) {
                break;
            }
            length -= piece;
            used = 0.0f;
            ++on;
        }
        if (on + 1 < line.size()) {
            used += length;
            out[i] = line[on] + poseUnit(line[on + 1] - line[on]) * used;
        } else {
            out[i] = out[i - 1] + poseUnit(line[line.size() - 1] - line[line.size() - 2]) * whole;
        }
    }
    return out;
}

struct RestBend {
    std::array<float, kTailBones> length{};
    std::array<float, kTailBones> most{};  // radians between a bone and the one before it
    PoseVec root;
    PoseVec out;                           // the way the tail leaves the body
};

// Every bone its own length and no sharper a bend than its thickness lets it, from the root out.
void restString(std::array<PoseVec, kTailPoints>& p, const RestBend& bend) {
    p[0] = bend.root;
    PoseVec before = bend.out;
    for (size_t i = 0; i < bend.length.size(); ++i) {
        PoseVec way = p[i + 1] - p[i];
        way = poseLen(way) > 1.0e-5f ? poseUnit(way) : before;
        const float angle = std::acos(poseClamp(poseDot(before, way), -1.0f, 1.0f));
        if (angle > bend.most[i]) {
            PoseVec side = way - before * poseDot(way, before);
            side = poseLen(side) > 1.0e-4f ? poseUnit(side) : poseUnit(poseCross(before, PoseVec{0.31f, 0.17f, 0.93f}));
            way = before * std::cos(bend.most[i]) + side * std::sin(bend.most[i]);
        }
        p[i + 1] = p[i] + way * bend.length[i];
        before = way;
    }
}

void restPush(std::array<PoseVec, kTailPoints>& p, const TailBody& body, const std::array<float, kTailPoints>& thick, const std::vector<RestBox>& boxes,
              const RestSeat& seat) {
    const bool bed = seat.kind == RestSeat::Kind::Bed;
    for (size_t i = 1; i < p.size(); ++i) {
        const float r = thick[i];
        for (const TailBody::Part& part : body.parts) {
            if (part.root && i <= 2) {
                continue;  // where it grows out
            }
            const unclip::Contact hit = unclip::contact(unclip::Tube{restV3(p[i - 1]), restV3(p[i]), static_cast<double>(thick[i - 1]), static_cast<double>(r)}, part.tube);
            if (hit.depth > 0.0) {
                const PoseVec push = restVec(hit.out) * static_cast<float>(hit.depth);
                const float on = static_cast<float>(hit.onP);
                p[i] = p[i] + push * poseMix(0.35f, 1.0f, on);
                if (i > 1) {
                    p[i - 1] = p[i - 1] + push * (1.0f - on);
                }
            }
        }
        for (const RestBox& box : boxes) {
            restOutOfBox(p[i], box, r);
            PoseVec middle = restMix(p[i - 1], p[i], 0.5f);
            const PoseVec was = middle;
            if (i > 1 && restOutOfBox(middle, box, r)) {
                p[i] = p[i] + (middle - was);
                p[i - 1] = p[i - 1] + (middle - was);
            }
        }
        float ground = body.floor;
        if (bed && std::abs(p[i].x - seat.middleX) < seat.halfWide && p[i].y > seat.front && p[i].y < seat.back) {
            ground = seat.top;
        }
        p[i].z = std::max(p[i].z, ground + r);
    }
}

}  // namespace

RestPoseRules RestPoseRules::read(const DefDatabase& defs) {
    RestPoseRules r;
    const Def* def = defs.find("Rules", "RestPose");
    if (def == nullptr) {
        return r;
    }
    const auto num = [def](const char* key, float& value) { value = static_cast<float>(def->number(key, static_cast<double>(value))); };
    num("wings.openSeconds", r.openSeconds);
    num("wings.closeSeconds", r.closeSeconds);
    num("wings.openFlare", r.openFlare);
    num("wings.shortest", r.shortest);
    num("wings.clearM", r.clearM);
    num("wings.narrowM", r.narrowM);
    num("wings.narrowAgainM", r.narrowAgainM);
    num("wings.crowdM", r.crowdM);
    num("wings.backFlat", r.backFlat);
    num("wings.backFlattest", r.backFlattest);
    num("wings.packedRise", r.packedRise);
    num("wings.packedAcross", r.packedAcross);
    num("wings.lieAcross", r.lieAcross);
    num("wings.lieLength", r.lieLength);
    num("wings.seatForwardM", r.wingForwardM);
    num("wings.squash", r.squash);
    num("wings.tightElbow", r.tightElbow);
    num("wings.packedElbow", r.packedElbow);
    num("wings.packedThin", r.packedThin);
    num("wings.squatSwing", r.squatSwing);
    num("tails.thinM", r.thinM);
    num("tails.thickM", r.thickM);
    num("tails.furGives", r.furGives);
    num("tails.seconds", r.tailSeconds);
    num("tails.rootSpeed", r.rootSpeed);
    num("tails.tipSpeed", r.tipSpeed);
    num("tails.tipFlickM", r.tipFlickM);
    num("tails.tipFlickHz", r.tipFlickHz);
    num("tails.seatForwardM", r.seatForwardM);
    num("tails.hang", r.hang);
    num("tails.stepSway", r.stepSway);
    num("tails.runLift", r.runLift);
    num("tails.weight", r.weight);
    num("tails.layBend", r.layBend);
    num("tails.dragSeconds", r.dragSeconds);
    return r;
}

// ---- Wings

void WingRest::aimAt(const WingRoom& room, const RestPoseRules& rules) {
    const float slack = narrow_ ? rules.narrowAgainM / std::max(0.1f, rules.narrowM) : 1.0f;
    narrow_ = room.wide <= rules.narrowM * slack || room.nearest <= rules.crowdM * slack;
    const Aim want = room.packs ? Aim::Packed : narrow_ ? Aim::Tight : Aim::Loose;
    if (want != aim_) {
        aim_ = want;
        since_ = 0.0f;
    }
    lengthAim_ = flatAim_ = acrossAim_ = riseAim_ = 1.0f;
    squash_ = rules.squash;
    tightElbow_ = rules.tightElbow;
    packedElbow_ = rules.packedElbow;
    packedThin_ = rules.packedThin;
    swingAim_ = room.squats && !room.backed ? rules.squatSwing : 0.0f;
    if (want != Aim::Packed) {
        return;
    }
    flatAim_ = room.backed ? rules.backFlattest : rules.backFlat;
    acrossAim_ = room.lies ? rules.lieAcross : rules.packedAcross;
    riseAim_ = rules.packedRise;
    if (room.lies) {
        lengthAim_ = rules.lieLength;
    } else {
        // As long as there is room for: the longest feather's end stays off the seat, and the others with it.
        WingFold in;
        in.arm.fill(1.0f);
        in.guide.fill(1.0f);
        WingPose wing;
        FlightPoser::foldedWing(in, wing, kind_);
        WingPack low;
        low.rise = riseAim_;
        low.elbow = packedElbow_;
        FlightPoser::packWing(low, wing);
        for (int g = 0; g < 8; ++g) {
            const size_t quill = 3 + static_cast<size_t>(g);
            const size_t tip = quill + 8;
            const float half = FlightPoser::guideLength(g, kind_) - poseLen(wing.at[tip] - wing.at[quill]);
            const PoseVec end = wing.at[tip] + wing.turn[tip].turn(PoseVec{0.0f, half, 0.0f});
            const float reach = wing.at[quill].z - end.z;
            if (reach > 0.01f) {
                lengthAim_ = std::min(lengthAim_, (room.below - rules.clearM + wing.at[quill].z) / reach);
            }
        }
        lengthAim_ = std::max(rules.shortest, lengthAim_);
    }
}

void WingRest::start(const WingRoom& room, const RestPoseRules& rules) {
    aimAt(room, rules);
    const float in = aim_ == Aim::Loose ? 0.0f : 1.0f;
    parts_.fill(Part{in, 0.0f});
    packed_ = Part{aim_ == Aim::Packed ? 1.0f : 0.0f, 0.0f};
    length_ = Part{lengthAim_, 0.0f};
    flat_ = Part{flatAim_, 0.0f};
    across_ = Part{acrossAim_, 0.0f};
    rise_ = Part{riseAim_, 0.0f};
    swing_ = Part{swingAim_, 0.0f};
    since_ = 100.0f;
}

bool WingRest::step(const WingRoom& room, const RestPoseRules& rules, float dt) {
    aimAt(room, rules);
    const bool closing = aim_ != Aim::Loose;
    const float whole = std::max(0.1f, closing ? rules.closeSeconds : rules.openSeconds);
    float off = 0.0f;
    float left = poseClamp(dt, 0.0f, 0.25f);
    while (left > 0.0f) {
        const float h = std::min(left, 1.0f / 120.0f);
        left -= h;
        since_ += h;
        off = 0.0f;
        const float done = since_ / whole;
        // When each part sets off, as a share of the whole; a spring is there after about as long again as six over its speed.
        for (size_t i = 0; i < kParts; ++i) {
            const bool arm = i < 3;
            const float out = arm ? static_cast<float>(i) / 2.0f : static_cast<float>(i - 3) / 7.0f;  // 0 at the body, 1 at the wing's end
            const float wait = closing ? (arm ? 0.24f * (1.0f - out) : 0.16f * (1.0f - out)) : (arm ? 0.12f * out : 0.14f + 0.22f * out);
            float aim = closing ? 1.0f : 0.0f;
            if (!closing && !arm && done < 0.72f) {
                aim = -rules.openFlare * (0.5f + 0.5f * out);
            }
            if (done < wait) {
                aim = poseClamp(parts_[i].at, 0.0f, 1.0f);
            }
            off = std::max(off, restSpring(parts_[i].at, parts_[i].speed, aim, 6.0f / (whole * 0.72f), closing ? 1.0f : 0.86f, h));
        }
        // The feathers slide in once the wing is folded, and are out before it opens far.
        const float slide = 6.0f / (whole * 0.6f);
        const bool waits = aim_ == Aim::Packed && done < 0.18f;
        off = std::max(off, restSpring(packed_.at, packed_.speed, waits ? packed_.at : aim_ == Aim::Packed ? 1.0f : 0.0f, slide, 1.0f, h));
        off = std::max(off, restSpring(length_.at, length_.speed, waits ? length_.at : lengthAim_, slide, 1.0f, h));
        off = std::max(off, restSpring(flat_.at, flat_.speed, waits ? flat_.at : flatAim_, slide, 1.0f, h));
        off = std::max(off, restSpring(across_.at, across_.speed, waits ? across_.at : acrossAim_, slide, 1.0f, h));
        off = std::max(off, restSpring(rise_.at, rise_.speed, waits ? rise_.at : riseAim_, slide, 1.0f, h));
        off = std::max(off, restSpring(swing_.at, swing_.speed, waits ? swing_.at : swingAim_, slide, 1.0f, h));
        if (done < 0.75f) {
            off = 1.0f;
        }
    }
    return off > kRestStill;
}

void WingRest::pose(WingPose& out) const {
    WingFold fold;
    for (size_t i = 0; i < 3; ++i) {
        fold.arm[i] = parts_[i].at;
    }
    for (size_t g = 0; g < 8; ++g) {
        fold.guide[g] = parts_[3 + g].at;
    }
    out.drawn.fill(0.0f);
    out.thin.fill(0.0f);
    FlightPoser::foldedWing(fold, out, kind_);
    WingPack pack;
    pack.length = length_.at;
    pack.flat = flat_.at;
    pack.across = across_.at;
    pack.rise = rise_.at;
    pack.squash = squash_;
    // The longest feathers, at the wing's end, go in first and come out last.
    for (size_t g = 0; g < 8; ++g) {
        const float late = 0.30f * static_cast<float>(7 - g) / 7.0f;
        pack.slid[g] = packed_.at <= 0.0f ? 0.0f : packed_.at >= 1.0f ? packed_.at : poseEase(packed_.at, late, late + 0.70f);
    }
    pack.elbow = poseMix(poseMix(1.0f, tightElbow_, poseClamp(parts_[0].at, 0.0f, 1.0f)), packedElbow_, poseClamp(packed_.at, 0.0f, 1.0f));
    pack.thin = packedThin_ * poseEase(packed_.at, 0.0f, 1.0f);
    FlightPoser::packWing(pack, out);
    if (swing_.at > 0.0005f) {
        const PoseTurn back = poseX(swing_.at);
        for (size_t i = 0; i < kWingBones; ++i) {
            out.at[i] = back.turn(out.at[i]);
            out.turn[i] = back * out.turn[i];
        }
    }
}

bool WingRest::over(WingPose& wing) const {
    const float still = poseEase(std::max(parts_[0].at, packed_.at), 0.02f, 0.9f);
    if (still <= 0.0f) {
        return false;
    }
    WingPose mine;
    pose(mine);
    for (size_t i = 0; i < kWingBones; ++i) {
        wing.at[i] = restMix(wing.at[i], mine.at[i], still);
        wing.turn[i] = poseBlend(wing.turn[i], mine.turn[i], still);
        wing.drawn[i] = poseMix(wing.drawn[i], mine.drawn[i], still);
        wing.thin[i] = poseMix(wing.thin[i], mine.thin[i], still);
    }
    return true;
}

// ---- Limp wings

namespace {

constexpr float kLimpStep = 1.0f / 120.0f;
constexpr float kLimpOff = 0.02f;            // the arm and the feathers have a thickness: this far off the ground and the back
constexpr float kLimpEase = 0.25f;           // seconds out of the pose it was in
constexpr float kLimpFastest = 24.0f;        // metres a second
constexpr float kLimpTurns = 18.0f;          // and radians a second a joint turns
constexpr float kLimpLeave = 0.7f;           // and into the next one
constexpr float kLimpSleep = 0.5f;
constexpr float kLimpLies = 3.0f;            // so long after its owner, at most, it still moves
constexpr size_t kLimpInner = 1;             // the innermost guide that is carried by a point of its own, and the outermost
constexpr size_t kLimpOuter = 7;
constexpr std::array<float, 5> kLimpDrag{0.0f, 1.2f, 2.2f, 3.6f, 3.6f};  // of the air on arm and feathers, a second
constexpr std::array<float, 5> kLimpLight{0.0f, 0.5f, 1.0f, 1.6f, 1.6f};  // how easily each point gives way to the next

struct LimpReach {
    float upper = 0.0f;
    float fore = 0.0f;
    std::array<float, 8> along{};    // where on the forearm each guide grows: 1 at the wrist
    std::array<PoseVec, 8> off{};    // and how far off it, in the slack wing
    std::array<PoseVec, 8> way{};
    std::array<float, 8> inner{};    // its two halves' lengths
    std::array<float, 8> outer{};
};

LimpReach limpReach(const WingPose& slack, WingKind kind) {
    LimpReach r;
    const PoseVec arm = slack.at[2] - slack.at[1];
    r.upper = poseLen(slack.at[1] - slack.at[0]);
    r.fore = poseLen(arm);
    for (size_t g = 0; g < 8; ++g) {
        const PoseVec root = slack.at[3 + g];
        r.along[g] = poseClamp(poseDot(root - slack.at[1], arm) / std::max(1.0e-4f, poseDot(arm, arm)), 0.0f, 1.0f);
        r.off[g] = root - (slack.at[1] + arm * r.along[g]);
        r.inner[g] = poseLen(slack.at[11 + g] - root);
        r.outer[g] = std::max(0.02f, FlightPoser::guideLength(static_cast<int>(g), kind) - r.inner[g]);
        r.way[g] = poseUnit(slack.at[11 + g] - root);
    }
    return r;
}

// Between two lengths: both ends give way, each by its share.
void limpBetween(PoseVec& a, PoseVec& b, float lightA, float lightB, float least, float most) {
    const PoseVec d = b - a;
    const float now = std::max(1.0e-5f, poseLen(d));
    const float want = poseClamp(now, least, most);
    const float all = lightA + lightB;
    if (want == now || all <= 0.0f) {
        return;
    }
    const PoseVec move = d * ((want - now) / (now * all));
    a = a - move * lightA;
    b = b + move * lightB;
}

// The turn whose y is `way` and whose z is as near `up` as can be.
PoseTurn limpTurn(const PoseVec& way, const PoseVec& up) {
    const PoseTurn swing = poseSwing(PoseVec{0.0f, 1.0f, 0.0f}, way);
    const PoseVec x = swing.turn(PoseVec{1.0f, 0.0f, 0.0f});
    const PoseVec z = swing.turn(PoseVec{0.0f, 0.0f, 1.0f});
    return poseAbout(way, std::atan2(poseDot(up, x), poseDot(up, z))) * swing;
}

PoseVec limpMirror(const PoseVec& v, size_t side) { return side == 0 ? v : PoseVec{-v.x, v.y, v.z}; }

}  // namespace

void WingLimp::start(const Body& body, const std::array<WingPose, 2>& shown, WingKind kind) {
    WingFold loose;
    loose.arm.fill(-0.45f);
    loose.guide.fill(-0.45f);
    FlightPoser::foldedWing(loose, slack_, kind);
    kind_ = kind;
    from_ = shown;
    last_ = body;
    eased_ = 0.0f;
    still_ = 0.0f;
    left_ = 0.0f;
    leaves_ = false;
    lain_ = 0.0f;
    shown_ = shown;
    placed_ = false;
    first_ = true;
    on_ = true;
    for (size_t side = 0; side < 2; ++side) {
        const WingPose& w = shown[side];
        const auto out = [&](const PoseVec& v) { return body.root[side] + body.back.turn(limpMirror(v, side)) * body.size; };
        const auto end = [&](size_t g) { return w.at[11 + g] + w.turn[11 + g].turn(PoseVec{0.0f, std::max(0.02f, FlightPoser::guideLength(static_cast<int>(g), kind) - poseLen(slack_.at[11 + g] - slack_.at[3 + g])), 0.0f}); };
        wing_[side].at = {body.root[side], out(w.at[1] - w.at[0]), out(w.at[2] - w.at[0]), out(end(kLimpOuter) - w.at[0]), out(end(kLimpInner) - w.at[0])};
        wing_[side].was = wing_[side].at;
    }
}

void WingLimp::hold(Wing& wing, size_t side, const PoseVec& root, const PoseTurn& back, const Body& body, bool ends) const {
    const LimpReach reach = limpReach(slack_, kind_);
    const float s = body.size;
    std::array<PoseVec, kPoints>& p = wing.at;
    p[0] = root;
    const auto& l = kLimpLight;
    limpBetween(p[0], p[1], 0.0f, 1.0f, reach.upper * s, reach.upper * s);
    limpBetween(p[1], p[2], l[1], l[2], reach.fore * s, reach.fore * s);
    limpBetween(p[0], p[2], 0.0f, 1.0f, 0.40f * (reach.upper + reach.fore) * s, 0.985f * (reach.upper + reach.fore) * s);
    const float outer = (reach.inner[kLimpOuter] + reach.outer[kLimpOuter]) * s;
    const float inner = (reach.inner[kLimpInner] + reach.outer[kLimpInner]) * s;
    limpBetween(p[2], p[3], l[2], l[3], outer, outer);
    limpBetween(p[1], p[3], l[1], l[3], 0.45f * (reach.fore * s + outer), 0.99f * (reach.fore * s + outer));
    PoseVec grows = p[1] + (p[2] - p[1]) * reach.along[kLimpInner];
    limpBetween(grows, p[4], 0.0f, 1.0f, inner, inner);
    // The skin or the feathers between the two: they open so far and no further, and don't pass each other.
    const PoseVec innerEnd = slack_.at[3 + kLimpInner] + reach.way[kLimpInner] * (inner / s);
    const PoseVec outerEnd = slack_.at[3 + kLimpOuter] + reach.way[kLimpOuter] * (outer / s);
    const float apart = poseLen(outerEnd - innerEnd) * s;
    limpBetween(p[3], p[4], 1.0f, 1.0f, 0.55f * apart, 1.7f * apart);
    limpBetween(p[1], p[4], l[1], l[4], 0.6f * poseLen(innerEnd - slack_.at[1]) * s, 1.25f * poseLen(innerEnd - slack_.at[1]) * s);
    for (size_t i = 1; i < kPoints; ++i) {
        // Not into its owner's back or chest, and the shoulder doesn't go round to the front.
        PoseVec in = limpMirror(back.back().turn(p[i] - root), side) * (1.0f / s);
        const bool high = in.z < 0.32f && in.z > -0.75f;
        if (i == 1) {
            in.x = std::max(in.x, 0.01f);
            in.y = std::max(in.y, -0.06f);
        }
        if (high && in.x < 0.15f && in.y < kLimpOff && in.y > -0.30f) {
            if (kLimpOff - in.y < 0.15f - in.x || in.x < 0.0f) {
                in.y = kLimpOff;
            } else {
                in.x = 0.15f;
            }
        }
        p[i] = root + back.turn(limpMirror(in, side)) * s;
        const float under = kLimpOff - poseDot(p[i] - body.ground, body.up);
        if (under > 0.0f) {
            p[i] = p[i] + body.up * under;
            if (ends) {
                // It lies there: it no longer slides about, and doesn't bounce.
                const PoseVec went = p[i] - wing.was[i];
                const PoseVec aside = went - body.up * poseDot(went, body.up);
                wing.was[i] = p[i] - aside * 0.72f;
            }
        }
    }
}

bool WingLimp::step(const Body& body, float dt) {
    if (!on_ || dt <= 0.0f) {
        return false;
    }
    if (leaves_) {
        left_ += dt / kLimpLeave;
        on_ = leaves_ = left_ < 1.0f;
        return true;
    }
    const float went = std::max(poseLen(body.root[0] - last_.root[0]), poseLen(body.root[1] - last_.root[1]));
    lain_ = went < 0.05f * dt + 0.0005f ? lain_ + dt : 0.0f;
    if (lain_ > 0.2f && eased_ >= 1.0f && (still_ > kLimpSleep || lain_ > kLimpLies)) {
        return false;
    }
    if (went > 3.0f) {
        // Put down somewhere else altogether: the wings go with it.
        for (size_t side = 0; side < 2; ++side) {
            for (size_t i = 0; i < kPoints; ++i) {
                wing_[side].at[i] = wing_[side].at[i] + body.root[side] - last_.root[side];
                wing_[side].was[i] = wing_[side].at[i];
            }
        }
        last_ = body;
    }
    const float time = std::min(dt, 0.1f);
    const int steps = std::max(1, static_cast<int>(std::ceil(time / kLimpStep)));
    const float h = time / static_cast<float>(steps);
    if (first_) {
        // Already as fast as its owner.
        for (size_t side = 0; side < 2; ++side) {
            const PoseVec each = (body.root[side] - last_.root[side]) * (1.0f / static_cast<float>(steps));
            for (size_t i = 0; i < kPoints; ++i) {
                wing_[side].was[i] = wing_[side].at[i] - each;
            }
        }
        first_ = false;
    }
    float fastest = 0.0f;
    for (int n = 1; n <= steps; ++n) {
        const float t = static_cast<float>(n) / static_cast<float>(steps);
        const PoseTurn back = poseBlend(last_.back, body.back, t);
        for (size_t side = 0; side < 2; ++side) {
            Wing& w = wing_[side];
            const PoseVec root = restMix(last_.root[side], body.root[side], t);
            for (size_t i = 1; i < kPoints; ++i) {
                PoseVec move = w.at[i] - w.was[i];
                const float length = poseLen(move);
                const float most = kLimpFastest * h;
                move = move * (std::exp(-(kLimpDrag[i] + 5.0f * std::min(1.0f, lain_)) * h) * (length > most ? most / length : 1.0f));
                w.was[i] = w.at[i];
                w.at[i] = w.at[i] + move + PoseVec{0.0f, 0.0f, -9.81f * h * h};
            }
            for (int k = 0; k < 6; ++k) {
                hold(w, side, root, back, body, k == 5);
            }
            for (size_t i = 1; i < kPoints; ++i) {
                // Whatever pushes it, no part of a wing is anywhere at once; what is left over the next steps make good.
                const PoseVec move = w.at[i] - w.was[i];
                w.at[i] = w.was[i] + move * std::min(1.0f, kLimpFastest * h / std::max(1.0e-6f, poseLen(move)));
            }
            for (size_t i = 1; n == steps && i < kPoints; ++i) {
                fastest = std::max(fastest, poseLen(w.at[i] - w.was[i]) / h);
            }
        }
    }
    last_ = body;
    eased_ = std::min(1.0f, eased_ + time / kLimpEase);
    still_ = fastest < 0.15f ? still_ + time : 0.0f;
    solve(time);
    return true;
}

void WingLimp::solve(float dt) {
    const LimpReach reach = limpReach(slack_, kind_);
    // Which side of the plane through the outermost and the innermost guide is its upper one.
    const PoseVec flat = poseCross(reach.way[kLimpOuter], reach.way[kLimpInner]);
    const float upper = poseDot(flat, slack_.turn[3 + kLimpOuter].turn(PoseVec{0.0f, 0.0f, 1.0f})) >= 0.0f ? 1.0f : -1.0f;
    for (size_t side = 0; side < 2; ++side) {
        // Seen from its root, and as if it were a left one.
        const auto in = [&](const PoseVec& v) { return limpMirror(last_.back.back().turn(v), side); };
        const float each = 1.0f / last_.size;
        std::array<PoseVec, kPoints> p;
        for (size_t i = 0; i < kPoints; ++i) {
            p[i] = in(wing_[side].at[i] - last_.root[side]) * each + slack_.at[0];
        }
        const PoseVec up = in(last_.up);
        const float ground = poseDot(in(last_.ground - last_.root[side]) * each + slack_.at[0], up) + 0.5f * kLimpOff;
        WingPose w = slack_;
        const PoseTurn upperArm = poseSwing(poseUnit(slack_.at[1] - slack_.at[0]), poseUnit(p[1] - p[0]));
        const PoseTurn foreArm = poseSwing(upperArm.turn(poseUnit(slack_.at[2] - slack_.at[1])), poseUnit(p[2] - p[1])) * upperArm;
        const PoseVec outer = poseUnit(p[3] - p[2]);
        const PoseTurn hand = poseSwing(foreArm.turn(reach.way[kLimpOuter]), outer) * foreArm;
        w.turn[0] = upperArm * slack_.turn[0];
        w.turn[1] = foreArm * slack_.turn[1];
        w.turn[2] = hand * slack_.turn[2];
        const PoseVec inner = poseUnit(p[4] - (p[1] + (p[2] - p[1]) * reach.along[kLimpInner]));
        const PoseVec cross = poseCross(outer, inner) * upper;
        const PoseVec top = poseLen(cross) > 0.05f ? poseUnit(cross) : hand.turn(slack_.turn[3 + kLimpOuter].turn(PoseVec{0.0f, 0.0f, 1.0f}));
        for (size_t g = 0; g < 8; ++g) {
            PoseVec root = p[1] + (p[2] - p[1]) * reach.along[g] + poseBlend(foreArm, hand, reach.along[g] >= 0.97f ? 1.0f : 0.0f).turn(reach.off[g]);
            root = root + up * std::max(0.0f, ground - poseDot(root, up));
            // As far between the innermost and the outermost as it is in the slack wing.
            const float whole = std::acos(poseClamp(poseDot(reach.way[kLimpInner], reach.way[kLimpOuter]), -1.0f, 1.0f));
            const float mine = std::acos(poseClamp(poseDot(reach.way[g], reach.way[kLimpOuter]), -1.0f, 1.0f));
            const PoseVec way = poseUnit(restMix(outer, inner, whole > 0.01f ? poseClamp(mine / whole, 0.0f, 1.15f) : 0.0f));
            // Each half lies down on the ground by itself.
            const auto lay = [&](const PoseVec& from, const PoseVec& along, float length) {
                const float rise = poseClamp((ground - poseDot(from, up)) / std::max(0.01f, length), -1.0f, 0.98f);
                if (poseDot(along, up) >= rise) {
                    return along;
                }
                const PoseVec level = along - up * poseDot(along, up);
                return poseUnit(poseLen(level) > 0.01f ? level : up * 0.01f + outer - up * poseDot(outer, up)) * std::sqrt(1.0f - rise * rise) + up * rise;
            };
            const PoseVec first = lay(root, way, reach.inner[g]);
            const PoseVec second = lay(root + first * reach.inner[g], first, reach.outer[g]);
            w.turn[3 + g] = limpTurn(first, top);
            w.turn[11 + g] = limpTurn(second, top);
        }
        // A joint that folds over the other way takes its time for it, however suddenly the points say so.
        WingPose& show = shown_[side];
        for (size_t i = 0; i < kWingBones; ++i) {
            const PoseTurn& a = show.turn[i];
            const PoseTurn& b = w.turn[i];
            const float same = std::min(1.0f, std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w));
            const float angle = 2.0f * std::acos(same);
            const float part = placed_ ? std::min(1.0f, kLimpTurns * dt / std::max(1.0e-4f, angle)) : 1.0f;
            show.turn[i] = poseBlend(a, b, part);
        }
        const auto bone = [&](size_t i) { return show.turn[i] * slack_.turn[i].back(); };
        // A joint still on its way round may point down into the ground: what hangs on it lies on top all the same.
        const auto above = [&](const PoseVec& v) { return v + up * std::max(0.0f, ground - poseDot(v, up)); };
        show.at[0] = slack_.at[0];
        show.at[1] = above(show.at[0] + bone(0).turn(slack_.at[1] - slack_.at[0]));
        show.at[2] = above(show.at[1] + bone(1).turn(slack_.at[2] - slack_.at[1]));
        for (size_t g = 0; g < 8; ++g) {
            const PoseVec root = show.at[1] + (show.at[2] - show.at[1]) * reach.along[g] + bone(reach.along[g] >= 0.97f ? 2 : 1).turn(reach.off[g]);
            show.at[3 + g] = above(root);
            show.at[11 + g] = above(show.at[3 + g] + show.turn[3 + g].turn(PoseVec{0.0f, reach.inner[g], 0.0f}));
        }
    }
    placed_ = true;
}

void WingLimp::pose(std::array<WingPose, 2>& out) const {
    const float t = eased_ * eased_ * (3.0f - 2.0f * eased_);
    for (size_t side = 0; side < 2; ++side) {
        for (size_t i = 0; i < kWingBones; ++i) {
            out[side].at[i] = restMix(from_[side].at[i], shown_[side].at[i], t);
            out[side].turn[i] = poseBlend(from_[side].turn[i], shown_[side].turn[i], t);
            out[side].drawn[i] = from_[side].drawn[i] * (1.0f - t);
            out[side].thin[i] = from_[side].thin[i] * (1.0f - t);
        }
    }
}

void WingLimp::over(std::array<WingPose, 2>& wings) const {
    if (!on_) {
        return;
    }
    std::array<WingPose, 2> mine;
    pose(mine);
    const float t = 1.0f - left_ * left_ * (3.0f - 2.0f * left_);
    for (size_t side = 0; side < 2; ++side) {
        for (size_t i = 0; i < kWingBones; ++i) {
            wings[side].at[i] = restMix(wings[side].at[i], mine[side].at[i], t);
            wings[side].turn[i] = poseBlend(wings[side].turn[i], mine[side].turn[i], t);
            wings[side].drawn[i] = poseMix(wings[side].drawn[i], mine[side].drawn[i], t);
            wings[side].thin[i] = poseMix(wings[side].thin[i], mine[side].thin[i], t);
        }
    }
}

// ---- Tails

void TailRest::start(uint32_t seed) {
    Rng rng(static_cast<uint64_t>(seed) * 2654435761ULL + 97ULL);
    *this = TailRest{};
    habit_ = rng.unit() < 0.5f ? -1.0f : 1.0f;
    time_ = rng.unit() * 10.0f;
}

namespace {
// Degrees each bone hangs below level: down from the back, and out again towards the end, as a cat's does.
constexpr std::array<float, kTailBones> kTailHang{24.0f, 50.0f, 64.0f, 67.0f, 60.0f, 46.0f, 28.0f};
// The same on one who stands, a heavy one's: straight down from the hips, and the rest of it on the ground.
constexpr std::array<float, kTailBones> kTailDrop{42.0f, 72.0f, 80.0f, 80.0f, 76.0f, 68.0f, 58.0f};
constexpr float kTailDegree = kPosePi / 180.0f;
constexpr float kTailTurns = 0.62f;     // radians one part of it lies out of line with the one before, at most
constexpr float kTailFurthest = 1.75f;  // and out of line with its owner, or it would be under their feet
}  // namespace

void TailSway::start(uint32_t seed) {
    Rng rng(static_cast<uint64_t>(seed) * 2654435761ULL + 131ULL);
    *this = TailSway{};
    own_ = 0.90f + 0.18f * rng.unit();
    habit_ = rng.unit() < 0.5f ? -1.0f : 1.0f;
    time_ = 40.0f * rng.unit();
}

void TailSway::step(const TailGait& gait, const TailShape& shape, const RestPoseRules& rules, float dt, TailBody& body) {
    const float step = poseClamp(dt, 0.0f, kRestLongestStep);
    const PoseVec left = poseUnit(body.hip[0] - body.hip[1]);
    const PoseVec back = restLevel(PoseVec{-left.y, left.x, 0.0f}, PoseVec{0.0f, 1.0f, 0.0f});
    const PoseVec aside{back.y, -back.x, 0.0f};
    if (weight_ < 0.0f) {
        weight_ = gait.hangs ? 1.0f : 0.0f;
    }
    weight_ = poseClamp(weight_ + (gait.hangs ? step : -step) / 0.45f, 0.0f, 1.0f);
    // How far the left foot is behind the right one: the hips turn with it, and the swing runs down the tail, each bone after the last.
    const float feet = poseClamp(poseDot(body.ankle[0] - body.ankle[1], back) / 0.45f, -1.0f, 1.0f);
    // A thick tail is heavy: it swings slower and later, from its root on, hangs lower and dips with each step.
    const float heavy = poseClamp((shape.core[1] - rules.thinM) / std::max(0.001f, rules.thickM - rules.thinM), 0.0f, 1.0f) * rules.weight;
    const float run = poseEase(gait.speed, 1.9f, 4.8f);
    const float quick = poseMix(17.0f, 13.5f + 8.0f * run, heavy);  // held firmer in a run
    float left_ = step;
    while (left_ > 0.0f) {
        const float h = std::min(left_, 1.0f / 90.0f);
        left_ -= h;
        for (size_t i = 0; i < swing_.size(); ++i) {
            const float after = i == 0 ? feet : swing_[i - 1];
            restSpring(swing_[i], speed_[i], after, i == 0 ? poseMix(11.0f, 7.5f + 3.5f * run, heavy) : quick, 0.62f, h);
        }
    }
    time_ = std::fmod(time_ + step, 200.0f);
    const float mine = poseEase(weight_, 0.0f, 1.0f) * poseClamp(rules.hang, 0.0f, 1.0f);
    if (mine <= 0.0f) {
        laid_ = false;
        return;
    }
    const float lift = (1.0f - rules.runLift * run) * (1.0f - 0.55f * poseClamp(gait.wag, 0.0f, 1.0f)) * own_;
    const float low = 22.0f * poseClamp(gait.low, 0.0f, 1.0f);
    // Standing, there are no heels behind to keep clear of: it drops.
    const float still = 1.0f - poseEase(gait.speed, 0.15f, 1.1f);
    const float drops = poseMix(0.35f, 1.0f, heavy) * poseMix(0.25f, 1.0f, still) * (1.0f - run);
    const float bend = poseMix(0.7f, 1.0f, heavy) * rules.layBend;
    const float keeps = std::exp(-step / std::max(0.05f, rules.dragSeconds));
    std::array<PoseVec, kTailPoints> to = body.tail;
    float before = 0.0f;
    for (size_t i = 0; i < kTailBones; ++i) {
        const PoseVec was = body.tail[i + 1] - body.tail[i];
        const float reach = std::max(1.0e-3f, poseLen(was));
        const float along = static_cast<float>(i + 1) / static_cast<float>(kTailBones);
        // The swish it has from the animation stays; only how high it is held is ours.
        const float swish = std::asin(poseClamp(poseDot(was, aside) / reach, -0.8f, 0.8f));
        const float swung = swish + kTailDegree * rules.stepSway * poseMix(along, 0.70f + 0.75f * along, heavy) * swing_[i];
        const float hangs = kTailHang[i] * lift * (1.0f + heavy * (0.12f - 0.34f * along)) + low * (1.2f - along) + poseMix(5.0f * along, 9.0f, heavy) * swing_[i] * swing_[i];
        const float wants = kTailDegree * std::min(84.0f, poseMix(hangs, kTailDrop[i], drops));
        const auto way = [&](float yaw, float down) { return (back * std::cos(yaw) + aside * std::sin(yaw)) * std::cos(down) - PoseVec{0.0f, 0.0f, std::sin(down)}; };
        // Down to the ground there is and along it, in a curve and not at a corner.
        const auto lays = [&](float yaw, float& down) {
            for (int pass = 0; pass < 4; ++pass) {
                const PoseVec end = to[i] + way(yaw, down) * reach;
                down = std::min(wants, poseLayDown(to[i].z - body.floor - body.ground.at(end.x, end.y) - shape.core[i + 1], reach, bend));
            }
            const PoseVec end = to[i] + way(yaw, down) * reach;
            return 1.0f - poseEase(end.z - body.floor - body.ground.at(end.x, end.y) - shape.core[i + 1], 0.01f, 0.16f);
        };
        float down = wants;
        float yaw = swung;
        const float lies = lays(yaw, down);
        if (lies > 0.0f) {
            // What lies on the ground stays where it is until it is pulled along; left alone it slides into an easy bow, never quite still.
            const float bow = habit_ * 0.30f * still + 0.16f * std::sin(0.8f * time_ - 0.9f * static_cast<float>(i));
            float rests = poseMix(swung, before + bow, lies);
            if (laid_) {
                const PoseVec old = last_[i + 1] - to[i];
                const float pulled = std::atan2(poseDot(old, aside), poseDot(old, back));
                rests += std::remainder(pulled - rests, 2.0f * kPosePi) * keeps * lies;
            }
            yaw = poseClamp(poseClamp(rests, before - kTailTurns, before + kTailTurns), -kTailFurthest, kTailFurthest);
            lays(yaw, down);
        }
        // Never into its owner's legs: a hanging part gives way backwards, a lying one to the side.
        // It gives quickly and comes back slowly, so that a walker's heels find it out of their way already at the next step.
        const float close = body.floor + 0.05f;
        const float freeDown = down;
        const float freeYaw = yaw;
        down = std::max(0.0f, freeDown - givesUp_[i]);
        yaw = freeYaw + givesAside_[i];
        for (int pass = 0; pass < 6 && i > 0; ++pass) {
            const PoseVec line = way(yaw, down);
            float deepest = 0.0f;
            float side = 1.0f;
            for (size_t k = 0; k < 2; ++k) {
                const PoseVec heel = body.ankle[k] + back * 0.03f - PoseVec{0.0f, 0.0f, std::max(0.0f, std::min(0.05f, body.ankle[k].z - close))};
                for (const auto& [a, b, thick] : {std::tuple{body.hip[k], body.knee[k], 0.078f}, std::tuple{body.knee[k], body.ankle[k], 0.060f}, std::tuple{body.ankle[k], heel, 0.055f}}) {
                    for (const float t : {0.5f, 1.0f}) {
                        const PoseVec p = to[i] + line * (reach * t);
                        const PoseVec u = b - a;
                        const PoseVec on = a + u * poseClamp(poseDot(p - a, u) / std::max(1.0e-6f, poseDot(u, u)), 0.0f, 1.0f);
                        const float into = (thick + poseMix(shape.core[i], shape.core[i + 1], t) + 0.012f - poseLen(p - on)) / t;
                        if (into > deepest) {
                            deepest = into;
                            side = poseDot(p - on, aside) * std::cos(yaw) - poseDot(p - on, back) * std::sin(yaw) < 0.0f ? -1.0f : 1.0f;
                        }
                    }
                }
            }
            if (deepest < 1.0e-3f) {
                break;
            }
            const float gives = std::min(0.35f, deepest / reach);
            const float hanging = poseEase(down, 0.1f, 0.6f);
            down = std::max(0.0f, down - gives * hanging);
            yaw += side * gives * (1.0f - hanging);
        }
        const auto eases = [&](float& has, float needs) {
            const bool more = std::abs(needs) > std::abs(has);
            has = more ? poseMix(needs, has, laid_ ? std::exp(-22.0f * step) : 0.0f) : has * std::exp(-0.9f * step);
        };
        eases(givesUp_[i], freeDown - down);
        eases(givesAside_[i], yaw - freeYaw);
        down = std::max(0.0f, freeDown - givesUp_[i]);
        yaw = freeYaw + givesAside_[i];
        float level = down;
        lays(yaw, level);  // the ground may be higher there
        down = std::min(down, level);
        before = yaw;
        to[i + 1] = to[i] + poseBlend(PoseTurn{}, poseSwing(was, way(yaw, down)), mine).turn(was);
    }
    body.tail = to;
    last_ = to;
    laid_ = true;
}

void TailSway::carry(const PoseTurn& turn, const PoseVec& shift) {
    for (PoseVec& p : last_) {
        p = turn.turn(p) + shift;
    }
}

float TailGround::at(float x, float y) const {
    const float u = poseClamp((x - kLeft) / kApart, 0.0f, static_cast<float>(kAcross - 1));
    const float v = poseClamp((y - kNear) / kApart, 0.0f, static_cast<float>(kBack - 1));
    const size_t i = std::min(static_cast<size_t>(u), kAcross - 2);
    const size_t j = std::min(static_cast<size_t>(v), kBack - 2);
    const float s = u - static_cast<float>(i);
    const float t = v - static_cast<float>(j);
    const auto h = [this](size_t across, size_t behind) { return high[behind * kAcross + across]; };
    return poseMix(poseMix(h(i, j), h(i + 1, j), s), poseMix(h(i, j + 1), h(i + 1, j + 1), s), t);
}

bool TailRest::resting(const TailBody& body) {
    const PoseVec trunk = poseUnit(body.chest - body.pelvis);
    if (trunk.z < 0.45f) {
        return true;
    }
    for (size_t k = 0; k < 2; ++k) {
        if (poseUnit(body.knee[k] - body.hip[k]).z < -0.5f) {
            return false;
        }
    }
    return true;
}

float TailRest::seatForward(const TailShape& shape, const RestSeat& seat, const RestPoseRules& rules) {
    if (seat.kind != RestSeat::Kind::Seat || seat.backTop <= seat.top) {
        return 0.0f;
    }
    return poseClamp(2.0f * shape.core[1] - 0.04f, 0.0f, rules.seatForwardM);
}

// Where the tail would lie by itself. Every place in it comes from the body's own bones and the seat's own size.
void TailRest::guide(const TailBody& body, const TailShape& shape, const RestSeat& seat, const RestPoseRules& rules, bool asleep, Points& out) const {
    const PoseVec left = poseUnit(body.hip[0] - body.hip[1]);
    const PoseVec up = poseUnit(body.chest - body.pelvis);
    const PoseVec behind = poseUnit(poseCross(up, left));
    const auto s = static_cast<size_t>(side_ > 0 ? 0 : 1);
    const PoseVec aside = left * static_cast<float>(side_);
    const PoseVec root = body.tail[0];
    const float half = 0.5f * poseLen(body.hip[0] - body.hip[1]) + 0.085f;  // to the outside of the hip
    const float r = shape.core[2] + shape.fur[2] * (1.0f - rules.furGives);
    const float end = shape.core[5] + shape.fur[5] * (1.0f - rules.furGives);
    const float thick = poseEase(shape.core[1], rules.thinM, rules.thickM);
    const PoseVec sky{0.0f, 0.0f, 1.0f};
    const float ground = seat.kind == RestSeat::Kind::None ? body.floor : seat.top;
    const PoseVec hip = body.hip[s];
    const PoseVec knee = body.knee[s];
    const PoseVec ankle = body.ankle[s];
    const auto over = [&](const PoseVec& p, float z) { return PoseVec{p.x, p.y, z}; };
    RestWay way;
    way.go(root);
    if (up.z < 0.45f) {
        const PoseVec down = restLevel(restMix(body.knee[0], body.knee[1], 0.5f) - body.pelvis, up * -1.0f);  // to the feet
        if (std::abs(left.z) > 0.6f) {
            // On one side.
            const PoseVec back = restLevel(behind, behind);
            // On the bed behind, in a bow towards the feet however far the knees are drawn up.
            const PoseVec feet = poseUnit(restLevel(up * -1.0f, down) + down * 0.2f);
            way.go(over(root + back * 0.13f + feet * 0.07f, std::max(ground + shape.core[1], root.z - 0.05f)));
            way.go(over(root + back * 0.22f + feet * 0.24f, ground + r + 0.02f));
            way.go(over(root + back * 0.25f + feet * 0.50f, ground + r));
            way.go(over(root + back * 0.17f + feet * 0.76f, ground + end));
            way.go(over(root - back * 0.02f + feet * 0.98f, ground + end));
        } else if (behind.z > 0.0f) {
            // On the front: down over one thigh and off it beside the calf.
            const float lift = 0.085f + r;
            way.go(root + down * 0.12f + sky * 0.05f + aside * 0.01f);
            way.go(restMix(hip, knee, 0.45f) + sky * lift);
            way.go(restMix(hip, knee, 0.95f) + sky * (lift - 0.03f) + aside * 0.03f);
            way.go(over(restMix(knee, ankle, 0.4f) + aside * 0.13f, ground + end));
            way.go(over(restMix(knee, ankle, 0.9f) + aside * 0.16f, ground + end));
        } else {
            // On the back, where somebody else laid them: out to the side and along the leg.
            way.go(over(root + aside * 0.13f + down * 0.03f, ground + shape.core[1]));
            way.go(over(hip + aside * (0.16f + r) + down * 0.10f, ground + r));
            way.go(over(restMix(hip, knee, 0.7f) + aside * (0.15f + r), ground + r));
            way.go(over(restMix(knee, ankle, 0.5f) + aside * (0.13f + end), ground + end));
        }
    } else if (seat.kind == RestSeat::Kind::Seat) {
        const float high = seat.top + r;
        const float edge = seat.middleX + static_cast<float>(side_) * (seat.halfWide + r + 0.015f);
        const float out1 = static_cast<float>(side_);
        if (seat.backTop <= seat.top) {
            // Straight back off a stool, down, and round on the floor.
            way.go(over(root + PoseVec{0.0f, 0.13f, 0.0f}, high + 0.02f));
            const float y = std::max(seat.back, root.y + 0.08f) + r;
            way.go(PoseVec{root.x + out1 * 0.01f, y + 0.02f, seat.top - 0.04f});
            way.go(PoseVec{root.x + out1 * 0.05f, y + 0.07f, poseMix(body.floor, seat.top, 0.42f)});
            way.go(PoseVec{root.x + out1 * 0.12f, y + 0.12f, body.floor + end + 0.02f});
            way.go(PoseVec{root.x + out1 * 0.32f, y + 0.14f, body.floor + end});
            way.go(PoseVec{root.x + out1 * 0.52f, y + 0.02f, body.floor + end});
        } else if (seat.armTop > seat.top) {
            // Between the thigh and the chair's arm, over the front.
            const float in = seat.middleX + out1 * (seat.halfWide - r);
            way.go(PoseVec{body.pelvis.x + out1 * 0.12f, root.y + 0.03f, high + 0.01f});
            way.go(PoseVec{in, body.pelvis.y + 0.02f, high});
            way.go(PoseVec{in, poseMix(body.pelvis.y, seat.front, 0.75f), high});
            way.go(PoseVec{in + out1 * 0.01f, seat.front - r - 0.01f, seat.top - 0.05f});
            way.go(PoseVec{in + out1 * 0.03f, seat.front - r - 0.05f, body.floor + 0.10f});
            way.go(PoseVec{in + out1 * 0.16f, seat.front - r - 0.14f, body.floor + end});
        } else {
            // Out over the side of the chair, down, and round on the floor to beside the foot.
            way.go(PoseVec{body.pelvis.x + out1 * 0.13f, root.y + 0.04f, high + 0.02f});
            way.go(PoseVec{edge - out1 * (r + 0.01f), root.y - 0.01f, high + 0.015f});
            way.go(PoseVec{edge + out1 * 0.02f, root.y - 0.03f, seat.top - 0.07f});
            way.go(PoseVec{edge + out1 * 0.05f, root.y - 0.05f, poseMix(body.floor, seat.top, 0.35f)});
            way.go(PoseVec{edge + out1 * 0.09f, root.y - 0.14f, body.floor + end + 0.01f});
            way.go(PoseVec{edge + out1 * 0.10f, root.y - 0.40f, body.floor + end});
        }
    } else {
        // On the ground (or squatting over it): round to one side in a bow, as a cat sits.
        const PoseVec back = restLevel(behind, PoseVec{0.0f, 1.0f, 0.0f});
        const PoseVec side = restLevel(aside, PoseVec{static_cast<float>(side_), 0.0f, 0.0f});
        const float wide = std::max({half, poseDot(knee - body.pelvis, side) + 0.07f, poseDot(ankle - body.pelvis, side) + 0.05f}) + r;
        const float from = poseDot(root - body.pelvis, back);
        const float deep = from + poseMix(0.09f, 0.16f, thick);
        for (int k = 1; k <= 5; ++k) {
            const float a = static_cast<float>(k) * 0.42f;
            const PoseVec on = body.pelvis + side * (std::sin(a) * wide) + back * (std::cos(a) * deep - (a > 1.57f ? (a - 1.57f) * 0.35f : 0.0f));
            const float fall = k == 1 ? std::max(ground + r, poseMix(ground + r, root.z, 0.45f)) : ground + poseMix(r, end, static_cast<float>(k) / 5.0f);
            way.go(over(on, fall));
        }
    }
    out = restAlong(way, body.tail);
    if (seat.kind == RestSeat::Kind::Seat && up.z >= 0.45f) {
        // Not down on it yet: held clear of the chair, out to the side.
        const float high = poseEase(body.pelvis.z - seat.top, 0.14f, 0.27f);
        if (high > 0.0f) {
            RestWay clear;
            clear.go(root);
            if (seat.armTop > seat.top) {
                // Between the arms with its owner: already forward beside the hip.
                clear.go(root + behind * 0.05f + aside * 0.12f + sky * 0.03f);
                clear.go(body.pelvis + aside * (half + r) + sky * 0.06f);
                clear.go(body.pelvis + aside * (half + r) - behind * 0.30f + sky * 0.04f);
                clear.go(body.pelvis + aside * (half + r - 0.02f) - behind * 0.60f - sky * 0.08f);
            } else {
                clear.go(root + behind * 0.07f + aside * 0.10f);
                clear.go(root + behind * 0.06f + aside * 0.32f - sky * 0.03f);
                clear.go(root - behind * 0.02f + aside * 0.56f - sky * 0.05f);
                clear.go(root - behind * 0.16f + aside * 0.76f - sky * 0.02f);
            }
            const Points held = restAlong(clear, body.tail);
            for (size_t i = 1; i < out.size(); ++i) {
                out[i] = restMix(out[i], held[i], high);
            }
        }
    }
    for (size_t i = 1; i < out.size(); ++i) {
        if (!asleep && i > 4) {
            const float more = static_cast<float>(i - 4) / 3.0f;
            const float beat = std::sin(2.0f * kPosePi * rules.tipFlickHz * time_ - 0.9f * more) * (0.55f + 0.45f * std::sin(0.37f * time_));
            out[i] = out[i] + aside * (rules.tipFlickM * more * more * beat);
        }
    }
}

bool TailRest::step(const TailBody& body, const TailShape& shape, const RestSeat& seat, bool rests, bool asleep, const std::array<float, 2>& room,
                    const RestPoseRules& rules, float dt, std::array<PoseVec, kTailPoints>& out) {
    const float step = poseClamp(dt, 0.0f, kRestLongestStep);
    time_ += step;
    const float pace = step / std::max(0.05f, rules.tailSeconds);
    if (rests && weight_ <= 0.0f && hold_ <= 0.0f) {
        at_ = body.tail;
        speed_.fill(PoseVec{});
        chosen_ = false;
    }
    weight_ = poseClamp(weight_ + (rests ? pace : -pace), 0.0f, 1.0f);
    hold_ = poseClamp(weight_ > 0.0f ? hold_ + step / 0.12f : hold_ - step / 0.45f, 0.0f, 1.0f);
    if (hold_ <= 0.0f) {
        return false;
    }
    if (rests && !chosen_) {
        // To the side with more room; with as much on both, the one its owner always takes.
        const float more = std::min(room[0], 1.2f) - std::min(room[1], 1.2f);
        side_ = more > 0.15f ? 1 : more < -0.15f ? -1 : habit_ > 0.0f ? 1 : -1;
        chosen_ = true;
        laid_ = 0;
    }
    std::array<float, kTailPoints> thick{};
    RestBend bend;
    bend.root = body.tail[0];
    bend.out = poseUnit(body.tail[1] - body.tail[0]);
    for (size_t i = 0; i < thick.size(); ++i) {
        thick[i] = shape.core[i] + shape.fur[i] * (1.0f - rules.furGives);
    }
    for (size_t i = 0; i < bend.length.size(); ++i) {
        bend.length[i] = poseLen(body.tail[i + 1] - body.tail[i]);
        // No sharper than round something about as thick as itself; the root turns in the flesh of the back.
        bend.most[i] = i == 0 ? 1.35f : poseClamp(bend.length[i] / (0.045f + 1.5f * shape.core[i]), 0.35f, 1.15f);
    }
    const std::vector<RestBox> boxes = restBoxes(seat);
    if (weight_ > 0.0f) {
        Points want;
        guide(body, shape, seat, rules, asleep, want);
        // Laid out with care the first time, then only kept up with.
        const int rounds = laid_ < 2 ? 40 : 5;
        if (laid_ == 0) {
            aim_ = want;
        }
        ++laid_;
        for (int n = 0; n < rounds; ++n) {
            const float pull = laid_ <= 2 ? 0.35f * (1.0f - static_cast<float>(n) / static_cast<float>(rounds)) : 0.12f;
            for (size_t i = 1; i < aim_.size(); ++i) {
                aim_[i] = aim_[i] + (want[i] - aim_[i]) * pull;
                aim_[i].z -= kRestWeight * pull * poseClamp(static_cast<float>(i) - 1.0f, 0.0f, 3.0f) / 3.0f;
            }
            restPush(aim_, body, thick, boxes, seat);
            restString(aim_, bend);
        }
    }
    // From where the animation has it to where it lies, the root first.
    Points goal = body.tail;
    if (weight_ > 0.0f) {
        for (size_t i = 0; i < bend.length.size(); ++i) {
            const float late = 0.35f * static_cast<float>(i) / static_cast<float>(kTailBones - 1);
            const float w = poseEase(weight_, rests ? late : 0.0f, rests ? late + 0.65f : 1.0f - late);
            const PoseTurn way = poseBlend(PoseTurn{}, poseSwing(body.tail[i + 1] - body.tail[i], aim_[i + 1] - aim_[i]), w);
            goal[i + 1] = goal[i] + way.turn(body.tail[i + 1] - body.tail[i]);
        }
    }
    const Points before = at_;
    for (size_t i = 1; i < at_.size(); ++i) {
        const float quick = poseMix(rules.rootSpeed, rules.tipSpeed, static_cast<float>(i) / static_cast<float>(kTailBones));
        const PoseVec pull = (goal[i] - at_[i]) * (quick * quick) - speed_[i] * (2.0f * 0.92f * quick);
        speed_[i] = speed_[i] + pull * step;
        at_[i] = at_[i] + speed_[i] * step;
    }
    restString(at_, bend);
    if (weight_ > 0.0f) {
        for (int n = 0; n < 4; ++n) {
            restPush(at_, body, thick, boxes, seat);
            restString(at_, bend);
        }
    }
    if (step > 1.0e-4f) {
        // Never thrown out of the way: what comes into a chair suddenly is eased out of it. By how far each bone turns, so that
        // the tail keeps its length and its bends and its end can't whip.
        const PoseVec carried = at_[0] - before[0];
        const Points wanted = at_;
        for (size_t i = 0; i < bend.length.size(); ++i) {
            const PoseVec was = before[i + 1] - before[i];
            const PoseVec now = wanted[i + 1] - wanted[i];
            const float turn = std::acos(poseClamp(poseDot(poseUnit(was), poseUnit(now)), -1.0f, 1.0f));
            const float most = kRestFastest * step;
            const PoseVec go = turn > most ? poseBlend(PoseTurn{}, poseSwing(was, now), most / turn).turn(was) : now;
            at_[i + 1] = at_[i] + poseUnit(go) * bend.length[i];
        }
        for (size_t i = 1; i < at_.size(); ++i) {
            const PoseVec now = (at_[i] - before[i] - carried) * (1.0f / step);
            const float fast = poseLen(now);
            speed_[i] = fast > 6.0f ? now * (6.0f / fast) : now;
        }
    }
    out = at_;
    if (hold_ < 1.0f) {
        const float mine = poseEase(hold_, 0.0f, 1.0f);
        out[0] = body.tail[0];
        for (size_t i = 0; i < bend.length.size(); ++i) {
            const PoseVec from = body.tail[i + 1] - body.tail[i];
            out[i + 1] = out[i] + poseBlend(PoseTurn{}, poseSwing(from, at_[i + 1] - at_[i]), mine).turn(from);
        }
    }
    return true;
}

void TailRest::carry(const PoseTurn& turn, const PoseVec& shift) {
    for (size_t i = 0; i < at_.size(); ++i) {
        at_[i] = turn.turn(at_[i]) + shift;
        aim_[i] = turn.turn(aim_[i]) + shift;
        speed_[i] = turn.turn(speed_[i]);
    }
}

void TailRest::turns(const std::array<PoseVec, kTailPoints>& from, const std::array<PoseVec, kTailPoints>& to, std::array<PoseTurn, kTailBones>& out) {
    PoseTurn turn;
    for (size_t i = 0; i < out.size(); ++i) {
        const PoseVec was = turn.turn(from[i + 1] - from[i]);
        turn = poseUnit(poseSwing(was, to[i + 1] - to[i]) * turn);
        out[i] = turn;
    }
}

// ---- What is there to sit on, and to go through

void SeatShape::start(float lowX, float lowY, float highX, float highY) {
    lowX_ = lowX;
    lowY_ = lowY;
    wide_ = std::clamp(static_cast<int>(std::ceil((highX - lowX) / kSeatCell)), 1, 400);
    deep_ = std::clamp(static_cast<int>(std::ceil((highY - lowY) / kSeatCell)), 1, 400);
    high_.assign(static_cast<size_t>(wide_) * static_cast<size_t>(deep_), 0.0f);
    lying_ = high_;
    roof_ = high_;
}

float SeatShape::lyingAt(float x, float y, float radius) const {
    std::vector<float> found;
    for (float dy = -radius; dy <= radius + 0.001f; dy += kSeatCell) {
        for (float dx = -radius; dx <= radius + 0.001f; dx += kSeatCell) {
            const int cx = static_cast<int>(std::floor((x + dx - lowX_) / kSeatCell));
            const int cy = static_cast<int>(std::floor((y + dy - lowY_) / kSeatCell));
            if (dx * dx + dy * dy <= radius * radius + 0.0001f && cx >= 0 && cy >= 0 && cx < wide_ && cy < deep_) {
                if (const float high = lying_[static_cast<size_t>(cy) * static_cast<size_t>(wide_) + static_cast<size_t>(cx)]; high > 0.0f) {
                    found.push_back(high);
                }
            }
        }
    }
    if (found.empty()) {
        return 0.0f;
    }
    const auto middle = found.begin() + static_cast<std::ptrdiff_t>(found.size() / 2);
    std::nth_element(found.begin(), middle, found.end());
    return *middle;
}

float SeatShape::roofAt(float x, float y, float radius) const {
    float lowest = 0.0f;
    const int reach = static_cast<int>(std::ceil(radius / kSeatCell));
    const int midX = static_cast<int>(std::floor((x - lowX_) / kSeatCell));
    const int midY = static_cast<int>(std::floor((y - lowY_) / kSeatCell));
    for (int cy = std::max(0, midY - reach); cy <= std::min(deep_ - 1, midY + reach); ++cy) {
        for (int cx = std::max(0, midX - reach); cx <= std::min(wide_ - 1, midX + reach); ++cx) {
            const float over = roof_[static_cast<size_t>(cy) * static_cast<size_t>(wide_) + static_cast<size_t>(cx)];
            lowest = over > 0.0f && (lowest <= 0.0f || over < lowest) ? over : lowest;
        }
    }
    return lowest;
}

float SeatShape::heightAt(float x, float y) const {
    const int cx = static_cast<int>(std::floor((x - lowX_) / kSeatCell));
    const int cy = static_cast<int>(std::floor((y - lowY_) / kSeatCell));
    return cx < 0 || cy < 0 || cx >= wide_ || cy >= deep_ ? 0.0f : high_[static_cast<size_t>(cy) * static_cast<size_t>(wide_) + static_cast<size_t>(cx)];
}

void SeatShape::triangle(const PoseVec& a, const PoseVec& b, const PoseVec& c) {
    if (high_.empty()) {
        return;
    }
    const PoseVec ab = b - a;
    const PoseVec ac = c - a;
    const float longest = std::max({poseLen(ab), poseLen(ac), poseLen(c - b)});
    const int steps = std::clamp(static_cast<int>(std::ceil(longest / (0.7f * kSeatCell))), 1, 600);
    for (int i = 0; i <= steps; ++i) {
        for (int j = 0; j <= steps - i; ++j) {
            const PoseVec p = a + ab * (static_cast<float>(i) / static_cast<float>(steps)) + ac * (static_cast<float>(j) / static_cast<float>(steps));
            const int cx = static_cast<int>(std::floor((p.x - lowX_) / kSeatCell));
            const int cy = static_cast<int>(std::floor((p.y - lowY_) / kSeatCell));
            if (cx < 0 || cy < 0 || cx >= wide_ || cy >= deep_) {
                continue;
            }
            const size_t at = static_cast<size_t>(cy) * static_cast<size_t>(wide_) + static_cast<size_t>(cx);
            if (p.z <= kSeatHighest) {  // (over that a roof or an umbrella)
                high_[at] = std::max(high_[at], p.z);
            }
            if (p.z <= kLyingHighest) {
                lying_[at] = std::max(lying_[at], p.z);
            } else {
                roof_[at] = roof_[at] > 0.0f ? std::min(roof_[at], p.z) : p.z;
            }
        }
    }
}

RestSeat SeatShape::seatAt(float x, float y, const PoseVec& behind, float top) const {
    const PoseVec left{-behind.y, behind.x, 0.0f};
    RestSeat seat;
    seat.kind = RestSeat::Kind::Seat;
    seat.top = top;
    const auto high = [&](float across, float back) { return heightAt(x + left.x * across + behind.x * back, y + left.y * across + behind.y * back); };
    // From the middle outwards until the seat ends or something stands up from it: how far, and how high that is (0: it ends).
    const auto look = [&](bool across, float way, float standsUp, float& height) {
        height = 0.0f;
        float far = 0.0f;
        while (far < kSeatLook) {
            const float next = far + 0.5f * kSeatCell;
            // Three lines side by side, so that a gap between two boards isn't the end of it.
            float here = 0.0f;
            for (const float beside : {-0.06f, 0.0f, 0.06f}) {
                here = std::max(here, across ? high(way * next, beside) : high(beside, way * next));
            }
            if (here > top + standsUp) {
                height = here;
                break;
            }
            if (here < top - 0.12f) {
                break;
            }
            far = next;
        }
        return far;
    };
    float arm[2] = {0.0f, 0.0f};
    const float toLeft = look(true, 1.0f, 0.08f, arm[0]);
    const float toRight = look(true, -1.0f, 0.08f, arm[1]);
    seat.middleX = 0.5f * (toLeft - toRight);
    seat.halfWide = std::max(0.12f, 0.5f * (toLeft + toRight));
    for (size_t k = 0; k < 2; ++k) {
        if (arm[k] > top) {
            const float way = k == 0 ? 1.0f : -1.0f;
            const float from = k == 0 ? toLeft : toRight;
            float thick = 0.0f;
            while (thick < 0.4f && high(way * (from + thick + kSeatCell), 0.0f) > top + 0.08f) {
                thick += kSeatCell;
                arm[k] = std::max(arm[k], high(way * (from + thick), 0.0f));
            }
            seat.armTop = std::max(seat.armTop, arm[k]);
            seat.armThick = std::max(seat.armTop > arm[k] ? seat.armThick : 0.0f, thick);
        }
    }
    float none = 0.0f;
    seat.front = -std::max(0.1f, look(false, -1.0f, 9.0f, none));
    float back = 0.0f;
    seat.back = std::max(0.08f, look(false, 1.0f, 0.12f, back));
    if (back > top) {
        for (float far = 0.0f; far < 0.25f; far += kSeatCell) {
            back = std::max(back, high(0.0f, seat.back + far));
        }
        seat.backTop = back;
    }
    return seat;
}

float restWayWide(const Map& map, float x, float y, int level, float dirX, float dirY) {
    const bool goes = dirX * dirX + dirY * dirY > 0.01f;
    float least = kWayOpen;
    const auto open = [&](float px, float py) { return map.walkable(CellPos{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), level}); };
    const auto across = [&](float px, float py, float sideX, float sideY) {
        float wide = 0.0f;
        for (const float way : {-1.0f, 1.0f}) {
            float far = 0.0f;
            while (far < 1.6f && open(px + sideX * way * (far + 0.1f), py + sideY * way * (far + 0.1f))) {
                far += 0.1f;
            }
            wide += far;
            if (far >= 1.6f) {
                return kWayOpen;  // nothing on that side: room to keep away from the other
            }
        }
        return wide;
    };
    if (!goes) {
        return open(x, y) ? std::min(across(x, y, 1.0f, 0.0f), across(x, y, 0.0f, 1.0f)) : kWayOpen;
    }
    // By the grid's own way, so that a slanting walk through a door measures the door and not a long slant across it.
    const bool alongX = std::abs(dirX) >= std::abs(dirY);
    for (const float ahead : {0.0f, 0.45f, 0.9f, 1.35f}) {
        const float px = x + dirX * ahead;
        const float py = y + dirY * ahead;
        if (!open(px, py)) {
            break;  // a wall ahead: they will turn before it
        }
        least = std::min(least, across(px, py, alongX ? 0.0f : 1.0f, alongX ? 1.0f : 0.0f));
    }
    return least;
}

}  // namespace colony
