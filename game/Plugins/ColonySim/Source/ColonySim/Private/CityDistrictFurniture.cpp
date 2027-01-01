// The furniture of the streets, by rule, last of all on what the rest has built (docs/design/city-furniture.md): better pieces in the
// place of old ones, lights and signs where streets meet, the boulevards on the lines between districts, roadworks, and what stands
// along the kerb. Which piece goes where is data: "better" and "furniture" in data/city/districts.json.
#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr double kFurnTop = 0.115;         // the pavement
constexpr double kFurnOff = 0.6;           // from the kerb to a post
constexpr double kFurnHead = 2.6;          // what hangs higher is over one's head
constexpr double kFurnSignals = 11.0;      // two streets of this width have traffic lights where they cross
constexpr double kFurnMast = 14.0;         // and from this one on the lights reach out over the road
constexpr double kFurnLamps = 30.0;        // the double lamps of a boulevard
constexpr double kFurnBoards = 240.0;      // its signs over the road
constexpr double kFurnWorks = 12.0;        // a hole in the road, from barrier to barrier
constexpr double kFurnMeet = 8.0;          // a street this near the middle of a crossing is part of it
constexpr double kFurnApart = 26.0;        // and two crossings nearer than this are one, or their lights would say different things
constexpr float kFurnPaints = 10.0f;       // colours of cars and lorries (AV_PAINT, FU_PAINT)
constexpr double kFurnZebra = 2.7;         // from the corner of the other street to the middle of the zebra crossing
constexpr double kFurnBar = 1.08;          // from one of its bars to the next
constexpr double kFurnStop = 2.9;          // from there back to the line one stops at
constexpr double kFurnArm = 14.0;          // a street goes on past a crossing when this much of it is left

bool furnStarts(const std::string& name, const char* with) { return name.rfind(with, 0) == 0; }

bool furnCar(const std::string& name) {
    return furnStarts(name, "AV_Car") || furnStarts(name, "NC_Car_") || furnStarts(name, "AV_Van") || furnStarts(name, "TR_") || furnStarts(name, "FU_Lorry") || furnStarts(name, "covered_car");
}

bool furnGives(const std::string& name) { return furnCar(name) || furnStarts(name, "AV_Median"); }  // to a crossing's paint

bool furnLamp(const std::string& name) { return name.find("_Lamp") != std::string::npos || name.find("StreetLamp") != std::string::npos || name == "RD_StreetLight_Old"; }

// The ground each piece takes that stands where people go.
class FurnGround {
public:
    FurnGround(const Input& in, const Rules& rules, const Output& out) : sizes_(in.sizes) {
        for (const auto& [name, list] : out.pieces) {
            for (const Instance& i : list) {
                if (detailAway(rules, i.x, i.y) < rules.detailRadius * 1.5) {
                    add(name, i);
                }
            }
        }
        for (const Person& p : out.people) {
            if (p.action != "walk") {
                field_.add(Box::fromCentre(p.x, p.y, p.yaw, 0.3, 0.3), 0);
            }
        }
    }

    void add(const std::string& name, const Instance& i) {
        float box[6] = {-0.6f, -0.6f, 0.0f, 0.6f, 0.6f, 1.0f};  // a crown is wide, but it is the trunk that stands there
        if (const auto known = sizes_.find(name.substr(0, name.find('@'))); known != sizes_.end() && !furnStarts(name, "SM_")) {
            std::copy(std::begin(known->second.box), std::end(known->second.box), std::begin(box));
        }
        if (i.z + box[2] * i.sz > kFurnHead || i.z + box[5] * i.sz < 0.2) {
            return;
        }
        (furnGives(name) ? yields_ : field_).add(boxOf(box, i), 0);
    }

    static Box boxOf(const float (&box)[6], const Instance& i) {
        const Vec2 mid = Frame(i.x, i.y, i.yaw).at((box[0] + box[3]) * 0.5 * i.sx, (box[1] + box[4]) * 0.5 * i.sy);
        return Box::fromCentre(mid.x, mid.y, i.yaw, (box[3] - box[0]) * 0.5 * std::fabs(i.sx), (box[4] - box[1]) * 0.5 * std::fabs(i.sy));
    }

    bool free(const Box& b) const { return !field_.hits(b, -1, 0.0) && !yields_.hits(b, -1, 0.0); }
    bool freeOfFixed(const Box& b) const { return !field_.hits(b, -1, 0.0); }  // but for what makes way
    void take(const Box& b) { field_.add(b, 0); }

private:
    const PieceBook& sizes_;
    BoxField field_;
    BoxField yields_;
};

