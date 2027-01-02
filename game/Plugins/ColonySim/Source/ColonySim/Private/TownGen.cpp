// Faction towns by rules (docs/design/faction-towns.md). Order: the wall and the gate, the lanes the pattern asks for, the
// buildings in the program's order (each where its pattern likes it best), a path from every door, fields, things.
#include "ColonySim/TownGen.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <queue>
#include <utility>

// The sim builds without exceptions, so the JSON library must not throw (see Replay.cpp).
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using TownGenJson = nlohmann::json;

const TownGenJson& townGenAt(const TownGenJson& j, const char* key) {
    static const TownGenJson none;
    if (!j.is_object()) {
        return none;
    }
    const auto it = j.find(key);
    return it != j.end() ? *it : none;
}

double townGenNum(const TownGenJson& j, const char* key, double fallback) {
    const TownGenJson& v = townGenAt(j, key);
    return v.is_number() ? v.get<double>() : fallback;
}
int townGenInt(const TownGenJson& j, const char* key, int fallback) { return static_cast<int>(townGenNum(j, key, fallback)); }

std::string townGenText(const TownGenJson& j, const char* key, const std::string& fallback = {}) {
    const TownGenJson& v = townGenAt(j, key);
    return v.is_string() ? v.get<std::string>() : fallback;
}

bool townGenFlag(const TownGenJson& j, const char* key) {
    const TownGenJson& v = townGenAt(j, key);
    return v.is_boolean() && v.get<bool>();
}

// One number of a list by tier (the last one serves the larger tiers).
int townGenTier(const TownGenJson& j, const char* key, int tier, int fallback) {
    const TownGenJson& v = townGenAt(j, key);
    if (v.is_number()) {
        return static_cast<int>(v.get<double>());
    }
    if (!v.is_array() || v.empty()) {
        return fallback;
    }
    const TownGenJson& e = v[std::min(static_cast<size_t>(std::max(0, tier)), v.size() - 1)];
    return e.is_number() ? static_cast<int>(e.get<double>()) : fallback;
}

TownGenJson townGenAll(const DefDatabase& defs) {
    const Def* def = defs.find("Rules", "TownStyles");
    if (def == nullptr) {
        return TownGenJson();
    }
    const TownGenJson root = TownGenJson::parse(def->json(), nullptr, false);
    return root.is_discarded() ? TownGenJson() : townGenAt(root, "styles");
}

TownGenJson townGenStyle(const TownGenJson& styles, const std::string& name) {
    const TownGenJson& own = townGenAt(styles, name.c_str());
    if (!own.is_object()) {
        return TownGenJson();
    }
    const std::string base = townGenText(own, "base");
    if (base.empty()) {
        return own;
    }
    TownGenJson out = townGenAt(styles, base.c_str());  // one step only: a base has no base of its own
    if (!out.is_object()) {
        return own;
    }
    out.erase("abstract");
    for (const auto& [key, value] : own.items()) {
        if (key == "programAdd" || key == "thingsAdd") {
            TownGenJson& list = out[key == "programAdd" ? "program" : "things"];
            for (const TownGenJson& e : value) {
                list.push_back(e);
            }
        } else if (key != "base" && key != "drop") {
            out[key] = value;
        }
    }
    if (const TownGenJson& drop = townGenAt(own, "drop"); drop.is_array()) {
        TownGenJson kept = TownGenJson::array();
        for (const TownGenJson& e : out["program"]) {
            const TownGenJson id = townGenText(e, "id");
            if (std::find(drop.begin(), drop.end(), id) == drop.end()) {
                kept.push_back(e);
            }
        }
        out["program"] = std::move(kept);
    }
    return out;
}

// Names that start with $ stand for the style's own thing of that sort (`words`): "$Table" is a hewn table with a clan and a
// steel one with the Concord. In a list a word the style has not is left out, and a word may be a list itself.
void townGenWords(TownGenJson& j, const TownGenJson& words) {
    const auto word = [&](const TownGenJson& e) -> const TownGenJson* {
        if (!e.is_string()) return nullptr;
        const std::string& text = e.get_ref<const std::string&>();
        return text.empty() || text[0] != '$' ? nullptr : &townGenAt(words, text.c_str() + 1);
    };
    if (j.is_array()) {
        TownGenJson out = TownGenJson::array();
        for (TownGenJson& e : j) {
            if (const TownGenJson* w = word(e); w == nullptr) {
                townGenWords(e, words);
                out.push_back(std::move(e));
            } else if (w->is_array()) {
                for (const TownGenJson& o : *w) out.push_back(o);
            } else if (w->is_string()) {
                out.push_back(*w);
            }
        }
        j = std::move(out);
    } else if (j.is_object()) {
        for (auto& [key, value] : j.items()) {
            if (const TownGenJson* w = word(value); w != nullptr) {
                value = *w;
            } else {
                townGenWords(value, words);
            }
        }
    }
}

// What a town of this level of craft has beyond the style's own program (TownPurposes def): each purpose becomes an item of
// the program, its furniture a list under its name in `furnish`, and its rules, with the level's own laid over them, stand
// in `purposes` for whoever dresses it. `skip`: purposes this people does without; `more`: how many times as many.
void townGenPurposes(const DefDatabase& defs, TownGenJson& j) {
    const std::string level = townGenText(j, "level");
    const Def* def = level.empty() ? nullptr : defs.find("Rules", "TownPurposes");
    const TownGenJson root = def != nullptr ? TownGenJson::parse(def->json(), nullptr, false) : TownGenJson();
    const TownGenJson& levels = townGenAt(root, "levels");
    const TownGenJson& skip = townGenAt(j, "skip");
    const TownGenJson words = townGenAt(j, "words");
    const bool low = townGenAt(j, "island").is_object();  // there are no storeys over the sky islands (Map::kSkyLevel)
    TownGenJson out = TownGenJson::object();
    if (!j["program"].is_array()) j["program"] = TownGenJson::array();
    for (const TownGenJson& p : townGenAt(root, "purposes")) {
        const std::string id = townGenText(p, "id");
        const TownGenJson& own = townGenAt(p, level.c_str());
        if (!own.is_object() || (skip.is_array() && std::find(skip.begin(), skip.end(), TownGenJson(id)) != skip.end())) continue;
        TownGenJson item = p;
        for (const auto& [name, value] : levels.items()) {
            (void)value;
            item.erase(name);
        }
        for (const auto& [key, value] : own.items()) item[key] = value;
        townGenWords(item, words);
        if (low) item.erase("storeys");
        item["preset"] = "tp_" + id;
        if (const TownGenJson& list = townGenAt(item, "furnish"); list.is_array()) j["furnish"][id] = list;
        out[id] = item;
        if (townGenFlag(item, "part")) continue;  // of another building
        if (const double times = townGenNum(townGenAt(j, "more"), id.c_str(), 1.0); times != 1.0) {
            item["share"] = townGenNum(item, "share", 0.0) * times;
            if (townGenAt(item, "count").is_array()) {
                for (TownGenJson& n : item["count"]) n = static_cast<int>(std::lround(n.get<double>() * times));
            }
        }
        j["program"].push_back(std::move(item));
    }
    j["purposes"] = std::move(out);
    // What its people do in the open needs (TownPurposes `life`), whatever people they are.
    if (const TownGenJson& life = townGenAt(townGenAt(root, "life"), level.c_str()); life.is_array()) {
        if (!j["things"].is_array()) j["things"] = TownGenJson::array();
        for (TownGenJson t : life) {
            townGenWords(t, words);
            j["things"].push_back(std::move(t));
        }
    }
}

// A style with everything its level brings.
TownGenJson townGenWhole(const DefDatabase& defs, const std::string& name) {
    TownGenJson j = townGenStyle(townGenAll(defs), name);
    if (j.is_object() && !townGenFlag(j, "abstract")) townGenPurposes(defs, j);
    return j;
}

constexpr int kTownGateWidth = 5;  // cells open in the wall

enum class TownGenCell : uint8_t { Free, House, Lane, Square, Field, Rampart, Thing, Yard, Outside, Kept };  // Kept: free, and to stay so

struct TownGenBox {
    int x = 0, y = 0, w = 0, h = 0;
};

struct TownGenHouse {
    std::string id, preset;
    TownGenBox box;
    char facing = 'S';
};

// A building with the ground that belongs to it, in its own directions: x along its front, y back from it.
struct TownGenLot {
    int w = 0, d = 0;
    TownGenBox house, lean, yard;  // no size: none
};

// Ground to be filled: a shed's floor, a yard.
struct TownGenGround {
    TownGenBox box;
    TownGenJson rules;
    char facing = 'S';
    bool lean = false;
};

// A part of a lot that stands at (x, y) with its front to `facing`.
TownGenBox townGenTurn(const TownGenBox& b, const TownGenLot& lot, char facing, int x, int y) {
    switch (facing) {
        case 'S': return {x + b.x, y + b.y, b.w, b.h};
        case 'N': return {x + lot.w - b.x - b.w, y + lot.d - b.y - b.h, b.w, b.h};
        case 'W': return {x + b.y, y + b.x, b.h, b.w};
        default: return {x + lot.d - b.y - b.h, y + lot.w - b.x - b.w, b.h, b.w};
    }
}

// The cell just outside the front door; stampTown puts the door in the middle of the facing side.
std::pair<int, int> townGenDoorstep(const TownGenBox& b, char facing) {
    switch (facing) {
        case 'S': return {b.x + b.w / 2, b.y - 1};
        case 'N': return {b.x + b.w / 2, b.y + b.h};
        case 'W': return {b.x - 1, b.y + b.h / 2};
        default: return {b.x + b.w, b.y + b.h / 2};
    }
}

class TownPlanner {
public:
    // `grow`: metres added to the size that was reckoned for the town's houses, when they did not all fit.
    TownPlanner(const TownGenJson& style, std::string name, int tier, uint64_t seed, int grow = 0)
        : style_(style), seed_(seed), name_(std::move(name)), tier_(tier), again_(grow > 0), rng_(splitMix64(seed ^ 0x746F776E67656EULL), 23) {
        const TownGenJson& tiers = townGenAt(style_, "tiers");
        size_ = 60;
        island_ = townGenAt(style_, "island").is_object();
        gap_ = townGenInt(style_, "gap", 2);
        if (tiers.is_array() && !tiers.empty()) {
            tier_ = std::clamp(tier_, 0, static_cast<int>(tiers.size()) - 1);
            const TownGenJson& range = townGenAt(tiers[static_cast<size_t>(tier_)], "size");
            if (range.is_array() && range.size() == 2) {
                size_ = between(range);
            }
            people_ = townGenInt(tiers[static_cast<size_t>(tier_)], "people", 0);
            houseCount(townGenInt(tiers[static_cast<size_t>(tier_)], "houses", 0), grow);
        }
        cells_.assign(static_cast<size_t>(size_ * size_), TownGenCell::Free);
    }

