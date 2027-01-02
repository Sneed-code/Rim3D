// Everyday motions from motion capture: which one a pawn plays, where a pair stands and how one follows another
// (docs/design/mocap-clips.md "In the game").
#include "ColonySim/WorkMotions.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Water.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kMotionPi = 3.14159265358979f;
constexpr float kMotionTurnFade = 0.7f;  // seconds in which two who changed parts go over into the other one's movement (ours)

int motionTri(const Def& def, const char* path) {
    return def.has(path) ? (def.flag(path) ? 1 : 0) : -1;
}

std::vector<DefId> motionIds(const DefDatabase& defs, const Def& def, const char* path, const char* kind) {
    std::vector<DefId> out;
    for (size_t i = 0; i < def.count(path); ++i) {
        const DefId id = defs.idOf(kind, def.textAt(path, i));
        if (id.valid()) {
            out.push_back(id);
        }
    }
    return out;
}

bool motionHas(const std::vector<DefId>& list, DefId id) {
    return list.empty() || std::find(list.begin(), list.end(), id) != list.end();
}

bool motionIs(int wanted, bool is) {
    return wanted < 0 || (wanted == 1) == is;
}

std::vector<pairfit::Touch> motionTouches(const Def& def) {
    std::vector<pairfit::Touch> out;
    for (size_t i = 0; i < def.count("touches"); ++i) {
        const std::string at = "touches." + std::to_string(i) + ".";
        pairfit::Touch t;
        t.by = def.text((at + "by").c_str()) == "partner" ? 1 : 0;
        t.hand = def.text((at + "hand").c_str()) == "right" ? 1 : 0;
        t.on = pairfit::spotFrom(def.text((at + "on").c_str()));
        t.side = def.text((at + "side").c_str()) == "right" ? 1 : 0;
        t.from = static_cast<float>(def.number((at + "from").c_str(), 0.0));
        t.to = static_cast<float>(def.number((at + "to").c_str(), 0.0));
        t.slides = def.flag((at + "slides").c_str());
        if (t.on != pairfit::Spot::None && t.to > t.from) {
            out.push_back(t);
        }
    }
    return out;
}

std::vector<pairfit::Touch> motionStrokes(const Def& def) {
    std::vector<pairfit::Touch> out;
    for (size_t i = 0; i < def.count("strokes"); ++i) {
        const std::string at = "strokes." + std::to_string(i) + ".";
        pairfit::Touch t;
        t.hand = def.text((at + "hand").c_str()) == "right" ? 1 : 0;
        t.from = static_cast<float>(def.number((at + "from").c_str(), 0.0));
        t.to = static_cast<float>(def.number((at + "to").c_str(), 0.0));
        if (t.to > t.from) {
            out.push_back(t);
        }
    }
    return out;
}

// What one of them has in the hands over the clip (carried::Span).
std::vector<carried::Span> motionThings(const Def& def, const char* list) {
    std::vector<carried::Span> out;
    for (size_t i = 0; i < def.count(list); ++i) {
        const std::string at = std::string(list) + "." + std::to_string(i) + ".";
        const auto key = [&at](const char* name) { return at + name; };
        carried::Span s;
        s.thing = def.text(key("thing").c_str());
        const std::string by = def.text(key("by").c_str());
        s.by = by == "left" ? carried::By::Left : by == "both" ? carried::By::Both : carried::By::Right;
        s.from = static_cast<float>(def.number(key("from").c_str(), 0.0));
        s.to = static_cast<float>(def.number(key("to").c_str(), 0.0));
        const std::string source = def.text(key("source").c_str());
        s.source = source == "goods" ? carried::Source::Goods : source == "ground" ? carried::Source::Ground : source == "partner" ? carried::Source::Partner : carried::Source::Belt;
        const std::string end = def.text(key("end").c_str());
        s.end = end == "goods" ? carried::End::Goods : end == "ground" ? carried::End::Ground : end == "stay" ? carried::End::Stay : end == "partner" ? carried::End::Partner : carried::End::Belt;
        for (size_t k = 0; k < def.count(key("throws").c_str()); ++k) {
            s.throws.push_back(static_cast<float>(def.numberAt(key("throws").c_str(), k, 0.0)));
        }
        s.hold = holds::holdFrom(def.text(key("hold").c_str()));
        s.rightFirst = def.text(key("first").c_str()) != "left";
        out.push_back(std::move(s));
    }
    return out;
}

