// The town brain's trade from real stock (T5), its save text and the layout reader (docs/design/town-ai.md).
#include "ColonySim/Towns.h"

#include "TownsInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The sim builds without exceptions, so the JSON library must not throw (see Replay.cpp).
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using TownJson = nlohmann::ordered_json;

constexpr const char* kTownSaveFormat = "rim3d-towns";
constexpr int64_t kTownSaveVersion = 1;

int64_t townInt(const TownJson& j, const char* key, int64_t fallback = 0) {
    auto it = j.find(key);
    if (it == j.end()) return fallback;
    if (it->is_number_integer() || it->is_number_unsigned()) return it->get<int64_t>();
    if (it->is_number_float()) return static_cast<int64_t>(it->get<double>());
    return fallback;
}
uint64_t townU64(const TownJson& j, const char* key) {
    auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        return std::strtoull(it->get<std::string>().c_str(), nullptr, 10);  // 64-bit values are kept as text so no reader rounds them
    }
    return 0;
}
double townNum(const TownJson& j, const char* key, double fallback = 0.0) {
    auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<double>() : fallback;
}
bool townBool(const TownJson& j, const char* key, bool fallback = false) {
    auto it = j.find(key);
    return it != j.end() && it->is_boolean() ? it->get<bool>() : fallback;
}
std::string townStr(const TownJson& j, const char* key) {
    auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}
const TownJson& townArr(const TownJson& j, const char* key) {
    static const TownJson empty = TownJson::array();
    auto it = j.find(key);
    return it != j.end() && it->is_array() ? *it : empty;
}
TownJson townCounts(const std::map<std::string, int>& m) {
    TownJson out = TownJson::object();
    for (const auto& [k, v] : m) out[k] = v;
    return out;
}
std::map<std::string, int> townReadCounts(const TownJson& j, const char* key) {
    std::map<std::string, int> out;
    auto it = j.find(key);
    if (it == j.end() || !it->is_object()) return out;
    for (auto e = it->begin(); e != it->end(); ++e) {
        if (e.value().is_number_integer()) out[e.key()] = e.value().get<int>();
    }
    return out;
}

}  // namespace

// T5 ---------------------------------------------------------------------------------------------------------------

int TownBrain::buyPrice(const std::string& thing) const {
    const double value = items_->get(thing).marketValue;
    return value <= 0.0 ? 0 : std::max(1, static_cast<int>(std::ceil(value * rules_.townSellsAt - 1e-9)));
}

int TownBrain::sellPrice(const std::string& thing) const {
    const double value = items_->get(thing).marketValue;
    return std::max(0, static_cast<int>(std::floor(value * rules_.townBuysAt + 1e-9)));
}

std::vector<TownOffer> TownBrain::offers(uint32_t townId) const {
    std::vector<TownOffer> out;
    const Town* t = town(townId);
    if (t == nullptr || t->hostile || t->ruined) {
        return out;
    }
    const std::map<std::string, int> want = wants(townId);
    for (const auto& [thing, n] : t->stock) {
        if (thing == "Silver") continue;
        int spare = n - keepOf(*t, thing);
        auto w = want.find(thing);
        if (w != want.end()) spare = 0;
        const int price = buyPrice(thing);
        if (spare > 0 && price > 0) {
            out.push_back(TownOffer{thing, spare, price});
        }
    }
    return out;
}

std::map<std::string, int> TownBrain::wants(uint32_t townId) const {
    std::map<std::string, int> out;
    const Town* t = town(townId);
    if (t == nullptr || t->ruined) {
        return out;
    }
    for (const TownOrder& o : t->orders) {
        const int short_ = o.keep - t->count(o.thing);
        if (short_ <= 0) continue;
        if (o.recipe.empty()) {
            out[o.thing] = std::max(out[o.thing], short_);
            continue;
        }
        if (canCraft(*t, o.recipe)) continue;
        // Short of ingredients: the named items for the runs it lacks.
        const TownRecipe& r = recipes_->get(o.recipe);
        int perRun = 1;
        for (const auto& [thing, n] : r.products) perRun = std::max(1, n);
        const int runs = (short_ + perRun - 1) / perRun;
        for (const TownIngredient& ing : r.ingredients) {
            if (ing.items.empty() || ing.count <= 0) continue;
            const std::string& item = ing.items.front();
            const int lack = ing.count * runs - t->count(item);
            if (lack > 0) out[item] = std::max(out[item], lack);
        }
    }
    for (const TownSite& s : t->sites) {
        if (!s.destroyed || s.materialsIn) continue;
        auto p = rules_.presets.find(s.preset);
        if (p == rules_.presets.end()) continue;
        for (const auto& [thing, n] : p->second.buildCost) {
            const int lack = n - t->count(thing);
            if (lack > 0) out[thing] = std::max(out[thing], lack);
        }
    }
    for (const auto& [thing, n] : t->needs) {
        out[thing] = std::max(out[thing], n);  // what its builders wait for
    }
    return out;
}