    int size() const { return size_; }
    bool island() const { return island_; }
    // A town of so many `houses` has them all.
    bool full() const { return static_cast<int>(houses_.size()) >= target_; }

    std::string plan() {
        const std::string pattern = townGenText(style_, "pattern", "Ring");
        walls();
        lanes(pattern);
        streets();
        const TownGenJson& program = townGenAt(style_, "program");
        if (program.is_array()) {
            // In the program's order; when that left something out, those that need the most ground choose first, or the
            // small houses break up every stretch between two streets that would have taken a barn or a machine shop.
            std::vector<size_t> order(program.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            const auto bigger = [&](size_t a, size_t b) { return groundOf(program[a]) > groundOf(program[b]); };
            if (again_) {
                std::stable_sort(order.begin(), order.end(), bigger);
                std::stable_sort(extras_.begin(), extras_.end(), bigger);
            }
            // One of everything first, so that a crowded town goes without its last houses and not without its kitchen.
            for (const bool first : {true, false}) {
                for (const size_t k : order) {
                    const TownGenJson& item = program[k];
                    if (townGenFlag(item, "gap")) continue;
                    const int count = k < counts_.size() ? counts_[k] : townGenTier(item, "count", tier_, 1);
                    const bool pair = pattern == "Axis" && townGenFlag(item, "pair");
                    const int own = std::min(count, pair ? 2 : 1);
                    for (int i = first ? 0 : own; i < (first ? own : count); ++i) {
                        if (pair && i + 1 < count && placeAxis(item, true)) {
                            ++i;
                        } else {
                            place(item, pattern);
                        }
                    }
                }
            }
            // A full town goes on, from its middle outwards, until it has its number of houses.
            filling_ = true;
            for (const size_t i : extras_) {
                place(program[i], pattern);
            }
        }
        for (const TownGenHouse& h : houses_) {
            if (!townGenFlag(rulesOf(h.preset), "open")) path(h);
        }
        gaps(program);
        lots();
        fields();
        things();
        animals();
        return write();
    }

private:
    int between(const TownGenJson& range) {
        const int lo = range[0].get<int>();
        const int hi = std::max(lo, range[1].get<int>());
        return lo + static_cast<int>(rng_.below(static_cast<uint32_t>(hi - lo + 1)));
    }
    // A town of `houses`: what each kind of building gets beyond the program's own count, by the items' `share`, mixed as
    // evenly as it goes, and how large a square they need.
    void houseCount(int houses, int grow) {
        const TownGenJson& program = townGenAt(style_, "program");
        if (houses <= 0 || !program.is_array() || program.empty()) return;
        target_ = houses;
        std::vector<double> due(program.size(), 0.0);
        std::vector<int> all(program.size(), 0);
        double shares = 0.0;
        for (size_t i = 0; i < program.size(); ++i) {
            if (townGenFlag(program[i], "gap")) continue;  // takes what the houses leave, so the town is no larger for it
            all[i] = townGenTier(program[i], "count", tier_, 1);
            base_ += townGenFlag(program[i], "bare") ? 0 : all[i];
            shares += townGenNum(program[i], "share", 0.0);
        }
        // Too many for a town of this size: fewer of what there is most of, never the last of a kind.
        while (base_ > houses) {
            size_t most = 0;
            for (size_t i = 0; i < program.size(); ++i) {
                if (!townGenFlag(program[i], "bare") && (townGenFlag(program[most], "bare") || all[i] >= all[most])) most = i;
            }
            if (all[most] < 2) break;
            --all[most];
            --base_;
        }
        counts_ = all;
        for (int n = base_; n < houses && shares > 0.0; ++n) {
            size_t next = 0;
            for (size_t i = 0; i < program.size(); ++i) {
                due[i] += townGenNum(program[i], "share", 0.0) / shares;
                if (due[i] > due[next]) next = i;
            }
            due[next] -= 1.0;
            extras_.push_back(next);
            ++all[next];
        }
        const auto middle = [](const TownGenJson& range, double none = 6.0) { return range.is_array() && range.size() == 2 ? (range[0].get<double>() + range[1].get<double>()) * 0.5 : none; };
        const double half = townGenTier(style_, "square", tier_, 6) + 2.0;
        double area = 4.0 * half * half;
        for (size_t i = 0; i < program.size(); ++i) {
            const TownGenJson& lean = townGenAt(program[i], "lean");
            const TownGenJson& yard = townGenAt(program[i], "yard");
            const double side = lean.is_object() ? townGenNum(lean, "chance", 1.0) * townGenNum(lean, "deep", 3.0) : 0.0;
            const double back = yard.is_object() ? townGenNum(yard, "chance", 1.0) * middle(townGenAt(yard, "deep"), 0.0) : 0.0;
            area += all[i] * (middle(townGenAt(program[i], "frontage")) + side + gap_) * (middle(townGenAt(program[i], "depth")) + back + gap_ + 1) * townGenNum(style_, "spread", 1.1);
        }
        // On an island the same ground is a disc, with its landing places round the rim.
        size_ = static_cast<int>(std::lround(std::sqrt(island_ ? area * 1.2732 + 60.0 * townGenTier(townGenAt(style_, "island"), "landings", tier_, 1) : area))) +
                2 * townGenInt(style_, "band", 1) + 2 + grow;
    }
    // The ground a building of the program asks for at the most, with its lean-to and its yard.
    static double groundOf(const TownGenJson& item) {
        const auto most = [](const TownGenJson& range, double none) { return range.is_array() && range.size() == 2 ? range[1].get<double>() : none; };
        const TownGenJson& lean = townGenAt(item, "lean");
        const TownGenJson& yard = townGenAt(item, "yard");
        const double side = lean.is_object() ? townGenNum(lean, "deep", 3.0) : 0.0;
        const double back = yard.is_object() ? most(townGenAt(yard, "deep"), 0.0) : 0.0;
        return (most(townGenAt(item, "frontage"), 6.0) + side) * (most(townGenAt(item, "depth"), 6.0) + back);
    }
    // Houses of this town for one of the program's own: what lies about in yards and by lanes grows with it.
    double many() const { return target_ > 0 && base_ > 0 ? static_cast<double>(target_) / base_ : 1.0; }

    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < size_ && y < size_; }
    TownGenCell at(int x, int y) const { return in(x, y) ? cells_[static_cast<size_t>(y * size_ + x)] : TownGenCell::Outside; }
    void set(int x, int y, TownGenCell c) {
        if (in(x, y)) cells_[static_cast<size_t>(y * size_ + x)] = c;
    }
    bool inside(int x, int y) const { return x > wall_.x && y > wall_.y && x < wall_.x + wall_.w - 1 && y < wall_.y + wall_.h - 1; }
    void lane(int x, int y) {
        if (at(x, y) == TownGenCell::Free) {
            set(x, y, TownGenCell::Lane);
            paths_.push_back({x, y});
        }
    }
    // Nothing but free ground in the box and `gap` cells round it (lanes and the square may lie in the gap).
    bool clear(const TownGenBox& b, int gap) const {
        for (int y = b.y - gap; y < b.y + b.h + gap; ++y) {
            for (int x = b.x - gap; x < b.x + b.w + gap; ++x) {
                const bool own = x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h;
                const TownGenCell c = at(x, y);
                const bool next = x >= b.x - 1 && y >= b.y - 1 && x <= b.x + b.w && y <= b.y + b.h;
                if (own ? c != TownGenCell::Free || !inside(x, y) : c == TownGenCell::House || c == TownGenCell::Rampart || c == TownGenCell::Outside || (c == TownGenCell::Yard && next)) {
                    return false;
                }
            }
        }
        return true;
    }
    void fill(const TownGenBox& b, TownGenCell c) {
        for (int y = b.y; y < b.y + b.h; ++y) {
            for (int x = b.x; x < b.x + b.w; ++x) set(x, y, c);
        }
    }

    // ---- the edge of the town, the gate in its south side ----
    void walls() {
        const int band = townGenInt(style_, "band", 1);
        wall_ = TownGenBox{band, 1, size_ - 2 * band, size_ - 1 - band};
        rampart_ = !townGenText(style_, "rampart").empty();
        if (island_) {
            shore();
            return;
        }
        const int sway = townGenNum(style_, "wobble", 0.0) > 0.0 ? wall_.w / 8 : 0;
        gateX_ = wall_.x + wall_.w / 2 + (sway > 0 ? static_cast<int>(rng_.below(static_cast<uint32_t>(2 * sway + 1))) - sway : 0);
        for (int i = 0; i < wall_.w; ++i) {
            const bool gate = std::abs(wall_.x + i - gateX_) <= kTownGateWidth / 2;
            if (!gate) set(wall_.x + i, wall_.y, TownGenCell::Rampart);
            set(wall_.x + i, wall_.y + wall_.h - 1, TownGenCell::Rampart);
        }
        for (int i = 0; i < wall_.h; ++i) {
            set(wall_.x, wall_.y + i, TownGenCell::Rampart);
            set(wall_.x + wall_.w - 1, wall_.y + i, TownGenCell::Rampart);
        }
        // Watch towers in the corners; two stand on the gate's side.
        const int n = std::min(target_ > 0 ? 7 : 4, townGenTier(style_, "towers", tier_, 0));
        const int x0 = wall_.x + 1, x1 = wall_.x + wall_.w - 3, y0 = wall_.y + 1, y1 = wall_.y + wall_.h - 3;
        const TownGenBox spots[7] = {{x0, y0, 2, 2}, {x1, y0, 2, 2}, {x1, y1, 2, 2}, {x0, y1, 2, 2}, {x0, (y0 + y1) / 2, 2, 2}, {x1, (y0 + y1) / 2, 2, 2}, {(x0 + x1) / 2, y1, 2, 2}};
        for (int i = 0; i < n; ++i) {
            towers_.push_back(spots[i]);
            fill(spots[i], TownGenCell::Thing);
        }
    }