// Old pieces give way to the better ones of the same kind, in the same place.
void furnBetter(const Rules& rules, Output& out, std::uint64_t seed) {
    for (const Better& b : rules.better) {
        for (const std::string& old : b.old) {
            const auto found = out.pieces.find(old);
            if (found == out.pieces.end()) {
                continue;
            }
            std::vector<Instance> was = std::move(found->second);
            out.pieces.erase(found);
            std::vector<Instance> kept;
            Rng rng(seedFor(seed, "better." + old));
            for (const Instance& i : was) {
                if (i.z < b.above || !chance(rng, b.share)) {
                    kept.push_back(i);
                    continue;
                }
                Emit e(out, Frame(i.x, i.y, i.yaw));
                if (b.each > 0.0) {  // a wall: as many as its length asks for, end to end
                    const int n = std::max(1, static_cast<int>(std::lround(i.sx / b.each)));
                    for (int k = 0; k < n; ++k) {
                        e.piece(b.by, ((k + 0.5) / n - 0.5) * i.sx, 0.0, i.z, rng, chance(rng, 0.5) ? 180.0 : 0.0).sx = static_cast<float>(i.sx / (n * b.each));
                    }
                } else {
                    Instance& now = e.piece(b.any.empty() ? b.by : choose(b.any, rng), b.x * i.sx, b.y * i.sy, i.z + b.z * i.sz, rng, b.turn, i.sx, i.sy, i.sz);
                    now.lit = i.lit;
                    now.tone = i.tone;
                    now.wear = i.wear;
                    if (!b.with.empty() && chance(rng, b.withShare)) {
                        e.piece(b.with, 0.0, b.withY, i.z + b.withZ, rng, b.withTurn).lit = 1.0f;
                    }
                }
            }
            if (!kept.empty()) {
                std::vector<Instance>& list = out.pieces[old];  // a piece may be its own better one, with something at it
                list.insert(list.end(), kept.begin(), kept.end());
            }
        }
    }
}

// Where two streets run into each other a lamp of one may stand in a pole of the other: the wires need the pole.
void furnPoles(Output& out) {
    const auto poles = out.pieces.find("RD_Pole_Utility");
    const auto lamps = out.pieces.find("RD_StreetLight_Old");
    if (poles == out.pieces.end() || lamps == out.pieces.end()) {
        return;
    }
    std::erase_if(lamps->second, [&](const Instance& l) {
        const bool shares = std::any_of(poles->second.begin(), poles->second.end(), [&](const Instance& p) { return std::hypot(p.x - l.x, p.y - l.y) < 0.7f; });
        if (shares) {
            std::erase_if(out.lights, [&](const Light& q) { return q.kind == "lamp" && std::hypot(q.x - l.x, q.y - l.y) < 2.5f && q.z > l.z + 4.0f; });
        }
        return shares;
    });
}

// Two rules put vehicles on a street, those that drive and those that wait at the kerb: none stands in another.
void furnTraffic(const Input& in, Output& out) {
    BoxField taken;
    for (const bool parked : {true, false}) {  // who waits stays, who drives makes way
        for (auto& [name, list] : out.pieces) {
            if (!furnCar(name)) {
                continue;
            }
            const float usual[6] = {-2.4f, -0.95f, 0.0f, 2.4f, 0.95f, 1.6f};
            const auto known = in.sizes.find(name);
            const float(&box)[6] = known != in.sizes.end() ? known->second.box : usual;
            std::erase_if(list, [&](const Instance& i) {
                if ((i.lit <= 0.0f || name.rfind("FU_Lorry", 0) == 0) != parked || i.z > 1.0f) {
                    return false;
                }
                const Box b = FurnGround::boxOf(box, i);
                if (taken.hits(b, -1, 0.0)) {
                    return true;
                }
                taken.add(b, 0);
                return false;
            });
        }
    }
    for (auto& [name, list] : out.pieces) {
        const bool scooter = furnStarts(name, "NC_Scooter_");
        if (scooter || furnStarts(name, "AV_") || furnStarts(name, "NC_Car_") || furnStarts(name, "FU_Lorry")) {
            for (Instance& i : list) {
                i.style = scooter || furnCar(name) ? std::floor(std::fmod(i.seed * 97.0f, 1.0f) * kFurnPaints) : i.style;  // or all of them are of the first colour
            }
        }
    }
    std::erase_if(out.pieces, [](const auto& one) { return one.second.empty(); });
}

struct FurnArm {
    Vec2 at;          // the middle of the crossing
    double yaw;       // the way one drives towards it
    double width;
    std::size_t street;
};

class Furniture {
public:
    Furniture(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed)
        : in_(in), rules_(rules), packer_(packer), out_(out), seed_(seed), ground_(in, rules, out) {}

