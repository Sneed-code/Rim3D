// Reads what the city generator and the highways module wrote into the input of the district rules.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ColonySim/CityDistrict.h"
#include "ColonySim/Random.h"

namespace colony::district {

namespace {

std::vector<Vec2> readPoints(const nlohmann::json& j) {
    std::vector<Vec2> out;
    for (const nlohmann::json& p : j) {
        if (p.is_array() && p.size() >= 2) {
            out.push_back({p[0].get<double>(), p[1].get<double>()});
        }
    }
    return out;
}

}  // namespace

bool readLayoutTile(const std::string& text, Input& in) {
    const nlohmann::json t = nlohmann::json::parse(text, nullptr, false);
    if (!t.is_object() || !t.contains("streets") || !t.contains("plots")) {
        return false;
    }
    for (const auto& [id, s] : t["streets"].items()) {
        Street street;
        street.id = id;
        street.kind = s.value("kind", "Lane");
        street.district = s.value("district", "HA");
        street.width = s.value("width", 8.0);
        if (s.contains("points")) {
            street.points = readPoints(s["points"]);
        }
        if (street.points.size() >= 2) {
            in.streets.push_back(street);
        }
    }
    for (const auto& [id, p] : t["plots"].items()) {
        Plot q;
        q.id = id;
        q.type = p.value("type", "");
        q.x = p.value("x", 0.0);
        q.y = p.value("y", 0.0);
        q.w = p.value("w", 0.0);
        q.d = p.value("d", 0.0);
        q.yaw = p.value("yaw", 0.0);
        q.storeys = p.value("storeys", 0);
        q.access = p.value("access", "");
        if (p.contains("arcade") && p["arcade"].is_object()) {
            q.freeWidth = p["arcade"].value("freeWidth", 0.0);
        }
        in.plots.push_back(q);
    }
    if (t.contains("terrain") && t["terrain"].contains("water")) {
        for (const nlohmann::json& w : t["terrain"]["water"]) {
            in.water.push_back(readPoints(w));
        }
    }
    if (t.contains("venues") && t["venues"].is_array()) {
        for (const nlohmann::json& v : t["venues"]) {
            in.venues.push_back({v.value("id", ""), v.value("type", ""), v.value("x", 0.0), v.value("y", 0.0), v.value("yaw", 0.0), v.value("preset", ""), v.value("wide", 0.0), v.value("deep", 0.0), v.value("street", 0.0), {}, 0, 0.0, 0.0, 0.0, 0.0});
            if (v.contains("over") && v["over"].is_object()) {
                const nlohmann::json& o = v["over"];
                Venue& made = in.venues.back();
                made.over = o.value("rule", "");
                made.overStoreys = o.value("storeys", 0);
                made.overWide = o.value("wide", 0.0);
                made.overDeep = o.value("deep", 0.0);
                made.overY = o.value("y", 0.0);
                made.overZ = o.value("z", 0.0);
            }
        }
    }
    return true;
}

bool readHighway(const std::string& text, Input& in) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("pieces")) {
        return false;
    }
    for (const nlohmann::json& p : j["pieces"]) {
        const std::string mesh = p.value("meshId", "");
        const double x = p.value("x", 0.0);
        const double y = p.value("y", 0.0);
        if (mesh == "CT_X_Deck" || mesh == "CT_X_Joint" || mesh == "CT_X_Ramp") {
            in.decks.push_back({x, y, p.value("yawDeg", 0.0), p.value("lengthM", 8.0), p.value("widthM", 18.0), p.value("z", 0.0), p.value("routeId", ""),
                                mesh == "CT_X_Ramp"});
        } else if (mesh == "CT_X_MagTrack") {
            in.tracks.push_back({x, y, p.value("yawDeg", 0.0), p.value("lengthM", 8.0), p.value("widthM", 3.0), p.value("z", 0.0), p.value("routeId", ""), false});
        } else if (mesh == "CT_X_Pier" || mesh == "TC_Bent") {
            in.piers.push_back({x, y});
        }
    }
    return true;
}