    // ---- an island in the air: no wall and no gate, landing places round its rim (docs/design/sky-towns.md) ----
    void shore() {
        const float middle = static_cast<float>(size_) * 0.5f, radius = middle - 1.0f;
        for (int y = 0; y < size_; ++y) {
            for (int x = 0; x < size_; ++x) {
                const float dx = static_cast<float>(x) + 0.5f - middle, dy = static_cast<float>(y) + 0.5f - middle;
                if (dx * dx + dy * dy > radius * radius) set(x, y, TownGenCell::Outside);
            }
        }
        const TownGenJson& rules = townGenAt(style_, "island");
        const int count = std::max(1, townGenTier(rules, "landings", tier_, 1)), wide = std::max(4, townGenInt(rules, "landing", 8));
        const float out = radius - static_cast<float>(wide) * 0.71f - 1.0f;
        for (int i = 0; i < count; ++i) {
            // The first in the south, where the main lane starts; the others as evenly as they go.
            const float a = 6.2832f * (static_cast<float>(i) + (i > 0 ? 0.24f * (rng_.unit() - 0.5f) : 0.0f)) / static_cast<float>(count);
            const TownGenBox b{static_cast<int>(std::lround(middle - std::sin(a) * out)) - wide / 2, static_cast<int>(std::lround(middle - std::cos(a) * out)) - wide / 2, wide, wide};
            fill(b, TownGenCell::Lane);
            for (int y = b.y; y < b.y + b.h; ++y) {
                for (int x = b.x; x < b.x + b.w; ++x) paths_.push_back({x, y});
            }
            landings_.push_back(b);
        }
        gateX_ = landings_[0].x + wide / 2;
    }

    // ---- the square and the main lane ----
    void lanes(const std::string& pattern) {
        const int half = townGenTier(style_, "square", tier_, 6);
        const int width = townGenInt(style_, "laneWidth", 3);
        const int top = wall_.y + wall_.h - 1;
        squareX_ = pattern == "Axis" ? gateX_ : wall_.x + wall_.w / 2 + static_cast<int>(rng_.below(5)) - 2;
        squareY_ = wall_.y + (pattern == "Axis" ? wall_.h * 45 / 100 : wall_.h / 2 + static_cast<int>(rng_.below(5)) - 2);
        half_ = half;
        const bool round = townGenFlag(style_, "squareRound");
        for (int y = -half; y <= half; ++y) {
            for (int x = -half; x <= half; ++x) {
                if (!round || x * x + y * y <= half * half + half / 2) {
                    set(squareX_ + x, squareY_ + y, TownGenCell::Square);
                }
            }
        }
        // The main lane as bends: from in front of the gate to the square and, on a track or an avenue, on to the far end.
        const int from = island_ ? landings_[0].y + landings_[0].h / 2 : 0;
        std::vector<std::pair<int, int>> bends{{gateX_, from}, {gateX_, std::max(from, wall_.y + 4)}};
        if (pattern == "Track") {
            const int sway = std::max(3, wall_.w / 7);
            const int side = rng_.below(2) == 0 ? 1 : -1;
            bends.push_back({squareX_ + side * sway, wall_.y + wall_.h * 27 / 100});
            bends.push_back({squareX_, squareY_});
            bends.push_back({squareX_ - side * sway, wall_.y + wall_.h * 74 / 100});
            bends.push_back({squareX_ - side * sway / 2, top - 5});
        } else {
            bends.push_back({squareX_, squareY_});
        }
        for (size_t i = 1; i < bends.size(); ++i) {
            const int dx = bends[i].first - bends[i - 1].first, dy = bends[i].second - bends[i - 1].second;
            const int steps = std::max(1, std::max(std::abs(dx), std::abs(dy)));
            for (int k = 0; k <= steps; ++k) {
                const int cx = bends[i - 1].first + dx * k / steps, cy = bends[i - 1].second + dy * k / steps;
                if (at(cx, cy) != TownGenCell::Square) main_.push_back({cx, cy});
                for (int o = -(width - 1) / 2; o <= width / 2; ++o) {
                    lane(cx + o, cy);
                    if (pattern != "Axis") lane(cx, cy + o);
                }
            }
        }
        for (size_t i = 1; i < landings_.size(); ++i) {  // every landing place has its way to the square
            const int ax = landings_[i].x + landings_[i].w / 2, ay = landings_[i].y + landings_[i].h / 2;
            const int steps = std::max(1, std::max(std::abs(squareX_ - ax), std::abs(squareY_ - ay)));
            const float bend = static_cast<float>(townGenNum(townGenAt(style_, "streets"), "sway", 0.0)) * (rng_.unit() - 0.5f) * 3.0f;
            for (int k = 0; k <= steps; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(steps), off = bend * std::sin(t * 6.2832f);
                const float dx = static_cast<float>(squareX_ - ax), dy = static_cast<float>(squareY_ - ay), len = std::max(1.0f, std::hypot(dx, dy));
                const int cx = ax + static_cast<int>(std::lround(dx * t - dy / len * off)), cy = ay + static_cast<int>(std::lround(dy * t + dx / len * off));
                if (at(cx, cy) != TownGenCell::Square) main_.push_back({cx, cy});
                for (int o = -(width - 1) / 2; o <= width / 2; ++o) {
                    lane(cx + o, cy);
                    lane(cx, cy + o);
                }
            }
        }
    }

    // ---- the streets of a full town, off the main lane, and how far every cell is from one ----
    void street(int x, int y, int width) {
        if (!inside(x - 1, y - 1) || !inside(x + 2, y + 2) || at(x, y) == TownGenCell::Outside) return;
        if (at(x, y) != TownGenCell::Square) main_.push_back({x, y});
        for (int o = -(width - 1) / 2; o <= width / 2; ++o) {
            if (inside(x + o, y)) lane(x + o, y);
            if (inside(x, y + o)) lane(x, y + o);
        }
    }

    void streets() {
        const TownGenJson& s = townGenAt(style_, "streets");
        const std::string kind = townGenText(s, "kind");
        if (kind.empty() || (target_ <= 0 && !townGenFlag(s, "always"))) return;
        const int every = std::max(12, townGenInt(s, "every", 22)), width = townGenInt(s, "width", 3);
        const float sway = static_cast<float>(townGenNum(s, "sway", 0.0));
        if (kind == "Branches") {
            // Off the track to both sides in turn, none of them straight.
            const std::vector<std::pair<int, int>> track = main_;
            int side = rng_.below(2) == 0 ? 1 : -1;
            for (int y = wall_.y + every * 2 / 3; y < wall_.y + wall_.h - 6; y += every / 2) {
                side = -side;
                for (const auto& [mx, my] : track) {
                    if (my != y) continue;
                    const float phase = rng_.unit() * 6.2832f, bend = sway * (0.6f + 0.8f * rng_.unit());
                    int last = my;
                    for (int x = mx; x > wall_.x + 4 && x < wall_.x + wall_.w - 5; x += side) {
                        const int now = my + static_cast<int>(std::lround(bend * (std::sin(phase + static_cast<float>(x - mx) * 0.11f) - std::sin(phase))));
                        for (int k = std::min(last, now); k <= std::max(last, now); ++k) street(x, k, width);
                        last = now;
                    }
                    break;
                }
            }
        } else if (kind == "Rings") {
            const int spokes = std::max(3, townGenInt(s, "spokes", 8));
            const float far = std::hypot(static_cast<float>(wall_.w), static_cast<float>(wall_.h)) * 0.5f;
            const auto dot = [&](float angle, float radius) {
                street(squareX_ + static_cast<int>(std::lround(std::sin(angle) * radius)), squareY_ - static_cast<int>(std::lround(std::cos(angle) * radius)), width);
            };
            for (int i = 0; i < spokes; ++i) {  // the first is the gate's
                const float a = 6.2832f * static_cast<float>(i) / static_cast<float>(spokes), phase = rng_.unit() * 6.2832f;
                for (float r = static_cast<float>(half_); i > 0 && r < far; r += 0.5f) {
                    dot(a + sway * 0.5f * std::sin(phase + r * 0.09f) / std::max(6.0f, r), r);
                }
            }
            for (float ring = static_cast<float>(half_ + every); ring < far; ring += static_cast<float>(every)) {
                const float phase = rng_.unit() * 6.2832f;
                const int dots = static_cast<int>(ring * 13.0f);
                for (int i = 0; i < dots; ++i) {
                    const float a = 6.2832f * static_cast<float>(i) / static_cast<float>(dots);
                    dot(a, ring + sway * std::sin(phase + 3.0f * a));
                }
            }
        } else {  // Cross: straight over the avenue
            for (int k = 1; k * every < wall_.h; ++k) {
                for (const int y : {squareY_ - half_ - k * every, squareY_ - half_ + k * every}) {
                    if (std::abs(y - squareY_) <= half_ + 1) continue;
                    for (int x = wall_.x + 2; x < wall_.x + wall_.w - 2; ++x) street(x, y, width);
                }
            }
        }
        std::vector<int> open;
        near_.assign(cells_.size(), -1);
        for (size_t i = 0; i < cells_.size(); ++i) {
            if (cells_[i] == TownGenCell::Lane || cells_[i] == TownGenCell::Square) {
                near_[i] = 0;
                open.push_back(static_cast<int>(i));
            }
        }
        for (size_t k = 0; k < open.size(); ++k) {
            const int x = open[k] % size_, y = open[k] / size_;
            for (const auto& [dx, dy] : {std::pair(1, 0), std::pair(-1, 0), std::pair(0, 1), std::pair(0, -1)}) {
                if (!in(x + dx, y + dy)) continue;
                int& other = near_[static_cast<size_t>((y + dy) * size_ + x + dx)];
                if (other < 0) {
                    other = near_[static_cast<size_t>(open[k])] + 1;
                    open.push_back((y + dy) * size_ + x + dx);
                }
            }
        }
    }

    // ---- buildings ----
    TownGenLot lotOf(const TownGenJson& item) {
        const TownGenJson& f = townGenAt(item, "frontage");
        const TownGenJson& d = townGenAt(item, "depth");
        int front = f.is_array() && f.size() == 2 ? between(f) : 6;
        const int depth = d.is_array() && d.size() == 2 ? between(d) : 6;
        front -= front % 2;  // roofs meet in the middle of an even number of cells
        if (townGenFlag(item, "bare")) return TownGenLot{front, depth, {}, {}, {0, 0, front, depth}};
        const auto has = [&](const TownGenJson& part) { return part.is_object() && rng_.unit() < static_cast<float>(townGenNum(part, "chance", 1.0)); };
        const TownGenJson& lean = townGenAt(item, "lean");
        const TownGenJson& yard = townGenAt(item, "yard");
        const int side = has(lean) ? std::max(3, townGenInt(lean, "deep", 3)) : 0;
        const int back = has(yard) && townGenAt(yard, "deep").is_array() ? between(townGenAt(yard, "deep")) : 0;
        const bool left = side > 0 && rng_.below(2) == 0;
        TownGenLot lot{front + side, depth + back, {left ? side : 0, 0, front, depth}, {}, {}};
        if (side > 0) lot.lean = {left ? 0 : front, 1, side, depth - 1};
        if (back > 0) lot.yard = {0, depth, front + side, back};
        return lot;
    }
    static TownGenBox boxOf(const TownGenLot& lot, char facing) { return townGenTurn({0, 0, lot.w, lot.d}, lot, facing, 0, 0); }