int TownBrain::buyFromTown(uint32_t townId, const std::string& thing, int count, int& silver) {
    Town* t = town(townId);
    if (t == nullptr || count <= 0) return 0;
    int spare = 0;
    for (const TownOffer& o : offers(townId)) {
        if (o.thing == thing) spare = o.count;
    }
    const int price = buyPrice(thing);
    if (price <= 0) return 0;
    const int n = std::min({count, spare, silver / price});
    if (n <= 0) return 0;
    takeStock(townId, thing, n);
    t->stock["Silver"] += n * price;
    silver -= n * price;
    return n;
}

int TownBrain::sellToTown(uint32_t townId, const std::string& thing, int count, int& silver) {
    Town* t = town(townId);
    if (t == nullptr || t->hostile || t->ruined || count <= 0 || thing == "Silver") return 0;
    const int price = sellPrice(thing);
    if (price <= 0) return 0;
    const int n = std::min(count, t->count("Silver") / price);
    if (n <= 0) return 0;
    takeStock(townId, "Silver", n * price);
    t->stock[thing] += n;
    silver += n * price;
    return n;
}

// Save -------------------------------------------------------------------------------------------------------------

std::string TownBrain::saveText() const {
    TownJson root = TownJson::object();
    root["format"] = kTownSaveFormat;
    root["version"] = kTownSaveVersion;
    TownJson owned = TownJson::array();
    for (const auto& [thing, townId] : owned_) {
        owned.push_back(TownJson::array({std::to_string(thing), townId}));
    }
    root["owned"] = std::move(owned);
    TownJson list = TownJson::array();
    for (const Town& t : towns_) {
        TownJson j = TownJson::object();
        j["id"] = t.id;
        j["name"] = t.name;
        j["faction"] = t.faction;
        j["template"] = t.templateId;
        j["live"] = t.live;
        j["alarm"] = t.alarm == TownAlarm::Alarm;
        if (t.startledUntil >= 0) {
            j["startled"] = t.startledUntil;
        }
        j["quietHours"] = t.quietHours;
        j["hostile"] = t.hostile;
        j["ruined"] = t.ruined;
        j["hour"] = t.hour;
        j["nextArrivalHour"] = t.nextArrivalHour;
        j["fullHours"] = t.fullHours;
        j["rngState"] = std::to_string(t.rngState);
        j["rngInc"] = std::to_string(t.rngInc);
        j["onMap"] = t.onMap;
        j["mapX"] = t.mapX;
        j["mapY"] = t.mapY;
        if (t.mapLevel != 0) j["mapLevel"] = t.mapLevel;
        j["mapW"] = t.mapW;
        j["mapH"] = t.mapH;
        j["visit"] = t.visit;
        if (!t.style.empty()) {
            j["style"] = t.style;
            j["styleSeed"] = std::to_string(t.styleSeed);
            j["styleWall"] = {t.wallX, t.wallY, t.wallW, t.wallH};
        }
        j["offered"] = townCounts(t.offered);
        j["offeredSilver"] = t.offeredSilver;
        j["nextResident"] = t.nextResident;
        j["nextSite"] = t.nextSite;
        j["stock"] = townCounts(t.stock);
        j["needs"] = townCounts(t.needs);
        j["emptySince"] = t.emptySince;
        j["asleepSince"] = t.asleepSince;
        TownJson lost = TownJson::array();
        for (const TownLost& l : t.lost) {
            lost.push_back(TownJson::array({l.thing, l.stuff, l.x, l.y, l.rotation, l.gun, l.level}));
        }
        j["lost"] = std::move(lost);
        TownJson orders = TownJson::array();
        for (const TownOrder& o : t.orders) {
            orders.push_back({{"thing", o.thing}, {"keep", o.keep}, {"recipe", o.recipe}, {"at", townSiteKindName(o.at)}, {"preset", o.preset}});
        }
        j["orders"] = std::move(orders);
        TownJson sites = TownJson::array();
        for (const TownSite& s : t.sites) {
            TownJson e = {{"id", s.id},       {"plot", s.plot},       {"preset", s.preset},
                          {"kind", townSiteKindName(s.kind)},         {"rect", {s.x, s.y, s.w, s.h}}, {"facing", s.facing},
                          {"beds", s.beds},   {"guardPosts", s.guardPosts}, {"hp", s.hp},
                          {"destroyed", s.destroyed}, {"burning", s.burning}, {"buildLeft", s.buildLeft},
                          {"materialsIn", s.materialsIn}, {"plant", s.plant}, {"cells", s.cells},
                          {"fertility", s.fertility}};
            TownJson crops = TownJson::array();
            for (const TownCrop& c : s.crops) crops.push_back(TownJson::array({c.cells, c.growth}));
            e["crops"] = std::move(crops);
            e["loose"] = townCounts(s.loose);
            sites.push_back(std::move(e));
        }
        j["sites"] = std::move(sites);
        TownJson people = TownJson::array();
        for (const TownResident& r : t.residents) {
            TownJson skills = TownJson::array();
            for (int s : r.skills) skills.push_back(s);
            people.push_back({{"id", r.id},
                              {"pawn", std::to_string(r.pawn)},
                              {"role", townRoleName(r.role)},
                              {"skills", std::move(skills)},
                              {"food", r.food},
                              {"rest", r.rest},
                              {"joy", r.joy},
                              {"malnutrition", r.malnutrition},
                              {"injury", r.injury},
                              {"tended", r.tended},
                              {"alive", r.alive},
                              {"background", r.background},
                              {"bed", r.bed},
                              {"shift", r.shift},
                              {"activity", townActivityName(r.now.activity)},
                              {"task", townTaskName(r.now.task)},
                              {"site", r.now.site},
                              {"thing", r.now.thing},
                              {"post", r.now.post},
                              {"progress", r.progress},
                              {"shownActivity", townActivityName(r.shownActivity)},
                              {"shownSite", r.shownSite}});
        }
        j["residents"] = std::move(people);
        list.push_back(std::move(j));
    }
    root["towns"] = std::move(list);
    return root.dump(1);
}

