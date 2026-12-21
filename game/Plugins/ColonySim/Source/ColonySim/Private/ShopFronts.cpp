// Shop fronts, signs and street paint (docs/design/shop-fronts.md). See ShopFronts.h for the rules.

#include "ColonySim/ShopFronts.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Random.h"

#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace colony {
namespace shopfronts {

// Named (not anonymous) so Rules::Impl, declared in the header, may hold these types without -Wsubobject-linkage.
namespace sfdetail {

using SfWeights = std::vector<std::pair<std::string, float>>;

// Lowest edge of anything hanging over the pavement (projecting signs, hanging boards, lanterns, banners): people
// and pawns walk under them.
constexpr float kSfHeadroomM = 2.4f;
// Lowest front edge of an awning's valance.
constexpr float kSfAwningEdgeM = 2.15f;

struct SfTrade {
    std::string name;
    std::vector<std::string> words;
    std::string icon;
    int open = 8;
    int close = 20;
    bool cluster = false;
    bool vacant = false;
    bool civic = false;
    SfWeights fronts;
    SfWeights signs;
    std::map<std::string, float> districts;
};

struct SfStyle {
    std::string name;
    std::string mount;
    float fill[2] = {0.0f, 0.0f};
    float width[2] = {1.0f, 2.0f};
    float height[2] = {0.5f, 0.8f};
    float depth = 0.05f;
    int lines = 1;
    std::string letterCase = "upper";
    std::string light = "none";
    float flicker = 0.0f;
    float dead = 0.0f;
    float wear[2] = {0.1f, 0.5f};
    std::string background = "palette";
    bool secondary = true;
    bool vertical = false;
    bool perGlyph = false;
    bool menu = false;
    bool needsAwning = false;
    std::vector<std::string> fonts;
    std::map<std::string, float> districts;
};

struct SfFront {
    std::string name;
    float widthMin = 2.0f;
    float widthMax = 8.0f;
    bool shutter = true;
    bool glazed = false;
    bool boarded = false;
    bool arcade = false;
    float nightGrille = 0.0f;
    std::vector<std::string> materials;
    SfWeights awnings;
};

struct SfAwning {
    std::string name;
    float depth[2] = {0.0f, 0.0f};
    float drop[2] = {0.0f, 0.0f};
    bool stripes = false;
    bool none = false;
    std::string material;
    std::vector<std::string> textured;
};

struct SfPalette {
    std::string name;
    std::vector<std::string> colours;
    std::map<std::string, float> districts;
};

struct SfDistrict {
    std::string code;
    float shopShare = 0.75f;
    float closedAtNightShare = 0.6f;
    float secondarySignChance = 0.45f;
    float upperSignChance = 0.25f;
    float graffitiPer10m = 1.2f;
    float pieceChance = 0.04f;
    float buffShare = 0.15f;
    float posterPer10m = 0.8f;
    float stickerPer10m = 1.0f;
    float noticeShare = 0.1f;
    float wealth = 0.4f;
    float turfCellM = 120.0f;
    std::vector<std::string> crews;
};

struct SfPaintKind {
    std::string name;
    float weight = 1.0f;
    float reach[2] = {0.4f, 2.2f};
    float width[2] = {0.4f, 1.0f};
    float aspect[2] = {0.25f, 0.5f};
    std::vector<std::string> surfaces;
    float shutterBoost = 1.0f;
    float age[2] = {0.0f, 0.9f};
    std::vector<std::string> fonts;
    std::string text;
    std::string paint;
    std::string colours;
    bool drips = false;
    int layers[2] = {1, 1};
};

// A rectangle on the frontage's wall that paint may go on.
struct SfSurface {
    std::string name;
    float x0, x1, z0, z1;
};

std::vector<std::string> sfTexts(const Def& def, const char* path) {
    std::vector<std::string> out;
    const size_t n = def.count(path);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(def.textAt(path, i));
    }
    return out;
}

SfWeights sfWeights(const Def& def, const std::string& path) {
    SfWeights out;
    for (const std::string& key : def.keys(path.c_str())) {
        const float w = static_cast<float>(def.number((path + "." + key).c_str(), 0.0));
        out.emplace_back(key, w);
    }
    return out;
}

std::map<std::string, float> sfMap(const Def& def, const std::string& path) {
    std::map<std::string, float> out;
    for (const auto& kv : sfWeights(def, path)) {
        out[kv.first] = kv.second;
    }
    return out;
}

void sfRange(const Def& def, const char* path, float out[2]) {
    if (def.count(path) >= 2) {
        out[0] = static_cast<float>(def.numberAt(path, 0, out[0]));
        out[1] = static_cast<float>(def.numberAt(path, 1, out[1]));
    }
}

float sfLookup(const std::map<std::string, float>& m, const std::string& key, float fallback) {
    const auto it = m.find(key);
    return it == m.end() ? fallback : it->second;
}

uint64_t sfHashText(const std::string& text, uint64_t salt) {
    StateHasher h;
    h.add(salt);
    h.add(text.data(), text.size());
    return h.value();
}

// Index of a weighted pick; -1 when nothing has weight.
int sfPick(Rng& rng, const std::vector<float>& weights) {
    float total = 0.0f;
    for (float w : weights) {
        total += std::max(0.0f, w);
    }
    if (total <= 0.0f) {
        return -1;
    }
    float r = rng.unit() * total;
    for (size_t i = 0; i < weights.size(); ++i) {
        const float w = std::max(0.0f, weights[i]);
        if (r < w) {
            return static_cast<int>(i);
        }
        r -= w;
    }
    for (size_t i = weights.size(); i > 0; --i) {
        if (weights[i - 1] > 0.0f) {
            return static_cast<int>(i - 1);
        }
    }
    return -1;
}

const std::string& sfAny(Rng& rng, const std::vector<std::string>& list) {
    static const std::string empty;
    if (list.empty()) {
        return empty;
    }
    return list[rng.below(static_cast<uint32_t>(list.size()))];
}

std::string sfUpper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

void sfReplaceAll(std::string& s, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

std::vector<std::string> sfSplitWords(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ' ') {
            if (!cur.empty()) {
                out.push_back(cur);
            }
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) {
        out.push_back(cur);
    }
    return out;
}

bool sfOpenAt(int open, int close, int hour) {
    if (close <= open) {
        return false;
    }
    const int h = ((hour % 24) + 24) % 24;
    return (h >= open && h < close) || (h + 24 >= open && h + 24 < close);
}

bool sfOverlap(const Paint& a, float x, float z, float w, float h) {
    return std::fabs(a.x - x) * 2.0f < (a.w + w) && std::fabs(a.z - z) * 2.0f < (a.h + h);
}

}  // namespace sfdetail

using namespace sfdetail;

struct Rules::Impl {
    std::vector<SfTrade> trades;
    std::map<std::string, SfStyle> styles;
    std::map<std::string, SfFront> fronts;
    std::map<std::string, SfAwning> awnings;
    std::vector<SfPalette> palettes;
    std::map<std::string, SfDistrict> districts;
    std::map<std::string, SfPaintKind> paintKinds;
    std::map<std::string, std::vector<std::string>> words;
    SfWeights forms;

    const std::vector<std::string>& wordList(const std::string& name) const {
        static const std::vector<std::string> empty;
        const auto it = words.find(name);
        return it == words.end() ? empty : it->second;
    }
};

Rules::Rules() = default;
Rules::~Rules() = default;