    void boulevards();
    void crossings();
    void markets();
    void works();
    void kerbs();

private:
    // A road frame's place for a post: on no other street, before no gate, on dry ground and free.
    bool stands(const Emit& e, double s, double y, double halfX, double halfY, double yaw, std::size_t street, bool corner = false) const {
        const Vec2 p = e.frame().at(s, y);
        if (detailAway(rules_, p.x, p.y) > rules_.detailRadius * 1.3 || (corner ? onRoad(p) : packer_.streets().covers(p.x, p.y, static_cast<int>(street))) || packer_.gates().covers(p.x, p.y, -1) ||
            packer_.blocked().covers(p.x, p.y, -1) || packer_.onWater(p.x, p.y)) {
            return false;
        }
        return ground_.free(Box::fromCentre(p.x, p.y, e.frame().yaw + yaw, halfX, halfY));
    }
    bool onRoad(Vec2 p) const {  // on the asphalt itself: a corner is the pavement of both
        return std::any_of(in_.streets.begin(), in_.streets.end(), [&](const Street& s) {
            for (std::size_t i = 1; i < s.points.size(); ++i) {
                const Vec2 a = s.points[i - 1];
                const Vec2 b = s.points[i];
                const double len = std::hypot(b.x - a.x, b.y - a.y);
                const double on = len > 0.0 ? std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / len, 0.0, len) / len : 0.0;
                if (std::hypot(p.x - a.x - (b.x - a.x) * on, p.y - a.y - (b.y - a.y) * on) < s.width * 0.5 + 0.2) {
                    return true;
                }
            }
            return false;
        });
    }
    bool covered(const Emit& e, double s, double y) const {  // by a raised road
        const Vec2 p = e.frame().at(s, y);
        return std::any_of(in_.decks.begin(), in_.decks.end(), [&](const DeckSpan& d) { return Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 1.0, d.width * 0.5 + 1.0).contains(p.x, p.y); });
    }
    Instance& put(Emit& e, const std::string& name, double s, double y, double z, double yaw, Rng& rng, double size = 1.0) {
        Instance& i = e.piece(name, s, y, z, rng, yaw, size, size, size);
        ground_.add(name, i);
        return i;
    }
    bool post(Emit& e, const std::string& name, double s, double y, double yaw, std::size_t street, Rng& rng, bool corner = false) {
        if (!stands(e, s, y, 0.3, 0.3, yaw, street, corner)) {
            return false;
        }
        put(e, name, s, y, kFurnTop, yaw, rng);
        return true;
    }
    void meet(Vec2 at);
    void paint(const FurnArm& arm, double edge, bool zebra, bool stop);
    void clearMedian(const FurnArm& arm, const Box& from);
    double offRoad(std::size_t street, Vec2 p) const;  // from its edge, less than 0 on it
    void clearCars(const Box& from);

    const Input& in_;
    const Rules& rules_;
    const Packer& packer_;
    Output& out_;
    std::uint64_t seed_;
    FurnGround ground_;
    std::vector<Vec2> met_;
    std::vector<Instance> bars_;  // the paint of the crossings
};

bool furnDrives(const Street& s) { return s.kind != "Expressway" && s.kind != "Edge" && s.kind != "Market"; }

double furnFar(Vec2 a, Vec2 b) { return std::hypot(b.x - a.x, b.y - a.y); }

// Lamps for the walkers at the kerb; the road has its own down the middle, on the map that lies before the line.
void furnBoulevardLamps(const Street& s, Output& out) {
    const Vec2 a = s.points.front();
    const Vec2 b = s.points.back();
    const Box strip = Box::fromCentre((a.x + b.x) * 0.5, (a.y + b.y) * 0.5, std::atan2(b.y - a.y, b.x - a.x) * kDeg, furnFar(a, b) * 0.5, s.width * 0.5 + 2.0);
    std::vector<Instance> lamps;
    for (auto& [name, list] : out.pieces) {
        const bool lamp = furnLamp(name);
        if (lamp || name == "CC_Banner") {
            std::erase_if(list, [&](const Instance& i) {
                const bool there = strip.contains(i.x, i.y) && i.z < 1.0f;
                if (there && lamp) {
                    lamps.push_back(i);
                }
                return there;
            });
        }
    }
    std::erase_if(out.pieces, [](const auto& one) { return one.second.empty(); });
    std::erase_if(out.lights, [&](const Light& l) { return l.kind == "lamp" && l.z > 3.0f && strip.contains(l.x, l.y); });
    for (Instance& i : lamps) {
        i.lit = 1.0f;
        out.pieces["RD_PedestrianLamp"].push_back(i);
        out.lights.push_back({i.x, i.y, i.z + 3.6f, 2900.0f, 110.0f, "lamp"});
    }
}