namespace {

std::vector<Choice> readChoices(const nlohmann::json& j, const char* key) {
    std::vector<Choice> out;
    if (!j.contains(key)) {
        return out;
    }
    if (j[key].is_object()) {  // by weight
        for (const auto& [name, weight] : j[key].items()) {
            out.push_back({name, weight.is_number() ? weight.get<double>() : 1.0});
        }
    } else if (j[key].is_array()) {
        for (const nlohmann::json& name : j[key]) {
            out.push_back({name.is_string() ? name.get<std::string>() : std::string(), 1.0});
        }
    }
    return out;
}

std::vector<std::string> readNames(const nlohmann::json& j, const char* key) {
    std::vector<std::string> out;
    for (const Choice& c : readChoices(j, key)) {
        out.push_back(c.name);
    }
    return out;
}

RoomPart readRoomPart(const nlohmann::json& q) {
    RoomPart t;
    t.backRow = readNames(q, "backRow");
    t.sideRow = readNames(q, "sideRow");
    t.back = readChoices(q, "back");
    t.side = readChoices(q, "side");
    t.hang = readChoices(q, "hang");
    t.high = readChoices(q, "high");
    t.counter = readNames(q, "counter");
    t.counterOut = q.value("counterOut", t.counterOut);
    t.middle = readChoices(q, "middle");
    t.step = std::max(1.0, q.value("step", t.step));
    t.guests = readNames(q, "guests");
    t.staff = std::max(1, q.value("staff", t.staff));
    for (const nlohmann::json& c : q.value("cast", nlohmann::json::array())) {
        t.cast.push_back({c.value("who", ""), c.value("x", 0.0), c.value("y", 1.0), c.value("yaw", 0.0), c.value("seat", 0.0), c.value("act", ""), c.value("from", "")});
    }
    for (const nlohmann::json& c : q.value("place", nlohmann::json::array())) {
        t.place.push_back({c.value("what", ""), c.value("x", 0.0), c.value("y", 1.0), c.value("yaw", 0.0), c.value("from", ""), c.value("uses", false)});
    }
    return t;
}

// The rooms one can go into (CityRooms.cpp).
void readRooms(const nlohmann::json& j, Rules& rules) {
    rules.roomReach = j.value("reach", rules.roomReach);
    rules.roomSpread = j.value("spread", rules.roomSpread);
    rules.roomApart = j.value("apart", rules.roomApart);
    rules.roomFronts.clear();
    rules.roomTrades.clear();
    rules.roomAsks.clear();
    rules.roomUses.clear();
    const nlohmann::json fronts = j.value("fronts", nlohmann::json::object());
    const nlohmann::json trades = j.value("trades", nlohmann::json::object());
    for (const auto& [name, q] : fronts.items()) {
        RoomFront f;
        f.open = q.value("open", "");
        f.style = q.value("style", "old");
        f.wide = std::max(1.0, q.value("wide", f.wide));
        f.back = q.value("back", f.back);
        f.high = std::max(2.2, q.value("high", f.high));
        f.doorX = q.value("doorX", f.doorX);
        f.halfDoor = q.value("halfDoor", f.halfDoor);
        f.whole = q.value("whole", f.whole);
        f.deep = q.value("deep", f.deep);
        f.porch = q.value("porch", f.porch);
        f.shift = q.value("shift", f.shift);
        f.trades = readNames(q, "for");
        f.gang = q.value("gang", "");
        f.walks = readNames(q, "walks");
        for (const std::string& closed : readNames(q, "of")) {
            rules.roomFronts[closed] = f;
        }
    }
    for (const auto& [name, q] : trades.items()) {
        RoomTrade t;
        static_cast<RoomPart&>(t) = readRoomPart(q);
        t.wide = q.value("wide", t.wide);
        t.deep = q.value("deep", t.deep);
        t.sign = q.value("sign", "");
        t.floor = q.value("floor", "");
        t.walls = readNames(q, "walls");
        t.part = q.value("part", "");
        t.watts = q.value("watts", t.watts);
        t.spread = q.value("spread", t.spread);
        t.late = q.value("late", t.late);
        t.lot = q.value("lot", "");
        t.apart = q.value("apart", t.apart);
        t.innerDoor = q.value("innerDoor", t.innerDoor);
        t.from = q.value("from", t.from);
        t.to = q.value("to", t.to);
        if (q.contains("behind")) {
            t.behindDeep = std::max(1.5, q["behind"].value("deep", 2.6));
            t.behind = readRoomPart(q["behind"]);
        }
        rules.roomTrades[name] = t;
    }
    const nlohmann::json uses = j.value("uses", nlohmann::json::object());
    for (const auto& [piece, list] : uses.items()) {
        for (const nlohmann::json& q : list) {
            RoomUse u;
            u.x = q.value("x", 0.0);
            u.y = q.value("y", 0.0);
            u.yaw = q.value("yaw", 0.0);
            u.seat = q.value("seat", 0.0);
            u.who = q.value("who", "work");
            u.act = q.value("act", "");
            u.from = q.value("from", u.from);
            u.to = q.value("to", u.to);
            rules.roomUses[piece].push_back(u);
        }
    }
    const std::string own = rules.character.id.empty() ? "harbourside" : rules.character.id;
    if (j.contains("districts") && j["districts"].contains(own)) {
        for (const auto& [trade, count] : j["districts"][own].items()) {
            rules.roomAsks.push_back({trade, count.is_number_integer() ? count.get<int>() : 1});
        }
    }
    std::stable_sort(rules.roomAsks.begin(), rules.roomAsks.end(), [](const RoomAsk& a, const RoomAsk& b) { return a.count > b.count; });
}

SignRule readSign(const nlohmann::json& q) {
    SignRule s;
    s.what = readChoices(q, "what");
    s.share = q.value("share", s.share);
    s.low = q.value("low", s.low);
    s.high = std::max(s.low, q.value("high", s.low));
    s.out = q.value("out", s.out);
    s.each = q.value("each", s.each);
    s.edge = q.value("edge", s.edge);
    s.once = q.value("once", s.once);
    s.top = q.value("top", s.top);
    s.light = q.value("light", s.light);
    s.watts = q.value("watts", s.watts);
    return s;
}

BuildingRule readBuilding(const std::string& id, const nlohmann::json& j) {
    BuildingRule b;
    b.id = id;
    b.bay = std::max(1.0, j.value("bay", b.bay));
    b.storey = std::max(1.0, j.value("storey", b.storey));
    b.grow = j.value("grow", b.grow);
    b.leastStoreys = std::max(1, j.value("leastStoreys", b.leastStoreys));
    b.front = j.value("front", b.front);
    b.afloat = j.value("afloat", b.afloat);
    b.forecourt = j.value("forecourt", b.forecourt);
    b.vary = std::clamp(j.value("vary", b.vary), 0.0, 0.5);
    b.open = j.value("open", b.open);
    b.oneFront = j.value("oneFront", b.oneFront);
    b.roof = readChoices(j, "roof");
    b.roofMost = std::clamp(j.value("roofMost", b.roofMost), 0, 40);
    b.roofGreen = readNames(j, "roofGreen");
    if (j.contains("finishes") && j["finishes"].is_array()) {
        for (const nlohmann::json& f : j["finishes"]) {
            b.finishes.push_back(f.is_number_integer() ? f.get<int>() : 0);
        }
    }
    if (j.contains("rings") && j["rings"].is_array()) {
        for (const nlohmann::json& r : j["rings"]) {
            BuildingRing g;
            g.high = std::max(1.0, r.value("high", g.high));
            if (r.contains("courses") && r["courses"].is_array() && r["courses"].size() >= 2) {
                g.least = r["courses"][0].get<int>();
                g.most = r["courses"][1].get<int>();
            } else if (r.value("fill", false)) {
                g.most = 0;
            }
            g.inset = r.value("inset", g.inset);
            g.side = r.value("side", g.side);
            g.cut = r.value("cut", g.cut);
            g.cutSteps = std::clamp(r.value("cutSteps", g.cutSteps), 1, 8);
            g.deep = r.value("deep", g.deep);
            g.faces = readChoices(r, "faces");
            g.seams = readChoices(r, "seams");
            g.braid = r.value("braid", g.braid);
            g.corner = r.value("corner", std::string());
            g.cornerHigh = r.value("cornerHigh", g.cornerHigh);
            g.turn = r.value("turn", std::string());
            g.rims = readChoices(r, "rims");
            for (const nlohmann::json& q : r.value("signs", nlohmann::json::array())) {
                g.signs.push_back(readSign(q));
            }
            b.rings.push_back(g);
        }
    }
    return b;
}

}  // namespace