    // A purpose's rules by its preset's name; nothing for a building of the style's own.
    const TownGenJson& rulesOf(const std::string& preset) const { return townGenAt(townGenAt(style_, "purposes"), townPurposeOf(preset).c_str()); }

    void add(const TownGenJson& item, const TownGenLot& lot, const TownGenBox& at, char facing) {
        TownGenHouse h;
        h.preset = townGenText(item, "preset");
        const std::string id = townGenText(item, "id", "house");
        const int n = ++numbered_[h.preset];
        h.id = id + "_" + std::to_string(n);
        h.facing = facing;
        const TownGenBox yard = townGenTurn(lot.yard, lot, facing, at.x, at.y);
        if (lot.yard.w > 0) {
            fill(yard, TownGenCell::Yard);
            yards_.push_back({yard, townGenFlag(item, "bare") ? item : townGenAt(item, "yard"), facing});
        }
        if (townGenFlag(item, "bare")) {
            bare_.push_back({h.id, h.preset, yard, facing});
            return;
        }
        h.box = townGenTurn(lot.house, lot, facing, at.x, at.y);
        fill(h.box, TownGenCell::House);
        if (townGenFlag(item, "open")) {
            sheds_.push_back({h.box, item, facing});
        }
        if (lot.lean.w > 0) {
            // Open to all sides but the house's, its high side at the wall.
            TownGenHouse lean{h.id + "_lean", "tp_lean", townGenTurn(lot.lean, lot, facing, at.x, at.y), facing};
            const TownGenBox& l = lean.box;
            lean.facing = l.x >= h.box.x + h.box.w ? 'W' : l.x + l.w <= h.box.x ? 'E' : l.y >= h.box.y + h.box.h ? 'S' : 'N';
            fill(l, TownGenCell::House);
            sheds_.push_back({l, townGenAt(item, "lean"), lean.facing, true});
            leans_.push_back(std::move(lean));
        }
        const auto [sx, sy] = townGenDoorstep(h.box, facing);
        lane(sx, sy);
        houses_.push_back(std::move(h));
    }

    // The open ground between the houses is used too: allotments, paddocks, wood yards, one of each kind in turn, wherever
    // there is room for them and off the lanes. No room, none.
    void gaps(const TownGenJson& program) {
        if (!program.is_array()) return;
        std::vector<std::pair<size_t, int>> left;
        for (size_t i = 0; i < program.size(); ++i) {
            if (const int n = townGenFlag(program[i], "gap") ? townGenTier(program[i], "count", tier_, 1) : 0; n > 0) left.push_back({i, n});
        }
        while (!left.empty()) {
            for (size_t k = 0; k < left.size();) {
                if (gap(program[left[k].first]) && --left[k].second > 0) {
                    ++k;
                } else {
                    left.erase(left.begin() + static_cast<std::ptrdiff_t>(k));
                }
            }
        }
    }