void Furniture::boulevards() {
    for (std::size_t n = 0; n < in_.streets.size(); ++n) {
        const Street& s = in_.streets[n];
        if (!furnStarts(s.id, kLinkRoadId) || s.kind != "Avenue" || s.width != kSeamWide || s.points.size() < 2) {
            continue;
        }
        const Vec2 a = s.points.front();
        const Vec2 b = s.points.back();
        const double len = furnFar(a, b);
        const double yaw = std::atan2(b.y - a.y, b.x - a.x) * kDeg;
        const bool upright = std::fabs(b.x - a.x) < std::fabs(b.y - a.y);
        Emit e(out_, Frame(a.x, a.y, yaw));
        Rng rng(seedFor(seed_, s.id + ".furniture"));
        const double c = std::cos(yaw / kDeg);
        const double t = std::sin(yaw / kDeg);
        const double inside = -(rules_.focus.x - a.x) * t + (rules_.focus.y - a.y) * c > 0.0 ? 1.0 : -1.0;  // our side of the line
        const bool ours = upright ? a.x > rules_.focus.x : a.y > rules_.focus.y;
        const double zero = upright ? rules_.focus.y - a.y : rules_.focus.x - a.x;  // the beat counts from the tile's middle: the next map keeps it
        const bool track = rules_.character.street == "track";  // a causeway has its lamps along its walls
        const double middle = ours ? inside * 0.05 : -inside * 0.05;  // of two maps that both have the line one keeps them
        for (int k = static_cast<int>(std::ceil((3.0 - zero) / kFurnLamps)); !track && k * kFurnLamps + zero < len - 3.0; ++k) {
            const double at = k * kFurnLamps + zero;
            if (!stands(e, at, middle, 0.4, 0.4, 0.0, n) || covered(e, at, middle)) {
                continue;
            }
            put(e, "RD_StreetLight_Double", at, middle, 0.0, 0.0, rng).lit = 1.0f;
            for (const double side : {1.0, -1.0}) {
                e.light("lamp", at, middle + side * 2.1, 9.3, 3000, 240);
                if (stands(e, at + side * 1.3, middle, 0.15, 0.15, 0.0, n)) {  // so that nobody drives into it
                    put(e, "RD_Bollard_Steel", at + side * 1.3, middle, 0.0, 90.0 * pick(rng, 4), rng);
                }
            }
        }
        // Over the lanes on our side: where they lead.
        const double way = inside > 0.0 ? 90.0 : -90.0;
        for (int k = static_cast<int>(std::ceil((20.0 - zero) / kFurnBoards)); k * kFurnBoards + zero < len - 20.0; ++k) {
            for (const double off : {15.0, 45.0, 75.0, 105.0, 135.0}) {
                const double at = k * kFurnBoards + zero + off;
                if (at < len - 20.0 && stands(e, at, inside * 0.2, 0.45, 0.45, 0.0, n) && stands(e, at, inside * 8.2, 0.45, 0.45, 0.0, n) && !covered(e, at, inside * 4.2)) {
                    Instance& i = e.piece("RD_Sign_Overhead", at, inside * 4.2, 0.0, rng, way);
                    i.lit = 1.0f;
                    for (const double y : {0.2, 8.2}) {
                        const Vec2 foot = e.frame().at(at, inside * y);
                        ground_.take(Box::fromCentre(foot.x, foot.y, yaw, 0.45, 0.45));
                    }
                    break;
                }
            }
        }
        for (double at = 60.0 + 40.0 * rng.unit(); at < len - 20.0; at += 170.0) {
            post(e, "RD_Sign_Speed", at, inside * (s.width * 0.5 + kFurnOff), way, n, rng);
        }
    }
}

// Streets meet: lights where the two widest are wide, or else a sign for who comes out of a lesser one, and the names at a corner.
void Furniture::meet(Vec2 at) {
    std::vector<FurnArm> arms;
    std::string name;
    for (std::size_t n = 0; n < in_.streets.size(); ++n) {
        const Street& s = in_.streets[n];
        if (!furnDrives(s)) {
            continue;
        }
        double total = 0.0;
        double found = -1.0;
        double nearest = kFurnMeet;
        std::size_t part = 1;
        for (std::size_t i = 1; i < s.points.size(); ++i) {
            const Vec2 p = s.points[i - 1];
            const Vec2 q = s.points[i];
            const double len = furnFar(p, q);
            if (len < 0.01) {
                continue;
            }
            const double on = std::clamp(((at.x - p.x) * (q.x - p.x) + (at.y - p.y) * (q.y - p.y)) / len, 0.0, len);
            const double off = furnFar(at, {p.x + (q.x - p.x) * on / len, p.y + (q.y - p.y) * on / len});
            if (off < nearest) {
                nearest = off;
                found = total + on;
                part = i;
            }
            total += len;
        }
        if (found < 0.0) {
            continue;
        }
        name += s.id + "x";
        const double yaw = std::atan2(s.points[part].y - s.points[part - 1].y, s.points[part].x - s.points[part - 1].x) * kDeg;
        if (found > kFurnArm) {
            arms.push_back({at, yaw, s.width, n});
        }
        if (total - found > kFurnArm) {
            arms.push_back({at, yaw + 180.0, s.width, n});
        }
    }
    // Along the widest one, or across it.
    std::stable_sort(arms.begin(), arms.end(), [](const FurnArm& a, const FurnArm& b) { return a.width > b.width; });
    if (arms.size() < 3) {
        return;  // a bend, or a street that goes on under another name
    }
    const auto across = [&](const FurnArm& arm) { return std::fabs(std::sin((arm.yaw - arms.front().yaw) / kDeg)) > 0.5; };
    double wide[2] = {arms.front().width, 0.0};
    for (const FurnArm& arm : arms) {
        if (across(arm)) {
            wide[1] = std::max(wide[1], arm.width);
        }
    }
    if (wide[1] <= 0.0) {
        return;
    }
    Rng rng(seedFor(seed_, name + std::to_string(static_cast<int>(at.x)) + "." + std::to_string(static_cast<int>(at.y))));
    const bool lights = wide[1] >= kFurnSignals;
    const bool greenAcross = chance(rng, 0.5);
    bool named = false;
    for (const FurnArm& arm : arms) {
        const bool aside = across(arm);
        const Frame from(at.x, at.y, arm.yaw);
        const double edge = wide[aside ? 0 : 1] * 0.5 + 1.3;
        const Vec2 stop = from.at(-edge, 0.0);
        Emit e(out_, Frame(stop.x, stop.y, arm.yaw));  // +x is the way they drive; their right is -y
        const double kerb = arm.width * 0.5 + kFurnOff;
        const bool gives = !lights && aside && wide[0] >= 8.0;
        paint(arm, edge, lights || (!gives && arm.width >= 9.0), lights || (gives && wide[0] >= 12.0));
        if (lights) {
            // Lit twice over: they burn by day too.
            const char* const state = aside == greenAcross ? "_G" : "_R";
            if (arm.width >= kFurnMast && !covered(e, 0.0, 0.0) && stands(e, 0.0, -kerb, 0.4, 0.4, 180.0, arm.street, true)) {
                put(e, std::string("RD_SignalMast") + state, 0.0, -kerb, kFurnTop, 180.0, rng).lit = 2.0f;
            } else if (stands(e, 0.0, -kerb, 0.25, 0.4, -90.0, arm.street, true)) {
                put(e, std::string("RD_SignalPost") + state, 0.0, -kerb, kFurnTop, -90.0, rng).lit = 2.0f;
            }
        } else if (gives) {
            post(e, wide[0] >= 12.0 ? "RD_Sign_Stop" : "RD_Sign_GiveWay", 0.0, -kerb, -90.0, arm.street, rng, true);
        } else if (arm.width >= 9.0) {
            post(e, "RD_Sign_Crossing", -1.2, -kerb, -90.0, arm.street, rng, true);
        }
        if (!named && wide[0] >= 8.0) {
            named = post(e, "RD_Sign_StreetName", 0.3, kerb + 0.5, -90.0 + 180.0 * pick(rng, 2), arm.street, rng, true);
        }
    }
}

