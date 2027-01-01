// Buildings by rule: a plot of the plan, or a piece of street wall, becomes a stack of rings of bay pieces (docs/design/city-estates.md).
// The rules are data (data/city/districts.json); a district's own look is its pieces and these numbers, no code of its own.
#include <algorithm>
#include <cmath>

#include "CityDistrictEmit.h"

namespace colony::district {

std::string choose(const std::vector<Choice>& from, Rng& rng) {
    double all = 0.0;
    for (const Choice& c : from) {
        all += c.weight;
    }
    double at = all * rng.unit();
    for (const Choice& c : from) {
        at -= c.weight;
        if (at < 0.0) {
            return c.name;
        }
    }
    return from.empty() ? std::string() : from.back().name;
}

int estateCourses(const BuildingRule& rule, int storeys) {
    double fixed = 0.0;
    double high = 1.0;
    double after = 0.0;
    bool passed = false;
    for (const BuildingRing& r : rule.rings) {
        if (r.most == 0) {
            high = r.high;
            passed = true;
        } else {
            (passed ? after : fixed) += r.high * r.least;
        }
    }
    return passed ? std::max(1, static_cast<int>(std::lround((storeys * rule.storey - fixed - after) / high))) : 0;
}

namespace {

// Which bays of a row break its rhythm. A house is made of one kind of bay; the other kind stands where somebody planned it: at both
// ends, in the middle, every third, or beside the middle.
bool estateAccent(int rhythm, int b, int bays) {
    if (bays < 3) {
        return false;
    }
    switch (rhythm % 4) {
        case 0:
            return b == 0 || b + 1 == bays;
        case 1:
            return b == bays / 2 || (bays % 2 == 0 && b == bays / 2 - 1);
        case 2:
            return b % 3 == 1;
        default:
            return bays > 4 && (b == 1 || b + 2 == bays);
    }
}

// A shop on an upper street: of all its kinds one that is not next door already.
std::string estateTrade(const std::vector<Choice>& faces, const std::string& kind, const std::string& nextDoor, Rng& rng) {
    std::vector<Choice> shops;
    for (const Choice& q : faces) {
        if (q.name.find("_Shop") != std::string::npos && q.name != nextDoor) {
            shops.push_back(q);
        }
    }
    return shops.empty() ? kind : choose(shops, rng);
}

bool estateDoor(const std::string& name) { return name.find("Door") != std::string::npos || name.find("Lobby") != std::string::npos; }

constexpr double kEstateRad = 1.0 / kDeg;
constexpr double kCornerPiece = 3.0;  // the height a corner piece is modelled at

struct Side {
    Vec2 a;          // seen from outside, its left end
    double length = 0.0;
    double yaw = 0.0;  // degrees; it looks along local -Y
    int of = 0;      // 0 front, 1 right, 2 back, 3 left; -1 a cut corner
};

// The outline of a ring round the middle of its site, walked with the building on the left.
std::vector<Side> outline(double w, double d, double cut, int steps) {
    const double c = std::min(cut, std::min(w, d) * 0.5);
    std::vector<Vec2> pts;
    std::vector<int> of;
    const Vec2 at[4] = {{w * 0.5, -d * 0.5}, {w * 0.5, d * 0.5}, {-w * 0.5, d * 0.5}, {-w * 0.5, -d * 0.5}};
    pts.push_back({-w * 0.5 + c, -d * 0.5});
    for (int k = 0; k < 4; ++k) {
        of.push_back(k);
        if (c <= 0.01) {
            pts.push_back(at[k]);
            continue;
        }
        // Round this corner about its own centre.
        const Vec2 mid{at[k].x - (k == 0 || k == 1 ? c : -c), at[k].y - (k == 1 || k == 2 ? c : -c)};
        for (int s = 0; s <= steps; ++s) {
            const double turn = (-90.0 + 90.0 * k + 90.0 * s / steps) * kEstateRad;
            pts.push_back({mid.x + c * std::cos(turn), mid.y + c * std::sin(turn)});
            if (s > 0) {
                of.push_back(-1);
            }
        }
    }
    std::vector<Side> sides;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        const double dx = pts[i + 1].x - pts[i].x;
        const double dy = pts[i + 1].y - pts[i].y;
        const double len = std::hypot(dx, dy);
        if (len > 0.3) {
            sides.push_back({pts[i], len, std::atan2(dy, dx) * kDeg, of[i]});
        }
    }
    return sides;
}

// A level floor under the whole outline: one slab from the middle to each side.
void estateDeck(Emit& e, const std::vector<Side>& sides, double z, Rng& rng) {
    for (const Side& s : sides) {
        const double c = std::cos(s.yaw * kEstateRad);
        const double n = std::sin(s.yaw * kEstateRad);
        const Vec2 mid{s.a.x + c * s.length * 0.5, s.a.y + n * s.length * 0.5};
        const double deep = std::fabs(-mid.x * n + mid.y * c);  // how far this side lies from the middle
        e.piece("DX_Roof", mid.x - n * deep * 0.5, mid.y + c * deep * 0.5, z, rng, s.yaw, s.length, deep, 1.0);
    }
}

// The solid inside a ring, behind its pieces.
void estateCore(Emit& e, const std::string& finish, double w, double d, double cut, double deep, double z, double high, Rng& rng) {
    const double iw = w - 2.0 * deep;
    const double id = d - 2.0 * deep;
    if (iw < 1.0 || id < 1.0) {
        return;
    }
    if (cut > 0.45 * std::min(w, d)) {  // round: squares inside the circle, turned against each other
        const double q = std::min(iw, id) * 0.7071;
        for (int k = 0; k < 3; ++k) {
            e.piece("DX_Shell" + finish, 0.0, 0.0, z, rng, 30.0 * k, q, q, high);
        }
        return;
    }
    const double more = std::max(cut - deep, 0.0) * 2.0;
    if (iw - more > 1.0) {
        e.piece("DX_Shell" + finish, 0.0, 0.0, z, rng, 0.0, iw - more, id, high);
    }
    if (more > 0.1 && id - more > 1.0) {
        e.piece("DX_Shell" + finish, 0.0, 0.0, z, rng, 0.0, iw, id - more, high);
    }
}

void estateRoof(Emit& e, const BuildingRule& rule, double w, double d, double z, Rng& rng) {
    // Machines in a row along the longer side, slats round them, a mast if the rule has one, the rest a garden.
    const double long_ = std::max(w, d) - 7.0;
    const double turn = w >= d ? 0.0 : 90.0;
    Emit r(e, Frame(e.frame().x, e.frame().y, e.frame().yaw + turn));
    const int spots = rule.roof.empty() ? 0 : std::clamp(static_cast<int>(long_ / 7.0), 0, rule.roofMost);
    const double row = spots * 7.0;
    for (int i = 0; i < spots; ++i) {
        const std::string what = choose(rule.roof, rng);
        if (!what.empty()) {
            r.piece(what, -row * 0.5 + 3.5 + 7.0 * i, 0.0, z, rng, chance(rng, 0.5) ? 180.0 : 0.0).lit = 1.0f;
        }
    }
    if (rule.roofGreen.empty()) {
        return;
    }
    const double keep = 2.2;
    for (double x = -w * 0.5 + keep; x < w * 0.5 - keep; x += 2.2 + 1.6 * rng.unit()) {
        for (double y = -d * 0.5 + keep; y < d * 0.5 - keep; y += 2.2 + 1.6 * rng.unit()) {
            const double along = turn > 0.0 ? y : x;
            const double across = turn > 0.0 ? x : y;
            const bool machines = std::fabs(along) < row * 0.5 + 0.5 && std::fabs(across) < 3.2;
            if (machines || !chance(rng, 0.5)) {
                continue;
            }
            const double size = 0.7 + 0.5 * rng.unit();
            e.piece(rule.roofGreen[static_cast<std::size_t>(pick(rng, static_cast<int>(rule.roofGreen.size())))], x, y, z, rng, 360.0 * rng.unit(), size, size, size);
        }
    }
}

// Signs, screens, ducts: on the bays of a ring that nobody else's wall covers. Their origin is the wall, they stick out along -Y.
void hangSigns(Emit& e, const BuildingRing& ring, const std::vector<Side>& sides, double bay, double z, double high, const double (&hidden)[4], Rng& rng) {
    for (const SignRule& r : ring.signs) {
        for (const Side& s : sides) {
            const int bays = r.once ? 1 : std::max(1, static_cast<int>(std::lround(s.length / bay)));
            const double wide = s.length / bays;
            const Vec2 a = e.frame().at(s.a.x, s.a.y);
            Emit f(e, Frame(a.x, a.y, e.frame().yaw + s.yaw));
            for (double up = r.top ? high : 0.0; up < (r.top ? high + 0.5 : high - 1.0); up += r.each > 0.0 ? r.each : high) {
                for (int b = r.edge ? 1 : 0; b < bays; ++b) {
                    const double foot = z + up + r.low + (r.high - r.low) * rng.unit();
                    if (!chance(rng, r.share) || foot > z + high + (r.top ? 0.5 : 0.0) || (s.of >= 0 && foot < hidden[s.of])) {
                        continue;
                    }
                    const std::string what = choose(r.what, rng);
                    if (what.empty()) {
                        continue;
                    }
                    const double x = wide * (b + (r.edge ? 0.0 : 0.5));
                    f.piece(what, x, -r.out, foot, rng).style = static_cast<float>(pick(rng, 5));
                    if (!r.light.empty()) {
                        f.light(r.light, x, -r.out - 1.2, foot + 0.5, 3000.0 + 5000.0 * rng.unit(), r.watts);
                    }
                }
            }
        }
    }
}

}  // namespace