void motionTurned(float x, float y, float degrees, float& outX, float& outY) {
    const float a = degrees * kMotionPi / 180.0f;
    outX = x * std::cos(a) - y * std::sin(a);
    outY = x * std::sin(a) + y * std::cos(a);
}

JobType motionJob(const std::string& name) {
    for (int i = 0; i <= static_cast<int>(JobType::Last); ++i) {
        if (name == jobTypeName(static_cast<JobType>(i))) {
            return static_cast<JobType>(i);
        }
    }
    return JobType::None;
}

// A hand that goes to another thing, stays there over the span and comes back.
float motionNear(const MotionTake::Draw& span, float time) {
    constexpr float kThere = 0.45f;  // the hand takes as long to get there as to the mouth
    if (span.to <= 0.0f) {
        return 0.0f;
    }
    const float t = std::clamp(1.0f - std::max(span.from - time, time - span.to) / kThere, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

bool MotionTake::inHand(bool main, float time) const {
    return held.to > 0.0f ? time >= held.from && time <= held.to : main || !draws.empty();
}

bool MotionTake::otherInHand(float time) const {
    return !other.empty() && (otherHeld.to <= 0.0f || (time >= otherHeld.from && time <= otherHeld.to));
}

float MotionTake::otherNear(float time) const { return otherInHand(time) ? motionNear(otherAt, time) : 0.0f; }

float WorkMotion::railBend(float height, float size) const {
    // The forearms go round the hips with the trunk.
    return std::asin(std::clamp((height - railM * size) / std::max(0.1f, aheadM * size), -1.0f, 1.0f)) * 180.0f / kMotionPi;
}

bool WorkMotion::railFits(float height, float size) const {
    const float bend = railBend(height, size);
    return rail == 1 && height > 0.0f && bend > -12.0f && bend < 32.0f;  // ours: from nearly upright to a little lower than filmed
}

float MotionTake::lightsNear(float time) const { return motionNear(lights, time); }

MotionBook MotionBook::read(const DefDatabase& defs) {
    MotionBook book;
    book.bodyHeightM = kPersonHeightM;
    for (const DefId id : defs.idsOfKind("MotionTakes")) {
        const Def& def = defs.get(id);
        MotionTake take;
        take.name = def.defName();
        take.seconds = static_cast<float>(def.number("seconds", 0.0));
        take.loop = def.flag("loop");
        for (size_t i = 0; i + 1 < def.count("draws"); i += 2) {
            take.draws.push_back(MotionTake::Draw{static_cast<float>(def.numberAt("draws", i, 0.0)), static_cast<float>(def.numberAt("draws", i + 1, 0.0))});
        }
        for (size_t i = 0; i < def.count("breaths"); ++i) {
            take.breaths.push_back(static_cast<float>(def.numberAt("breaths", i, 0.0)));
        }
        const auto span = [&def](const char* key) {
            return def.count(key) < 2 ? MotionTake::Draw{} : MotionTake::Draw{static_cast<float>(def.numberAt(key, 0, 0.0)), static_cast<float>(def.numberAt(key, 1, 0.0))};
        };
        take.held = span("held");
        take.litFrom = static_cast<float>(def.number("litFrom", 0.0));
        take.drops = def.flag("drops");
        take.other = def.text("other");
        take.otherHeld = span("otherHeld");
        take.otherAt = span("otherAt");
        take.tool = def.text("tool");
        take.lights = span("lights");
        if (take.seconds > 0.0f) {
            book.takes.push_back(std::move(take));
        }
    }
    std::vector<DefId> ids = defs.idsOfKind("Motions");
    std::stable_sort(ids.begin(), ids.end(), [&defs](DefId a, DefId b) {
        return defs.get(a).integer("order", 100) < defs.get(b).integer("order", 100);
    });
    for (const DefId id : ids) {
        const Def& def = defs.get(id);
        WorkMotion m;
        m.def = id;
        m.name = def.defName();
        m.enter = book.takeOf(def.text("enter"));
        m.main = book.takeOf(def.text("clip"));
        m.exit = book.takeOf(def.text("exit"));
        m.partner = book.takeOf(def.text("partner"));
        m.pose = def.flag("pose");
        m.older = def.flag("older");
        m.upper = def.flag("upper");
        m.things = motionThings(def, "things");
        m.partnerThings = motionThings(def, "partnerThings");
        if ((m.main < 0 && m.enter < 0 && !m.pose && !m.older && def.count("variants") == 0) || (m.main < 0 && !def.text("clip").empty()) ||
            (m.partner < 0 && !def.text("partner").empty())) {
            continue;  // its clip is not there
        }
        m.once = def.flag("once");
        m.from = static_cast<float>(def.number("from", 0.0));
        m.to = static_cast<float>(def.number("to", 0.0));
        m.rate = std::max(0.1f, static_cast<float>(def.number("rate", 1.0)));
        m.fadeIn = std::max(0.05f, static_cast<float>(def.number("fadeIn", m.fadeIn)));
        m.fadeOut = std::max(0.05f, static_cast<float>(def.number("fadeOut", m.fadeOut)));
        const std::string anchor = def.text("anchor");
        m.anchor = anchor == "seat" ? MotionAnchor::Seat : (anchor == "bed" ? MotionAnchor::Bed : MotionAnchor::Feet);
        m.leadStands = def.flag("leadStands");
        m.leadKneels = def.flag("leadKneels");
        m.forward = static_cast<float>(def.number("forward", 0.0));
        m.work = def.flag("work");
        m.tool = def.text("tool");
        const std::string hands = def.text("twoHands");
        m.twoHands = hands == "right" ? 1 : (hands == "left" ? 2 : 0);
        m.apart = static_cast<float>(def.number("apart", 0.0));
        m.leadTurn = static_cast<float>(def.number("leadTurn", 0.0));
        m.partnerTurn = static_cast<float>(def.number("partnerTurn", 0.0));
        m.closer = static_cast<float>(def.number("closer", 0.0));
        m.touches = motionTouches(def);
        m.strokes = motionStrokes(def);
        for (size_t i = 0; i < def.count("jobs"); ++i) {
            const JobType job = motionJob(def.textAt("jobs", i));
            if (job != JobType::None) {
                m.jobs.push_back(job);
            }
        }
        m.at = motionIds(defs, def, "at", "Things");
        m.activities = motionIds(defs, def, "activities", "RecreationActivities");
        m.talks = motionIds(defs, def, "talks", "Interactions");
        for (size_t i = 0; i < def.count("acts"); ++i) {
            m.acts.push_back(def.textAt("acts", i));
        }
        m.breaks = motionIds(defs, def, "breaks", "MentalBreaks");
        m.hediffs = motionIds(defs, def, "hediffs", "Hediffs");
        m.fromSeverity = static_cast<float>(def.number("fromSeverity", 0.0));
        m.every = static_cast<int>(def.integer("every", 0));
        m.when = def.text("when");
        for (size_t i = 0; i < def.count("uses"); ++i) {
            m.uses.push_back(def.textAt("uses", i));
        }
        m.wall = motionTri(def, "wall");
        m.backM = static_cast<float>(def.number("backM", 0.0));
        m.rail = motionTri(def, "rail");
        m.railM = static_cast<float>(def.number("railM", 0.0));
        m.aheadM = static_cast<float>(def.number("aheadM", 0.0));
        m.smokes = def.text("smokes");
        m.bothHold = def.flag("bothHold");
        for (size_t i = 0; i < def.count("passes"); ++i) {
            m.passes.push_back(static_cast<float>(def.numberAt("passes", i, 0.0)));
        }
        // A list that names nothing this game has must not turn into "any".
        if ((m.at.empty() && def.count("at") > 0) || (m.activities.empty() && def.count("activities") > 0) ||
            (m.talks.empty() && def.count("talks") > 0) || (m.breaks.empty() && def.count("breaks") > 0) ||
            (m.jobs.empty() && def.count("jobs") > 0) ||
            (m.hediffs.empty() && def.count("hediffs") > 0)) {
            continue;
        }
        m.seated = motionTri(def, "seated");
        m.bed = motionTri(def, "bed");
        m.high = motionTri(def, "high");
        m.rising = motionTri(def, "rising");
        m.self = motionTri(def, "self");
        m.low = motionTri(def, "low");
        m.tight = motionTri(def, "tight");
        m.talking = motionTri(def, "talking");
        m.sideways = static_cast<float>(def.number("sideways", 0.0));
        m.side = static_cast<int>(def.integer("side", 0));
        m.alongHead = static_cast<float>(def.number("alongHead", 0.0));
        for (size_t i = 0; i < 3 && i < def.count("shift"); ++i) {
            m.shift[i] = static_cast<float>(def.numberAt("shift", i, 0.0));
        }
        m.rollOver = std::max(0.0f, static_cast<float>(def.number("rollOver", 0.0)));
        book.motions.push_back(std::move(m));
    }
    for (WorkMotion& m : book.motions) {
        const Def& def = defs.get(m.def);
        for (size_t i = 0; i < def.count("variants"); ++i) {
            const std::string name = def.textAt("variants", i);
            for (size_t j = 0; j < book.motions.size(); ++j) {
                if (book.motions[j].name == name) {
                    m.variants.push_back(static_cast<int>(j));
                }
            }
        }
    }
    return book;
}

int MotionBook::takeOf(const std::string& name) const {
    if (name.empty()) {
        return -1;
    }
    for (size_t i = 0; i < takes.size(); ++i) {
        if (takes[i].name == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const WorkMotion* MotionBook::find(DefId def) const {
    if (!def.valid()) {
        return nullptr;
    }
    for (const WorkMotion& m : motions) {
        if (m.def == def) {
            return &m;
        }
    }
    return nullptr;
}

const WorkMotion* MotionBook::solo(const MotionAsk& ask) const {
    if (!ask.working && !ask.rising && !ask.mentalBreak.valid()) {
        return nullptr;
    }
    for (const WorkMotion& m : motions) {
        if (m.jobs.empty() && m.breaks.empty()) {
            continue;  // a pair's, or only a variant of another
        }
        if (!m.breaks.empty()) {
            if (!ask.mentalBreak.valid() || !motionHas(m.breaks, ask.mentalBreak) || ask.working) {
                continue;
            }
        } else if (!(ask.working || ask.rising) || std::find(m.jobs.begin(), m.jobs.end(), ask.job) == m.jobs.end() || ask.rising != (m.rising == 1)) {
            continue;
        }
        if (m.acts.empty() != ask.act.empty() || (!m.acts.empty() && std::find(m.acts.begin(), m.acts.end(), ask.act) == m.acts.end())) {
            continue;
        }
        if (!motionHas(m.at, ask.at) || !motionHas(m.talks, ask.talk) || !motionHas(m.activities, ask.activity) || !motionIs(m.seated, ask.seated) || !motionIs(m.bed, ask.bed) ||
            !motionIs(m.high, ask.high) || !motionIs(m.self, ask.self) || !motionIs(m.low, ask.low) ||
            !motionIs(m.tight, ask.tight) || !motionIs(m.talking, ask.talking) || !motionIs(m.wall, ask.wall) || !motionIs(m.rail, ask.rail)) {
            continue;
        }
        if (!m.uses.empty() && std::find(m.uses.begin(), m.uses.end(), ask.use) == m.uses.end()) {
            continue;
        }
        if (!momentOf(m, ask.who, ask.step)) {
            continue;
        }
        if (!m.variants.empty()) {
            const size_t pick = ((ask.who * 2654435761u) >> 9) % (m.variants.size() + 1);
            return pick == 0 ? &m : &motions[static_cast<size_t>(m.variants[pick - 1])];
        }
        return &m;
    }
    return nullptr;
}

bool MotionBook::momentOf(const WorkMotion& motion, uint32_t who, int64_t step) const {
    if (motion.every <= 0 || motion.main < 0) {
        return true;
    }
    const int64_t at = (step + static_cast<int64_t>((who * 2654435761u) >> 12)) % motion.every;
    const float seconds = takes[static_cast<size_t>(motion.main)].seconds / motion.rate;
    return at < static_cast<int64_t>(seconds * static_cast<float>(kStepsPerRealSecondAt1x));
}

bool MotionBook::leadHolds(const WorkMotion& motion, float sync) const {
    if (motion.passes.empty() || motion.main < 0) {
        return true;
    }
    const float length = std::max(0.1f, takes[static_cast<size_t>(motion.main)].seconds);
    const float t = std::max(0.0f, sync) * motion.rate;
    const int loops = static_cast<int>(t / length);
    size_t gone = static_cast<size_t>(loops) * motion.passes.size();
    for (const float pass : motion.passes) {
        gone += t - static_cast<float>(loops) * length >= pass ? 1 : 0;
    }
    return gone % 2 == 0;
}

const WorkMotion* MotionBook::during(const char* when) const {
    for (const WorkMotion& m : motions) {
        if (m.main >= 0 && m.when == when) {
            return &m;
        }
    }
    return nullptr;
}

const WorkMotion* MotionBook::together(const char* first, const char* when, uint32_t pick, float& sync) const {
    std::vector<const WorkMotion*> fits;
    for (const WorkMotion& m : motions) {
        if (m.main >= 0 && m.when == when) {
            fits.push_back(&m);
        }
    }
    if (fits.empty()) {
        return nullptr;
    }
    if (const WorkMotion* opening = during(first)) {
        const float seconds = takes[static_cast<size_t>(opening->main)].seconds / opening->rate;
        if (sync < seconds) {
            return opening;
        }
        sync -= seconds;
    }
    return fits[((pick * 2654435761u) >> 8) % fits.size()];
}

bool MotionBook::turnAbout(const WorkMotion& motion, float& sync) const {
    if (motion.passes.empty() || motion.main < 0) {
        return false;
    }
    const float length = std::max(0.1f, takes[static_cast<size_t>(motion.main)].seconds / motion.rate);
    const int rounds = static_cast<int>(std::max(0.0f, sync) / length);
    sync -= static_cast<float>(rounds) * length;
    return rounds % 2 == 1 && motion.passes.size() % 2 == 1;  // passed there and back again: as it was
}

const WorkMotion* MotionBook::pair(DefId talk, DefId at, bool onBed, int side, int turn) const {
    if (!talk.valid()) {
        return nullptr;
    }
    std::vector<const WorkMotion*> fits;
    for (const WorkMotion& m : motions) {
        if (m.partner >= 0 && m.main >= 0 && !m.talks.empty() && motionHas(m.talks, talk) && motionHas(m.at, at) &&
            motionIs(m.bed, onBed) && (m.side == 0 || side == 0 || m.side == side)) {
            fits.push_back(&m);
        }
    }
    return fits.empty() ? nullptr : fits[static_cast<size_t>(std::max(0, turn)) % fits.size()];
}

const WorkMotion* MotionBook::pairAct(const std::string& act) const {
    for (const WorkMotion& m : motions) {
        if (m.partner >= 0 && m.main >= 0 && std::find(m.acts.begin(), m.acts.end(), act) != m.acts.end()) {
            return &m;
        }
    }
    return nullptr;
}

PairPlace placePair(const WorkMotion& motion, float leadX, float leadY, float partnerX, float partnerY, float scale, float maxStep,
                    float more) {
    PairPlace out;
    const float dx = partnerX - leadX;
    const float dy = partnerY - leadY;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float apart = (motion.apart - motion.closer) * scale + more;
    if (d < 0.05f || std::fabs(d - apart) * 0.5f > maxStep) {
        return out;
    }
    const float ux = dx / d;
    const float uy = dy / d;
    const float mx = (leadX + partnerX) * 0.5f;
    const float my = (leadY + partnerY) * 0.5f;
    out.ok = true;
    out.leadX = mx - ux * apart * 0.5f;
    out.leadY = my - uy * apart * 0.5f;
    out.partnerX = mx + ux * apart * 0.5f;
    out.partnerY = my + uy * apart * 0.5f;
    motionTurned(ux, uy, motion.leadTurn, out.leadFaceX, out.leadFaceY);
    motionTurned(-ux, -uy, motion.partnerTurn, out.partnerFaceX, out.partnerFaceY);
    return out;
}

PairPlace placePairAt(const WorkMotion& motion, float seatX, float seatY, float wayX, float wayY, float headX, float headY, float scale, float more) {
    PairPlace out;
    const float apart = (motion.apart - motion.closer) * scale + more;
    out.ok = true;
    out.partnerX = seatX - (wayX * motion.shift[0] - headX * motion.shift[1]) * scale;
    out.partnerY = seatY - (wayY * motion.shift[0] - headY * motion.shift[1]) * scale;
    out.leadX = out.partnerX - wayX * apart;
    out.leadY = out.partnerY - wayY * apart;
    motionTurned(wayX, wayY, motion.leadTurn, out.leadFaceX, out.leadFaceY);
    motionTurned(-wayX, -wayY, motion.partnerTurn, out.partnerFaceX, out.partnerFaceY);
    if (motion.anchor == MotionAnchor::Bed) {
        out.leadX += headX * motion.alongHead * scale;
        out.leadY += headY * motion.alongHead * scale;
    }
    return out;
}

void tipToolToFloor(float& x, float& y, float& z, float gripZ, float reach, float maxDegrees) {
    const float flat = std::sqrt(x * x + y * y);
    if (reach <= 0.01f || flat < 0.001f) {
        return;
    }
    const float now = std::atan2(z, flat);
    const float wanted = std::asin(std::clamp(-gripZ / reach, -1.0f, 1.0f));
    const float most = maxDegrees * kMotionPi / 180.0f;
    const float angle = now + std::clamp(wanted - now, -most, most);
    const float k = std::cos(angle) / flat;
    x *= k;
    y *= k;
    z = std::sin(angle);
}

void MotionTrack::reset() {
    const uint32_t serial = frame_.serial;
    *this = MotionTrack{};
    frame_.serial = serial;
}

void MotionTrack::start(Part part, int take, float time, float fade) {
    frame_.part = part;
    frame_.take = take;
    frame_.time = time;
    frame_.fade = fade;
    ++frame_.serial;
}

MotionTrack::Frame MotionTrack::step(const MotionBook& book, const WorkMotion* wanted, MotionSide side, float dt, bool mustLeave,
                                     float syncSeconds, uint32_t who) {
    const uint32_t mixed = who * 2654435761u;
    const float own = who == 0 ? 1.0f : 0.95f + 0.10f * static_cast<float>((mixed >> 12) & 1023u) / 1023.0f;
    const bool first = !drawnBefore_;
    drawnBefore_ = true;
    dt = std::max(0.0f, dt);
    const auto length = [&book](int take) { return take >= 0 ? book.takes[static_cast<size_t>(take)].seconds : 0.0f; };

    if (mustLeave || wanted == nullptr) {
        if (frame_.part == Part::None) {
            def_ = DefId{};
            return frame_;
        }
        // Done with it: got up from by its own clip if it has one and there is time, else blended out of.
        if (!mustLeave && frame_.part == Part::Main && exitTake_ >= 0) {
            start(Part::Exit, exitTake_, 0.0f, exitFade_);
            def_ = DefId{};
            return frame_;
        }
        if (!mustLeave && frame_.part == Part::Exit && frame_.time + dt < length(frame_.take)) {
            frame_.time += dt;
            return frame_;
        }
        const WorkMotion* was = book.find(def_);
        frame_.part = Part::None;
        frame_.take = -1;
        frame_.time = 0.0f;
        frame_.fade = was != nullptr ? was->fadeOut : 0.3f;
        def_ = DefId{};
        exitTake_ = -1;
        return frame_;
    }

    const int mainTake = side == MotionSide::Partner ? wanted->partner : wanted->main;
    const float end = wanted->to > 0.0f ? std::min(wanted->to, length(mainTake)) : length(mainTake);
    const float from = std::min(wanted->from, std::max(0.0f, end - 0.1f));
    const float span = std::max(0.1f, end - from);
    const bool seamless = mainTake >= 0 && book.takes[static_cast<size_t>(mainTake)].loop && from <= 0.0f && end >= length(mainTake) - 0.001f;

    const bool synced = syncSeconds >= 0.0f;
    const float t = std::max(0.0f, syncSeconds) * wanted->rate;
    const float syncAt = seamless ? std::fmod(t, span) : from + std::min(t, span);  // once, then held: the talk is over by then

    if (def_ != wanted->def) {
        // Sitting or lying down is played once, by a pawn seen coming to it; one already sitting (a new motion on the
        // same seat) or first drawn at its work goes straight in.
        const MotionAnchor anchor = anchorOf(*wanted, side);
        const bool stands = anchor != wanted->anchor;
        const bool settled = frame_.part == Part::Main && anchor_ == anchor && anchor != MotionAnchor::Feet;
        // Still on its way down onto the same seat or bed: it goes on with that.
        const bool coming = frame_.part == Part::Enter && anchor_ == anchor && !stands && wanted->enter >= 0 && frame_.take == wanted->enter;
        const float roll = side == MotionSide::Partner ? wanted->rollOver : 0.0f;
        exitFade_ = std::max(0.25f, roll);
        def_ = wanted->def;
        anchor_ = anchor;
        exitTake_ = stands ? -1 : wanted->exit;
        if (coming) {
            return frame_;
        }
        if (wanted->enter >= 0 && !stands && !first && !settled) {
            start(Part::Enter, wanted->enter, 0.0f, wanted->fadeIn);
        } else if (mainTake >= 0) {
            // What has things taken up and put down in it begins at its beginning; anything else that loops, anywhere.
            const bool anywhere = who != 0 && seamless && !wanted->once && wanted->things.empty();
            start(Part::Main, mainTake, synced ? syncAt : anywhere ? span * static_cast<float>(mixed >> 22) / 1024.0f : from,
                  first ? 0.0f : std::max(roll, wanted->fadeIn));
        } else {
            start(Part::Main, -1, 0.0f, wanted->fadeIn);
        }
        return frame_;
    }
    if (frame_.part == Part::Enter) {
        frame_.time += dt * wanted->rate;
        // Into the main clip a moment before the end, so the blend runs over the last of the movement.
        const float roll = side == MotionSide::Partner ? wanted->rollOver : 0.0f;
        const float blend = std::min(mainTake < 0 ? 0.8f : std::max(0.25f, roll), length(frame_.take) * 0.25f);
        if (frame_.time >= length(frame_.take) - blend) {
            start(Part::Main, mainTake, synced ? syncAt : from, blend);
        }
        return frame_;
    }
    if (mainTake < 0) {
        return frame_;
    }
    if (synced) {
        if (frame_.part == Part::Main && frame_.take != mainTake) {
            start(Part::Main, mainTake, syncAt, kMotionTurnFade);  // the two have changed parts (MotionBook::turnAbout)
            return frame_;
        }
        frame_.time = syncAt;
        return frame_;
    }
    frame_.time += dt * wanted->rate * own;
    if (wanted->once) {
        frame_.time = std::min(frame_.time, end);
    } else if (seamless) {
        frame_.time = std::fmod(frame_.time, span);
    } else if (frame_.time >= end - std::min(0.35f, span * 0.25f)) {
        start(Part::Main, mainTake, from, std::min(0.35f, span * 0.25f));  // again, blended over its own end
    }
    return frame_;
}

}  // namespace colony