// Every place where two streets come together; what lies within a few metres is one crossing.
void Furniture::crossings() {
    struct Part {
        Vec2 from, way;
        double len, half;
        std::size_t street;
    };
    std::vector<Part> parts;
    for (std::size_t n = 0; n < in_.streets.size(); ++n) {
        const Street& s = in_.streets[n];
        for (std::size_t i = 1; i < s.points.size() && furnDrives(s); ++i) {
            const double len = furnFar(s.points[i - 1], s.points[i]);
            if (len > 0.5) {
                parts.push_back({s.points[i - 1], {(s.points[i].x - s.points[i - 1].x) / len, (s.points[i].y - s.points[i - 1].y) / len}, len, s.width * 0.5, n});
            }
        }
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        for (std::size_t j = i + 1; j < parts.size(); ++j) {
            const Part& a = parts[i];
            const Part& b = parts[j];
            const double cross = a.way.x * b.way.y - a.way.y * b.way.x;
            if (a.street == b.street || std::fabs(cross) < 0.5) {  // sharper than 30 degrees: no corner to stand at
                continue;
            }
            const Vec2 d{b.from.x - a.from.x, b.from.y - a.from.y};
            const double s = (d.x * b.way.y - d.y * b.way.x) / cross;
            const double t = (d.x * a.way.y - d.y * a.way.x) / cross;
            if (s < -b.half - 1.0 || s > a.len + b.half + 1.0 || t < -a.half - 1.0 || t > b.len + a.half + 1.0) {
                continue;
            }
            const Vec2 at{a.from.x + a.way.x * s, a.from.y + a.way.y * s};
            if (detailAway(rules_, at.x, at.y) > rules_.detailRadius * 1.2 || std::any_of(met_.begin(), met_.end(), [&](const Vec2& m) { return furnFar(m, at) < kFurnApart; })) {
                continue;
            }
            met_.push_back(at);
            meet(at);
        }
    }
    if (!bars_.empty()) {
        std::vector<Instance>& all = out_.pieces["AV_Crossing"];
        all.insert(all.end(), bars_.begin(), bars_.end());
        bars_.clear();
    }
    std::erase_if(out_.pieces, [](const auto& one) { return one.second.empty(); });
}

double Furniture::offRoad(std::size_t street, Vec2 p) const {
    const Street& s = in_.streets[street];
    double best = 1.0e9;
    for (std::size_t i = 1; i < s.points.size(); ++i) {
        const Vec2 a = s.points[i - 1];
        const Vec2 b = s.points[i];
        const double len = std::max(furnFar(a, b), 1.0e-6);
        const double on = std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / len, 0.0, len) / len;
        best = std::min(best, furnFar(p, {a.x + (b.x - a.x) * on, a.y + (b.y - a.y) * on}));
    }
    return best - s.width * 0.5;
}