void raiseBuilding(const Site& site, Output& out, std::uint64_t seed) {
    if (!site.rule || site.rule->rings.empty()) {
        return;
    }
    const BuildingRule& rule = *site.rule;
    const Story& story = site.story;
    const std::size_t block = out.blocks.size();
    out.blocks.push_back({site.id, site.x, site.y, site.yaw, site.w, site.d, story, 0.0, rule.id});
    const double tall = 1.0 + rule.vary * story.tall;
    Rng rng(seedFor(seed, site.id + ".raise"));
    Emit e(out, Frame(site.x, site.y, site.yaw));
    e.belongs(story);
    const std::string finish = "@" + std::to_string(site.finish);
    double w = site.w;
    double d = site.d;
    double z = 0.0;
    const double top = site.storeys * rule.storey;
    for (std::size_t i = 0; i < rule.rings.size(); ++i) {
        const BuildingRing& ring = rule.rings[i];
        w -= 2.0 * ring.inset;
        d -= 2.0 * ring.inset;
        if (ring.side > 0.0) {
            w = std::min(w, ring.side);
            d = std::min(d, ring.side);
        }
        if (w < rule.bay || d < rule.bay) {
            return;
        }
        int courses = ring.least + pick(rng, std::max(1, ring.most - ring.least + 1));
        if (ring.most == 0) {
            double rest = 0.0;
            for (std::size_t k = i + 1; k < rule.rings.size(); ++k) {
                rest += rule.rings[k].high * rule.rings[k].least;
            }
            courses = std::max(1, static_cast<int>(std::lround((top - z - rest) / ring.high)));
        }
        const std::vector<Side> sides = outline(w, d, ring.cut, ring.cutSteps);
        const double step = ring.high * tall;
        const double high = step * courses;
        const std::string plain = i < story.mains.size() ? story.mains[i] : std::string();
        const std::string other = i < story.accents.size() ? story.accents[i] : plain;
        const bool ground = i == 0 && (rule.rings.size() > 1 || plain.empty());  // shops and doors: a trade each, no row of one kind
        estateCore(e, finish, w, d, ring.cut, ring.deep, z, high, rng);
        for (const Side& s : sides) {
            const int bays = std::max(1, static_cast<int>(std::lround(s.length / rule.bay)));
            const double wide = s.length / bays;
            Emit f(e, Frame(e.frame().at(s.a.x, s.a.y).x, e.frame().at(s.a.x, s.a.y).y, e.frame().yaw + s.yaw));
            std::vector<std::string> column;
            for (int b = 0; b < bays; ++b) {
                std::string kind = ground ? choose(ring.faces, rng) : estateAccent(story.rhythm, b, bays) ? other : plain;
                for (int again = 0; ground && again < 4 && b > 0 && kind == column.back(); ++again) {  // never two of a trade side by side
                    kind = choose(ring.faces, rng);
                }
                if (!ground && kind.find("_Shop") != std::string::npos) {
                    kind = estateTrade(ring.faces, kind, column.empty() ? std::string() : column.back(), rng);
                }
                column.push_back(std::move(kind));
            }
            if (i == 0 && s.of == 0 && bays > 0 && std::none_of(column.begin(), column.end(), estateDoor)) {  // every building has a way in
                const auto way = std::find_if(ring.faces.begin(), ring.faces.end(), [](const Choice& q) { return estateDoor(q.name); });
                if (way != ring.faces.end()) {
                    column[static_cast<std::size_t>(bays / 2)] = way->name;
                }
            }
            // Where a covered walk meets the one of the next street it goes round the corner.
            const bool turns = !ring.turn.empty() && ring.cut <= 0.01 && s.of >= 0 && bays > 1;
            const bool turnsLeft = turns && site.hidden[(s.of + 3) % 4] <= z;
            const bool turnsRight = turns && site.hidden[(s.of + 1) % 4] <= z;
            for (int c = 0; c < courses; ++c) {
                const double foot = z + step * c;
                const bool covered = s.of >= 0 && foot + step <= site.hidden[s.of] + 0.1;
                for (int b = 0; b < bays && !covered; ++b) {
                    std::string kind = column[static_cast<std::size_t>(b)];  // from bottom to top; here and there somebody built it otherwise
                    if (ring.braid && ring.faces.size() > 1) {
                        kind = ring.faces[static_cast<std::size_t>((b + c) % 2)].name;
                    } else if (!ground && courses > 1 && !rule.oneFront && chance(rng, 0.05)) {
                        kind = choose(ring.faces, rng);
                    }
                    if (b == 0 && turnsLeft) {
                        kind = ring.turn + "0";
                    } else if (b + 1 == bays && turnsRight) {
                        kind = ring.turn + "1";
                    }
                    if (kind.empty()) {
                        continue;
                    }
                    Instance& p = f.piece(kind + finish, wide * (b + 0.5), 0.0, foot, rng, 0.0, wide / rule.bay, 1.0, tall);
                    p.lit = story.cause == Cause::Empty ? 0.0f : foot < 1.0 ? 0.8f : roomLight(rng);
                    p.style = static_cast<float>(story.paint);
                }
            }
            for (int c = 0; ring.cornerHigh > 0.0 && c < courses && !ring.corner.empty(); ++c) {
                f.piece(ring.corner + finish, 0.0, 0.0, z + step * c, rng, 0.0, 1.0, 1.0, step / ring.cornerHigh).lit = 1.0f;
            }
            if (!ring.corner.empty() && ring.cornerHigh <= 0.0) {
                f.piece(ring.corner + finish, 0.0, 0.0, z, rng, 0.0, 1.0, 1.0, high / kCornerPiece);
            }
        }
        hangSigns(e, ring, sides, rule.bay, z, high, site.hidden, rng);
        z += high;
        out.blocks[block].high = z;
        const bool last = i + 1 == rule.rings.size();
        const bool steps = last || rule.rings[i + 1].inset > 0.0 || rule.rings[i + 1].side > 0.0 || rule.rings[i + 1].cut > ring.cut + 0.5;
        if (!steps) {
            continue;
        }
        if (last && rule.open) {
            return;
        }
        estateDeck(e, sides, z, rng);
        for (const Side& s : sides) {
            if (ring.rims.empty() || (s.of >= 0 && z + 1.0 <= site.hidden[s.of])) {
                continue;
            }
            const int bays = std::max(1, static_cast<int>(std::lround(s.length / rule.bay)));
            const Vec2 a = e.frame().at(s.a.x, s.a.y);
            Emit f(e, Frame(a.x, a.y, e.frame().yaw + s.yaw));
            for (int b = 0; b < bays; ++b) {
                const std::string kind = choose(ring.rims, rng);
                if (!kind.empty()) {
                    f.piece(kind + finish, s.length / bays * (b + 0.5), 0.0, z, rng, 0.0, s.length / bays / rule.bay).style = static_cast<float>(story.paint);
                }
            }
        }
        if (last) {
            estateRoof(e, rule, w, d, z + 0.05, rng);
        }
    }
}