static std::vector<Dressing> readThings(const nlohmann::json& j, const char* key) {
    std::vector<Dressing> out;
    if (!j.contains(key) || !j[key].is_array()) {
        return out;
    }
    const auto pair = [](const nlohmann::json& q, const char* name, double& a, double& b) {
        if (!q.contains(name)) {
            return;
        }
        const nlohmann::json& v = q[name];
        a = v.is_array() && v.size() > 1 ? v[0].get<double>() : v.is_number() ? v.get<double>() : a;
        b = v.is_array() && v.size() > 1 ? std::max(a, v[1].get<double>()) : a;
    };
    for (const nlohmann::json& q : j[key]) {
        Dressing t;
        t.what = readChoices(q, "what");
        pair(q, "every", t.least, t.most);
        t.least = std::max(t.least, 0.3);
        t.most = std::max(t.most, t.least);
        pair(q, "size", t.small, t.large);
        t.from = q.value("from", t.from);
        t.on = q.value("on", t.on);
        t.apart = std::max(0.5, q.value("apart", t.apart));
        t.at = q.value("at", t.at);
        t.x = q.value("x", t.x);
        t.y = q.value("y", t.y);
        t.z = q.value("z", t.z);
        t.room = q.value("room", t.room);
        t.turn = q.value("turn", t.turn);
        t.spin = q.value("spin", t.spin);
        t.share = q.value("share", t.share);
        t.narrowest = q.value("narrowest", t.narrowest);
        t.widest = q.value("widest", t.widest);
        t.reach = q.value("reach", t.reach);
        t.lit = q.value("lit", t.lit);
        t.light = q.value("light", t.light);
        t.lightZ = q.value("lightZ", t.lightZ);
        t.lightOut = q.value("lightOut", t.lightOut);
        t.kelvin = q.value("kelvin", t.kelvin);
        t.watts = q.value("watts", t.watts);
        t.tree = q.value("tree", t.tree);
        t.flat = q.value("flat", t.flat);
        t.along = q.value("along", t.along);
        t.before = q.value("before", t.before);
        t.side = q.value("side", t.side);
        t.planted = q.value("planted", t.planted);
        t.soil = q.value("soil", t.soil);
        if (q.contains("by") && q["by"].is_array()) {
            for (const nlohmann::json& name : q["by"]) {
                t.by.push_back(name.get<std::string>());
            }
        }
        if (q.contains("plantedSize") && q["plantedSize"].is_array() && q["plantedSize"].size() == 3) {
            for (std::size_t i = 0; i < 3; ++i) {
                t.plantedSize[i] = q["plantedSize"][i].get<double>();
            }
        }
        t.people = readNames(q, "people");
        out.push_back(t);
    }
    return out;
}