bool Rules::load(const DefDatabase& defs) {
    impl = std::make_unique<Impl>();
    errors.clear();
    Impl& r = *impl;
    for (DefId id : defs.idsOfKind("ShopTrades")) {
        const Def& d = defs.get(id);
        SfTrade t;
        t.name = d.defName();
        t.words = sfTexts(d, "words");
        t.icon = d.text("icon");
        t.open = static_cast<int>(d.numberAt("hours", 0, 8));
        t.close = static_cast<int>(d.numberAt("hours", 1, 20));
        t.cluster = d.flag("cluster");
        t.vacant = d.flag("vacant");
        t.civic = d.flag("civic");
        t.fronts = sfWeights(d, "fronts");
        t.signs = sfWeights(d, "signs");
        t.districts = sfMap(d, "districts");
        if (t.words.empty()) {
            errors.push_back("ShopTrades " + t.name + ": no words");
        }
        r.trades.push_back(std::move(t));
    }
    for (DefId id : defs.idsOfKind("SignStyles")) {
        const Def& d = defs.get(id);
        SfStyle s;
        s.name = d.defName();
        s.mount = d.text("mount", "fascia");
        sfRange(d, "fill", s.fill);
        sfRange(d, "widthM", s.width);
        sfRange(d, "heightM", s.height);
        s.depth = static_cast<float>(d.number("depthM", 0.05));
        s.lines = static_cast<int>(d.integer("lines", 1));
        s.letterCase = d.text("letterCase", "upper");
        s.light = d.text("light", "none");
        s.flicker = static_cast<float>(d.number("flickerChance", 0.0));
        s.dead = static_cast<float>(d.number("deadLetterChance", 0.0));
        sfRange(d, "wearM", s.wear);
        s.background = d.text("background", "palette");
        s.secondary = d.flag("secondary", true);
        s.vertical = d.flag("vertical");
        s.perGlyph = d.flag("perGlyph");
        s.menu = d.flag("menu");
        s.needsAwning = d.flag("needsAwning");
        s.fonts = sfTexts(d, "fonts");
        s.districts = sfMap(d, "districts");
        r.styles[s.name] = std::move(s);
    }
    for (DefId id : defs.idsOfKind("ShopFronts")) {
        const Def& d = defs.get(id);
        const std::string part = d.text("part");
        if (part == "front") {
            SfFront f;
            f.name = d.defName();
            f.widthMin = static_cast<float>(d.numberAt("widthM", 0, 2.0));
            f.widthMax = static_cast<float>(d.numberAt("widthM", 1, 8.0));
            f.shutter = d.flag("shutter", true);
            f.glazed = d.flag("glazed");
            f.boarded = d.flag("boarded");
            f.arcade = d.flag("arcade");
            f.nightGrille = static_cast<float>(d.number("nightGrille", 0.0));
            f.materials = sfTexts(d, "materials");
            f.awnings = sfWeights(d, "awnings");
            r.fronts[f.name] = std::move(f);
        } else if (part == "awning") {
            SfAwning a;
            a.name = d.defName();
            sfRange(d, "depthM", a.depth);
            sfRange(d, "dropM", a.drop);
            a.stripes = d.flag("stripes");
            a.none = d.flag("none");
            a.material = d.text("material");
            a.textured = sfTexts(d, "textured");
            r.awnings[a.name] = std::move(a);
        } else if (part == "palette") {
            SfPalette p;
            p.name = d.defName();
            p.colours = sfTexts(d, "colours");
            p.districts = sfMap(d, "districts");
            if (p.colours.size() != 4) {
                errors.push_back("ShopFronts " + p.name + ": a palette needs 4 colours");
            }
            r.palettes.push_back(std::move(p));
        } else if (part == "district") {
            SfDistrict s;
            s.code = d.text("code");
            s.shopShare = static_cast<float>(d.number("shopShare", s.shopShare));
            s.closedAtNightShare = static_cast<float>(d.number("closedAtNightShare", s.closedAtNightShare));
            s.secondarySignChance = static_cast<float>(d.number("secondarySignChance", s.secondarySignChance));
            s.upperSignChance = static_cast<float>(d.number("upperSignChance", s.upperSignChance));
            s.graffitiPer10m = static_cast<float>(d.number("graffitiPer10m", s.graffitiPer10m));
            s.pieceChance = static_cast<float>(d.number("pieceChance", s.pieceChance));
            s.buffShare = static_cast<float>(d.number("buffShare", s.buffShare));
            s.posterPer10m = static_cast<float>(d.number("posterPer10m", s.posterPer10m));
            s.stickerPer10m = static_cast<float>(d.number("stickerPer10m", s.stickerPer10m));
            s.noticeShare = static_cast<float>(d.number("noticeShare", s.noticeShare));
            s.wealth = static_cast<float>(d.number("wealth", s.wealth));
            s.turfCellM = std::max(10.0f, static_cast<float>(d.number("turfCellM", s.turfCellM)));
            s.crews = sfTexts(d, "crews");
            if (!s.code.empty()) {
                r.districts[s.code] = std::move(s);
            }
        } else {
            errors.push_back("ShopFronts " + d.defName() + ": unknown part '" + part + "'");
        }
    }
    for (DefId id : defs.idsOfKind("Graffiti")) {
        const Def& d = defs.get(id);
        SfPaintKind k;
        k.name = d.defName();
        k.weight = static_cast<float>(d.number("weight", 1.0));
        sfRange(d, "reachM", k.reach);
        sfRange(d, "widthM", k.width);
        sfRange(d, "aspect", k.aspect);
        sfRange(d, "ageM", k.age);
        k.surfaces = sfTexts(d, "surfaces");
        k.shutterBoost = static_cast<float>(d.number("shutterBoost", 1.0));
        k.fonts = sfTexts(d, "fonts");
        k.text = d.text("text", "none");
        k.paint = d.text("paint", "marker");
        k.colours = d.text("colours", "single");
        k.drips = d.flag("drips");
        if (d.count("layers") >= 2) {
            k.layers[0] = static_cast<int>(d.numberAt("layers", 0, 1));
            k.layers[1] = static_cast<int>(d.numberAt("layers", 1, 1));
        }
        r.paintKinds[k.name] = std::move(k);
    }
    for (DefId id : defs.idsOfKind("SignWords")) {
        const Def& d = defs.get(id);
        if (d.defName() == "NameForms") {
            r.forms = sfWeights(d, "forms");
        } else {
            r.words[d.defName()] = sfTexts(d, "words");
        }
    }
    // Every trade's front, sign and the fronts' awnings must exist: a typo would silently drop a choice.
    for (const SfTrade& t : r.trades) {
        for (const auto& f : t.fronts) {
            if (!r.fronts.count(f.first)) {
                errors.push_back("ShopTrades " + t.name + ": unknown front " + f.first);
            }
        }
        for (const auto& s : t.signs) {
            if (!r.styles.count(s.first)) {
                errors.push_back("ShopTrades " + t.name + ": unknown sign style " + s.first);
            }
        }
    }
    for (const auto& f : r.fronts) {
        for (const auto& a : f.second.awnings) {
            if (!r.awnings.count(a.first)) {
                errors.push_back("ShopFronts " + f.first + ": unknown awning " + a.first);
            }
        }
    }
    if (r.trades.empty() || r.styles.empty() || r.fronts.empty() || r.palettes.empty() || r.paintKinds.empty()) {
        errors.push_back("shop front defs missing (ShopTrades, SignStyles, ShopFronts, Graffiti)");
    }
    loaded = errors.empty();
    return loaded;
}

