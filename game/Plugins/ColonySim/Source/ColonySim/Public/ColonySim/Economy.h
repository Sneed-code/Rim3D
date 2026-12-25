// The living economy (docs/design/economy.md): every town that trades makes and uses a dozen kinds of goods, sends what it has
// too much of to its neighbours by wagon and train, and its prices follow what lies in its storehouse. Far towns are only these
// numbers, worked out once a game day. The colony's sim owns it; the sims of other maps ask the colony's. The numbers are
// data/defs/Rules/EconomyRules.json; amounts are silver of market value.
#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class StateHasher;
class World;

// The words traders sort a thing by ("Foods", "Metals", "Weapons"...): its categories and what its def says it is.
COLONY_API std::vector<std::string> tradeWords(const Def& def);

// Why a price moved, when it wasn't a trouble in the town (those are looked up).
enum class PriceCause : uint8_t { None, YouSold, YouBought, Caravan, Train, SentOut, Robbed, Raided };

// One kind of goods in one town.
struct EconomyShelf {
    float stock = 0.0f;
    float push = 0.0f;       // the largest recent push on the stock, as a share of the usual stock; fades
    PriceCause cause = PriceCause::None;
    int32_t from = -1;       // the settlement (index in World::settlements) or, for Raided, the raider (index in the raids' `by`)
};

struct EconomyTown {
    int32_t tile = -1;       // -1: what the ships overhead deal in
    bool gone = false;       // razed
    std::vector<EconomyShelf> shelves;  // one a kind of goods
};

// Something going on in a town. `kind` counts the rules' troubles; -1 is a raid by `by`.
struct EconomyTrouble {
    int32_t town = 0;
    int32_t kind = 0;
    int32_t by = -1;
    int64_t until = 0;       // the game day it is over
};

// Goods on their way from town to town.
struct EconomyFreight {
    int32_t from = 0;        // town indices
    int32_t to = 0;
    bool train = false;
    int64_t arrives = 0;     // game day
    std::vector<std::pair<int32_t, float>> goods;  // kind, amount
    // Met on the road (Convoys.h, docs/design/convoys.md).
    uint32_t id = 0;         // 0: from a save of before they could be met; nobody meets it
    int64_t left = 0;        // the game day it set out
    int32_t at = 0;          // it is at least this far along its way (an index into Economy::route)
    int32_t held = -1;       // the world tile on whose map it is real people and real goods; -1 it is only these numbers
    int32_t met = -1;        // the last world tile it was met on
    bool guarded = false;    // the colony took the job of guarding it
};

struct EconomyNews {
    int64_t day = 0;
    std::string text;
};

struct EconomyState {
    int64_t day = -1;                     // the last game day worked out
    std::vector<EconomyTown> towns;
    std::vector<EconomyTrouble> troubles;
    std::vector<EconomyFreight> freight;
    uint32_t nextFreight = 1;
    std::vector<EconomyNews> news;        // the newest last, at most kEconomyNews; not in the state hash
};

inline constexpr size_t kEconomyNews = 12;