// The planted bed ends before the crossing: what lies on it goes, and the next piece gets the round end.
void Furniture::clearMedian(const FurnArm& arm, const Box& from) {
    std::vector<Instance> gone;
    for (const char* name : {"AV_Median", "AV_MedianEnd"}) {
        if (const auto found = out_.pieces.find(name); found != out_.pieces.end()) {
            std::erase_if(found->second, [&](const Instance& i) {
                const bool lies = from.overlaps(Box::fromCentre(i.x, i.y, i.yaw, 3.0, 0.8), 0.0);
                if (lies) {
                    gone.push_back(i);
                }
                return lies;
            });
        }
    }
    const auto beds = out_.pieces.find("AV_Median");
    if (gone.empty() || beds == out_.pieces.end()) {
        return;
    }
    const Frame road(arm.at.x, arm.at.y, arm.yaw);
    std::vector<Instance> ends;
    std::erase_if(beds->second, [&](const Instance& i) {
        const bool next = std::any_of(gone.begin(), gone.end(), [&](const Instance& g) {
            return furnFar({g.x, g.y}, {i.x, i.y}) < 6.5 && (g.x - i.x) * road.c + (g.y - i.y) * road.s > 5.0;
        });
        if (next) {
            ends.push_back(i);
            ends.back().yaw = static_cast<float>(arm.yaw);
        }
        return next;
    });
    if (!ends.empty()) {
        std::vector<Instance>& all = out_.pieces["AV_MedianEnd"];
        all.insert(all.end(), ends.begin(), ends.end());
    }
}

// What is painted on the road before a crossing: a zebra from kerb to kerb, and the line where one waits, on the side one drives on.
void Furniture::paint(const FurnArm& arm, double edge, bool zebra, bool stop) {
    if (rules_.character.street == "track" || (!zebra && !stop)) {
        return;
    }
    const Frame road(arm.at.x, arm.at.y, arm.yaw);  // +x is the way they drive, towards the crossing
    zebra = zebra && !furnStarts(in_.streets[arm.street].id, kLinkRoadId);  // the far half of a boulevard is the next district's
    const int bars = std::max(1, static_cast<int>((arm.width - 1.4) / kFurnBar));
    const auto across = [&](int i) { return (i - (bars - 1) * 0.5) * kFurnBar; };
    const auto ours = [&](double s, double y) {  // on this road, and on no other one
        const Vec2 p = road.at(s, y);
        if (offRoad(arm.street, p) > -0.3 || packer_.onWater(p.x, p.y)) {
            return false;
        }
        for (std::size_t n = 0; n < in_.streets.size(); ++n) {
            if (n != arm.street && furnDrives(in_.streets[n]) && offRoad(n, p) < 0.3) {
                return false;
            }
        }
        return true;
    };
    const auto free = [&](double s, double y, double halfX, double halfY) {
        const Vec2 p = road.at(s, y);
        return ground_.freeOfFixed(Box::fromCentre(p.x, p.y, arm.yaw, halfX, halfY));
    };
    // As near to the corner as it finds room from kerb to kerb: a slanting street or a pillar pushes it back.
    double at = 0.0;
    int most = -1;
    for (double more = 0.0; more < 8.5 && most < bars; more += 1.0) {
        const double s = -(edge - 1.3 + kFurnZebra + more);
        int fit = 0;
        bool whole = true;
        for (int i = 0; i < bars && whole; ++i) {
            whole = ours(s + 1.7, across(i)) && ours(s - 1.7, across(i));
            fit += free(s, across(i), 1.9, 0.3) ? 1 : 0;
        }
        if (whole && fit > most) {
            most = fit;
            at = s;
        }
    }
    if (most * 3 < bars * 2) {
        return;  // no crossing with holes in it
    }
    const Vec2 middle = road.at(at - 1.4, 0.0);
    const Box marked = Box::fromCentre(middle.x, middle.y, arm.yaw, 3.6, arm.width * 0.5);
    clearCars(marked);
    clearMedian(arm, marked);
    if (const auto old = out_.pieces.find("AV_Crossing"); old != out_.pieces.end()) {  // the street's own one a little way on
        const Vec2 mid = road.at(-(edge + 22.0) * 0.5, 0.0);
        const Box before = Box::fromCentre(mid.x, mid.y, arm.yaw, (edge + 22.0) * 0.5, arm.width * 0.5 + 1.0);
        std::erase_if(old->second, [&](const Instance& i) { return before.contains(i.x, i.y); });
    }
    const auto lay = [&](double s, double y, double yaw, double long_) {
        const Vec2 p = road.at(s, y);
        Instance i{};
        i.x = static_cast<float>(p.x);
        i.y = static_cast<float>(p.y);
        i.z = 0.004f;
        i.yaw = static_cast<float>(arm.yaw + yaw);
        i.sx = static_cast<float>(long_);
        i.sy = 1.0f;
        i.sz = 1.0f;
        i.lit = 1.0f;
        i.seed = static_cast<float>(std::fmod(std::fabs(p.x * 0.37 + p.y * 0.61), 1.0));
        bars_.push_back(i);
    };
    for (int i = 0; i < bars && zebra; ++i) {
        if (free(at, across(i), 1.9, 0.3)) {
            lay(at, across(i), 0.0, 1.0);
        }
    }
    if (stop) {
        const double wide = arm.width * 0.5 - 0.9;  // from beside the middle to beside the kerb
        const int n = std::max(1, static_cast<int>(std::lround(wide / 3.8)));
        const double each = wide / n;
        const double s = zebra ? at - kFurnStop : at;
        for (int i = 0; i < n; ++i) {
            const double y = -(0.4 + (i + 0.5) * each);
            if (ours(s, y) && free(s, y, 0.3, each * 0.5)) {
                lay(s, y, 90.0, each / 3.8);
            }
        }
    }
    ground_.take(marked);
}