// A row of a list all districts share may name those it is "in", or those it is "notIn".
static bool readIsOurs(const nlohmann::json& q, const std::string& own) {
    const auto lists = [&](const char* key) {
        const std::vector<std::string> names = readNames(q, key);
        return std::find(names.begin(), names.end(), own) != names.end();
    };
    return (!q.contains("in") || lists("in")) && !lists("notIn");
}

static void readFurniture(const nlohmann::json& j, Rules& rules) {
    const std::string own = rules.character.id.empty() ? "harbourside" : rules.character.id;
    nlohmann::json mine = {{"kerbs", nlohmann::json::array()}};
    const nlohmann::json rows = j.value("furniture", nlohmann::json::array());
    for (const nlohmann::json& q : rows) {
        if (readIsOurs(q, own)) {
            mine["kerbs"].push_back(q);
        }
    }
    rules.furniture = readThings(mine, "kerbs");
    rules.keepers.clear();
    const nlohmann::json keepers = j.value("keepers", nlohmann::json::object());
    for (const auto& [name, q] : keepers.items()) {
        StallKeeper k;
        k.race = q.value("race", "");
        const auto spot = [&q](const char* key, std::array<double, 3>& out) {
            for (std::size_t i = 0; q.contains(key) && i < 3 && i < q[key].size(); ++i) {
                out[i] = q[key][i].is_number() ? q[key][i].get<double>() : 0.0;
            }
        };
        std::array<double, 3> at{};
        spot("at", at);
        k.at = {at[0], at[1]};
        spot("lamp", k.lamp);
        spot("steam", k.steam);
        std::array<double, 3> hours{};
        spot("hours", hours);
        k.from = static_cast<int>(hours[0]);
        k.to = static_cast<int>(hours[1]);
        if (!k.race.empty()) {
            rules.keepers[name] = k;
        }
    }
    rules.traders = MarketTraders{};
    const nlohmann::json traders = j.value("marketTraders", nlohmann::json::array());
    for (const nlohmann::json& q : traders) {
        if (readIsOurs(q, own)) {
            rules.traders.share = q.value("share", 0.0);
            rules.traders.what = readChoices(q, "what");
        }
    }
    rules.better.clear();
    const nlohmann::json better = j.value("better", nlohmann::json::array());
    for (const nlohmann::json& q : better) {
        if (!readIsOurs(q, own)) {
            continue;
        }
        Better b;
        b.old = readNames(q, "old");
        b.any = readChoices(q, "any");
        b.by = q.value("by", b.any.empty() ? "" : b.any.front().name);
        b.x = q.value("x", b.x);
        b.y = q.value("y", b.y);
        b.z = q.value("z", b.z);
        b.turn = q.value("turn", b.turn);
        b.each = q.value("each", b.each);
        b.above = q.value("above", b.above);
        b.share = q.value("share", b.share);
        b.with = q.value("with", "");
        b.withShare = q.value("withShare", b.withShare);
        b.withY = q.value("withY", b.withY);
        b.withZ = q.value("withZ", b.withZ);
        b.withTurn = q.value("withTurn", b.withTurn);
        if (!b.by.empty()) {
            rules.better.push_back(std::move(b));
        }
    }
}