std::vector<Site> rowSites(const std::vector<Lot>& lots, const Rules& rules) {
    std::vector<Site> out;
    for (std::size_t i = 0; i < lots.size(); ++i) {
        const Lot& l = lots[i];
        const auto rule = rules.buildings.find(l.building);
        if (l.kind != LotKind::Estate || rule == rules.buildings.end()) {
            continue;
        }
        Site s;
        s.id = l.id;
        s.rule = &rule->second;
        const Vec2 mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
        s.x = mid.x;
        s.y = mid.y;
        s.yaw = l.yaw;
        s.w = l.w;
        s.d = l.d;
        s.storeys = l.storeys;
        s.finish = l.finish;  // one of the rule's: planStories
        s.story = l.story;
        // A wall shared with the house before or after it in the row is built only where it stands higher.
        const Frame f(l.x, l.y, l.yaw);
        for (const std::size_t k : {i - 1, i + 1}) {
            if (k >= lots.size() || lots[k].street != l.street || lots[k].kind != LotKind::Estate) {
                continue;
            }
            const double along = f.c * (lots[k].x - l.x) + f.s * (lots[k].y - l.y);
            const double covered = std::min(l.storeys, lots[k].storeys) * s.rule->storey - 6.0;
            if (l.joinLeft && std::fabs(along + lots[k].w) < 0.1) {
                s.hidden[3] = covered;
            } else if (l.joinRight && std::fabs(along - l.w) < 0.1) {
                s.hidden[1] = covered;
            }
        }
        out.push_back(s);
    }
    return out;
}