namespace {

// Everything one dress() call shares while it walks the frontages.
struct SfContext {
    const Rules::Impl& r;
    uint64_t seed;
    int hour;
    std::set<std::string> names;
};

struct SfStreetState {
    std::vector<const ShopFront*> done;
    std::vector<std::string> mainStyles;
    std::map<std::string, int> tradeCount;
    int total = 0;
};

// Each {token} gets its own pick, so "{owner} vs {owner}" names two people.
void sfReplaceEach(std::string& s, const std::string& token, Rng& rng, const std::vector<std::string>& pool) {
    size_t pos = 0;
    while ((pos = s.find(token, pos)) != std::string::npos) {
        const std::string& w = sfAny(rng, pool);
        s.replace(pos, token.size(), w);
        pos += w.size();
    }
}

std::string sfFill(SfContext& ctx, Rng& rng, std::string text, const SfTrade* trade) {
    const Rules::Impl& r = ctx.r;
    sfReplaceEach(text, "{owner}", rng, r.wordList("Owners"));
    sfReplaceEach(text, "{adj}", rng, r.wordList("Adjectives"));
    sfReplaceEach(text, "{place}", rng, r.wordList("Places"));
    sfReplaceEach(text, "{noun}", rng, r.wordList("Nouns"));
    sfReplaceEach(text, "{local}", rng, r.wordList("LocalWords"));
    char num[8];
    std::snprintf(num, sizeof num, "%u", 1u + rng.below(99u));
    sfReplaceAll(text, "{num}", num);
    char yy[8];
    std::snprintf(yy, sizeof yy, "%02u", 1u + rng.below(48u));
    sfReplaceAll(text, "{yy}", yy);
    if (trade) {
        sfReplaceAll(text, "{word}", sfAny(rng, trade->words));
    } else {
        sfReplaceAll(text, "{word}", "Market");
    }
    return text;
}

std::string sfShopName(SfContext& ctx, Rng& rng, const SfTrade& trade) {
    std::vector<float> w;
    for (const auto& f : ctx.r.forms) {
        w.push_back(f.second);
    }
    for (int attempt = 0; attempt < 12; ++attempt) {
        const int i = sfPick(rng, w);
        std::string name = sfFill(ctx, rng, i < 0 ? std::string("{word}") : ctx.r.forms[static_cast<size_t>(i)].first, &trade);
        if (trade.vacant) {
            name = sfAny(rng, trade.words);
        }
        if (trade.vacant || ctx.names.insert(name).second) {
            return name;
        }
    }
    std::string name = sfAny(rng, trade.words) + " " + std::to_string(2 + ctx.names.size());
    ctx.names.insert(name);
    return name;
}

// The shortest strong word for a vertical or per-letter sign.
std::string sfShortWord(Rng& rng, const ShopFront& shop, const SfTrade& trade, size_t maxLen) {
    std::vector<std::string> pool;
    for (const std::string& w : sfSplitWords(shop.name)) {
        std::string clean;
        for (char c : w) {
            if (std::isalpha(static_cast<unsigned char>(c))) {
                clean += c;
            }
        }
        if (clean.size() >= 3 && clean.size() <= maxLen && clean != "The" && clean != "Sons" && clean != "Daughters") {
            pool.push_back(clean);
        }
    }
    for (const std::string& w : trade.words) {
        if (w.size() <= maxLen && w.find(' ') == std::string::npos) {
            pool.push_back(w);
        }
    }
    if (pool.empty()) {
        return trade.words.empty() ? std::string("SHOP") : trade.words.front().substr(0, maxLen);
    }
    return pool[rng.below(static_cast<uint32_t>(pool.size()))];
}

void sfSignColours(SfContext& ctx, Rng& rng, const SfStyle& style, const ShopFront& shop, Sign& s) {
    const std::vector<std::string>& c = shop.colours;
    const std::string base = c.size() > 0 ? c[0] : "#333333";
    const std::string trim = c.size() > 1 ? c[1] : "#DDDDDD";
    const std::string text = c.size() > 2 ? c[2] : "#FFFFFF";
    const std::string accent = c.size() > 3 ? c[3] : "#CC3333";
    const std::string& bgKind = style.background;
    if (bgKind == "palette" || bgKind == "cloth") {
        const uint32_t v = rng.below(3);
        if (v == 0) {
            s.bg = base;
            s.fg = text;
        } else if (v == 1) {
            s.bg = trim;
            s.fg = base;
        } else {
            s.bg = base;
            s.fg = trim;
        }
    } else if (bgKind == "dark") {
        s.bg = "#121314";
        s.fg = sfAny(rng, ctx.r.wordList("NeonColours"));
    } else if (bgKind == "brass") {
        s.bg = "#B08D57";
        s.fg = "#221C14";
    } else if (bgKind == "paper") {
        s.bg = rng.unit() < 0.6f ? "#C8281E" : "#F3E6C4";
        s.fg = s.bg == "#C8281E" ? "#1A1208" : "#B21E16";
    } else if (bgKind == "scrap") {
        s.bg = sfAny(rng, ctx.r.wordList("ScrapBoards"));
        s.fg = rng.unit() < 0.7f ? "#151515" : "#B3261E";
    } else if (bgKind == "chalk") {
        s.bg = "#1E2420";
        s.fg = "#EDEDE6";
    } else if (bgKind == "paint") {
        s.bg = rng.unit() < 0.5f ? base : "";
        s.fg = s.bg.empty() ? (rng.unit() < 0.5f ? "#F2EEE2" : trim) : text;
    } else {  // none: letters on their own (neon, raised letters, window vinyl, awning print)
        s.bg = "";
        if (style.light == "neon") {
            s.fg = sfAny(rng, ctx.r.wordList("NeonColours"));
        } else if (style.light == "halo") {
            s.fg = rng.unit() < 0.5f ? "#C9A35A" : text;
        } else {
            s.fg = rng.unit() < 0.5f ? text : accent;
        }
    }
}

// Places a sign of a style on the frontage; false when it does not fit (no awning, too narrow, one storey...).
bool sfPlaceSign(SfContext& ctx, Rng& rng, const SfStyle& style, const Frontage& f, ShopFront& shop, const SfTrade& trade,
                 const SfDistrict& dist, bool main, Sign& s) {
    const float width = f.widthM;
    const float storey = std::max(2.8f, f.groundStoreyM);
    const float fasciaTop = storey - 0.1f;
    s.style = style.name;
    s.mount = style.mount;
    s.d = style.depth;
    s.vertical = style.vertical;
    s.light = style.light;
    s.background = style.background;
    s.font = sfAny(rng, style.fonts);
    s.seed = rng.next();
    const float wealthWear = 1.25f - 0.6f * dist.wealth;
    s.wear = std::min(1.0f, rng.range(style.wear[0], style.wear[1]) * wealthWear);
    const bool upper = style.letterCase == "upper";

    auto pickW = [&]() {
        if (style.fill[1] > 0.0f) {
            return std::max(0.6f, rng.range(style.fill[0], style.fill[1]) * width);
        }
        return rng.range(style.width[0], style.width[1]);
    };
    const float h = rng.range(style.height[0], style.height[1]);
    float w = std::min(pickW(), width - 0.2f);
    if (w < 0.3f) {
        return false;
    }
    // Text first: the name on main signs, a short word or the tagline on the others.
    if (style.menu) {
        s.lines.push_back(rng.unit() < 0.5f ? "TODAY" : "MENU");
        std::vector<std::string> items = ctx.r.wordList("MenuItems");
        for (int i = 1; i < style.lines && !items.empty(); ++i) {
            const uint32_t k = rng.below(static_cast<uint32_t>(items.size()));
            s.lines.push_back(items[k]);
            items.erase(items.begin() + k);
        }
    } else if (style.vertical || style.perGlyph) {
        s.lines.push_back(sfShortWord(rng, shop, trade, style.perGlyph ? 6 : 9));
    } else if (main || rng.unit() < 0.5f) {
        s.lines.push_back(shop.name);
        if (style.lines >= 2 && !shop.tagline.empty() && rng.unit() < 0.55f) {
            s.lines.push_back(shop.tagline);
        }
    } else {
        s.lines.push_back(rng.unit() < 0.5f ? sfAny(rng, trade.words) : (shop.tagline.empty() ? sfAny(rng, trade.words) : shop.tagline));
    }
    if (upper) {
        for (std::string& line : s.lines) {
            line = sfUpper(line);
        }
    }

    const std::string& m = style.mount;
    const bool leftSide = rng.unit() < 0.5f;
    if (m == "fascia" || m == "fasciaOrGround") {
        if (m == "fasciaOrGround" && !main) {
            s.mount = "ground";
            s.w = std::min(w, 1.2f);
            s.h = h;
            s.x = leftSide ? 0.5f + s.w * 0.5f : width - 0.5f - s.w * 0.5f;
            s.z = 0.45f + h * 0.5f;
            s.out = 0.6f;
        } else {
            s.mount = "fascia";
            s.w = w;
            s.h = std::min(h, storey - 2.55f);
            s.x = width * 0.5f;
            s.z = fasciaTop - s.h * 0.5f;
            s.out = style.depth * 0.5f;
        }
    } else if (m == "fasciaStrip") {
        s.w = w;
        s.h = h;
        s.x = width * 0.5f;
        s.z = std::max(2.3f, fasciaTop - 0.95f) ;
        s.out = style.depth * 0.5f;
    } else if (m == "projecting" || m == "hanging") {
        float hh = h;
        if (m == "projecting" && style.vertical) {
            // Tall vertical boxes start above the fascia and climb the upper storeys (the concept's market lanes).
            const float room = static_cast<float>(std::max(1, f.storeys - 1)) * 3.1f;
            hh = std::min(h, room);
            if (f.storeys < 2) {
                hh = std::min(h, 1.2f);
            }
            s.z = std::max(kSfHeadroomM + hh * 0.5f, fasciaTop - 0.4f + hh * 0.5f);
        } else {
            s.z = kSfHeadroomM + 0.15f + hh * 0.5f;
        }
        s.w = std::min(w, 1.0f);
        s.h = hh;
        // Projecting signs sit at the right end of a frontage and hanging boards a little in from the left, so the
        // next shop's projecting sign never lands on top of this one.
        s.x = m == "projecting" ? width - 0.25f : std::min(width * 0.4f, 1.0f);
        s.yawDeg = 90.0f;
        s.out = 0.18f + s.w * 0.5f;
    } else if (m == "pier") {
        s.w = w;
        s.h = h;
        s.x = leftSide ? 0.05f + w * 0.5f : width - 0.05f - w * 0.5f;
        s.z = 1.55f;
        s.out = 0.01f;
    } else if (m == "wallOrWindow" || m == "window") {
        const SfFront* front = nullptr;
        const auto it = ctx.r.fronts.find(shop.front);
        if (it != ctx.r.fronts.end()) {
            front = &it->second;
        }
        const bool glazed = front && front->glazed && shop.shutter < 0.5f;
        if (glazed) {
            s.mount = "window";
            s.w = std::min(w, width * 0.45f);
            s.h = h;
            s.x = leftSide ? 0.4f + s.w * 0.5f : width - 0.4f - s.w * 0.5f;
            s.z = m == "window" ? 1.35f + h * 0.5f : 1.5f + h * 0.5f;
            s.out = -0.02f;
        } else if (m == "wallOrWindow" && f.storeys >= 2) {
            s.mount = "wall";
            s.w = std::min(w, width - 0.6f);
            s.h = h;
            s.x = width * 0.5f + rng.range(-0.25f, 0.25f) * (width - s.w);
            s.z = storey + 0.5f + h * 0.5f;
            s.out = 0.04f;
        } else {
            return false;
        }
    } else if (m == "lanterns") {
        const size_t letters = std::max<size_t>(1, s.lines.empty() ? 1 : s.lines[0].size());
        const float pitch = 0.62f;
        if (static_cast<float>(letters) * pitch > width - 0.3f) {
            return false;
        }
        s.w = w;
        s.h = h;
        s.x = width * 0.5f;
        s.z = kSfHeadroomM + 0.2f + h * 0.5f;
        s.out = 0.45f + (shop.awningDepthM > 0.0f ? shop.awningDepthM - 0.3f : 0.0f);
    } else if (m == "banner") {
        const float room = static_cast<float>(std::max(0, f.storeys - 1)) * 3.1f;
        if (room < 1.2f) {
            return false;
        }
        s.w = std::min(w, 0.8f);
        s.h = std::min(h, room - 0.3f);
        s.x = leftSide ? 0.15f + s.w * 0.5f : width - 0.15f - s.w * 0.5f;
        s.z = storey + 0.2f + s.h * 0.5f;
        s.out = 0.03f;
    } else if (m == "awning") {
        if (shop.awning.empty() || shop.awning == "None" || shop.awningDropM <= 0.0f || shop.awningMaterial == "glass") {
            return false;
        }
        s.w = std::min(w, width - 0.4f);
        s.h = h;
        s.x = width * 0.5f;
        s.z = std::max(kSfAwningEdgeM, 2.75f - shop.awningDropM) + h * 0.5f;
        s.out = shop.awningDepthM;
    } else if (m == "ground") {
        s.w = w;
        s.h = h;
        s.x = leftSide ? 0.4f + w * 0.5f : width - 0.4f - w * 0.5f;
        s.z = h * 0.5f;
        s.out = 0.7f + rng.unit() * 0.5f;
        s.yawDeg = rng.range(-20.0f, 20.0f);
    } else if (m == "wallHigh") {
        if (f.storeys < 2) {
            return false;
        }
        s.w = std::min(w, width - 0.4f);
        s.h = std::min(h, static_cast<float>(f.storeys - 1) * 3.1f - 0.4f);
        s.x = width * 0.5f;
        s.z = storey + static_cast<float>(f.storeys - 1) * 3.1f * rng.range(0.45f, 0.75f);
        s.z = std::min(s.z, storey + static_cast<float>(f.storeys - 1) * 3.1f - s.h * 0.5f - 0.2f);
        s.z = std::max(s.z, storey + 0.2f + s.h * 0.5f);
        s.out = 0.0f;
    } else {
        return false;
    }
    sfSignColours(ctx, rng, style, shop, s);
    s.flicker = rng.unit() < style.flicker ? rng.range(0.2f, 1.0f) : 0.0f;
    if (rng.unit() < style.dead && !s.lines.empty()) {
        s.deadLetters = 1 + static_cast<int>(rng.below(2));
    }
    if (s.light == "none") {
        s.lit = false;
    } else if (shop.open) {
        s.lit = true;
    } else {
        // Shut shops leave some lightboxes and neon burning; the hour makes daylight signs dark.
        const bool night = ctx.hour % 24 >= 18 || ctx.hour % 24 < 6;
        s.lit = night && (s.light == "neon" || s.light == "backlit" || s.light == "led") && rng.unit() < 0.3f;
    }
    return true;
}

// The crew whose turf a wall stands in. The turf grid is fixed by the seed, so a block keeps its crew.
std::string sfCrewAt(const SfContext& ctx, const SfDistrict& dist, float wx, float wy, int shift) {
    if (dist.crews.empty()) {
        return std::string();
    }
    const int64_t cx = static_cast<int64_t>(std::floor(wx / dist.turfCellM)) + shift;
    const int64_t cy = static_cast<int64_t>(std::floor(wy / dist.turfCellM));
    StateHasher h;
    h.add(ctx.seed);
    h.add(cx);
    h.add(cy);
    h.add(dist.code.data(), dist.code.size());
    return dist.crews[static_cast<size_t>(h.value() % dist.crews.size())];
}

// A crew's two colours and its writers are the same everywhere in the city.
std::vector<std::string> sfCrewColours(const SfContext& ctx, const std::string& crew) {
    const std::vector<std::string>& spray = ctx.r.wordList("SprayColours");
    if (spray.empty()) {
        return {"#111111", "#F4F4F0"};
    }
    const uint64_t h = sfHashText(crew, 0xC0105ULL);
    const size_t a = static_cast<size_t>(h % spray.size());
    size_t b = static_cast<size_t>((h >> 20) % spray.size());
    if (b == a) {
        b = (a + 1) % spray.size();
    }
    return {spray[a], spray[b]};
}

std::string sfCrewWriter(const SfContext& ctx, Rng& rng, const std::string& crew) {
    const std::vector<std::string>& writers = ctx.r.wordList("Writers");
    if (writers.empty()) {
        return crew;
    }
    const uint64_t h = sfHashText(crew, 0x57A1ULL) + rng.below(4u) * 0x9E3779B97F4A7C15ULL;
    return writers[static_cast<size_t>(splitMix64(h) % writers.size())];
}

void sfPaintText(SfContext& ctx, Rng& rng, const SfPaintKind& k, const std::string& crew, Paint& p) {
    const Rules::Impl& r = ctx.r;
    if (k.text == "crew") {
        p.text = crew.empty() ? sfAny(rng, r.wordList("Writers")) : crew;
    } else if (k.text == "crewOrName") {
        p.text = (!crew.empty() && rng.unit() < 0.4f) ? crew : sfCrewWriter(ctx, rng, crew.empty() ? std::string("LONE") : crew);
    } else if (k.text == "name") {
        p.text = sfAny(rng, r.wordList("Writers"));
    } else if (k.text == "crewGlyph") {
        p.text = crew.empty() ? std::string("X") : crew.substr(0, rng.unit() < 0.6f ? 1 : 2);
    } else if (k.text == "slogan") {
        p.text = sfAny(rng, r.wordList("Slogans"));
    } else if (k.text == "poster") {
        p.text = sfFill(ctx, rng, sfAny(rng, r.wordList("PosterLines")), nullptr);
    } else if (k.text == "notice") {
        p.text = sfFill(ctx, rng, sfAny(rng, r.wordList("NoticeLines")), nullptr);
    } else {
        p.text.clear();
    }
}

void sfPaintColours(SfContext& ctx, Rng& rng, const SfPaintKind& k, const std::string& crew, Paint& p) {
    const Rules::Impl& r = ctx.r;
    const std::vector<std::string> crewCols = sfCrewColours(ctx, crew.empty() ? std::string("LONE") : crew);
    if (k.colours == "crew") {
        p.colours = crewCols;
    } else if (k.colours == "fillOutline") {
        p.colours = {crewCols[0], crewCols[1], "#111111"};
        if (rng.unit() < 0.35f) {
            p.colours[0] = "#F1F1EC";  // chrome-and-black throw-ups
            p.colours[1] = "#111111";
        }
    } else if (k.colours == "pieceGradient") {
        p.colours = {crewCols[0], sfAny(rng, r.wordList("SprayColours")), crewCols[1], "#111111", "#F4F4F0"};
    } else if (k.colours == "scratch") {
        p.colours = {"#D8D8D0"};
    } else if (k.colours == "poster") {
        const std::vector<std::string>& paper = r.wordList("PaperColours");
        p.colours = {sfAny(rng, paper), "#141414", sfAny(rng, paper)};
    } else if (k.colours == "notice") {
        p.colours = {"#EFE6CF", "#1B2A4A", "#8A1F1F"};
    } else if (k.colours == "buff") {
        p.colours = {sfAny(rng, r.wordList("BuffColours"))};
    } else if (k.colours == "random") {
        p.colours = {sfAny(rng, r.wordList("SprayColours")), sfAny(rng, r.wordList("SprayColours"))};
    } else {  // single
        const float roll = rng.unit();
        p.colours = {roll < 0.45f ? crewCols[0] : (roll < 0.75f ? std::string("#111111") : sfAny(rng, r.wordList("SprayColours")))};
    }
}

bool sfSurfaceAllowed(const SfPaintKind& k, const std::string& surface) {
    if (surface == "wallHigh") {
        return k.name == "Tag" || k.name == "ThrowUp";
    }
    return std::find(k.surfaces.begin(), k.surfaces.end(), surface) != k.surfaces.end();
}

// Tries to put one paint item of kind k on the frontage. Posters, stickers and buffs may overlap; the rest may not.
bool sfPlacePaint(SfContext& ctx, Rng& rng, const SfPaintKind& k, const std::vector<SfSurface>& surfaces,
                  const std::vector<Sign>& signs, const std::string& crew, ShopFront& shop, float ageBias) {
    std::vector<float> w;
    for (const SfSurface& s : surfaces) {
        const bool ok = sfSurfaceAllowed(k, s.name) && (s.x1 - s.x0) > 0.2f;
        float weight = ok ? (s.x1 - s.x0) : 0.0f;
        if (ok && s.name == "shutter") {
            weight *= k.shutterBoost;
        }
        if (ok && s.name == "wallHigh") {
            weight *= 0.08f;  // a few high tags from the fire stairs and ledges
        }
        w.push_back(weight);
    }
    const bool mayOverlap = k.layers[1] > 1 || k.name == "Buff";
    for (int attempt = 0; attempt < 8; ++attempt) {
        const int si = sfPick(rng, w);
        if (si < 0) {
            return false;
        }
        const SfSurface& s = surfaces[static_cast<size_t>(si)];
        float pw = rng.range(k.width[0], k.width[1]);
        pw = std::min(pw, (s.x1 - s.x0) - 0.05f);
        float ph = pw * rng.range(k.aspect[0], k.aspect[1]);
        const float zLo = s.name == "wallHigh" ? s.z0 : std::max(s.z0, k.reach[0]);
        const float zHi = s.name == "wallHigh" ? s.z1 : std::min(s.z1, k.reach[1]);
        if (zHi - zLo < 0.15f) {
            continue;
        }
        ph = std::min(ph, zHi - zLo);
        if (pw < 0.15f || ph < 0.08f) {
            continue;
        }
        Paint p;
        p.kind = k.name;
        p.surface = s.name == "wallHigh" ? std::string("wall") : s.name;
        p.w = pw;
        p.h = ph;
        p.x = rng.range(s.x0 + pw * 0.5f, std::max(s.x0 + pw * 0.5f, s.x1 - pw * 0.5f));
        p.z = rng.range(zLo + ph * 0.5f, std::max(zLo + ph * 0.5f, zHi - ph * 0.5f));
        bool clash = false;
        if (!mayOverlap) {
            for (const Paint& o : shop.paint) {
                if (o.layers <= 1 && o.kind != "Buff" && sfOverlap(o, p.x, p.z, p.w, p.h)) {
                    clash = true;
                    break;
                }
            }
        }
        // Nobody paints over a lit lightbox or the brass plaque; low flat signs block paint.
        for (const Sign& sg : signs) {
            if (sg.yawDeg == 0.0f && sg.out < 0.3f && std::fabs(sg.x - p.x) * 2.0f < sg.w + p.w &&
                std::fabs(sg.z - p.z) * 2.0f < sg.h + p.h) {
                clash = true;
                break;
            }
        }
        if (clash) {
            continue;
        }
        p.font = sfAny(rng, k.fonts);
        p.paint = k.paint;
        p.crew = crew;
        p.rotDeg = k.name == "Notice" ? 0.0f : rng.range(-6.0f, 6.0f);
        p.age = std::min(1.0f, rng.range(k.age[0], k.age[1]) * ageBias);
        p.drips = k.drips || (k.paint == "bubble" && rng.unit() < 0.3f) || (k.paint == "marker" && rng.unit() < 0.12f);
        p.layers = k.layers[0] + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, k.layers[1] - k.layers[0] + 1))));
        p.seed = rng.next();
        sfPaintText(ctx, rng, k, crew, p);
        sfPaintColours(ctx, rng, k, crew, p);
        shop.paint.push_back(std::move(p));
        return true;
    }
    return false;
}