namespace {

void readSense(const nlohmann::json& j, Rules& rules) {
    SenseRules& s = rules.sense;
    const nlohmann::json none = nlohmann::json::object();
    const auto part = [&](const char* key) -> const nlohmann::json& { return j.contains(key) && j[key].is_object() ? j[key] : none; };
    for (const auto& [name, row] : part("mixes").items()) {
        for (std::size_t i = 0; i < 4 && i < row.size(); ++i) {
            s.mixes[name][i] = row[i].is_number() ? row[i].get<double>() : 0.0;
        }
    }
    if (j.contains("wear")) {
        for (std::size_t i = 0; i < 4 && i < j["wear"].size(); ++i) {
            if (const nlohmann::json& q = j["wear"][i]; q.is_array() && q.size() == 2 && q[0].is_number() && q[1].is_number()) {
                s.wear[i] = {q[0].get<double>(), q[1].get<double>()};
            }
        }
    }
    const std::string own = rules.character.id.empty() ? "harbourside" : rules.character.id;
    s.raw.clear();
    for (const nlohmann::json& f : j.value("raw", nlohmann::json::array())) {
        if (f.is_number_integer()) {
            s.raw.push_back(f.get<int>());
        }
    }
    if (const nlohmann::json& all = part("districts"); all.contains(own)) {
        const nlohmann::json& q = all[own];
        s.mix = q.value("mix", s.mix);
        s.families.clear();
        for (const nlohmann::json& family : q.value("families", nlohmann::json::array())) {
            std::vector<int> list;
            for (const nlohmann::json& f : family) {
                if (f.is_number_integer()) {
                    list.push_back(f.get<int>());
                }
            }
            if (!list.empty()) {
                s.families.push_back(list);
            }
        }
    }
    for (const auto& [name, panes] : part("glass").items()) {
        for (const nlohmann::json& q : panes) {
            std::array<double, 5> pane{};
            for (std::size_t i = 0; i < 5 && i < q.size(); ++i) {
                pane[i] = q[i].is_number() ? q[i].get<double>() : 0.0;
            }
            s.glass[name].push_back(pane);
        }
    }
    for (const auto& [name, q] : part("boxes").items()) {
        PieceInfo& info = s.boxes[name];
        for (std::size_t i = 0; i < 6 && i < q.size(); ++i) {
            info.box[i] = info.foot[i] = q[i].is_number() ? q[i].get<float>() : 0.0f;
        }
    }
}

}  // namespace