    bool gap(const TownGenJson& item) {
        TownGenBox best;
        TownGenLot bestLot;
        char bestFacing = 0;
        float bestScore = -1.0e9f;
        const std::string preset = townGenText(item, "preset");
        for (int tries = 0; tries < 400; ++tries) {
            const char facing = "SENW"[rng_.below(4)];
            const TownGenLot lot = lotOf(item);
            TownGenBox b = boxOf(lot, facing);
            const int spanX = wall_.w - 2 - b.w, spanY = wall_.h - 2 - b.h;
            if (spanX <= 0 || spanY <= 0) continue;
            b.x = wall_.x + 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(spanX)));
            b.y = wall_.y + 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(spanY)));
            if (!clear(b, 1)) continue;
            const float cx = static_cast<float>(b.x) + static_cast<float>(b.w) * 0.5f, cy = static_cast<float>(b.y) + static_cast<float>(b.h) * 0.5f;
            // The larger the better, near the middle first, two of a kind not side by side.
            float score = static_cast<float>(b.w * b.h) * 0.08f - 0.2f * std::hypot(cx - static_cast<float>(squareX_), cy - static_cast<float>(squareY_));
            for (const TownGenHouse& h : bare_) {
                if (h.preset == preset) score -= 0.8f * std::max(0.0f, 24.0f - std::hypot(cx - static_cast<float>(h.box.x) - static_cast<float>(h.box.w) * 0.5f, cy - static_cast<float>(h.box.y) - static_cast<float>(h.box.h) * 0.5f));
            }
            if (score > bestScore) {
                bestScore = score;
                best = b;
                bestLot = lot;
                bestFacing = facing;
            }
        }
        if (bestFacing != 0) add(item, bestLot, best, bestFacing);
        return bestFacing != 0;
    }

    void place(const TownGenJson& item, const std::string& pattern) {
        if (pattern == "Axis" && placeAxis(item, false)) {
            return;
        }
        TownGenBox best;
        TownGenLot bestLot;
        char bestFacing = 0;
        float bestScore = -1.0e9f;
        const float wobble = static_cast<float>(townGenNum(style_, "wobble", 1.0));
        const float reach = static_cast<float>(std::min(wall_.w, wall_.h)) * 0.5f - 2.0f;
        // A second well, forge or barn goes to another part of the town.
        std::vector<std::pair<float, float>> alike;
        if (townGenText(item, "kind") != "Housing") {
            for (const std::vector<TownGenHouse>* all : {&houses_, &bare_}) {
                for (const TownGenHouse& h : *all) {
                    if (h.preset == townGenText(item, "preset")) alike.push_back({static_cast<float>(h.box.x) + static_cast<float>(h.box.w) * 0.5f, static_cast<float>(h.box.y) + static_cast<float>(h.box.h) * 0.5f});
                }
            }
        }
        // Longer only while nothing at all has fitted.
        for (int tries = 0; tries < (bestFacing == 0 ? 6000 : 420); ++tries) {
            const char facing = "SENW"[rng_.below(4)];
            const TownGenLot lot = lotOf(item);
            TownGenBox b = boxOf(lot, facing);
            const int spanX = wall_.w - 2 - b.w, spanY = wall_.h - 2 - b.h;
            if (spanX <= 0 || spanY <= 0) continue;
            b.x = wall_.x + 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(spanX)));
            b.y = wall_.y + 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(spanY)));
            const float noise = rng_.unit() * wobble;
            if (!clear(b, gap_)) continue;
            const auto [sx, sy] = townGenDoorstep(lot.house.w > 0 ? townGenTurn(lot.house, lot, facing, b.x, b.y) : b, facing);
            const float cx = static_cast<float>(b.x) + static_cast<float>(b.w) * 0.5f - static_cast<float>(squareX_);
            const float cy = static_cast<float>(b.y) + static_cast<float>(b.h) * 0.5f - static_cast<float>(squareY_);
            float score = noise;
            for (const auto& [ax, ay] : alike) {
                score -= 0.8f * std::max(0.0f, static_cast<float>(size_) * 0.3f - std::hypot(static_cast<float>(b.x) + static_cast<float>(b.w) * 0.5f - ax, static_cast<float>(b.y) + static_cast<float>(b.h) * 0.5f - ay));
            }
            if (!near_.empty()) {  // on a street, its door a step away from it
                score -= 1.5f * std::fabs(static_cast<float>(near_[static_cast<size_t>(sy * size_ + sx)]) - 2.0f);
            }
            if (filling_) {
                score -= static_cast<float>(townGenNum(item, "ring", 0.0) > 0.85 ? 0.05 : 0.35) * std::hypot(cx, cy);  // what stands at the edge stays there
            } else if (pattern == "Track") {
                float nearest = 1.0e9f;
                for (const auto& [mx, my] : main_) {
                    nearest = std::min(nearest, std::hypot(static_cast<float>(mx - sx), static_cast<float>(my - sy)));
                }
                nearest = std::min(nearest, std::fabs(std::hypot(static_cast<float>(sx - squareX_), static_cast<float>(sy - squareY_)) - static_cast<float>(half_)));
                score -= std::fabs(nearest - 3.0f - static_cast<float>(townGenNum(item, "off", 0.0)) * rng_.unit());
                if (const float along = static_cast<float>(townGenNum(item, "along", -1.0)); along >= 0.0f) {
                    const float here = (static_cast<float>(b.y - wall_.y) + static_cast<float>(b.h) * 0.5f) / static_cast<float>(wall_.h);
                    score -= std::fabs(here - along) * 30.0f;
                }
            } else {
                const float inner = static_cast<float>(half_) + static_cast<float>(std::min(b.w, b.h)) * 0.5f + 1.5f;
                const float want = inner + static_cast<float>(townGenNum(item, "ring", 0.6)) * std::max(2.0f, reach - inner);
                score -= std::fabs(std::hypot(cx, cy) - want);
                // The door looks to the fire ground, or at least not away from it.
                const float toX = static_cast<float>(squareX_ - sx), toY = static_cast<float>(squareY_ - sy);
                const float far = std::max(1.0f, std::hypot(toX, toY));
                const float look = facing == 'S' ? -toY : facing == 'N' ? toY : facing == 'E' ? toX : -toX;
                score += look / far * 6.0f;
            }
            if (score > bestScore) {
                bestScore = score;
                best = b;
                bestLot = lot;
                bestFacing = facing;
            }
        }
        if (bestFacing != 0) {
            add(item, bestLot, best, bestFacing);
        }
    }

    // A building on the avenue: the centre piece at its far end, others with their door to it, row behind row; `both`
    // puts the same one on the other side as well.
    bool placeAxis(const TownGenJson& item, bool both) {
        if (townGenFlag(item, "centre")) {
            const TownGenLot lot = lotOf(item);
            TownGenBox b = boxOf(lot, 'S');
            b.x = gateX_ - b.w / 2;
            for (b.y = squareY_ + half_ + 2; b.y + b.h < wall_.y + wall_.h - 2; ++b.y) {
                if (clear(b, 1)) {
                    add(item, lot, b, 'S');
                    return true;
                }
            }
            return false;
        }
        const int width = townGenInt(style_, "laneWidth", 6);
        const TownGenLot lot = lotOf(item);
        const TownGenBox e = boxOf(lot, 'E');
        for (int row = 0; row < (target_ > 0 ? 24 : 4); ++row) {
            // Rows by how far their fronts stand from the avenue; the second row leaves a street before it.
            const int off = width / 2 + 3 + row * (e.w + 5);
            for (int k = 0; k < wall_.h; ++k) {
                // From the square outwards, up and down the avenue in turn.
                const int y = squareY_ - e.h / 2 + (k % 2 == 0 ? 1 : -1) * ((k + 1) / 2);
                TownGenBox left{gateX_ - off - e.w + 1, y, e.w, e.h}, right{gateX_ + off, y, e.w, e.h};
                const bool l = clear(left, gap_), r = clear(right, gap_);
                if (both ? l && r : l || r) {
                    if (both || l) add(item, lot, left, 'E');
                    if (both || !l) add(item, lot, right, 'W');
                    return true;
                }
            }
        }
        return false;
    }

    // ---- paths ----
    // The cheapest way from a doorstep to the lanes and the square: straight where it can, wandering a little by the
    // style's wobble, along paths that are there already.
    void path(const TownGenHouse& h) {
        const auto [sx, sy] = townGenDoorstep(h.box, h.facing);
        const float wobble = static_cast<float>(townGenNum(style_, "wobble", 0.0));
        std::vector<float> cost(cells_.size(), 1.0e9f);
        std::vector<int> from(cells_.size(), -1);
        using Node = std::pair<float, int>;
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
        const auto index = [&](int x, int y) { return y * size_ + x; };
        cost[static_cast<size_t>(index(sx, sy))] = 0.0f;
        open.push({0.0f, index(sx, sy)});
        int goal = -1;
        while (!open.empty()) {
            const auto [c, i] = open.top();
            open.pop();
            if (c > cost[static_cast<size_t>(i)]) continue;
            const int x = i % size_, y = i / size_;
            if (joined(x, y)) {
                goal = i;
                break;
            }
            constexpr int kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; ++d) {
                const int nx = x + kDx[d], ny = y + kDy[d];
                const TownGenCell cell = at(nx, ny);
                if (!inside(nx, ny) || (cell != TownGenCell::Free && cell != TownGenCell::Lane && cell != TownGenCell::Square)) continue;
                float step = cell == TownGenCell::Free ? 1.0f : 0.5f;
                step += wobble * 0.25f * static_cast<float>(splitMix64(static_cast<uint64_t>(index(nx, ny)) * 7919ULL) >> 54) / 1024.0f;
                // Not hard along a wall when there is room.
                for (int k = 0; k < 4; ++k) {
                    if (at(nx + kDx[k], ny + kDy[k]) == TownGenCell::House) step += 0.6f;
                }
                if (c + step < cost[static_cast<size_t>(index(nx, ny))]) {
                    cost[static_cast<size_t>(index(nx, ny))] = c + step;
                    from[static_cast<size_t>(index(nx, ny))] = i;
                    open.push({c + step, index(nx, ny)});
                }
            }
        }
        for (int i = goal; i >= 0; i = from[static_cast<size_t>(i)]) {
            const int x = i % size_, y = i / size_;
            lane(x, y);
            joined_[static_cast<size_t>(i)] = 1;
            if (inside(x + 1, y)) lane(x + 1, y);
            if (inside(x, y + 1)) lane(x, y + 1);
        }
    }
    // On the main lane, the square or a path that already leads there.
    bool joined(int x, int y) {
        if (at(x, y) == TownGenCell::Square) return true;
        if (joined_.empty()) {
            joined_.assign(cells_.size(), 0);
            for (const auto& [mx, my] : main_) {
                if (in(mx, my)) joined_[static_cast<size_t>(my * size_ + mx)] = 1;
            }
        }
        return in(x, y) && joined_[static_cast<size_t>(y * size_ + x)] != 0;
    }

    // ---- what belongs to a building: sheds on posts, lean-tos, yards ----
    void lots() {
        const std::string post = townGenText(style_, "post", "TP_PostWood");
        for (const TownGenGround& s : sheds_) {
            // A post in every corner and at most four metres from the next; a lean-to needs none along the house.
            const TownGenBox& b = s.box;
            const auto steps = [](int n) {
                std::vector<int> out;
                const int gaps = std::max(1, (n - 1 + 3) / 4);
                for (int i = 0; i <= gaps; ++i) out.push_back((n - 1) * i / gaps);
                return out;
            };
            for (const int x : steps(b.w)) {
                for (const int y : steps(b.h)) {
                    const bool rim = x == 0 || y == 0 || x == b.w - 1 || y == b.h - 1;
                    const bool wall = s.lean && ((s.facing == 'W' && x == 0) || (s.facing == 'E' && x == b.w - 1) || (s.facing == 'S' && y == 0) || (s.facing == 'N' && y == b.h - 1));
                    if (rim && !wall) stand(s.lean ? post + "Low" : post, b.x + x, b.y + y, 0, {});
                }
            }
            stock(b, townGenAt(s.rules, "things"), s.facing, {});
        }
        for (const TownGenGround& y : yards_) yard(y);
    }

    void yard(const TownGenGround& s) {
        const TownGenBox& b = s.box;
        std::vector<std::pair<int, int>> keep;  // the way in
        TownGenBox inner = b;
        if (const std::string fence = townGenText(s.rules, "fence"); !fence.empty()) {
            struct Rim {
                int x, y, dx, dy;
            };
            std::vector<Rim> rim, ways;
            for (int x = b.x; x < b.x + b.w; ++x) {
                rim.push_back({x, b.y, 0, -1});
                rim.push_back({x, b.y + b.h - 1, 0, 1});
            }
            for (int y = b.y + 1; y < b.y + b.h - 1; ++y) {
                rim.push_back({b.x, y, -1, 0});
                rim.push_back({b.x + b.w - 1, y, 1, 0});
            }
            for (const Rim& r : rim) {
                const TownGenCell out = at(r.x + r.dx, r.y + r.dy);
                const bool corner = (r.x == b.x || r.x == b.x + b.w - 1) && (r.y == b.y || r.y == b.y + b.h - 1);
                if (!corner && (out == TownGenCell::Free || out == TownGenCell::Lane || out == TownGenCell::Square)) ways.push_back(r);
            }
            const Rim way = ways.empty() ? Rim{-1, -1, 0, 0} : ways[rng_.below(static_cast<uint32_t>(ways.size()))];
            // A fence of our own has a corner piece and a gate; the game's plain one links by itself and is made of wood.
            const bool own = townGenAt(townGenAt(style_, "sizes"), (fence + "Corner").c_str()).is_array();
            const std::string gate = own ? fence + "Gate" : "FenceGate";
            const std::string stuff = own ? "" : "WoodLog";
            for (const Rim& r : rim) {
                const bool west = r.x == b.x, east = r.x == b.x + b.w - 1, south = r.y == b.y, north = r.y == b.y + b.h - 1;
                const bool open = r.x == way.x && r.y == way.y;
                const bool corner = own && (west || east) && (south || north);
                const int turn = corner ? (west ? (south ? 0 : 1) : (north ? 2 : 3)) : (own || open) && r.dx != 0 ? 1 : 0;
                stand(open ? gate : corner ? fence + "Corner" : fence, r.x, r.y, turn, stuff);
            }
            if (!ways.empty()) keep.push_back({way.x - way.dx, way.y - way.dy});
            inner = {b.x + 1, b.y + 1, b.w - 2, b.h - 2};
        }
        if (townGenFlag(s.rules, "trodden")) {
            for (int y = inner.y; y < inner.y + inner.h; ++y) {
                for (int x = inner.x; x < inner.x + inner.w; ++x) paths_.push_back({x, y});
            }
        }
        const TownGenJson& crops = townGenAt(townGenAt(style_, "fields"), "crops");
        if (townGenFlag(s.rules, "garden") && (island_ || (crops.is_array() && !crops.empty())) && inner.w > 2 && inner.h > 1) {
            // A metre left free along the fence to walk round it.
            const TownGenBox bed{inner.x + 1, inner.y + (inner.h > 3 ? 1 : 0), inner.w - 2, inner.h - (inner.h > 3 ? 2 : 0)};
            if (island_) {
                // The rock has no depth of soil: greens stand in tubs and troughs with a way between.
                const std::string tub = townGenText(townGenAt(style_, "island"), "planter");
                const auto [tw, th] = sizeOf(tub);
                for (int y = bed.y; !tub.empty() && y + th <= bed.y + bed.h; y += th + 1) {
                    for (int x = bed.x; x + tw <= bed.x + bed.w; x += tw + 1) stand(tub, x, y, 0, {});
                }
            } else {
                fill(bed, TownGenCell::Field);
                fields_.push_back({bed, crops[rng_.below(static_cast<uint32_t>(crops.size()))].get<std::string>()});
            }
        }
        stock(inner, townGenAt(s.rules, "things"), s.facing, keep);
        if (townGenAt(s.rules, "animals").is_object()) pastures_.push_back({inner, townGenAt(s.rules, "animals"), s.facing});
    }

    // A few beasts in the fenced yards, one kind to a yard, until the town has the most a town of its size keeps
    // (`animalsMost`). Drawn from numbers of their own, so that they change nothing else in the plan.
    void animals() {
        Rng rng(splitMix64(seed_ ^ 0x68657264ULL), 29);
        int left = townGenTier(style_, "animalsMost", tier_, 0);
        for (size_t i = pastures_.size(); i > 1; --i) std::swap(pastures_[i - 1], pastures_[rng.below(static_cast<uint32_t>(i))]);
        for (const TownGenGround& p : pastures_) {
            const TownGenJson& kinds = townGenAt(p.rules, "kinds");
            const TownGenJson& range = townGenAt(p.rules, "count");
            if (!kinds.is_array() || kinds.empty() || !range.is_array() || range.size() != 2) continue;
            const std::string kind = kinds[rng.below(static_cast<uint32_t>(kinds.size()))].get<std::string>();
            const int least = range[0].get<int>();
            int count = std::min(left, least + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(0, range[1].get<int>() - least) + 1))));
            std::vector<std::pair<int, int>> room;
            for (int y = p.box.y; y < p.box.y + p.box.h; ++y) {
                for (int x = p.box.x; x < p.box.x + p.box.w; ++x) {
                    if (at(x, y) == TownGenCell::Yard) room.push_back({x, y});
                }
            }
            for (; count > 0 && !room.empty(); --count, --left) {
                const size_t k = rng.below(static_cast<uint32_t>(room.size()));
                animals_.push_back({{"kind", kind}, {"at", {room[k].first, room[k].second}}});
                room.erase(room.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
    }

    // Served over (`building.counter`): one stands behind it and one before it, so nothing else comes there.
    bool counter(const std::string& name) const {
        const TownGenJson& all = townGenAt(style_, "counters");
        return all.is_array() && std::find(all.begin(), all.end(), TownGenJson(name)) != all.end();
    }
    bool keepsFree(const std::string& name, int x, int y) const {
        const auto [w, h] = sizeOf(name);
        for (int i = 0; counter(name) && i < w; ++i) {
            for (const int cy : {y - 1, y + h}) {
                const TownGenCell c = at(x + i, cy);
                if (!inside(x + i, cy) || c == TownGenCell::Thing || (c == TownGenCell::House && at(x, y) != TownGenCell::House) || c == TownGenCell::Field || c == TownGenCell::Rampart ||
                    c == TownGenCell::Outside) {
                    return false;
                }
            }
        }
        return true;
    }
    void keepFree(const std::string& name, int x, int y) {
        const auto [w, h] = sizeOf(name);
        if (!counter(name)) return;
        fill(TownGenBox{x, y - 1, w, 1}, TownGenCell::Kept);
        fill(TownGenBox{x, y + h, w, 1}, TownGenCell::Kept);
    }

    void stand(const std::string& name, int x, int y, int rot, const std::string& stuff) {
        const auto [w, h] = sizeOf(name);
        fill(TownGenBox{x, y, w, h}, TownGenCell::Thing);
        keepFree(name, x, y);
        TownGenJson e = {{"thing", name}, {"at", {x, y}}, {"rot", rot}};
        if (!stuff.empty()) e["stuff"] = stuff;
        things_.push_back(std::move(e));
    }

    // Puts a list of things down in a box. `where`: "Middle", "Rim" (at its edge), "Rows" (graves, stalls: `row` cells from
    // one to the next), or anywhere. `count`: how many, one number or from and to.
    void stock(const TownGenBox& b, const TownGenJson& list, char facing, const std::vector<std::pair<int, int>>& keep) {
        const int front = facing == 'N' ? 0 : facing == 'E' ? 1 : facing == 'S' ? 2 : 3;
        for (size_t k = 0; list.is_array() && k < list.size(); ++k) {
            const TownGenJson& t = list[k];
            const TownGenJson& names = townGenAt(t, "things");
            if (!names.is_array() || names.empty()) continue;
            const TownGenJson& range = townGenAt(t, "count");
            const int count = range.is_array() && range.size() == 2 ? between(range) : townGenInt(t, "count", 1);
            const std::string where = townGenText(t, "where");
            const TownGenJson& row = townGenAt(t, "row");
            const int stepX = row.is_array() && row.size() == 2 ? row[0].get<int>() : 1, stepY = row.is_array() && row.size() == 2 ? row[1].get<int>() : 1;
            for (int n = 0; n < count; ++n) {
                const std::string name = names[rng_.below(static_cast<uint32_t>(names.size()))].get<std::string>();
                const auto [w, h] = sizeOf(name);
                std::pair<int, int> best{-1, -1};
                int bestCost = 1 << 30;
                for (int y = b.y; y + h <= b.y + b.h; ++y) {
                    for (int x = b.x; x + w <= b.x + b.w; ++x) {
                        bool free = true, beside = false;
                        for (int cy = y - 1; cy <= y + h && free; ++cy) {
                            for (int cx = x - 1; cx <= x + w && free; ++cx) {
                                const bool own = cx >= x && cy >= y && cx < x + w && cy < y + h;
                                const bool in = cx >= b.x && cy >= b.y && cx < b.x + b.w && cy < b.y + b.h;
                                const TownGenCell c = at(cx, cy);
                                if (own) {
                                    free = (c == TownGenCell::Yard || c == TownGenCell::House) && std::find(keep.begin(), keep.end(), std::pair(cx, cy)) == keep.end();
                                } else if (in && c == TownGenCell::Thing) {
                                    beside = true;
                                }
                            }
                        }
                        if (!free || !keepsFree(name, x, y)) continue;
                        const int dx = std::abs(2 * x + w - 2 * b.x - b.w), dy = std::abs(2 * y + h - 2 * b.y - b.h);
                        int cost = static_cast<int>(rng_.below(6));
                        if (where == "Middle") {
                            cost += 6 * (dx + dy);
                        } else if (where == "Rim") {
                            cost += 8 * std::min(std::min(x - b.x, b.x + b.w - x - w), std::min(y - b.y, b.y + b.h - y - h)) + (beside ? 5 : 0);
                        } else if (where == "Rows") {
                            if ((x - b.x) % stepX != 0 || (y - b.y) % stepY != 0) continue;
                            cost += 9 * (y - b.y);
                        } else {
                            cost += static_cast<int>(rng_.below(40)) + (beside ? 60 : 0);
                        }
                        if (cost < bestCost) {
                            bestCost = cost;
                            best = {x, y};
                        }
                    }
                }
                if (best.first < 0) break;
                const bool turn = w == 1 && h == 1 && !townGenFlag(t, "facing");
                stand(name, best.first, best.second, turn ? static_cast<int>(rng_.below(4)) : w == h ? front : 0, townGenText(t, "stuff"));
            }
        }
    }

    // ---- fields ----
    void fields() {
        const TownGenJson& f = townGenAt(style_, "fields");
        const TownGenJson& crops = townGenAt(f, "crops");
        const int count = townGenTier(f, "count", tier_, 0);
        const bool outside = townGenText(f, "where") == "Outside";
        if (!crops.is_array() || crops.empty() || !townGenAt(f, "w").is_array() || !townGenAt(f, "h").is_array()) return;
        for (int n = 0; n < count; ++n) {
            const std::string crop = crops[static_cast<size_t>(n) % crops.size()].get<std::string>();
            for (int tries = 0; tries < 300; ++tries) {
                TownGenBox b{0, 0, between(townGenAt(f, "w")), between(townGenAt(f, "h"))};
                const int side = static_cast<int>(rng_.below(3));  // west, north, east: the gate's side stays open
                if (side != 1 && outside) std::swap(b.w, b.h);
                if (outside) {
                    const int alongX = std::max(1, size_ - b.w - 2), alongY = std::max(1, size_ - b.h - 2);
                    b.x = side == 0 ? 1 : side == 2 ? size_ - 1 - b.w : 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(alongX)));
                    b.y = side == 1 ? size_ - 1 - b.h : 1 + static_cast<int>(rng_.below(static_cast<uint32_t>(alongY)));
                } else {
                    b.x = wall_.x + 2 + static_cast<int>(rng_.below(static_cast<uint32_t>(std::max(1, wall_.w - 4 - b.w))));
                    b.y = wall_.y + 2 + static_cast<int>(rng_.below(static_cast<uint32_t>(std::max(1, wall_.h - 4 - b.h))));
                }
                bool fits = true;
                for (int y = b.y - 1; y <= b.y + b.h && fits; ++y) {
                    for (int x = b.x - 1; x <= b.x + b.w && fits; ++x) {
                        const TownGenCell c = at(x, y);
                        const bool rim = x < b.x || y < b.y || x >= b.x + b.w || y >= b.y + b.h;
                        fits = c == TownGenCell::Free || (rim && c != TownGenCell::House && c != TownGenCell::Field);
                    }
                }
                if (!fits) continue;
                fill(b, TownGenCell::Field);
                fields_.push_back({b, crop});
                break;
            }
        }
    }

    // ---- things that stand about ----
    struct Spot {
        int x = 0, y = 0;
        int rot = -1;  // -1: any way
    };
    void things() {
        const TownGenJson& list = townGenAt(style_, "things");
        if (!list.is_array()) return;
        for (const TownGenJson& t : list) {
            const TownGenJson& names = townGenAt(t, "things");
            if (!names.is_array() || names.empty()) continue;
            const std::string where = townGenText(t, "where");
            const bool spread = where == "Yard" || where == "LaneSide";
            const int count = static_cast<int>(std::lround(townGenTier(t, "count", tier_, 1) * (spread ? many() : 1.0)));
            const int apart = townGenInt(t, "apart", 1);
            std::vector<Spot> spots = spotsFor(where, t, count);
            std::vector<Spot> used;
            for (const Spot& s : spots) {
                if (static_cast<int>(used.size()) >= count) break;
                if (std::any_of(used.begin(), used.end(), [&](const Spot& u) { return std::max(std::abs(u.x - s.x), std::abs(u.y - s.y)) < apart; })) continue;
                const std::string name = names[rng_.below(static_cast<uint32_t>(names.size()))].get<std::string>();
                if (put(name, s, where, t)) used.push_back(s);
            }
        }
    }

    std::vector<Spot> spotsFor(const std::string& where, const TownGenJson& t, int count) {
        std::vector<Spot> out;
        if (where == "SquareMiddle") {
            out.push_back({squareX_, squareY_});
        } else if (where == "Square") {
            const float radius = static_cast<float>(townGenNum(t, "radius", 0.7)) * static_cast<float>(half_);
            const float start = rng_.unit() * 6.2832f;
            for (int i = 0; i < count * 3; ++i) {
                const float a = start + 6.2832f * static_cast<float>(i % count) / static_cast<float>(count) + static_cast<float>(i / count) * 0.35f;
                out.push_back({squareX_ + static_cast<int>(std::lround(std::cos(a) * radius)), squareY_ + static_cast<int>(std::lround(std::sin(a) * radius))});
            }
        } else if (where == "SquareEdge") {
            // Mirrored pairs along the square's east and west sides.
            for (int k = 1; k < half_; k += 1) {
                for (const int sy : {1, -1}) {
                    for (const int sx : {-1, 1}) out.push_back({squareX_ + sx * (half_ - 1), squareY_ + sy * (half_ - 2 * k)});
                }
            }
        } else if (where == "Avenue") {
            const int off = townGenInt(style_, "laneWidth", 6) / 2 + 1;
            for (int y = wall_.y + 4; y < squareY_ - half_; ++y) {
                out.push_back({gateX_ - off, y});
            }
            std::vector<Spot> pairs;
            const int apart = townGenInt(t, "apart", 1);
            for (int y = wall_.y + 3 + apart / 2; y < squareY_ - half_; y += apart) {
                pairs.push_back({gateX_ - off, y});
                pairs.push_back({gateX_ + off + 1, y});
            }
            return pairs;
        } else if (where == "Gate") {
            for (int k = 0; k < 4; ++k) {
                for (const int side : {-1, 1}) out.push_back({gateX_ + side * (kTownGateWidth / 2 + 1 + k % 2 * 2), wall_.y + 2 + k});
            }
        } else if (where == "Landing") {
            // Round every landing place, one after another, so that each gets its share.
            std::vector<std::vector<Spot>> round(landings_.size());
            for (size_t i = 0; i < landings_.size(); ++i) {
                const TownGenBox& b = landings_[i];
                for (int k = 0; k < b.w; ++k) {
                    round[i].push_back({b.x + k, b.y - 1, 2});
                    round[i].push_back({b.x + k, b.y + b.h, 0});
                    round[i].push_back({b.x - 1, b.y + k, 1});
                    round[i].push_back({b.x + b.w, b.y + k, 3});
                }
                for (size_t k = round[i].size(); k > 1; --k) std::swap(round[i][k - 1], round[i][rng_.below(static_cast<uint32_t>(k))]);
            }
            for (size_t k = 0; !round.empty() && k < round[0].size(); ++k) {
                for (const std::vector<Spot>& r : round) out.push_back(r[k]);
            }
        } else if (where == "Beside") {
            // Round what stands there already (seats at a table, crates by a stall), looking at it.
            const TownGenJson& of = townGenAt(t, "of");
            for (const TownGenJson& e : things_) {
                if (!of.is_array() || std::find(of.begin(), of.end(), townGenAt(e, "thing")) == of.end()) continue;
                const TownGenJson& spot = townGenAt(e, "at");
                const std::pair<int, int> size = sizeOf(townGenText(e, "thing"));
                const int x = spot[0].get<int>(), y = spot[1].get<int>(), w = size.first, h = size.second;
                for (int i = 0; i < w; ++i) {
                    out.push_back({x + i, y - 1, 2});
                    out.push_back({x + i, y + h, 0});
                }
                for (int i = 0; i < h; ++i) {
                    out.push_back({x - 1, y + i, 1});
                    out.push_back({x + w, y + i, 3});
                }
            }
            for (size_t i = out.size(); i > 1; --i) std::swap(out[i - 1], out[rng_.below(static_cast<uint32_t>(i))]);
        } else if (where == "WallCorner") {
            for (const int d : {4, 5, 6}) {
                out.push_back({wall_.x + d, wall_.y + 1});
                out.push_back({wall_.x + wall_.w - 1 - d, wall_.y + 1});
                out.push_back({wall_.x + wall_.w - 1 - d, wall_.y + wall_.h - 2});
                out.push_back({wall_.x + d, wall_.y + wall_.h - 2});
            }
        } else {
            const TownGenCell beside = where == "LaneSide" ? TownGenCell::Lane : TownGenCell::House;
            for (int y = 0; y < size_; ++y) {
                for (int x = 0; x < size_; ++x) {
                    if (at(x, y) != TownGenCell::Free || !inside(x, y)) continue;
                    if (at(x + 1, y) == beside || at(x - 1, y) == beside || at(x, y + 1) == beside || at(x, y - 1) == beside) out.push_back({x, y});
                }
            }
            for (size_t i = out.size(); i > 1; --i) std::swap(out[i - 1], out[rng_.below(static_cast<uint32_t>(i))]);
        }
        return out;
    }

    std::pair<int, int> sizeOf(const std::string& name) const {
        const TownGenJson& own = townGenAt(townGenAt(style_, "sizes"), name.c_str());
        return own.is_array() && own.size() == 2 ? std::pair(own[0].get<int>(), own[1].get<int>()) : std::pair(1, 1);
    }

    bool put(const std::string& name, Spot s, const std::string& where, const TownGenJson& t) {
        const auto [w, h] = sizeOf(name);
        if (where == "SquareMiddle") {
            s.x -= w / 2;
            s.y -= h / 2;
        }
        const bool onSquare = where.rfind("Square", 0) == 0 || where == "Beside";
        for (int y = s.y; y < s.y + h; ++y) {
            for (int x = s.x; x < s.x + w; ++x) {
                const TownGenCell c = at(x, y);
                if (c != TownGenCell::Free && !(onSquare && c == TownGenCell::Square)) return false;
                if (!inside(x, y)) return false;
            }
        }
        if (!keepsFree(name, s.x, s.y)) return false;
        fill(TownGenBox{s.x, s.y, w, h}, TownGenCell::Thing);
        keepFree(name, s.x, s.y);
        TownGenJson e = {{"thing", name}, {"at", {s.x, s.y}}};
        // Small things turn any way; along the avenue and at the gate everything faces the visitor.
        const bool turn = w == 1 && h == 1 && where != "Avenue" && where != "SquareEdge" && where != "Gate" && where != "WallCorner";
        if (townGenFlag(t, "away")) {  // its back to the middle of the square
            const int dx = s.x - squareX_, dy = s.y - squareY_;
            s.rot = std::abs(dx) > std::abs(dy) ? (dx > 0 ? 1 : 3) : (dy > 0 ? 0 : 2);
        }
        e["rot"] = s.rot >= 0 && w == h ? s.rot : turn ? static_cast<int>(rng_.below(4)) : 0;
        if (const std::string stuff = townGenText(t, "stuff"); !stuff.empty()) e["stuff"] = stuff;
        if (townGenFlag(t, "turret")) e["turret"] = true;
        things_.push_back(std::move(e));
        return true;
    }

    std::string write() const {
        TownGenJson j = TownGenJson::object();
        j["id"] = name_;
        j["style"] = name_;
        j["tier"] = tier_;
        j["seed"] = std::to_string(seed_);
        j["size"] = {size_, size_};
        if (people_ > 0) j["people"] = people_;
        if (island_) j["island"] = static_cast<double>(size_) * 0.5;  // the round ground it needs, metres from its middle
        TownGenJson wall = {{"rect", {wall_.x, wall_.y, wall_.w, wall_.h}}, {"def", townGenText(style_, "rampart")}};
        wall["gates"] = TownGenJson::array({{{"plot", "gate"}}});
        TownGenJson towers = TownGenJson::array();
        TownGenJson stand = things_;
        const std::string tower = townGenText(style_, "tower");
        for (const TownGenBox& b : towers_) {
            towers.push_back({b.x + 1, b.y + 1});
            if (!tower.empty()) stand.push_back({{"thing", tower}, {"at", {b.x, b.y}}, {"rot", 0}});
        }
        wall["towers"] = std::move(towers);
        j["wall"] = std::move(wall);
        TownGenJson plots = TownGenJson::array();
        const int gateY = island_ ? landings_[0].y + 1 : wall_.y;  // one comes in at the first landing place
        plots.push_back({{"id", "gate"}, {"preset", "tw_gate"}, {"rect", {gateX_ - kTownGateWidth / 2, gateY, kTownGateWidth, 1}}, {"facing", "S"}});
        for (const std::vector<TownGenHouse>* all : {&houses_, &leans_}) {
            for (const TownGenHouse& h : *all) {
                plots.push_back({{"id", h.id}, {"preset", h.preset}, {"rect", {h.box.x, h.box.y, h.box.w, h.box.h}}, {"facing", std::string(1, h.facing)}});
            }
        }
        j["plots"] = std::move(plots);
        TownGenJson grounds = TownGenJson::array();
        for (const TownGenHouse& h : bare_) grounds.push_back({{"id", h.id}, {"purpose", townPurposeOf(h.preset)}, {"rect", {h.box.x, h.box.y, h.box.w, h.box.h}}});
        j["grounds"] = std::move(grounds);
        TownGenJson zones = TownGenJson::array();
        zones.push_back({{"kind", "square"}, {"rect", {squareX_ - half_, squareY_ - half_, 2 * half_ + 1, 2 * half_ + 1}}});
        for (size_t i = 0; i < landings_.size(); ++i) {
            const TownGenBox& b = landings_[i];
            zones.push_back({{"kind", "landing"}, {"name", "landing_" + std::to_string(i + 1)}, {"rect", {b.x, b.y, b.w, b.h}}});
        }
        for (const auto& [b, crop] : fields_) {
            zones.push_back({{"kind", "field"}, {"crop", crop}, {"rect", {b.x, b.y, b.w, b.h}}});
        }
        for (const TownGenHouse& h : bare_) {
            if (townGenFlag(rulesOf(h.preset), "relax")) zones.push_back({{"kind", "park"}, {"name", h.id}, {"rect", {h.box.x, h.box.y, h.box.w, h.box.h}}});
        }
        j["zones"] = std::move(zones);
        TownGenJson paths = TownGenJson::array();
        for (const auto& [x, y] : paths_) paths.push_back({x, y});
        j["paths"] = std::move(paths);
        TownGenJson square = TownGenJson::array();
        for (int y = 0; y < size_; ++y) {
            for (int x = 0; x < size_; ++x) {
                const int dx = x - squareX_, dy = y - squareY_;
                const bool in = std::abs(dx) <= half_ && std::abs(dy) <= half_ &&
                                (!townGenFlag(style_, "squareRound") || dx * dx + dy * dy <= half_ * half_ + half_ / 2);
                if (in) square.push_back({x, y});
            }
        }
        j["squareCells"] = std::move(square);
        j["things"] = std::move(stand);
        j["animals"] = animals_;
        return j.dump();
    }

    TownGenJson style_;
    uint64_t seed_ = 0;
    std::string name_;
    int tier_ = 0;
    bool again_ = false;          // not the first drawing: the largest first
    Rng rng_;
    int size_ = 0;
    int gap_ = 2;
    int half_ = 6;  // of the square
    int gateX_ = 0, squareX_ = 0, squareY_ = 0;
    bool rampart_ = false;
    bool island_ = false;
    std::vector<TownGenBox> landings_;
    TownGenBox wall_;
    std::vector<TownGenCell> cells_;
    std::vector<TownGenBox> towers_;
    std::vector<std::pair<int, int>> main_;
    std::vector<uint8_t> joined_;  // by cell
    std::vector<int> near_;       // by cell: steps to the next street; empty where a town has only its main lane
    std::vector<int> counts_;     // of each item of the program in a town of this size
    std::vector<size_t> extras_;  // items of the program, in the order a full town gets more of them
    int target_ = 0;              // houses of a full town, 0: the program's own counts
    int base_ = 0;                // the program's own
    int people_ = 0;              // most who live here, 0: as many as there are beds for
    bool filling_ = false;
    std::vector<std::pair<int, int>> paths_;
    std::vector<TownGenHouse> houses_, leans_, bare_;
    std::vector<TownGenGround> sheds_, yards_, pastures_;
    std::map<std::string, int> numbered_;  // by preset
    std::vector<std::pair<TownGenBox, std::string>> fields_;
    TownGenJson things_ = TownGenJson::array(), animals_ = TownGenJson::array();
};

}  // namespace

