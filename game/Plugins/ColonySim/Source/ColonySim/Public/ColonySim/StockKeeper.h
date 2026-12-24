#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class BillSystem;
class DepartmentSystem;
class Designations;
class Farming;
class JobSystem;
class Map;
class Mineables;
class Plants;
class StateHasher;
class Things;
struct GameTime;
struct Recipe;

// Stock orders (docs/design/departments.md): the player says how much of an item the colony should have ("100 meals per 10
// people", "500 steel") and the colony sees to it. An order puts "until you have" bills on benches that can make the item, and
// marks trees, wild plants and ore near the base when the item grows or is dug. How often somebody looks at it depends on
// the head of the department that does the work.

enum class StockState : uint8_t {
    Met,           // there is enough
    Working,       // bills or marks are out for it
    Paused,
    NoBench,       // no finished bench can make it (`about`: a building that could)
    NoIngredient,  // the benches lack something (`about`: the item)
    NobodyWorks,   // nobody has the work switched on, or nobody is skilled enough
    Farmed,        // it only comes from fields (`about`: the crop)
    NoSource,      // nothing makes it, and none grows or lies near the base
};

struct StockOrder {
    uint32_t id = 0;
    DefId item;
    int amount = 0;
    bool perTen = false;  // `amount` for every 10 people, so it grows with the colony
    bool paused = false;
    StockState state = StockState::Working;
    DefId about;             // what `state` speaks of
    int64_t nextCheck = 0;   // game second
    std::vector<std::pair<Entity, uint32_t>> bills;  // the bills it put out: bench, bill id
};

struct StockSaved {
    uint32_t nextId = 1;
    std::vector<StockOrder> orders;
};

class COLONY_API StockKeeper {
public:
    StockKeeper(const Map& map, Things& things, BillSystem& bills, const JobSystem& jobs, const DepartmentSystem& departments, const Plants& plants,
                const Mineables& mineables, Designations& designations, const DefDatabase& defs, const GameTime& time);
    void setFarming(const Farming* farming) { farming_ = farming; }

    const std::vector<StockOrder>& orders() const { return orders_; }
    const StockOrder* find(uint32_t id) const;
    // How many the order asks for now, and how many there are.
    int wanted(const StockOrder& order) const;
    int stock(const StockOrder& order) const;
    // The work type that does the order's work, or empty.
    std::string workTypeOf(const StockOrder& order) const;
    // The first thing a recipe needs that there is not enough of, or an invalid id.
    DefId missingFor(const Recipe& recipe) const;
    // Every item an order can be made for: something makes it, or it grows wild or is dug.
    std::vector<DefId> orderable() const;

    uint32_t add(const std::string& item, int amount, bool perTen, std::string& error);  // 0 on failure
    bool set(uint32_t id, int amount, bool perTen, std::string& error);
    bool setPaused(uint32_t id, bool paused, std::string& error);
    bool remove(uint32_t id, std::string& error);  // its bills go too; marks stay

    // Once a calendar step. True if it marked something on the map.
    bool step();

    StockSaved saved() const { return StockSaved{nextId_, orders_}; }
    bool restore(const StockSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    StockOrder* need(uint32_t id, std::string& error);
    bool look(StockOrder& order);  // true if it marked something
    void dropBills(StockOrder& order);
    DefId easiest(const Recipe& recipe, DefId missing) const;
    bool natural(DefId item) const;
    int gather(StockOrder& order, int missing, bool& marked);  // marks what gives the item; returns what the marks will give
    bool base(CellPos& centre, CellPos& person) const;
    bool anyoneDoes(const std::string& workType, const Recipe* recipe) const;
    std::string workOfBench(DefId bench) const;

    const Map& map_;
    Things& things_;
    BillSystem& bills_;
    const JobSystem& jobs_;
    const DepartmentSystem& departments_;
    const Plants& plants_;
    const Mineables& mineables_;
    Designations& designations_;
    const DefDatabase& defs_;
    const GameTime& time_;
    const Farming* farming_ = nullptr;
    int radius_ = 60;
    int maxOrders_ = 60;
    int maxBenches_ = 12;
    double catchUpHours_ = 4.0;
    uint32_t nextId_ = 1;
    std::vector<StockOrder> orders_;
};

}  // namespace colony