bool TownBrain::loadText(const std::string& text, std::string& error) {
    const TownJson root = TownJson::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object() || townStr(root, "format") != kTownSaveFormat) {
        error = "not a towns save";
        return false;
    }
    if (townInt(root, "version") > kTownSaveVersion) {
        error = "towns save is from a newer game";
        return false;
    }
    std::vector<Town> loaded;
    std::map<uint64_t, uint32_t> owned;
    for (const TownJson& o : townArr(root, "owned")) {
        if (o.is_array() && o.size() == 2 && o[0].is_string() && o[1].is_number_integer()) {
            owned[std::strtoull(o[0].get<std::string>().c_str(), nullptr, 10)] = o[1].get<uint32_t>();
        }
    }
    for (const TownJson& j : townArr(root, "towns")) {
        if (!j.is_object()) continue;
        Town t;
        t.id = static_cast<uint32_t>(townInt(j, "id"));
        t.name = townStr(j, "name");
        t.faction = townStr(j, "faction");
        t.templateId = townStr(j, "template");
        t.live = townBool(j, "live");
        t.alarm = townBool(j, "alarm") ? TownAlarm::Alarm : TownAlarm::Calm;
        t.startledUntil = j.contains("startled") ? townInt(j, "startled") : -1;
        t.quietHours = townNum(j, "quietHours");
        t.hostile = townBool(j, "hostile");
        t.ruined = townBool(j, "ruined");
        t.hour = townInt(j, "hour");
        t.nextArrivalHour = townNum(j, "nextArrivalHour");
        t.fullHours = townNum(j, "fullHours");
        t.rngState = townU64(j, "rngState");
        t.rngInc = townU64(j, "rngInc");
        t.onMap = townBool(j, "onMap");
        t.mapX = static_cast<int>(townInt(j, "mapX"));
        t.mapY = static_cast<int>(townInt(j, "mapY"));
        t.mapLevel = static_cast<int>(townInt(j, "mapLevel"));
        t.mapW = static_cast<int>(townInt(j, "mapW"));
        t.mapH = static_cast<int>(townInt(j, "mapH"));
        t.visit = static_cast<uint32_t>(townInt(j, "visit"));
        t.style = townStr(j, "style");
        t.styleSeed = townU64(j, "styleSeed");
        if (const TownJson& w = townArr(j, "styleWall"); w.size() == 4 && w[0].is_number() && w[1].is_number() && w[2].is_number() && w[3].is_number()) {
            t.wallX = w[0].get<int>();
            t.wallY = w[1].get<int>();
            t.wallW = w[2].get<int>();
            t.wallH = w[3].get<int>();
        }
        t.offered = townReadCounts(j, "offered");
        t.offeredSilver = static_cast<int>(townInt(j, "offeredSilver"));
        t.nextResident = static_cast<uint32_t>(townInt(j, "nextResident", 1));
        t.nextSite = static_cast<uint32_t>(townInt(j, "nextSite", 1));
        t.stock = townReadCounts(j, "stock");
        t.needs = townReadCounts(j, "needs");
        t.emptySince = townInt(j, "emptySince", -1);
        t.asleepSince = townInt(j, "asleepSince", -1);
        for (const TownJson& l : townArr(j, "lost")) {
            if (l.is_array() && (l.size() == 6 || (l.size() == 7 && l[6].is_number_integer())) && l[0].is_string() && l[1].is_string() && l[2].is_number_integer() && l[3].is_number_integer() &&
                l[4].is_number_integer() && l[5].is_boolean()) {
                t.lost.push_back(TownLost{l[0].get<std::string>(), l[1].get<std::string>(), l[2].get<int>(), l[3].get<int>(), l[4].get<int>(),
                                          l[5].get<bool>(), l.size() == 7 ? l[6].get<int>() : t.mapLevel});
            }
        }
        for (const TownJson& o : townArr(j, "orders")) {
            if (!o.is_object()) continue;
            TownOrder order;
            order.thing = townStr(o, "thing");
            order.keep = static_cast<int>(townInt(o, "keep"));
            order.recipe = townStr(o, "recipe");
            townSiteKindFromName(townStr(o, "at"), order.at);
            order.preset = townStr(o, "preset");
            t.orders.push_back(std::move(order));
        }
        for (const TownJson& e : townArr(j, "sites")) {
            if (!e.is_object()) continue;
            TownSite s;
            s.id = static_cast<uint32_t>(townInt(e, "id"));
            s.plot = townStr(e, "plot");
            s.preset = townStr(e, "preset");
            townSiteKindFromName(townStr(e, "kind"), s.kind);
            const TownJson& rect = townArr(e, "rect");
            if (rect.size() == 4 && rect[0].is_number_integer() && rect[1].is_number_integer() &&
                rect[2].is_number_integer() && rect[3].is_number_integer()) {
                s.x = rect[0].get<int>();
                s.y = rect[1].get<int>();
                s.w = rect[2].get<int>();
                s.h = rect[3].get<int>();
            }
            s.facing = townStr(e, "facing");
            s.beds = static_cast<int>(townInt(e, "beds"));
            s.guardPosts = static_cast<int>(townInt(e, "guardPosts"));
            s.hp = static_cast<float>(townNum(e, "hp", 1.0));
            s.destroyed = townBool(e, "destroyed");
            s.burning = townBool(e, "burning");
            s.buildLeft = static_cast<float>(townNum(e, "buildLeft"));
            s.materialsIn = townBool(e, "materialsIn");
            s.plant = townStr(e, "plant");
            s.cells = static_cast<int>(townInt(e, "cells"));
            s.fertility = townNum(e, "fertility", 1.0);
            for (const TownJson& c : townArr(e, "crops")) {
                if (c.is_array() && c.size() == 2 && c[0].is_number_integer() && c[1].is_number()) {
                    s.crops.push_back(TownCrop{c[0].get<int>(), c[1].get<double>()});
                }
            }
            s.loose = townReadCounts(e, "loose");
            t.sites.push_back(std::move(s));
        }
        for (const TownJson& p : townArr(j, "residents")) {
            if (!p.is_object()) continue;
            TownResident r;
            r.id = static_cast<uint32_t>(townInt(p, "id"));
            r.pawn = townU64(p, "pawn");
            townRoleFromName(townStr(p, "role"), r.role);
            const TownJson& skills = townArr(p, "skills");
            for (size_t i = 0; i < r.skills.size() && i < skills.size(); ++i) {
                if (skills[i].is_number_integer()) r.skills[i] = skills[i].get<int>();
            }
            r.food = static_cast<float>(townNum(p, "food"));
            r.rest = static_cast<float>(townNum(p, "rest"));
            r.joy = static_cast<float>(townNum(p, "joy"));
            r.malnutrition = static_cast<float>(townNum(p, "malnutrition"));
            r.injury = static_cast<float>(townNum(p, "injury"));
            r.tended = townBool(p, "tended", true);
            r.alive = townBool(p, "alive", true);
            r.background = townBool(p, "background");
            r.bed = static_cast<uint32_t>(townInt(p, "bed"));
            r.shift = static_cast<int>(townInt(p, "shift"));
            const std::string activity = townStr(p, "activity");
            for (int a = 0; a <= static_cast<int>(TownActivity::Dead); ++a) {
                if (activity == townActivityName(static_cast<TownActivity>(a))) r.now.activity = static_cast<TownActivity>(a);
            }
            townTaskFromName(townStr(p, "task"), r.now.task);
            r.now.site = static_cast<uint32_t>(townInt(p, "site"));
            r.now.thing = townStr(p, "thing");
            r.now.post = static_cast<int>(townInt(p, "post", -1));
            r.progress = townNum(p, "progress");
            const std::string shown = townStr(p, "shownActivity");
            for (int a = 0; a <= static_cast<int>(TownActivity::Dead); ++a) {
                if (shown == townActivityName(static_cast<TownActivity>(a))) r.shownActivity = static_cast<TownActivity>(a);
            }
            r.shownSite = static_cast<uint32_t>(townInt(p, "shownSite"));
            t.residents.push_back(std::move(r));
        }
        buildPosts(t);
        loaded.push_back(std::move(t));
    }
    towns_ = std::move(loaded);
    owned_ = std::move(owned);
    return true;
}