int sfCount(Rng& rng, float expected) {
    if (expected <= 0.0f) {
        return 0;
    }
    const float whole = std::floor(expected);
    return static_cast<int>(whole) + (rng.unit() < expected - whole ? 1 : 0);
}

void sfDressPaint(SfContext& ctx, Rng& rng, const Frontage& f, const SfDistrict& dist, ShopFront& shop) {
    const Rules::Impl& r = ctx.r;
    const float width = f.widthM;
    const float storey = std::max(2.8f, f.groundStoreyM);
    const bool blank = shop.trade.empty();
    const bool shut = !blank && shop.shutter >= 0.5f;
    const auto frontIt = r.fronts.find(shop.front);
    const bool glazed = frontIt != r.fronts.end() && frontIt->second.glazed;

    std::vector<SfSurface> surfaces;
    const float pier = std::min(0.45f, width * 0.12f);
    if (blank) {
        surfaces.push_back({"wall", 0.05f, width - 0.05f, 0.05f, storey - 0.1f});
    } else {
        surfaces.push_back({"pier", 0.0f, pier, 0.1f, 2.6f});
        surfaces.push_back({"pier", width - pier, width, 0.1f, 2.6f});
        const float openTop = std::min(2.75f, storey - 0.7f);
        if (shut) {
            surfaces.push_back({"shutter", pier + 0.05f, width - pier - 0.05f, 0.05f, openTop * shop.shutter});
        } else if (glazed) {
            surfaces.push_back({"glass", pier + 0.1f, width - pier - 0.1f, 0.9f, openTop - 0.1f});
        }
        if (frontIt != r.fronts.end() && frontIt->second.boarded) {
            surfaces.push_back({"shutter", pier + 0.05f, width - pier - 0.05f, 0.05f, openTop});
        }
    }
    if (f.storeys >= 2) {
        surfaces.push_back({"wallHigh", 0.2f, width - 0.2f, storey + 0.4f, storey + 1.4f});
    }

    const std::string crew = sfCrewAt(ctx, dist, f.x + width * 0.5f, f.y, 0);
    const std::string rival = sfCrewAt(ctx, dist, f.x + width * 0.5f, f.y, 1);
    const float ageBias = 1.15f - 0.4f * dist.wealth;

    // Weighted graffiti kinds (weight 0 kinds are placed by their own rules below).
    std::vector<const SfPaintKind*> kinds;
    std::vector<float> weights;
    for (const auto& kv : r.paintKinds) {
        if (kv.second.weight > 0.0f) {
            kinds.push_back(&kv.second);
            weights.push_back(kv.second.weight);
        }
    }
    float wallFactor = blank ? 1.6f : 1.0f;
    if (shut) {
        wallFactor *= 1.5f;  // shutters are the city's favourite canvas
    }
    const int nGraffiti = sfCount(rng, dist.graffitiPer10m * width / 10.0f * wallFactor);
    for (int i = 0; i < nGraffiti; ++i) {
        const int ki = sfPick(rng, weights);
        if (ki < 0) {
            break;
        }
        const SfPaintKind& k = *kinds[static_cast<size_t>(ki)];
        const std::string& who = rng.unit() < 0.15f ? rival : crew;
        if (!sfPlacePaint(ctx, rng, k, surfaces, shop.signs, who, shop, ageBias)) {
            continue;
        }
        // The Watch or the owner paints some of it over; the paint-over is a patch bigger than the tag.
        const Paint& last = shop.paint.back();
        const auto buffIt = r.paintKinds.find("Buff");
        if (buffIt != r.paintKinds.end() && last.kind != "Stencil" && rng.unit() < dist.buffShare) {
            Paint b;
            b.kind = "Buff";
            b.surface = last.surface;
            b.w = last.w * rng.range(1.1f, 1.35f);
            b.h = last.h * rng.range(1.15f, 1.6f);
            b.x = last.x + rng.range(-0.08f, 0.08f) * last.w;
            b.z = last.z + rng.range(-0.08f, 0.08f) * last.h;
            b.paint = "buff";
            b.age = rng.unit() * 0.4f;
            b.seed = rng.next();
            b.colours = {sfAny(rng, r.wordList("BuffColours"))};
            shop.paint.push_back(std::move(b));
        }
    }
    // A big piece on a long blank wall now and then.
    const auto pieceIt = r.paintKinds.find("Piece");
    if (pieceIt != r.paintKinds.end() && width >= 4.0f && rng.unit() < dist.pieceChance * (blank ? 5.0f : 0.5f)) {
        sfPlacePaint(ctx, rng, pieceIt->second, surfaces, shop.signs, crew, shop, ageBias * 0.6f);
    }
    // Posters (some of them Concord notices) and sticker clusters.
    const int nPosters = sfCount(rng, dist.posterPer10m * width / 10.0f * (shut || blank ? 1.4f : 0.8f));
    for (int i = 0; i < nPosters; ++i) {
        const bool notice = rng.unit() < dist.noticeShare;
        const auto it = r.paintKinds.find(notice ? "Notice" : "PasteUp");
        if (it != r.paintKinds.end()) {
            sfPlacePaint(ctx, rng, it->second, surfaces, shop.signs, std::string(), shop, ageBias);
        }
    }
    const int nStickers = sfCount(rng, dist.stickerPer10m * width / 10.0f);
    for (int i = 0; i < nStickers; ++i) {
        const auto it = r.paintKinds.find("Stickers");
        if (it != r.paintKinds.end()) {
            sfPlacePaint(ctx, rng, it->second, surfaces, shop.signs, crew, shop, ageBias);
        }
    }
}

