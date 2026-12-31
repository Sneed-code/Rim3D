// Every building has a story (docs/design/city-sense.md): how rich its people are, how old it is, how well it is kept and why. Its
// colour, height, main bay, railings and wear follow from that, never from a throw of the dice for each piece. Houses close together are
// about as rich as each other, a side of a street draws one family of colours, and no two neighbours look alike.
// How many are worn is not left to chance either: the neediest are, and exactly as many as assets/condition.json says.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

#include "CityDistrictEmit.h"
#include "CityDistrictWalk.h"

namespace colony::district {

namespace {

constexpr double kStoryTouch = 2.6;  // metres between two houses that still stand side by side: an alley
constexpr int kStoryTones = 6;

double storyHash(std::uint64_t seed, int x, int y) {
    std::uint64_t h = seed ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) * 0x9E3779B97F4A7C15ull) ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) * 0xC2B2AE3D27D4EB4Full);
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    return static_cast<double>((h ^ (h >> 31)) >> 11) / 9007199254740992.0;
}

// 0 to 1, much the same for houses closer together than `cell` metres.
double storyField(std::uint64_t seed, double x, double y, double cell) {
    const double gx = x / cell;
    const double gy = y / cell;
    const int ix = static_cast<int>(std::floor(gx));
    const int iy = static_cast<int>(std::floor(gy));
    const auto ease = [](double t) { return t * t * (3.0 - 2.0 * t); };
    const double u = ease(gx - ix);
    const double v = ease(gy - iy);
    const double low = storyHash(seed, ix, iy) * (1.0 - u) + storyHash(seed, ix + 1, iy) * u;
    const double high = storyHash(seed, ix, iy + 1) * (1.0 - u) + storyHash(seed, ix + 1, iy + 1) * u;
    return low * (1.0 - v) + high * v;
}

struct StoryHouse {
    std::string id;
    std::string street;            // and side: who shares a family of colours
    const BuildingRule* rule = nullptr;
    LotKind kind = LotKind::Frame;
    Lot* lot = nullptr;
    int* storeys = nullptr;
    int* finish = nullptr;
    Story* story = nullptr;
    Vec2 mid;
    Box box;
    Box near;                      // that and an alley round it
    double need = 0.0;             // how much its walls have to complain about
    std::vector<std::size_t> beside;
};