bool readDistricts(const std::string& text, Rules& rules) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("characters") || !j.contains("buildings")) {
        return j.is_object() && rules.character.id.empty();
    }
    rules.buildings.clear();
    rules.underRail = readThings(j, "underRail");
    rules.mainSigns = MainSigns{};
    if (j.contains("mainSigns")) {
        const nlohmann::json& m = j["mainSigns"];
        for (const nlohmann::json& q : m.value("signs", nlohmann::json::array())) {
            rules.mainSigns.rules.push_back(readSign(q));
        }
        rules.mainSigns.streets = m.value("streets", std::vector<std::string>{});
        rules.mainSigns.fade = m.value("fade", rules.mainSigns.fade);
        rules.mainSigns.side = m.value("side", rules.mainSigns.side);
    }
    if (rules.character.id.empty()) {
        rules.character.shore = readThings(j, "plainShore");  // the packed houses have a river bank too
    }
    for (const auto& [id, b] : j["buildings"].items()) {
        rules.buildings[id] = readBuilding(id, b);
    }
    rules.looks.clear();
    if (j.contains("looks")) {
        const auto rows = [](const nlohmann::json& q, const char* key) {
            std::vector<int> list;
            for (const nlohmann::json& v : q.value(key, nlohmann::json::array())) {
                list.push_back(std::clamp(v.is_number_integer() ? v.get<int>() : 0, 0, 7));
            }
            return list;
        };
        for (const auto& [part, q] : j["looks"].items()) {
            FarLook look;
            look.square = rows(q, "square");
            look.round = rows(q, "round");
            look.roundChance = q.value("roundChance", 0.0);
            if (!look.square.empty()) {
                rules.looks[part] = look;
            }
        }
    }
    readFurniture(j, rules);
    if (j.contains("sense")) {
        readSense(j["sense"], rules);
    }
    if (j.contains("rooms")) {
        readRooms(j["rooms"], rules);
    }
    Character& c = rules.character;
    if (c.id.empty()) {
        return true;
    }
    if (!j["characters"].contains(c.id)) {
        return false;
    }
    const nlohmann::json& q = j["characters"][c.id];
    if (q.contains("plots")) {
        for (const auto& [type, building] : q["plots"].items()) {
            c.plots[type] = building.is_string() ? building.get<std::string>() : std::string();
        }
    }
    c.rows = readChoices(q, "rows");
    c.rowLeast = q.value("rowLeast", c.rowLeast);
    c.rowMost = std::max(c.rowLeast, q.value("rowMost", c.rowMost));
    c.rowDeep = q.value("rowDeep", c.rowDeep);
    c.pavement = q.value("pavement", c.pavement);
    c.alleyChance = q.value("alleyChance", c.alleyChance);
    c.street = q.value("street", c.street);
    c.road = q.value("road", c.road);
    c.trees = readNames(q, "trees");
    c.things = readThings(q, "things");
    c.shore = readThings(q, "shore");
    c.cars = readChoices(q, "cars");
    c.traffic = q.value("traffic", c.traffic);
    c.rowShare = q.value("rowShare", c.rowShare);
    c.folk = q.value("folk", c.folk);
    c.bridge = readChoices(q, "bridge");
    if (q.contains("raised")) {
        const nlohmann::json& r = q["raised"];
        c.raised.slabs = readChoices(r, "slabs");
        c.raised.rails = readChoices(r, "rails");
        c.raised.corner = r.value("corner", "");
        c.raised.columns = readChoices(r, "columns");
        c.raised.hung = readChoices(r, "hung");
        c.raised.hungShare = r.value("hungShare", 0.0);
        c.raised.fill = readThings(r, "fill");
        c.raised.rim = readThings(r, "rim");
        c.raised.folk = r.value("folk", c.raised.folk);
    }
    c.base = q.value("base", c.base);
    if (j.contains("grounds")) {
        for (const auto& [name, g] : j["grounds"].items()) {
            GroundRule ground;
            ground.floor = g.value("floor", ground.floor);
            ground.inset = g.value("inset", ground.inset);
            ground.gate = g.value("gate", ground.gate);
            ground.barrier = g.value("barrier", ground.barrier);
            ground.set = readThings(g, "set");
            ground.edge = readThings(g, "edge");
            ground.rows = readThings(g, "rows");
            ground.fill = readThings(g, "fill");
            ground.folk = g.value("folk", ground.folk);
            c.grounds[name] = ground;
        }
    }
    if (c.pavement > 0.0) {
        rules.pavement = c.pavement;
    }
    if (c.alleyChance >= 0.0) {
        rules.alleyChance = c.alleyChance;
    }
    const auto known = [&](const std::string& id) { return rules.buildings.count(id) > 0; };
    return std::all_of(c.rows.begin(), c.rows.end(), [&](const Choice& r) { return known(r.name); }) &&
           std::all_of(c.plots.begin(), c.plots.end(), [&](const auto& r) { return known(r.second) || r.second.rfind("ground:", 0) == 0; });
}