std::string townPurposeOf(const std::string& preset) { return preset.rfind("tp_", 0) == 0 ? preset.substr(3) : std::string(); }

std::string townStyleOf(const DefDatabase& defs, const std::string& faction) {
    const TownGenJson styles = townGenAll(defs);
    if (styles.is_object()) {
        for (const auto& [name, style] : styles.items()) {
            const TownGenJson& list = townGenAt(style, "factions");
            if (list.is_array() && std::find(list.begin(), list.end(), TownGenJson(faction)) != list.end()) {
                return name;
            }
        }
    }
    return std::string();
}

std::vector<std::string> townStyles(const DefDatabase& defs) {
    std::vector<std::string> out;
    const TownGenJson styles = townGenAll(defs);
    if (styles.is_object()) {
        for (const auto& [name, style] : styles.items()) {
            if (!townGenFlag(style, "abstract")) out.push_back(name);
        }
    }
    return out;
}

bool townInTheAir(const DefDatabase& defs, const std::string& style) {
    return !style.empty() && townGenAt(townGenStyle(townGenAll(defs), style), "island").is_object();
}

uint64_t townDebugSeed(uint64_t gameSeed) { return splitMix64(gameSeed ^ 0x746F776EULL); }

std::string townStyleJson(const DefDatabase& defs, const std::string& style) {
    const TownGenJson j = townGenWhole(defs, style);
    return j.is_object() ? j.dump() : std::string();
}