bool storyShaft(const std::string& name) {  // what a building has one row of, never a whole front
    for (const char* const part : {"Shaft", "Core", "Door", "Cloth", "Stone", "Fin2"}) {
        if (name.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::vector<Choice> storyWithout(const std::vector<Choice>& from, const std::set<std::string>& used, bool shafts) {
    std::vector<Choice> left;
    for (const Choice& c : from) {
        if (used.count(c.name) == 0 && (shafts || !storyShaft(c.name))) {
            left.push_back(c);
        }
    }
    return left;
}

// The bays a packed house can be made of.
std::vector<Choice> storyBays(LotKind kind) {
    if (kind == LotKind::Market) {
        return {{"loggia", 3.0}, {"balcony", 4.0}, {"window", 2.0}};
    }
    return {{"loggia", 2.0}, {"balcony", 2.5}, {"window", 3.5}};
}

void storyNeighbours(std::vector<StoryHouse>& houses) {
    constexpr double kCell = 24.0;
    std::map<std::pair<int, int>, std::vector<std::size_t>> cells;
    const auto key = [](double v) { return static_cast<int>(std::floor(v / kCell)); };
    for (std::size_t i = 0; i < houses.size(); ++i) {
        StoryHouse& h = houses[i];
        const double r = std::hypot(h.near.hx, h.near.hy);
        std::set<std::size_t> met;
        for (int gx = key(h.mid.x - r); gx <= key(h.mid.x + r); ++gx) {
            for (int gy = key(h.mid.y - r); gy <= key(h.mid.y + r); ++gy) {
                std::vector<std::size_t>& cell = cells[{gx, gy}];
                for (const std::size_t k : cell) {
                    if (met.count(k) == 0 && h.near.overlaps(houses[k].near, 0.0)) {
                        met.insert(k);
                    }
                }
                cell.push_back(i);
            }
        }
        for (const std::size_t k : met) {
            h.beside.push_back(k);
            houses[k].beside.push_back(i);
        }
    }
}

// Deals the four conditions: the neediest get the worst, and no more of them than the district's mix allows.
void storyCondition(std::vector<StoryHouse>& houses, const Rules& rules, std::uint64_t seed) {
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < houses.size(); ++i) {
        if (houses[i].kind != LotKind::Far) {
            order.push_back(i);
        }
    }
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return houses[a].need != houses[b].need ? houses[a].need > houses[b].need : houses[a].id < houses[b].id; });
    std::array<double, 4> mix{60.0, 30.0, 8.0, 2.0};
    if (const auto named = rules.sense.mixes.find(rules.sense.mix); named != rules.sense.mixes.end()) {
        mix = named->second;
    }
    const double all = std::max(1.0, mix[0] + mix[1] + mix[2] + mix[3]);
    const auto many = [&](std::size_t k) { return static_cast<std::size_t>(std::lround(static_cast<double>(order.size()) * mix[k] / all)); };
    std::size_t broken = many(3);
    for (std::size_t i = 0; i < order.size() && broken > 0; ++i) {  // one here and one there, never two side by side
        StoryHouse& h = houses[order[i]];
        if (std::none_of(h.beside.begin(), h.beside.end(), [&](std::size_t k) { return houses[k].story->kept == Kept::Damaged; })) {
            h.story->kept = Kept::Damaged;
            --broken;
        }
    }
    std::size_t worn = many(2);
    std::size_t used = many(1);
    for (const std::size_t i : order) {
        StoryHouse& h = houses[i];
        Story& s = *h.story;
        Rng rng(seedFor(seed, h.id + ".kept"));
        if (s.kept != Kept::Damaged && worn > 0) {
            s.kept = Kept::Worn;
            --worn;
        } else if (s.kept != Kept::Damaged && used > 0) {
            s.kept = Kept::Used;
            --used;
        }
        if (s.kept == Kept::Damaged) {
            const int why = pick(rng, 4);
            s.cause = why < 2 ? Cause::Leak : why == 2 ? Cause::Fight : Cause::Empty;
        } else if (s.kept == Kept::Worn) {
            s.cause = chance(rng, 0.4) ? Cause::Leak : Cause::Years;
        }
        const std::array<double, 2>& range = rules.sense.wear[static_cast<std::size_t>(s.kept)];
        s.wear = static_cast<float>(range[0] + (range[1] - range[0]) * rng.unit());
    }
}