bool readScene(const std::string& text, Input& in, Rules& rules, std::uint64_t& seed) {
    if (!readLayoutTile(text, in) || !readHighway(text, in)) {
        return false;
    }
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.contains("focus") || !j["focus"].is_array() || j["focus"].size() < 2) {
        return false;
    }
    rules.focus = {j["focus"][0].get<double>(), j["focus"][1].get<double>()};
    in.mainSigns = j.value("mainSigns", 0.0);
    in.raised = RaisedPlan{};
    if (j.contains("raised")) {
        const nlohmann::json& r = j["raised"];
        const auto oblongs = [&](const char* key, std::vector<std::array<double, 4>>& to) {
            for (const nlohmann::json& q : r.value(key, nlohmann::json::array())) {
                if (q.is_array() && q.size() >= 4) {
                    to.push_back({q[0].get<double>(), q[1].get<double>(), q[2].get<double>(), q[3].get<double>()});
                }
            }
        };
        oblongs("floors", in.raised.floors);
        oblongs("holes", in.raised.holes);
        for (const nlohmann::json& q : r.value("stairs", nlohmann::json::array())) {
            in.raised.stairs.push_back({q.value("x", 0.0), q.value("y", 0.0), q.value("yaw", 0.0), q.value("piece", "NC_DeckStair")});
        }
    }
    rules.detailRadius = j.value("radius", rules.detailRadius);
    seed = j.value("seed", std::uint64_t{1});
    rules.character = Character{};
    rules.character.id = j.value("character", std::string());
    return true;
}

// The train that stands at a stop of the elevated line: one car on every length of beam beside a platform, an end car at both ends.
static void parkTrain(Output& out) {
    const auto platforms = out.pieces.find("CT_X_MagPlatform");
    const auto beams = out.pieces.find("CT_X_MagTrack");
    if (platforms == out.pieces.end() || beams == out.pieces.end()) {
        return;
    }
    std::vector<Instance> cars;
    for (const Instance& b : beams->second) {
        if (std::any_of(platforms->second.begin(), platforms->second.end(), [&](const Instance& p) { return std::hypot(p.x - b.x, p.y - b.y) < 5.5f; })) {
            cars.push_back(b);
        }
    }
    for (std::size_t k = 0; k < cars.size(); ++k) {
        Instance car = cars[k];
        const bool first = k == 0;
        if (first && cars.size() > 1) {  // the end car looks along its +X: the first one is turned about
            car.yaw += 180.0f;
            car.pitch = -car.pitch;
            car.roll = -car.roll;
        }
        out.pieces[first || k + 1 == cars.size() ? "CC_MagNose" : "CC_MagCar"].push_back(car);
    }
}