// Mounts that share wall space: one sign per group per shop.
std::string sfMountGroup(const std::string& mount) {
    if (mount == "wall" || mount == "wallHigh" || mount == "banner" || mount == "wallOrWindow") {
        return "upper";
    }
    if (mount == "fascia" || mount == "fasciaOrGround") {
        return "fascia";
    }
    return mount;
}

const SfDistrict& sfDistrictFor(const Rules::Impl& r, const std::string& code) {
    static const SfDistrict fallback;
    const auto it = r.districts.find(code);
    return it == r.districts.end() ? fallback : it->second;
}

int sfPickWeighted(Rng& rng, const SfWeights& choices, const std::vector<float>& extra) {
    std::vector<float> w;
    for (size_t i = 0; i < choices.size(); ++i) {
        w.push_back(choices[i].second * (i < extra.size() ? extra[i] : 1.0f));
    }
    return sfPick(rng, w);
}

void sfDressShop(SfContext& ctx, Rng& rng, const Frontage& f, const SfDistrict& dist, SfStreetState& street, ShopFront& shop) {
    const Rules::Impl& r = ctx.r;
    // Neighbours are the last two shops on the street (a blank wall between two shops does not separate them).
    const ShopFront* prev = nullptr;
    const ShopFront* prev2 = nullptr;
    for (size_t i = street.done.size(); i > 0 && !prev2; --i) {
        const ShopFront* d = street.done[i - 1];
        if (d->trade.empty()) {
            continue;
        }
        if (!prev) {
            prev = d;
        } else {
            prev2 = d;
        }
    }

    // Trade: district weights, no repeats next door (market trades may pair once), a cap per street.
    const int cap = 1 + (street.total + 1) / 4;
    std::vector<float> tw;
    for (const SfTrade& t : r.trades) {
        float w = sfLookup(t.districts, f.district, 0.5f);
        if (prev && prev->trade == t.name && !(t.cluster && (!prev2 || prev2->trade != t.name))) {
            w = 0.0f;
        }
        if (prev2 && prev2->trade == t.name && !t.cluster) {
            w *= 0.25f;
        }
        const auto c = street.tradeCount.find(t.name);
        if (c != street.tradeCount.end() && c->second >= cap) {
            w = 0.0f;
        }
        bool fits = false;
        for (const auto& fr : t.fronts) {
            const auto it = r.fronts.find(fr.first);
            if (it != r.fronts.end() && it->second.widthMin <= f.widthM + 0.01f) {
                fits = true;
            }
        }
        tw.push_back(fits ? w : 0.0f);
    }
    const int ti = sfPick(rng, tw);
    if (ti < 0) {
        return;
    }
    const SfTrade& trade = r.trades[static_cast<size_t>(ti)];
    shop.trade = trade.name;
    street.tradeCount[trade.name] += 1;
    shop.openHour = trade.open;
    shop.closeHour = trade.close;
    // Hours wobble by up to an hour per shop so a street does not shut at once.
    if (!trade.vacant) {
        const int wobble = static_cast<int>(rng.below(3)) - 1;
        shop.openHour = std::max(0, trade.open + wobble);
        shop.closeHour = std::max(shop.openHour + 1, trade.close + static_cast<int>(rng.below(3)) - 1);
    }
    shop.open = !trade.vacant && sfOpenAt(shop.openHour, shop.closeHour, ctx.hour);
    shop.name = sfShopName(ctx, rng, trade);
    const std::vector<std::string>& tags = r.wordList("Taglines");
    if (!trade.vacant && rng.unit() < 0.55f && !tags.empty()) {
        shop.tagline = sfFill(ctx, rng, sfAny(rng, tags), &trade);
    }

    // Front: the trade's fronts that fit the width.
    std::vector<float> fit;
    for (const auto& fr : trade.fronts) {
        const auto it = r.fronts.find(fr.first);
        float k = (it != r.fronts.end() && it->second.widthMin <= f.widthM + 0.01f) ? 1.0f : 0.0f;
        if (prev && prev->front == fr.first) {
            k *= 0.35f;
        }
        fit.push_back(k);
    }
    const int fi = sfPickWeighted(rng, trade.fronts, fit);
    if (fi >= 0) {
        shop.front = trade.fronts[static_cast<size_t>(fi)].first;
    }
    const auto frontIt = r.fronts.find(shop.front);
    const SfFront* front = frontIt == r.fronts.end() ? nullptr : &frontIt->second;
    if (front && !front->materials.empty()) {
        shop.frontMaterial = sfAny(rng, front->materials);
    }
    // Shutters: up when open; when shut, most come down all the way and some stop half way.
    if (front && front->shutter) {
        if (shop.open) {
            shop.shutter = rng.unit() < 0.15f ? rng.range(0.05f, 0.25f) : 0.0f;
        } else {
            shop.shutter = rng.unit() < dist.closedAtNightShare + (trade.vacant ? 0.4f : 0.0f) ? 1.0f : rng.range(0.4f, 0.7f);
        }
    }

    // Colour scheme: differs from both neighbours.
    std::vector<float> pw;
    for (const SfPalette& p : r.palettes) {
        float w = sfLookup(p.districts, f.district, 1.0f);
        if ((prev && prev->palette == p.name) || (prev2 && prev2->palette == p.name)) {
            w = 0.0f;
        }
        pw.push_back(w);
    }
    const int pi = sfPick(rng, pw);
    if (pi >= 0) {
        shop.palette = r.palettes[static_cast<size_t>(pi)].name;
        shop.colours = r.palettes[static_cast<size_t>(pi)].colours;
    }

    // Awning.
    if (front && !front->awnings.empty()) {
        std::vector<float> aw;
        for (const auto& a : front->awnings) {
            aw.push_back(prev && prev->awning == a.first && a.first != "None" ? 0.5f : 1.0f);
        }
        const int ai = sfPickWeighted(rng, front->awnings, aw);
        shop.awning = ai >= 0 ? front->awnings[static_cast<size_t>(ai)].first : std::string("None");
        const auto awIt = r.awnings.find(shop.awning);
        if (awIt != r.awnings.end() && !awIt->second.none) {
            const SfAwning& a = awIt->second;
            shop.awningDepthM = rng.range(a.depth[0], a.depth[1]);
            shop.awningDropM = std::min(rng.range(a.drop[0], a.drop[1]), 2.75f - kSfAwningEdgeM);
            shop.awningMaterial = a.textured.empty() ? a.material : sfAny(rng, a.textured);
            if (a.material == "glass") {
                shop.awningMaterial = "glass";
            }
            const std::vector<std::string>& c = shop.colours;
            shop.awningColour = c.empty() ? std::string("#7A6A55") : c[rng.unit() < 0.7f ? 0 : 3];
            if (a.stripes && c.size() > 1) {
                shop.awningStripe = rng.unit() < 0.5f ? c[1] : std::string("#F2EEE2");
            }
            if (a.material == "plastic") {
                static const char* kTarps[] = {"#2F5DA8", "#C23B22", "#3C7A3A", "#D9A21B", "#6B6B6B", "#E8E3D3"};
                shop.awningColour = kTarps[rng.below(6)];
            }
        } else {
            shop.awning = "None";
        }
    }

    // Signs: one main sign that differs from the two before it, then a chance of a second, an upper storey sign,
    // a menu board for food and lettering on glass.
    auto styleWeight = [&](const std::string& name, float base) {
        const auto it = r.styles.find(name);
        if (it == r.styles.end()) {
            return 0.0f;
        }
        const SfStyle& st = it->second;
        if (st.needsAwning && (shop.awning.empty() || shop.awning == "None" || shop.awningMaterial == "glass")) {
            return 0.0f;
        }
        return base * sfLookup(st.districts, f.district, 1.0f);
    };
    std::vector<float> mw;
    for (const auto& s : trade.signs) {
        const auto it = r.styles.find(s.first);
        float w = styleWeight(s.first, s.second);
        if (it != r.styles.end() && (it->second.menu || it->second.mount == "window" || it->second.mount == "ground")) {
            w = 0.0f;
        }
        const size_t n = street.mainStyles.size();
        if ((n >= 1 && street.mainStyles[n - 1] == s.first) || (n >= 2 && street.mainStyles[n - 2] == s.first)) {
            w *= 0.08f;
        }
        mw.push_back(w);
    }
    std::set<std::string> used;
    for (int attempt = 0; attempt < 4; ++attempt) {
        const int mi = sfPick(rng, mw);
        if (mi < 0) {
            break;
        }
        const SfStyle& st = r.styles.at(trade.signs[static_cast<size_t>(mi)].first);
        Sign s;
        if (sfPlaceSign(ctx, rng, st, f, shop, trade, dist, true, s)) {
            shop.signs.push_back(std::move(s));
            used.insert(st.name);
            street.mainStyles.push_back(st.name);
            break;
        }
        mw[static_cast<size_t>(mi)] = 0.0f;
    }
    if (trade.vacant) {
        return;
    }
    auto addOne = [&](const std::vector<std::string>& candidates, const std::vector<float>& weightsIn) {
        std::vector<float> w = weightsIn;
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto it = r.styles.find(candidates[i]);
            if (it == r.styles.end() || used.count(candidates[i]) || !it->second.secondary) {
                w[i] = 0.0f;
            }
            // Two things on the same mount would sit on top of each other.
            for (const Sign& placed : shop.signs) {
                if (it != r.styles.end() && (sfMountGroup(placed.mount) == sfMountGroup(it->second.mount) ||
                                             (it->second.mount == "wallOrWindow" && placed.mount == "window"))) {
                    w[i] = 0.0f;
                }
            }
        }
        for (int attempt = 0; attempt < 3; ++attempt) {
            const int i = sfPick(rng, w);
            if (i < 0) {
                return;
            }
            const SfStyle& st = r.styles.at(candidates[static_cast<size_t>(i)]);
            Sign s;
            if (sfPlaceSign(ctx, rng, st, f, shop, trade, dist, false, s)) {
                used.insert(st.name);
                shop.signs.push_back(std::move(s));
                return;
            }
            w[static_cast<size_t>(i)] = 0.0f;
        }
    };
    std::vector<std::string> names;
    std::vector<float> ws;
    for (const auto& s : trade.signs) {
        names.push_back(s.first);
        ws.push_back(styleWeight(s.first, s.second));
    }
    if (rng.unit() < dist.secondarySignChance) {
        addOne(names, ws);
    }
    if (rng.unit() < dist.upperSignChance) {
        addOne({"BladeLightbox", "PaintedWall", "ClothBanner", "NeonScript"}, {2.0f, 1.0f, 1.0f, 1.0f});
    }
    for (const auto& s : trade.signs) {
        const auto it = r.styles.find(s.first);
        if (it != r.styles.end() && it->second.menu && rng.unit() < 0.75f) {
            addOne({s.first}, {1.0f});
        }
    }
    if (front && front->glazed && rng.unit() < 0.45f) {
        addOne({"WindowVinyl"}, {1.0f});
    }
}

}  // namespace