// Colour, then height, then what the front is made of: each time something none of the neighbours has that already chose.
void storyLooks(std::vector<StoryHouse>& houses, const Rules& rules, const Packer& packer, std::uint64_t seed) {
    std::vector<bool> done(houses.size(), false);
    for (std::size_t i = 0; i < houses.size(); ++i) {
        StoryHouse& h = houses[i];
        Story& s = *h.story;
        Rng rng(seedFor(seed, h.id + ".story"));
        std::vector<std::size_t> next;
        for (const std::size_t k : h.beside) {
            if (done[k]) {
                next.push_back(k);
            }
        }
        // ---- the wall: one of its street's colours that no neighbour has
        std::vector<int> all = h.rule != nullptr && h.kind != LotKind::Far ? h.rule->finishes : std::vector<int>();
        if (all.empty()) {
            for (int f = 0; f < kFinishes; ++f) {
                all.push_back(f);
            }
        }
        std::vector<int> mine;
        if (!rules.sense.families.empty()) {
            const std::vector<int>& family = rules.sense.families[static_cast<std::size_t>(seedFor(seed, h.street + ".family") % rules.sense.families.size())];
            std::copy_if(all.begin(), all.end(), std::back_inserter(mine), [&](int f) { return std::find(family.begin(), family.end(), f) != family.end(); });
        }
        const auto unlike = [&](const std::vector<int>& from) {
            std::vector<int> left;
            std::copy_if(from.begin(), from.end(), std::back_inserter(left), [&](int f) { return std::none_of(next.begin(), next.end(), [&](std::size_t k) { return *houses[k].finish == f; }); });
            return left;
        };
        std::vector<int> free = unlike(mine);
        free = free.empty() ? unlike(all) : free;
        std::vector<int> from = !free.empty() ? free : !mine.empty() ? mine : all;
        const bool bare = chance(rng, std::clamp(1.0 - 1.5 * s.wealth, 0.05, 0.95));  // the poor leave their concrete and brick as they are, whoever has money paints
        std::vector<int> fit;
        std::copy_if(from.begin(), from.end(), std::back_inserter(fit), [&](int f) { return bare == (std::find(rules.sense.raw.begin(), rules.sense.raw.end(), f) != rules.sense.raw.end()); });
        from = fit.empty() ? from : fit;
        *h.finish = from[static_cast<std::size_t>(pick(rng, static_cast<int>(from.size())))];
        double best = -1.0;
        const int first = pick(rng, kStoryTones);
        for (int t = 0; t < kStoryTones; ++t) {  // where all are of one brick, the shade tells them apart
            const double tone = ((first + t * 5) % kStoryTones + 0.2 + 0.6 * rng.unit()) / kStoryTones;
            double away = 1.0;
            for (const std::size_t k : next) {
                away = *houses[k].finish == *h.finish ? std::min(away, std::fabs(tone - static_cast<double>(houses[k].story->tone))) : away;
            }
            if (away > best + (t > 0 ? 0.02 : 0.0)) {
                best = away;
                s.tone = static_cast<float>(tone);
            }
        }
        // ---- the roof: a step in the skyline wherever two houses touch
        const auto top = [&](const StoryHouse& q, int storeys) { return q.rule != nullptr ? 100 + estateCourses(*q.rule, storeys) : storeys; };
        const auto level = [&](int storeys) {
            return std::any_of(next.begin(), next.end(), [&](std::size_t k) { return top(houses[k], *houses[k].storeys) == top(h, storeys); });
        };
        if (h.lot != nullptr && level(*h.storeys)) {
            const int was = *h.storeys;
            const int cap = packer.sightCap(h.mid.x, h.mid.y);
            const int least = h.rule != nullptr ? std::max(1, h.rule->leastStoreys) : 2;
            const int most = std::min(cap, h.rule != nullptr ? std::max(was, rules.character.rowMost) : was + 2);
            const int turn = chance(rng, 0.5) ? 1 : -1;
            for (const int off : {turn, -turn, 2 * turn, -2 * turn, 3 * turn, -3 * turn, 4 * turn, -4 * turn}) {
                if (was + off >= least && was + off <= most && !level(was + off)) {
                    *h.storeys = was + off;
                    break;
                }
            }
        }
        if (h.rule != nullptr && h.rule->vary > 0.0) {
            double most = -1.0;
            for (int t = 0; t < 5; ++t) {
                const double tall = 0.25 * ((first + 2 * t) % 5);
                double away = 1.0;
                for (const std::size_t k : next) {
                    away = std::min(away, std::fabs(tall - static_cast<double>(houses[k].story->tall)));
                }
                if (away > most) {
                    most = away;
                    s.tall = static_cast<float>(tall);
                }
            }
        }
        // ---- the front
        const std::size_t rings = h.rule != nullptr ? h.rule->rings.size() : 1;
        for (std::size_t r = 0; r < rings; ++r) {
            const std::vector<Choice> faces = h.rule != nullptr ? h.rule->rings[r].faces : storyBays(h.kind);
            std::set<std::string> theirs;
            for (const std::size_t k : next) {
                if (r < houses[k].story->mains.size()) {
                    theirs.insert(houses[k].story->mains[r]);
                }
            }
            std::vector<Choice> left = storyWithout(faces, theirs, false);
            left = left.empty() ? storyWithout(faces, {}, false) : left;
            std::size_t like = r;  // the ring below this one with the same faces
            for (std::size_t q = 0; q < r && like == r && h.rule->oneFront; ++q) {
                const std::vector<Choice>& those = h.rule->rings[q].faces;
                if (std::equal(faces.begin(), faces.end(), those.begin(), those.end(), [](const Choice& a, const Choice& b) { return a.name == b.name; })) {
                    like = q;
                }
            }
            if (like < r) {
                const std::string main = s.mains[like];
                const std::string accent = s.accents[like];
                s.mains.push_back(main);
                s.accents.push_back(accent);
                continue;
            }
            s.mains.push_back(choose(left.empty() ? faces : left, rng));
            if (h.rule != nullptr && !h.rule->rings[r].seams.empty()) {
                s.accents.push_back(choose(h.rule->rings[r].seams, rng));
                continue;
            }
            const std::vector<Choice> rest = storyWithout(faces, {s.mains.back()}, r > 0 || rings == 1);
            s.accents.push_back(rest.empty() ? s.mains.back() : choose(rest, rng));
        }
        const auto unused = [&](int n, int Story::*what) {
            const int roll = pick(rng, n);
            for (int t = 0; t < n; ++t) {
                if (std::none_of(next.begin(), next.end(), [&](std::size_t k) { return houses[k].story->*what == (roll + t) % n; })) {
                    return (roll + t) % n;
                }
            }
            return roll;
        };
        s.paint = unused(5, &Story::paint);
        s.rail = unused(4, &Story::rail);
        s.rhythm = unused(4, &Story::rhythm);
        done[i] = true;
    }
}

}  // namespace