int townTiers(const DefDatabase& defs, const std::string& style) {
    const TownGenJson j = townGenStyle(townGenAll(defs), style);
    const TownGenJson& tiers = townGenAt(j, "tiers");
    return tiers.is_array() ? static_cast<int>(tiers.size()) : 0;
}

int townTierFor(const DefDatabase& defs, const std::string& style, uint64_t seed) {
    const TownGenJson j = townGenStyle(townGenAll(defs), style);
    const TownGenJson& tiers = townGenAt(j, "tiers");
    if (!tiers.is_array() || tiers.empty()) {
        return 0;
    }
    int total = 0;
    for (const TownGenJson& t : tiers) total += std::max(0, townGenInt(t, "weight", 1));
    int roll = static_cast<int>(splitMix64(seed ^ 0x74696572ULL) % static_cast<uint64_t>(std::max(1, total)));
    for (size_t i = 0; i < tiers.size(); ++i) {
        roll -= std::max(0, townGenInt(tiers[i], "weight", 1));
        if (roll < 0) return static_cast<int>(i);
    }
    return static_cast<int>(tiers.size()) - 1;
}

TownPlan planTown(const DefDatabase& defs, const std::string& style, int tier, uint64_t seed) {
    TownPlan out;
    TownGenJson j = townGenWhole(defs, style);
    if (!j.is_object() || townGenFlag(j, "abstract")) {
        return out;
    }
    // Footprints of what stands about, so that nothing is planned on top of anything else.
    TownGenJson sizes = TownGenJson::object();
    TownGenJson counters = TownGenJson::array();
    const std::function<void(const TownGenJson&)> measure = [&](const TownGenJson& e) {
        if (e.is_string()) {
            const std::string name = e.get<std::string>();
            if (const Def* def = defs.find("Things", name)) {
                sizes[name] = {std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))), std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0)))};
            }
            if (const Def* def = defs.find("Things", name); def != nullptr && def->flag("building.counter")) counters.push_back(name);
            if (defs.find("Things", name + "Corner") != nullptr) sizes[name + "Corner"] = {1, 1};  // a fence of our own
        } else if (e.is_structured()) {
            for (const TownGenJson& o : e) measure(o);
        }
    };
    measure(townGenAt(j, "things"));
    measure(townGenAt(j, "purposes"));
    measure(townGenAt(j, "island"));
    j["sizes"] = std::move(sizes);
    j["counters"] = std::move(counters);
    const TownGenJson& tiers = townGenAt(j, "tiers");
    const size_t own = static_cast<size_t>(std::max(0, tier));
    const bool counted = tiers.is_array() && own < tiers.size() && townGenInt(tiers[own], "houses", 0) > 0;
    // Now and then a yard closes in on somebody's front door: then it is drawn again from the next seed. A town with a
    // number of houses is drawn a little larger as well, until it has them all.
    std::string why;
    for (uint64_t again = 0; again < (counted ? 24u : 8u); ++again) {
        TownPlanner planner(j, style, tier, again == 0 ? seed : splitMix64(seed + again), static_cast<int>(again) * 3);
        out.layout = planner.plan();
        out.size = planner.size();
        out.island = planner.island() ? static_cast<float>(planner.size()) * 0.5f : 0.0f;
        if (planner.full() && townPlanSound(defs, out, why)) {
            break;
        }
    }
    return out;
}