std::vector<ShopFront> dress(const std::vector<Frontage>& frontages, const Rules& rules, uint64_t seed, int hour) {
    std::vector<ShopFront> out(frontages.size());
    if (!rules.impl) {
        return out;
    }
    SfContext ctx{*rules.impl, seed, hour, {}};
    std::vector<size_t> order(frontages.size());
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const Frontage& fa = frontages[a];
        const Frontage& fb = frontages[b];
        if (fa.street != fb.street) {
            return fa.street < fb.street;
        }
        if (fa.order != fb.order) {
            return fa.order < fb.order;
        }
        return fa.id < fb.id;
    });
    std::map<std::string, SfStreetState> streets;
    for (const Frontage& f : frontages) {
        streets[f.street].total += 1;
    }
    for (size_t idx : order) {
        const Frontage& f = frontages[idx];
        ShopFront& shop = out[idx];
        shop.frontageId = f.id;
        // Each frontage has its own stream: its id, not its place in the list, decides its luck.
        Rng rng(splitMix64(seed ^ sfHashText(f.id, 0x5F0F1ULL)), 0x5F);
        const SfDistrict& dist = sfDistrictFor(ctx.r, f.district);
        SfStreetState& street = streets[f.street];
        const bool shopUse = f.use == "shop" && f.widthM >= 1.6f && rng.unit() < dist.shopShare;
        if (shopUse) {
            sfDressShop(ctx, rng, f, dist, street, shop);
        }
        if (shop.trade.empty()) {
            shop.awning = "None";
            // A blank wall may still carry an old painted advert.
            const auto it = ctx.r.styles.find("PaintedWall");
            if (it != ctx.r.styles.end() && f.storeys >= 2 && rng.unit() < 0.18f && !ctx.r.trades.empty()) {
                const SfTrade& t = ctx.r.trades[rng.below(static_cast<uint32_t>(ctx.r.trades.size()))];
                ShopFront ghost;
                ghost.name = sfShopName(ctx, rng, t);
                const SfPalette& p = ctx.r.palettes[rng.below(static_cast<uint32_t>(ctx.r.palettes.size()))];
                ghost.colours = p.colours;
                Sign s;
                if (sfPlaceSign(ctx, rng, it->second, f, ghost, t, dist, true, s)) {
                    s.wear = std::max(s.wear, 0.7f);
                    shop.signs.push_back(std::move(s));
                }
            }
        }
        sfDressPaint(ctx, rng, f, dist, shop);
        street.done.push_back(&shop);
    }
    return out;
}