struct COLONY_API EconomyRules {
    struct Good {
        std::string id;
        std::string label;
        float uses = 0.0f;   // a day, by a town of size 1
        float days = 30.0f;  // the usual stock is so many days of it
        std::vector<std::string> words;
        std::vector<std::string> prefixes;
        std::vector<std::string> things;
        bool mustHave = false;  // nobody can do with less of it when little is left
        float leastMade = 0.0f; // as the rules', for this kind
        bool rest = false;   // takes whatever fits nowhere else
        float season[4] = {1.0f, 1.0f, 1.0f, 1.0f};  // what is made, by season, where winters are cold
        std::map<std::string, float> madeBy;  // by a town's tags: its tech level, coast, mountain, rail, city...
        std::map<std::string, float> usedBy;
    };
    struct Trouble {
        std::string id;
        float perTownYear = 0.0f;
        std::string only;    // a town with this tag
        int daysMin = 5;
        int daysMax = 10;
        std::vector<float> makes;  // a factor for each kind of goods
        std::vector<float> uses;
        std::string news;
        std::string why;
    };
    bool present = false;
    std::vector<std::pair<float, float>> price;  // stock over the usual stock against the price
    float arrowFrom = 0.06f;
    float madeShare = 1.0f;    // what all towns make of what they use
    float leastMade = 0.0f;    // every town makes at least this share of what it uses of anything
    float keepsUpTo = 3.0f;    // what lies there over so many times the usual stock...
    float spoils = 0.0f;       // ...is lost by this share a day
    float makeByPrice = 0.7f;
    float useByPrice = 0.5f;
    float stretchedBelow = 0.0f;  // under this share of the usual stock people make the rest last
    int warmupDays = 120;
    std::map<std::string, float> townSize;
    float citySize = 5.0f;
    float portSize = 1.7f;
    float stopSize = 1.3f;
    float sizeSpread = 0.25f;
    float makeSpread = 0.35f;
    int everyDays = 3;
    float wagonLoad = 700.0f;
    float trainLoad = 2600.0f;
    int goodsPerTrip = 3;
    int partners = 6;
    float tilesPerDay = 9.0f;
    float roadTilesPerDay = 16.0f;
    float costPerDay = 0.03f;
    float leastGap = 0.12f;
    float mostOfStock = 0.2f;
    float robbedChance = 0.02f;
    int trainDays = 1;
    float orbitSize = 4.0f;
    std::vector<Good> goods;
    float raidsPerTownYear = 0.8f;
    std::vector<std::string> raiders;
    float raidReach = 14.0f;
    float raidTakes = 0.45f;
    int raidGoods = 4;
    Trouble raid;
    std::vector<Trouble> troubles;
    std::map<std::string, std::string> why;

    static EconomyRules read(const DefDatabase& defs);
};

class COLONY_API Economy {
public:
    // Its first day is `day`; it has run a while by then, so prices already differ.
    Economy(const World& world, const DefDatabase& defs, uint64_t seed, int64_t day);

    const EconomyRules& rules() const { return rules_; }
    const EconomyState& state() const { return state_; }
    // How much prices move: 0 not at all, 1 as the rules say (the difficulty settings' "economy.swing").
    void setSwing(std::function<float()> swing) { swing_ = std::move(swing); }

    // Works out every day up to `day`. `razed`: sorted tiles of settlements that are ruins; `railShut`: no train can run.
    void step(int64_t day, const std::vector<int>& razed, bool railShut);

    // ---- Whose prices ----
    static constexpr int kNoTown = -1;
    int townAt(int tile) const;                  // kNoTown: nobody trades there
    int orbit() const { return static_cast<int>(state_.towns.size()) - 1; }
    // Where a faction's caravans to `nearTile` come from: its nearest town still standing, else anybody's nearest.
    int townOf(const std::string& faction, int nearTile) const;
    std::string townName(int town) const;

    // ---- Prices ----
    int goodOf(const Def& thing) const;          // the kind of goods it counts as
    // The price of a kind of goods against the usual one, now.
    float factor(int town, int good) const;
    // The same on average while `into` silver's worth goes into the storehouse (below 0: out of it), after `before` already
    // went in. It is the area under one curve, so no order of buying and selling at one place earns anything by itself.
    float factorOver(int town, int good, float before, float into) const;
    // 1 dearer than usual, -1 cheaper, 0 about the same.
    int arrow(int town, int good) const;
    std::string reason(int town, int good) const;  // a few plain words; empty with no arrow
    // The colony sold (`into` above 0) or bought.
    void dealt(int town, int good, float into);
    // What lies in the storehouse over what usually does.
    float fill(int town, int good) const;