bool townPlanSound(const DefDatabase& defs, const TownPlan& plan, std::string& why) {
    const TownGenJson j = TownGenJson::parse(plan.layout, nullptr, false);
    if (!j.is_object() || plan.size <= 0) {
        why = "no plan";
        return false;
    }
    const int n = plan.size;
    std::vector<std::string> taken(static_cast<size_t>(n * n));  // what blocks the cell
    std::string clash;
    const bool island = townGenAt(j, "island").is_number();
    const auto block = [&](int x, int y, const std::string& what) {
        const double cx = x + 0.5 - n * 0.5, cy = y + 0.5 - n * 0.5;
        if (x < 0 || y < 0 || x >= n || y >= n || (island && cx * cx + cy * cy > n * 0.5 * n * 0.5)) {
            clash = what + " is outside the town";
            return;
        }
        std::string& cell = taken[static_cast<size_t>(y * n + x)];
        if (!cell.empty()) clash = what + " stands on " + cell;
        cell = what;
    };
    const TownGenJson& wall = townGenAt(j, "wall");
    const TownGenJson& rect = townGenAt(wall, "rect");
    std::vector<std::pair<int, int>> steps;
    std::map<std::string, int> built;
    int gateX = 0, gateY = 0;
    const TownGenJson style = townGenWhole(defs, townGenText(j, "style"));
    std::vector<TownGenBox> covered;  // houses, sheds and grounds: none lies on another
    const auto cover = [&](const TownGenBox& b, const std::string& what) {
        for (const TownGenBox& o : covered) {
            if (b.x < o.x + o.w && o.x < b.x + b.w && b.y < o.y + o.h && o.y < b.y + b.h) clash = what + " overlaps another building";
        }
        covered.push_back(b);
    };
    for (const TownGenJson& g : townGenAt(j, "grounds")) {
        const TownGenJson& r = townGenAt(g, "rect");
        cover({r[0].get<int>(), r[1].get<int>(), r[2].get<int>(), r[3].get<int>()}, townGenText(g, "id"));
        ++built["tp_" + townGenText(g, "purpose")];
    }
    for (const TownGenJson& p : townGenAt(j, "plots")) {
        const TownGenJson& r = townGenAt(p, "rect");
        const TownGenBox b{r[0].get<int>(), r[1].get<int>(), r[2].get<int>(), r[3].get<int>()};
        const std::string id = townGenText(p, "id");
        if (id == "gate") {
            gateX = b.x + b.w / 2;
            gateY = b.y;
            continue;
        }
        const std::string preset = townGenText(p, "preset");
        ++built[preset];
        cover(b, id);
        if (townGenFlag(townGenAt(townGenAt(style, "purposes"), townPurposeOf(preset).c_str()), "open")) continue;  // its posts are things
        for (int y = b.y; y < b.y + b.h; ++y) {
            for (int x = b.x; x < b.x + b.w; ++x) block(x, y, id);
        }
        steps.push_back(townGenDoorstep(b, townGenText(p, "facing", "S")[0]));
    }
    if (!townGenText(wall, "def").empty()) {
        const int x0 = rect[0].get<int>(), y0 = rect[1].get<int>(), x1 = x0 + rect[2].get<int>() - 1, y1 = y0 + rect[3].get<int>() - 1;
        for (int x = x0; x <= x1; ++x) {
            if (std::abs(x - gateX) > kTownGateWidth / 2) block(x, y0, "the town wall");
            block(x, y1, "the town wall");
        }
        for (int y = y0 + 1; y < y1; ++y) {
            block(x0, y, "the town wall");
            block(x1, y, "the town wall");
        }
    }
    for (const TownGenJson& t : townGenAt(j, "things")) {
        const std::string name = townGenText(t, "thing");
        const Def* def = defs.find("Things", name);
        if (def == nullptr) {
            why = "no Things def " + name;
            return false;
        }
        const int w = std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))), h = std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0)));
        const TownGenJson& at = townGenAt(t, "at");
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) block(at[0].get<int>() + x, at[1].get<int>() + y, name);
        }
    }
    if (!clash.empty()) {
        why = clash;
        return false;
    }
    for (const TownGenJson& item : townGenAt(style, "program")) {
        if (!townGenFlag(item, "gap") && townGenTier(item, "count", townGenInt(j, "tier", 0), 1) > 0 && built[townGenText(item, "preset")] == 0) {
            why = "no room for " + townGenText(item, "preset");
            return false;
        }
    }
    // On foot from the gate.
    std::vector<uint8_t> seen(taken.size(), 0);
    std::vector<int> open{gateY * n + gateX};
    seen[static_cast<size_t>(open.back())] = 1;
    while (!open.empty()) {
        const int i = open.back();
        open.pop_back();
        const int x = i % n, y = i / n;
        constexpr int kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
        for (int d = 0; d < 4; ++d) {
            const int nx = x + kDx[d], ny = y + kDy[d];
            if (nx < 0 || ny < 0 || nx >= n || ny >= n) continue;
            const size_t k = static_cast<size_t>(ny * n + nx);
            if (seen[k] == 0 && taken[k].empty()) {
                seen[k] = 1;
                open.push_back(static_cast<int>(k));
            }
        }
    }
    for (const auto& [x, y] : steps) {
        if (seen[static_cast<size_t>(y * n + x)] == 0) {
            why = "a front door at " + std::to_string(x) + ", " + std::to_string(y) + " cannot be reached from the gate";
            return false;
        }
    }
    return true;
}

}  // namespace colony