std::vector<Site> Packer::estates() {
    std::vector<Site> out;
    for (const Plot& p : in_.plots) {
        const auto named = rules_.character.plots.find(p.type);
        if (named == rules_.character.plots.end() || detailAway(rules_, p.x, p.y) > rules_.detailRadius * 1.35) {
            continue;
        }
        const auto rule = rules_.buildings.find(named->second);
        if (rule == rules_.buildings.end()) {
            continue;
        }
        const Frame f(p.x, p.y, p.yaw);
        double x0 = -p.w * 0.5;
        double x1 = p.w * 0.5;
        double y0 = -p.d * 0.5;
        double y1 = p.d * 0.5;
        const auto free = [&](double a0, double a1, double b0, double b1) {
            const Vec2 c = f.at((a0 + a1) * 0.5, (b0 + b1) * 0.5);
            const Box box = Box::fromCentre(c.x, c.y, p.yaw, (a1 - a0) * 0.5, (b1 - b0) * 0.5);
            if (streets_.hits(box, -1, 0.05) || blocked_.hits(box, -1, 0.05)) {
                return false;
            }
            return rule->second.afloat || !inWater(box);
        };
        for (int k = 0; k < 8 && !free(x0, x1, y0, y1); ++k) {  // the plan leaves less room for the pavement than we do
            x0 += 0.5;
            x1 -= 0.5;
            y0 += 0.5;
            y1 -= 0.5;
        }
        if (!free(x0, x1, y0, y1)) {  // a street, a railway or a raised road takes one side of the plot: the rest is built on
            const double least = 2.0 * rule->second.bay;
            const double half[4] = {p.d * 0.5, p.w * 0.5, p.d * 0.5, p.w * 0.5};
            bool found = false;
            for (double g = 1.0; g < std::max(p.w, p.d) - least && !found; g += 1.0) {
                for (int k = 0; k < 4 && !found; ++k) {
                    if (2.0 * half[k] - g < least + 4.0) {
                        continue;
                    }
                    x0 = -p.w * 0.5 + (k == 3 ? g : 2.0);
                    x1 = p.w * 0.5 - (k == 1 ? g : 2.0);
                    y0 = -p.d * 0.5 + (k == 0 ? g : 2.0);
                    y1 = p.d * 0.5 - (k == 2 ? g : 2.0);
                    found = free(x0, x1, y0, y1);
                }
            }
            if (!found) {
                continue;
            }
        }
        const double most = rule->second.grow;
        for (int k = 0; k < 4; ++k) {  // each side goes out to its street, or keeps its plot when there is none near
            for (double g = 0.5; g <= most; g += 0.5) {
                const double a0 = x0 - (k == 3 ? g : 0.0);
                const double a1 = x1 + (k == 1 ? g : 0.0);
                const double b0 = y0 - (k == 0 ? g : 0.0);
                const double b1 = y1 + (k == 2 ? g : 0.0);
                if (free(a0, a1, b0, b1)) {
                    continue;
                }
                const double back = g - 0.5;
                x0 -= k == 3 ? back : 0.0;
                x1 += k == 1 ? back : 0.0;
                y0 -= k == 0 ? back : 0.0;
                y1 += k == 2 ? back : 0.0;
                break;
            }
        }
        Site s;
        if (rule->second.front > 0.0 && y1 - y0 > rule->second.front + 2.0 * rule->second.bay) {
            const Vec2 mid = f.at((x0 + x1) * 0.5, y0 + rule->second.front * 0.5);
            s.court.id = p.id + ".court";
            s.court.type = rule->second.forecourt;
            s.court.x = mid.x;
            s.court.y = mid.y;
            s.court.yaw = p.yaw;
            s.court.w = x1 - x0;
            s.court.d = rule->second.front;
            blocked_.add(Box::fromCentre(mid.x, mid.y, p.yaw, s.court.w * 0.5, s.court.d * 0.5), 0);
            y0 += rule->second.front;
        }
        s.id = p.id;
        s.rule = &rule->second;
        const Vec2 c = f.at((x0 + x1) * 0.5, (y0 + y1) * 0.5);
        s.x = c.x;
        s.y = c.y;
        s.yaw = p.yaw;
        s.w = x1 - x0;
        s.d = y1 - y0;
        s.storeys = std::max(p.storeys, rule->second.leastStoreys);
        Rng rng(seedFor(seed_, p.id + ".estate"));
        s.finish = rule->second.finishes.empty() ? 0 : rule->second.finishes[static_cast<std::size_t>(pick(rng, static_cast<int>(rule->second.finishes.size())))];
        blocked_.add(Box::fromCentre(s.x, s.y, s.yaw, s.w * 0.5, s.d * 0.5), 0);
        out.push_back(s);
    }
    return out;
}

}  // namespace colony::district