bool frontagesFromJson(const std::string& text, std::vector<Frontage>& out) {
    using SfJson = nlohmann::json;
    const SfJson root = SfJson::parse(text, nullptr, false);
    if (root.is_discarded()) {
        return false;
    }
    const SfJson* list = &root;
    if (root.is_object() && root.contains("frontages")) {
        list = &root["frontages"];
    }
    if (!list->is_array()) {
        return false;
    }
    out.clear();
    for (const SfJson& j : *list) {
        if (!j.is_object()) {
            return false;
        }
        Frontage f;
        f.id = j.value("id", std::string());
        f.street = j.value("street", std::string());
        f.district = j.value("district", std::string("HA"));
        f.x = j.value("x", 0.0f);
        f.y = j.value("y", 0.0f);
        f.z = j.value("z", 0.0f);
        f.yawDeg = j.value("yawDeg", 0.0f);
        f.widthM = j.value("widthM", 6.0f);
        f.groundStoreyM = j.value("groundStoreyM", 3.6f);
        f.storeys = j.value("storeys", 3);
        f.order = j.value("order", 0);
        f.use = j.value("use", std::string("shop"));
        if (f.id.empty()) {
            return false;
        }
        out.push_back(std::move(f));
    }
    return true;
}

std::vector<Frontage> testStreet(const std::string& district, int count, uint64_t seed) {
    std::vector<Frontage> out;
    Rng rng(seed, 0x57);
    float x = 0.0f;
    for (int i = 0; i < count; ++i) {
        Frontage f;
        f.id = "test." + district + ".f" + std::to_string(i);
        f.street = "test." + district;
        f.district = district;
        f.widthM = rng.range(2.8f, 7.2f);
        f.x = x;
        f.storeys = 2 + static_cast<int>(rng.below(4));
        f.groundStoreyM = rng.range(3.4f, 3.9f);
        f.order = i;
        f.use = rng.unit() < 0.1f ? "blank" : "shop";
        x += f.widthM;
        out.push_back(std::move(f));
    }
    return out;
}