void planStories(std::vector<Site>& sites, std::vector<Lot>& lots, const Input& in, const Rules& rules, const Packer& packer, std::uint64_t seed) {
    std::vector<StoryHouse> houses;
    houses.reserve(sites.size() + lots.size());
    const std::uint64_t rich = seedFor(seed, "wealth");
    const std::uint64_t old = seedFor(seed, "age");
    const auto add = [&](StoryHouse h, double yaw, double w, double d, bool back) {
        h.box = Box::fromCentre(h.mid.x, h.mid.y, yaw, w * 0.5, d * 0.5);
        h.near = Box::fromCentre(h.mid.x, h.mid.y, yaw, w * 0.5 + kStoryTouch * 0.5, d * 0.5 + kStoryTouch * 0.5);
        h.street += "/" + std::to_string(static_cast<int>(std::lround(yaw / 5.0)));
        Rng rng(seedFor(seed, h.id + ".people"));
        const double away = std::hypot(h.mid.x - rules.focus.x, h.mid.y - rules.focus.y);
        Story& s = *h.story;
        s.wealth = static_cast<float>(std::clamp(0.66 * storyField(rich, h.mid.x, h.mid.y, 110.0) + 0.16 * (1.0 - std::min(1.0, away / 300.0)) + 0.26 * rng.unit() - (back ? 0.12 : 0.0), 0.0, 1.0));
        s.age = static_cast<float>(std::clamp(0.62 * storyField(old, h.mid.x, h.mid.y, 160.0) + 0.38 * rng.unit(), 0.0, 1.0));
        h.need = 0.48 * (1.0 - static_cast<double>(s.wealth)) + 0.32 * static_cast<double>(s.age) + 0.2 * rng.unit();
        houses.push_back(std::move(h));
    };
    for (Site& s : sites) {
        StoryHouse h;
        h.id = s.id;
        h.street = s.id.substr(0, s.id.find_last_of('.'));
        h.rule = s.rule;
        h.kind = LotKind::Estate;
        h.storeys = &s.storeys;
        h.finish = &s.finish;
        h.story = &s.story;
        h.mid = {s.x, s.y};
        add(std::move(h), s.yaw, s.w, s.d, false);
    }
    for (Lot& l : lots) {
        StoryHouse h;
        h.id = l.id;
        h.street = l.street;
        const auto rule = rules.buildings.find(l.building);
        h.rule = l.kind == LotKind::Estate && rule != rules.buildings.end() ? &rule->second : nullptr;
        h.kind = l.kind;
        h.lot = &l;
        h.storeys = &l.storeys;
        h.finish = &l.finish;
        h.story = &l.story;
        h.mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
        add(std::move(h), l.yaw, l.w, l.d, l.id.find(".back") != std::string::npos);
    }
    if (houses.empty()) {
        return;
    }
    storyNeighbours(houses);
    storyCondition(houses, rules, seed);
    storyLooks(houses, rules, packer, seed);

    // A corner house: its side looks on the street that crosses, and is a front as well.
    for (Lot& l : lots) {
        if (l.kind == LotKind::Estate || l.kind == LotKind::Far) {
            continue;
        }
        const Frame f(l.x, l.y, l.yaw);
        const auto street = [&](double x) {
            const Vec2 p = f.at(x, l.d * 0.5);
            return packer.streets().hits(Box::fromCentre(p.x, p.y, l.yaw, 3.0, l.d * 0.35), -1, 0.0);
        };
        l.streetLeft = !l.joinLeft && street(-3.2);
        l.streetRight = !l.joinRight && street(l.w + 3.2);
    }

    // Side walls: what the house next door hides needs no windows, and whatever stands higher does.
    for (std::size_t i = 1; i < lots.size(); ++i) {
        Lot& a = lots[i - 1];
        Lot& b = lots[i];
        if (a.street == b.street && a.joinLeft + b.joinRight == 2 && std::hypot(Frame(b.x, b.y, b.yaw).at(b.w, 0.0).x - a.x, Frame(b.x, b.y, b.yaw).at(b.w, 0.0).y - a.y) < 0.1) {
            a.coverLeft = b.storeys;
            b.coverRight = a.storeys;
        }
        if (a.street == b.street && a.joinRight + b.joinLeft == 2 && std::hypot(Frame(a.x, a.y, a.yaw).at(a.w, 0.0).x - b.x, Frame(a.x, a.y, a.yaw).at(a.w, 0.0).y - b.y) < 0.1) {
            a.coverRight = b.storeys;
            b.coverLeft = a.storeys;
        }
    }

    // Whose door would open on a yard that no street leads to? Those have none: one goes in through the house before them.
    Vec2 low{1.0e9, 1.0e9};
    Vec2 high{-1.0e9, -1.0e9};
    for (const StoryHouse& h : houses) {
        if (h.kind != LotKind::Far) {
            low = {std::min(low.x, h.mid.x - 40.0), std::min(low.y, h.mid.y - 40.0)};
            high = {std::max(high.x, h.mid.x + 40.0), std::max(high.y, h.mid.y + 40.0)};
        }
    }
    if (high.x < low.x) {
        return;
    }
    WalkGrid ground(low, high);
    ground.streets(in);
    for (const StoryHouse& h : houses) {
        Box wide = h.box;
        wide.hx += 0.2;
        wide.hy += 0.2;
        ground.block(wide);
    }
    ground.flood();
    for (Lot& l : lots) {
        const Frame f(l.x, l.y, l.yaw);
        int ways = 0;
        for (double x = 1.0; x < l.w; x += 1.0) {
            const Vec2 p = f.at(x, -0.9);
            ways += ground.reached(p) ? 1 : 0;
        }
        l.story.enclosed = l.kind != LotKind::Far && 2 * ways < l.w - 1;
    }
}

}  // namespace colony::district