    // For the world map and the trade window: what stands out in a town, the furthest from usual first.
    struct Tip {
        int good = 0;
        int arrow = 0;
        float factor = 1.0f;
        std::string label;
        std::string reason;
    };
    std::vector<Tip> tips(int town, size_t most) const;
    // Goods on the way to a town, in words: "steel and copper by train from Thalassa".
    std::vector<std::string> coming(int town) const;

    // ---- Met on the road (Convoys.h) ----
    // The world tiles a load goes over, both ends counted: along the roads where that is quicker, or the railway. Empty: no way.
    const std::vector<int>& route(int from, int to, bool train) const;
    // How far along its route a load is at this game second (an index into it), and the tile. -1: it hasn't set out, or has arrived.
    int placeOf(const EconomyFreight& f, int64_t second) const;
    const EconomyFreight* freight(uint32_t id) const;
    // It is on that tile's map now, and only a map can bring it on: nothing arrives by the calendar until `letGo`.
    void hold(uint32_t id, int tile);
    // It goes on by numbers from `at` along its route.
    void letGo(uint32_t id, int at);
    void setGuarded(uint32_t id, bool on);
    // It got there on a map before the calendar said so.
    void deliver(uint32_t id);
    // This share of what it still carries was taken on the road. The town that waited feels it; `news` ("{town}") goes round.
    void rob(uint32_t id, float share, const std::string& news);

    // After loading. False if it doesn't fit this world or the rules.
    bool restore(EconomyState state, std::string& error);
    void hashState(StateHasher& h) const;

    // What a town makes and uses in a day at the usual price, for the checks.
    float makes(int town, int good) const { return towns_[static_cast<size_t>(town)].makes[static_cast<size_t>(good)]; }
    float uses(int town, int good) const { return towns_[static_cast<size_t>(town)].uses[static_cast<size_t>(good)]; }

private:
    struct Partner {
        int town = 0;
        int days = 1;
        bool train = false;
    };
    struct TownFacts {
        int settlement = -1;
        int tile = -1;
        float size = 1.0f;
        float cold = 0.0f;  // 0 no winter to speak of, 1 a hard one
        std::vector<std::string> tags;
        std::vector<float> makes;
        std::vector<float> uses;
        std::vector<Partner> partners;  // nearest first, those by rail before them
    };
    bool open(int town) const { return town >= 0 && town < static_cast<int>(state_.towns.size()) && !state_.towns[static_cast<size_t>(town)].gone; }
    float usual(int town, int good) const;
    float curve(float fill) const;
    float curveArea(float fill) const;           // from 0
    float plain(int town, int good) const;       // the price factor before the swing setting
    float seasonOf(int town, int good, int64_t day) const;
    void push(int town, int good, float amount, PriceCause cause, int from);
    void tell(int64_t day, std::string text);
    std::string words(const std::string& text, int town, int by) const;
    float distance(int tileA, int tileB) const;
    void oneDay(int64_t day, bool railShut);
    void startTroubles(int64_t day);
    void send(int64_t day, bool railShut);
    void arrive(int64_t day);
    void produce(int64_t day);
    void takeIn(const EconomyFreight& f);
    EconomyFreight* load(uint32_t id);
    const EconomyTrouble* troubleBehind(int town, int good, int arrow) const;

    const World& world_;
    const DefDatabase& defs_;
    uint64_t seed_ = 0;
    EconomyRules rules_;
    std::vector<float> area_;    // under the price curve up to each of its points
    std::vector<TownFacts> towns_;
    EconomyState state_;
    std::function<float()> swing_;
    bool railShut_ = false;      // as of the last step
    std::vector<int> razed_;     // sorted tiles
    bool telling_ = false;       // not while warming up
    mutable std::map<std::string, int> goodOf_;
    mutable std::map<std::pair<int, int>, std::vector<int>> routes_;  // by tiles; worked out when somebody asks
    mutable std::map<std::pair<int, int>, bool> roads_;               // the world's roads, tile to tile
    mutable bool roadsKnown_ = false;
};

}  // namespace colony