// Layout -----------------------------------------------------------------------------------------------------------

TownSpec TownBrain::specFromLayout(const std::string& layoutText, uint64_t seed, std::string& error) const {
    TownSpec spec;
    spec.seed = seed;
    const TownJson root = TownJson::parse(layoutText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "layout is not JSON";
        return spec;
    }
    spec.templateId = townStr(root, "id");
    spec.name = spec.templateId;
    if (const auto people = root.find("people"); people != root.end() && people->is_number()) {
        spec.people = std::max(0, people->get<int>());
    }
    auto rectOf = [](const TownJson& j, TownSite& s) {
        auto it = j.find("rect");
        if (it == j.end() || !it->is_array() || it->size() != 4) return false;
        for (size_t i = 0; i < 4; ++i) {
            if (!(*it)[i].is_number()) return false;
        }
        s.x = (*it)[0].get<int>();
        s.y = (*it)[1].get<int>();
        s.w = std::max(1, (*it)[2].get<int>());
        s.h = std::max(1, (*it)[3].get<int>());
        return true;
    };
    for (const TownJson& p : townArr(root, "plots")) {
        if (!p.is_object()) continue;
        TownSite s;
        s.plot = townStr(p, "id");
        s.preset = townStr(p, "preset");
        s.facing = townStr(p, "facing");
        if (!rectOf(p, s)) continue;
        auto info = rules_.presets.find(s.preset);
        if (info == rules_.presets.end()) {
            error += "unknown preset " + s.preset + " on plot " + s.plot + "; ";
            continue;
        }
        s.kind = info->second.kind;
        spec.sites.push_back(std::move(s));
    }
    for (const TownJson& z : townArr(root, "zones")) {
        if (!z.is_object()) continue;
        TownSite s;
        if (!rectOf(z, s)) continue;
        const std::string kind = townStr(z, "kind");
        s.plot = townStr(z, "name").empty() ? kind : townStr(z, "name");
        if (kind == "field") {
            s.kind = TownSiteKind::Field;
            auto crop = rules_.crops.find(townStr(z, "crop"));
            if (crop == rules_.crops.end()) {
                error += "unknown crop " + townStr(z, "crop") + "; ";
                continue;
            }
            s.plant = crop->second;
            s.cells = s.w * s.h;
        } else if (kind == "square" || kind == "park") {
            s.kind = TownSiteKind::Square;
        } else if (kind == "yard") {
            s.kind = TownSiteKind::Yard;
        } else if (kind == "landing") {
            s.kind = TownSiteKind::Landing;
        } else {
            continue;
        }
        spec.sites.push_back(std::move(s));
    }
    auto wall = root.find("wall");
    if (wall != root.end() && wall->is_object()) {
        int n = 0;
        for (const TownJson& tower : townArr(*wall, "towers")) {
            if (!tower.is_array() || tower.size() != 2 || !tower[0].is_number() || !tower[1].is_number()) continue;
            TownSite s;
            s.kind = TownSiteKind::Tower;
            s.plot = "tower_" + std::to_string(++n);
            s.x = tower[0].get<int>() - 2;
            s.y = tower[1].get<int>() - 2;
            s.w = s.h = 4;
            s.guardPosts = 1;
            spec.sites.push_back(std::move(s));
        }
    }
    if (spec.sites.empty() && error.empty()) {
        error = "layout has no plots";
    }
    return spec;
}

}  // namespace colony