// No wheels in a market lane: posts across both its ends, and a sign.
void Furniture::markets() {
    for (std::size_t n = 0; n < in_.streets.size(); ++n) {
        const Street& s = in_.streets[n];
        if (s.kind != "Market" || s.points.size() < 2) {
            continue;
        }
        for (const bool last : {false, true}) {
            const Vec2 end = last ? s.points.back() : s.points.front();
            const Vec2 next = last ? s.points[s.points.size() - 2] : s.points[1];
            Emit e(out_, Frame(end.x, end.y, std::atan2(next.y - end.y, next.x - end.x) * kDeg));  // +x into the lane
            Rng rng(seedFor(seed_, s.id + (last ? ".mouth1" : ".mouth0")));
            const std::string kind = chance(rng, 0.5) ? "RD_Bollard_Steel" : "RD_Bollard_Concrete";
            double at = 1.0;
            while (at < 14.0 && packer_.streets().covers(e.frame().at(at, 0.0).x, e.frame().at(at, 0.0).y, static_cast<int>(n))) {
                at += 1.0;  // past the street it opens on
            }
            const int posts = std::max(2, static_cast<int>(s.width / 1.9));
            for (int i = 0; i < posts; ++i) {
                const double y = ((i + 0.5) / posts - 0.5) * s.width;
                if (stands(e, at, y, 0.26, 0.26, 0.0, n)) {
                    put(e, kind, at, y, 0.0, 90.0 * pick(rng, 4), rng);
                }
            }
            for (const double side : {-1.0, 1.0}) {
                if (stands(e, at + 0.7, side * (s.width * 0.5 - 0.3), 0.3, 0.3, 0.0, n)) {
                    put(e, "RD_Sign_NoEntry", at + 0.7, side * (s.width * 0.5 - 0.3), 0.0, -90.0, rng);
                    break;
                }
            }
        }
    }
}

void Furniture::clearCars(const Box& from) {
    for (auto& [name, list] : out_.pieces) {
        if (furnCar(name)) {
            std::erase_if(list, [&](const Instance& i) { return from.overlaps(Box::fromCentre(i.x, i.y, i.yaw, 2.5, 1.05), 0.0); });
        }
    }
    std::erase_if(out_.pieces, [](const auto& one) { return one.second.empty(); });
}

// Here and there a lane is dug up: cones lead round it, barriers close it, and what they need lies inside.
void Furniture::works() {
    int most = 3;
    for (std::size_t n = 0; n < in_.streets.size() && most > 0; ++n) {
        const Street& s = in_.streets[n];
        if (!furnDrives(s) || s.width < 9.0 || rules_.character.street == "track") {
            continue;
        }
        Rng rng(seedFor(seed_, s.id + ".works"));
        if (!chance(rng, 0.3)) {
            continue;
        }
        const std::size_t k = 1 + static_cast<std::size_t>(pick(rng, static_cast<int>(s.points.size()) - 1));
        const Vec2 a = s.points[k - 1];
        const Vec2 b = s.points[k];
        const double len = furnFar(a, b);
        if (len < 60.0) {
            continue;
        }
        const double side = chance(rng, 0.5) && !furnStarts(s.id, kLinkRoadId) ? 1.0 : -1.0;
        Emit road(out_, Frame(a.x, a.y, std::atan2(b.y - a.y, b.x - a.x) * kDeg));
        const double from = 24.0 + (len - 48.0 - kFurnWorks) * rng.unit();
        const Vec2 at = road.frame().at(from, side * s.width * 0.5);
        const double middle = from + kFurnWorks * 0.5;
        const Vec2 mid = road.frame().at(middle, side * (s.width * 0.5 - 1.8));
        const bool boulevard = furnStarts(s.id, kLinkRoadId);
        const double inside = -(rules_.focus.x - a.x) * road.frame().s + (rules_.focus.y - a.y) * road.frame().c;
        if (detailAway(rules_, mid.x, mid.y) > rules_.detailRadius || (boulevard && inside * side < 0.0) || covered(road, middle, 0.0) ||
            std::any_of(met_.begin(), met_.end(), [&](const Vec2& m) { return furnFar(m, mid) < kFurnWorks * 0.5 + 16.0; })) {
            continue;
        }
        const auto crossed = [&](double x) {
            const Vec2 p = road.frame().at(x, side * (s.width * 0.5 - 1.8));
            return packer_.streets().covers(p.x, p.y, static_cast<int>(n)) || packer_.gates().covers(p.x, p.y, -1) || packer_.blocked().covers(p.x, p.y, -1);
        };
        if (crossed(from) || crossed(middle) || crossed(from + kFurnWorks)) {
            continue;
        }
        --most;
        // Local: x along the kerb the way they drive on this side, y from the kerb out onto the road.
        clearCars(Box::fromCentre(mid.x, mid.y, road.frame().yaw, kFurnWorks * 0.5 + 9.0, 2.6));
        const double forward = side > 0.0 ? 180.0 : 0.0;
        const Vec2 corner = side > 0.0 ? road.frame().at(from + kFurnWorks, side * s.width * 0.5) : at;
        Emit e(out_, Frame(corner.x, corner.y, road.frame().yaw + forward));
        for (const double x : {0.0, kFurnWorks}) {
            for (const double y : {0.9, 2.6}) {
                put(e, "RD_Barrier_Works", x, y, 0.0, x > 0.0 ? 90.0 : -90.0, rng).lit = 1.0f;
            }
        }
        for (double x = 1.7; x < kFurnWorks - 1.0; x += 2.12) {
            put(e, "RD_Barrier_Water", x, 3.35, 0.0, 2.0 - 4.0 * rng.unit(), rng);
        }
        for (int i = 0; i < 4; ++i) {  // they lead out into the free lane before it
            put(e, "RD_Cone", -7.6 + 1.9 * i, 0.5 + 0.8 * i, 0.0, 360.0 * rng.unit(), rng);
        }
        put(e, "RD_Cone", kFurnWorks + 1.6, 2.2, 0.0, 360.0 * rng.unit(), rng);
        put(e, "RD_Pallet_Stack", 9.9, 1.3, 0.0, 8.0 - 16.0 * rng.unit(), rng);
        put(e, "RD_Crates_Market", 8.0, 0.9, 0.0, 180.0, rng);
        put(e, "FU_Heap1", 4.2, 1.6, 0.0, 90.0 * pick(rng, 4), rng, 0.42);
        put(e, "RD_Pipe_Steam", 1.5, 1.4, 0.0, 360.0 * rng.unit(), rng);
        e.person("stand", 6.6, 1.7, 0.02, 100.0, rng);
        e.light("bulb", 0.0, 1.7, 1.2, 2200, 12);
    }
}