std::string toJson(const std::vector<Frontage>& frontages, const std::vector<ShopFront>& fronts, uint64_t seed, int hour) {
    using SfJson = nlohmann::ordered_json;
    SfJson root;
    root["seed"] = seed;
    root["hour"] = hour;
    SfJson list = SfJson::array();
    for (size_t i = 0; i < fronts.size() && i < frontages.size(); ++i) {
        const Frontage& f = frontages[i];
        const ShopFront& s = fronts[i];
        SfJson j;
        j["id"] = f.id;
        j["street"] = f.street;
        j["district"] = f.district;
        j["x"] = f.x;
        j["y"] = f.y;
        j["z"] = f.z;
        j["yawDeg"] = f.yawDeg;
        j["widthM"] = f.widthM;
        j["groundStoreyM"] = f.groundStoreyM;
        j["storeys"] = f.storeys;
        j["trade"] = s.trade;
        j["name"] = s.name;
        j["tagline"] = s.tagline;
        j["front"] = s.front;
        j["frontMaterial"] = s.frontMaterial;
        j["awning"] = s.awning;
        j["awningMaterial"] = s.awningMaterial;
        j["awningDepthM"] = s.awningDepthM;
        j["awningDropM"] = s.awningDropM;
        j["awningColour"] = s.awningColour;
        j["awningStripe"] = s.awningStripe;
        j["palette"] = s.palette;
        j["colours"] = s.colours;
        j["open"] = s.open;
        j["shutter"] = s.shutter;
        j["hours"] = {s.openHour, s.closeHour};
        SfJson signs = SfJson::array();
        for (const Sign& g : s.signs) {
            SfJson sj;
            sj["style"] = g.style;
            sj["mount"] = g.mount;
            sj["x"] = g.x;
            sj["z"] = g.z;
            sj["out"] = g.out;
            sj["w"] = g.w;
            sj["h"] = g.h;
            sj["d"] = g.d;
            sj["yawDeg"] = g.yawDeg;
            sj["vertical"] = g.vertical;
            sj["lines"] = g.lines;
            sj["font"] = g.font;
            sj["fg"] = g.fg;
            sj["bg"] = g.bg;
            sj["background"] = g.background;
            sj["light"] = g.light;
            sj["lit"] = g.lit;
            sj["flicker"] = g.flicker;
            sj["deadLetters"] = g.deadLetters;
            sj["wear"] = g.wear;
            sj["seed"] = g.seed;
            signs.push_back(std::move(sj));
        }
        j["signs"] = std::move(signs);
        SfJson paint = SfJson::array();
        for (const Paint& p : s.paint) {
            SfJson pj;
            pj["kind"] = p.kind;
            pj["surface"] = p.surface;
            pj["x"] = p.x;
            pj["z"] = p.z;
            pj["w"] = p.w;
            pj["h"] = p.h;
            pj["rotDeg"] = p.rotDeg;
            pj["text"] = p.text;
            pj["font"] = p.font;
            pj["colours"] = p.colours;
            pj["crew"] = p.crew;
            pj["paint"] = p.paint;
            pj["age"] = p.age;
            pj["drips"] = p.drips;
            pj["layers"] = p.layers;
            pj["seed"] = p.seed;
            paint.push_back(std::move(pj));
        }
        j["paint"] = std::move(paint);
        list.push_back(std::move(j));
    }
    root["frontages"] = std::move(list);
    return root.dump(1);
}

}  // namespace shopfronts
}  // namespace colony