bool placeHighway(const std::string& text, std::uint64_t seed, Output& out) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("pieces")) {
        return false;
    }
    std::vector<Vec2> rebuilt;
    if (const auto it = out.pieces.find("DX_RingPier"); it != out.pieces.end()) {
        for (const Instance& i : it->second) {
            rebuilt.push_back({i.x, i.y});
        }
    }
    Rng rng(seed);
    for (const nlohmann::json& p : j["pieces"]) {
        std::string mesh = p.value("meshId", "");
        const std::string route = p.value("routeId", "");
        if (mesh.empty() || std::find(out.closedRoutes.begin(), out.closedRoutes.end(), route) != out.closedRoutes.end()) {
            continue;
        }
        Instance i{};
        i.x = p.value("x", 0.0f);
        i.y = p.value("y", 0.0f);
        i.z = p.value("z", 0.0f);
        i.yaw = p.value("yawDeg", 0.0f);
        i.pitch = p.value("pitchDeg", 0.0f);
        i.roll = p.value("rollDeg", 0.0f);
        i.sx = 1.0f;
        i.sy = p.value("scaleY", 1.0f);
        i.sz = p.value("scaleZ", 1.0f);
        i.seed = std::fmod(static_cast<float>(p.value("index", 0)) * 0.377f, 1.0f);
        i.lit = 1.0f;
        const float length = p.value("lengthM", 8.0f);
        const float width = p.value("widthM", 18.0f);
        if (mesh == "TC_Bent" || mesh == "TC_Crosshead" || mesh == "CT_X_Pier" || mesh == "HW_PortalStraddle") {
            const bool gone = std::any_of(rebuilt.begin(), rebuilt.end(), [&](const Vec2& q) { return std::hypot(q.x - i.x, q.y - i.y) < 5.5; });
            if (gone) {
                continue;
            }
        }
        if (mesh == "CT_X_Pier") {
            mesh = "CT_X_RoadPier";  // the kit's own, of the same size: the old one's surface is a few stretched pixels
        }
        if (mesh == "RD_S_Barrier_Jersey" || mesh == "MsConcreteBarrier") {
            mesh = "DX_Barrier";
            i.sx = length;
        } else if (mesh == "HW_NoiseWallPanel") {
            i.sx = length / 4.0f;
        } else if (mesh.rfind("HW_", 0) == 0) {
            i.sx = length;
            i.sy = width;
            i.sz = p.value("heightM", 1.0f);
        }
        out.pieces[mesh].push_back(i);
        if (mesh != "CT_X_Deck" && mesh != "CT_X_Ramp") {
            continue;
        }
        if (mesh == "CT_X_Deck") {  // the traffic reads as streaks of light
            Instance trail = i;
            trail.pitch = trail.roll = 0.0f;
            trail.sx = length / 8.0f;
            trail.sy = trail.sz = 1.0f;
            out.pieces["DX_LightTrail"].push_back(trail);
        }
        const bool left = rng.below(2) == 0;
        const float aside = (left ? 1.0f : -1.0f) * rng.range(2.2f, 6.4f) * width / 18.0f;
        if (rng.unit() > 0.62f) {
            continue;
        }
        const float a = i.yaw * std::numbers::pi_v<float> / 180.0f;
        Instance car = i;
        car.x -= std::sin(a) * aside;
        car.y += std::cos(a) * aside;
        car.z += 0.02f;
        car.yaw += left ? 180.0f : 0.0f;
        car.pitch = car.roll = 0.0f;
        car.sy = car.sz = 1.0f;
        car.seed = rng.unit();
        car.style = static_cast<float>(rng.below(5));
        out.pieces["TR_Car"].push_back(car);
    }
    parkTrain(out);
    return true;
}

}  // namespace colony::district