// What people use, along the kerbs and at the walls. The list's order is its rank.
void Furniture::kerbs() {
    const bool track = rules_.character.street == "track";
    for (std::size_t n = 0; n < in_.streets.size(); ++n) {
        const Street& s = in_.streets[n];
        if (!furnDrives(s) || track) {
            continue;
        }
        for (std::size_t k = 1; k < s.points.size(); ++k) {
            const Vec2 a = s.points[k - 1];
            const Vec2 b = s.points[k];
            const double len = furnFar(a, b);
            if (len < 8.0) {
                continue;
            }
            Emit e(out_, Frame(a.x, a.y, std::atan2(b.y - a.y, b.x - a.x) * kDeg));
            for (std::size_t r = 0; r < rules_.furniture.size(); ++r) {
                const Dressing& t = rules_.furniture[r];
                if (s.width < t.narrowest || s.width > t.widest) {
                    continue;
                }
                Rng rng(seedFor(seed_, s.id + ".kerb" + std::to_string(k) + "." + std::to_string(r)));
                for (const double side : {1.0, -1.0}) {
                    const double y = side * (t.from == "wall" ? s.width * 0.5 + rules_.pavement - t.at : s.width * 0.5 + t.at);
                    const double turn = side > 0.0 ? 0.0 : 180.0;
                    for (double at = t.room + 1.0 + t.most * rng.unit(); at < len - t.room - 1.0; at += t.least + (t.most - t.least) * rng.unit()) {
                        const Vec2 p = e.frame().at(at, y);
                        if (!chance(rng, t.share) || detailAway(rules_, p.x, p.y) > rules_.detailRadius * t.reach) {
                            continue;
                        }
                        const std::string what = choose(t.what, rng);
                        const auto size = in_.sizes.find(what);
                        const float standing[6] = {-static_cast<float>(t.room), -0.35f, 0.0f, static_cast<float>(t.room), 0.35f, 1.0f};
                        const Instance one{static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(kFurnTop), static_cast<float>(e.frame().yaw + turn + t.turn), 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.0f, 1.0f};
                        Box box = FurnGround::boxOf(size != in_.sizes.end() ? size->second.box : standing, one);
                        box.hx += 0.12;
                        box.hy += 0.12;
                        const double reach = std::max(t.room, box.hx);
                        if (!stands(e, at - reach, y, 0.05, 0.05, 0.0, n) || !stands(e, at + reach, y, 0.05, 0.05, 0.0, n) || !stands(e, at, y, 0.05, 0.05, 0.0, n) || !ground_.free(box)) {
                            continue;
                        }
                        Dressing mine = t;
                        mine.what = {{what, 1.0}};
                        ground_.take(box);
                        dressPut(e, mine, at, y, kFurnTop, turn, rng, rules_);
                    }
                }
            }
        }
    }
}

}  // namespace

void furnishStreets(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    furnBetter(rules, out, seed);
    furnPoles(out);
    furnTraffic(in, out);
    if (rules.furniture.empty()) {
        return;
    }
    for (const Street& s : in.streets) {
        if (furnStarts(s.id, kLinkRoadId) && s.kind == "Avenue" && s.width == kSeamWide && s.points.size() > 1 && rules.character.street != "track") {
            furnBoulevardLamps(s, out);
        }
    }
    Furniture f(in, rules, packer, out, seed);
    f.crossings();
    f.boulevards();
    f.markets();
    f.works();
    f.kerbs();
}

}  // namespace colony::district
