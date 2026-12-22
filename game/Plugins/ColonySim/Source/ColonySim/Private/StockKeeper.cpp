// Stock orders: keep so many of an item, however it is come by (docs/design/departments.md).
#include "ColonySim/StockKeeper.h"

#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int kStockMaxAmount = 9999;

bool stockMakes(const Recipe& recipe, DefId item) {
    return !recipe.products.empty() && recipe.products.front().item == item && !recipe.butcher && !recipe.cremate;
}

}  // namespace

StockKeeper::StockKeeper(const Map& map, Things& things, BillSystem& bills, const JobSystem& jobs, const DepartmentSystem& departments,
                         const Plants& plants, const Mineables& mineables, Designations& designations, const DefDatabase& defs, const GameTime& time)
    : map_(map), things_(things), bills_(bills), jobs_(jobs), departments_(departments), plants_(plants), mineables_(mineables),
      designations_(designations), defs_(defs), time_(time) {
    if (const Def* r = defs.find("Rules", "DepartmentRules")) {
        radius_ = static_cast<int>(r->integer("gatherRadius", radius_));
        maxOrders_ = static_cast<int>(r->integer("maxOrders", maxOrders_));
        maxBenches_ = std::max(1, static_cast<int>(r->integer("maxBenches", maxBenches_)));
        catchUpHours_ = std::max(0.1, r->number("catchUpHours", catchUpHours_));
    }
}

const StockOrder* StockKeeper::find(uint32_t id) const {
    for (const StockOrder& o : orders_) {
        if (o.id == id) {
            return &o;
        }
    }
    return nullptr;
}

StockOrder* StockKeeper::need(uint32_t id, std::string& error) {
    StockOrder* order = const_cast<StockOrder*>(find(id));
    if (order == nullptr) {
        error = "there is no such stock order";
    }
    return order;
}

int StockKeeper::wanted(const StockOrder& order) const {
    if (!order.perTen) {
        return order.amount;
    }
    const int people = static_cast<int>(departments_.people().size());
    return std::clamp((order.amount * people + 9) / 10, 1, kStockMaxAmount);
}

int StockKeeper::stock(const StockOrder& order) const {
    return bills_.stockOf(order.item);
}

std::string StockKeeper::workOfBench(DefId bench) const {
    return jobs_.workTypeOfTask(defs_.get(bench).text("workGiver"));
}

std::string StockKeeper::workTypeOf(const StockOrder& order) const {
    for (const Recipe& r : bills_.recipes()) {
        if (stockMakes(r, order.item) && !r.users.empty()) {
            return workOfBench(r.users.front());
        }
    }
    for (const DefId rock : mineables_.defs()) {
        if (defs_.idOf("Things", defs_.get(rock).text("mineable.dropDef")) == order.item) {
            return "Mining";
        }
    }
    return "PlantCutting";
}

std::vector<DefId> StockKeeper::orderable() const {
    std::vector<uint8_t> can(defs_.size(), 0);
    const auto mark = [&](DefId item) {
        if (item.valid() && defs_.get(item).text("category") == "Item") {
            can[item.value] = 1;
        }
    };
    for (const Recipe& r : bills_.recipes()) {
        if (!r.products.empty() && !r.users.empty() && stockMakes(r, r.products.front().item)) {
            mark(r.products.front().item);
        }
    }
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        for (const char* key : {"plant.harvestedThingDef", "mineable.dropDef"}) {
            if (def.has(key)) {
                mark(defs_.idOf("Things", def.text(key)));
            }
        }
    }
    std::vector<DefId> out;
    for (uint32_t i = 0; i < can.size(); ++i) {
        if (can[i] != 0) {
            out.push_back(DefId{i});
        }
    }
    return out;
}

uint32_t StockKeeper::add(const std::string& item, int amount, bool perTen, std::string& error) {
    const DefId def = defs_.idOf("Things", item);
    const std::vector<DefId> can = orderable();
    if (!def.valid() || std::find(can.begin(), can.end(), def) == can.end()) {
        error = "nothing in the colony can make, grow or dig that";
        return 0;
    }
    if (amount < 1 || amount > kStockMaxAmount) {
        error = "the amount is 1 to " + std::to_string(kStockMaxAmount);
        return 0;
    }
    if (std::any_of(orders_.begin(), orders_.end(), [&](const StockOrder& o) { return o.item == def; })) {
        error = "there is a stock order for that already";
        return 0;
    }
    if (static_cast<int>(orders_.size()) >= maxOrders_) {
        error = "there are as many stock orders as there can be";
        return 0;
    }
    StockOrder order;
    order.id = nextId_++;
    order.item = def;
    order.amount = amount;
    order.perTen = perTen;
    order.nextCheck = time_.seconds;
    orders_.push_back(std::move(order));
    return orders_.back().id;
}

bool StockKeeper::set(uint32_t id, int amount, bool perTen, std::string& error) {
    StockOrder* order = need(id, error);
    if (order == nullptr) {
        return false;
    }
    if (amount < 1 || amount > kStockMaxAmount) {
        error = "the amount is 1 to " + std::to_string(kStockMaxAmount);
        return false;
    }
    order->amount = amount;
    order->perTen = perTen;
    order->nextCheck = time_.seconds;
    return true;
}

bool StockKeeper::setPaused(uint32_t id, bool paused, std::string& error) {
    StockOrder* order = need(id, error);
    if (order == nullptr) {
        return false;
    }
    order->paused = paused;
    order->nextCheck = time_.seconds;
    if (paused) {
        dropBills(*order);
        order->state = StockState::Paused;
    }
    return true;
}

bool StockKeeper::remove(uint32_t id, std::string& error) {
    StockOrder* order = need(id, error);
    if (order == nullptr) {
        return false;
    }
    dropBills(*order);
    orders_.erase(orders_.begin() + (order - orders_.data()));
    return true;
}

void StockKeeper::dropBills(StockOrder& order) {
    std::string ignored;
    for (const auto& [bench, bill] : order.bills) {
        bills_.removeBill(bench, bill, ignored);
    }
    order.bills.clear();
}

// The middle of what the colony has built (or of its people while it has nothing), and a cell one of its people stands on.
bool StockKeeper::base(CellPos& centre, CellPos& person) const {
    const entt::registry& reg = things_.registry();
    bool found = false;
    double peopleX = 0.0;
    double peopleY = 0.0;
    int people = 0;
    for (const Entity pawn : departments_.people()) {
        const Position* at = reg.try_get<Position>(pawn);
        if (at == nullptr) {
            continue;
        }
        if (!found && at->level == 0) {
            person = cellOf(*at);
            found = true;
        }
        peopleX += static_cast<double>(at->x);
        peopleY += static_cast<double>(at->y);
        ++people;
    }
    int64_t x = 0;
    int64_t y = 0;
    int64_t buildings = 0;
    for (const auto [thing, footprint, at, made] : reg.view<const Footprint, const Position, const BuiltOf>().each()) {
        (void)footprint;
        (void)made;
        if (!reg.any_of<ConstructionSite, Unowned>(thing)) {
            const CellPos cell = cellOf(at);
            x += cell.x;
            y += cell.y;
            ++buildings;
        }
    }
    if (buildings > 0) {
        centre = CellPos{static_cast<int>(x / buildings), static_cast<int>(y / buildings), 0};
    } else if (people > 0) {
        centre = CellPos{static_cast<int>(std::floor(peopleX / people)), static_cast<int>(std::floor(peopleY / people)), 0};
    }
    return found;
}

bool StockKeeper::anyoneDoes(const std::string& workType, const Recipe* recipe) const {
    const int index = jobs_.workTypeIndex(defs_.idOf("WorkTypes", workType));
    if (index < 0) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    for (const Entity pawn : departments_.people()) {
        const WorkSettings& own = reg.get<WorkSettings>(pawn);
        const size_t w = static_cast<size_t>(index);
        if (w < own.entries.size() && !own.entries[w].disabled && own.entries[w].priority > 0 &&
            (recipe == nullptr || recipe->minSkill <= 0 || bills_.skillLevel(pawn, recipe->skill) >= recipe->minSkill)) {
            return true;
        }
    }
    return false;
}

// The first thing the recipe needs that there is not enough of, or an invalid id.
DefId StockKeeper::missingFor(const Recipe& recipe) const {
    for (const RecipeIngredient& need : recipe.ingredients) {
        double have = 0.0;
        for (const DefId item : need.items) {
            have += bills_.stockOf(item) * (need.byNutrition ? bills_.nutritionOf(item) : 1.0);
            if (have >= need.amount) {
                break;
            }
        }
        if (have < need.amount && !need.items.empty()) {
            return need.items.front();
        }
    }
    return DefId{};
}

// Of the things that would do where `missing` would, one that can be grown, else `missing` itself.
DefId StockKeeper::easiest(const Recipe& recipe, DefId missing) const {
    for (const RecipeIngredient& need : recipe.ingredients) {
        if (need.items.empty() || need.items.front() != missing) {
            continue;
        }
        for (const DefId id : defs_.idsOfKind("Things")) {
            const Def& def = defs_.get(id);
            if (def.has("plant.harvestedThingDef") && (!def.flag("plant.isTree") || def.flag("plant.sowable"))) {
                const DefId crop = defs_.idOf("Things", def.text("plant.harvestedThingDef"));
                if (std::find(need.items.begin(), need.items.end(), crop) != need.items.end()) {
                    return crop;
                }
            }
        }
    }
    return missing;
}

// It is dug out of the ground or cut from trees, so running out means looking further away rather than building a bench.
bool StockKeeper::natural(DefId item) const {
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        if ((def.has("mineable.dropDef") && defs_.idOf("Things", def.text("mineable.dropDef")) == item) ||
            (def.flag("plant.isTree") && defs_.idOf("Things", def.text("plant.harvestedThingDef")) == item)) {
            return true;
        }
    }
    return false;
}

// Marks trees, wild plants or ore that give the item, the nearest first, until what is marked covers `missing`.
int StockKeeper::gather(StockOrder& order, int missing, bool& marked) {
    CellPos centre;
    CellPos person;
    if (!base(centre, person)) {
        return 0;
    }
    struct Source {
        int distance;
        CellPos cell;
        int gives;
        DesignationKind kind;
    };
    std::vector<Source> sources;
    int coming = 0;
    // What each def gives, looked up once per def rather than per cell.
    std::vector<int> plantGives(defs_.size(), -1);
    for (int y = std::max(0, centre.y - radius_); y <= std::min(map_.height() - 1, centre.y + radius_); ++y) {
        for (int x = std::max(0, centre.x - radius_); x <= std::min(map_.width() - 1, centre.x + radius_); ++x) {
            const CellPos c{x, y, 0};
            const int distance = (x - centre.x) * (x - centre.x) + (y - centre.y) * (y - centre.y);
            if (distance > radius_ * radius_) {
                continue;
            }
            Source s{distance, c, 0, DesignationKind::None};
            if (plants_.has(c) && !mineables_.has(c)) {
                const DefId plant = plants_.defAt(c);
                int& gives = plantGives[plant.value];
                const Def& def = defs_.get(plant);
                if (gives < 0) {
                    gives = defs_.idOf("Things", def.text("plant.harvestedThingDef")) == order.item
                                ? std::max(1, static_cast<int>(def.number("plant.harvestYield", 0.0)))
                                : 0;
                }
                if (gives == 0 || plants_.growth(c) < static_cast<float>(def.number("plant.harvestMinGrowth", 0.65)) ||
                    (farming_ != nullptr && farming_->zoneAt(c) != 0)) {
                    continue;  // a field's crop is the farmers'
                }
                s.gives = gives;
                s.kind = def.flag("plant.isTree") ? DesignationKind::CutPlant : DesignationKind::HarvestPlant;
            } else if (mineables_.has(c)) {
                const MineDrop drop = mineables_.dropOf(c);
                if (drop.def != order.item || drop.count <= 0) {
                    continue;
                }
                s.gives = drop.count;
                s.kind = DesignationKind::Mine;
            } else {
                continue;
            }
            if (designations_.at(c) != DesignationKind::None) {
                coming += s.gives;
            } else {
                sources.push_back(s);
            }
        }
    }
    std::sort(sources.begin(), sources.end(), [](const Source& a, const Source& b) {
        return a.distance != b.distance ? a.distance < b.distance : a.cell.y != b.cell.y ? a.cell.y < b.cell.y : a.cell.x < b.cell.x;
    });
    // Ore inside the rock can be reached once the ore beside it is out, so the list is gone through until nothing more joins.
    bool more = true;
    while (more && coming < missing) {
        more = false;
        for (Source& s : sources) {
            if (coming >= missing) {
                break;
            }
            if (s.kind == DesignationKind::None) {
                continue;
            }
            bool reached = false;
            if (s.kind == DesignationKind::Mine) {
                for (const CellPos step : {CellPos{1, 0, 0}, CellPos{-1, 0, 0}, CellPos{0, 1, 0}, CellPos{0, -1, 0}}) {
                    reached = reached || designations_.at(CellPos{s.cell.x + step.x, s.cell.y + step.y, 0}) == DesignationKind::Mine;
                }
            }
            CellPos stand;
            if (!reached && !(map_.walkable(s.cell) ? jobs_.canReach(person, s.cell) : jobs_.touchCell(person, s.cell, stand))) {
                continue;
            }
            designations_.set(s.cell, s.kind);
            coming += s.gives;
            marked = true;
            more = s.kind == DesignationKind::Mine || more;
            s.kind = DesignationKind::None;
        }
    }
    return coming;
}

bool StockKeeper::look(StockOrder& order) {
    const int want = wanted(order);
    const int have = stock(order);
    const entt::registry& reg = things_.registry();
    std::string ignored;
    // Bills the player took off, and benches that are gone.
    order.bills.erase(std::remove_if(order.bills.begin(), order.bills.end(),
                                     [&](const std::pair<Entity, uint32_t>& b) { return bills_.find(b.first, b.second) == nullptr; }),
                      order.bills.end());
    for (const auto& [bench, id] : order.bills) {
        const Bill& bill = *bills_.find(bench, id);
        if (bill.count != want || bill.mode != BillMode::UntilHave) {
            bills_.setBill(bench, id, BillMode::UntilHave, want, bill.suspended, ignored);
        }
    }
    order.about = DefId{};
    if (have >= want) {
        order.state = StockState::Met;
        return false;
    }

    // Enough benches to make what is missing in a few hours of work, at least one. One that has the bill keeps it.
    const Recipe* made = nullptr;  // the recipe the benches in hand can make it by
    DefId couldBench;
    for (const auto& [bench, id] : order.bills) {
        made = bills_.recipe(bills_.find(bench, id)->recipe);
    }
    for (const Recipe& r : bills_.recipes()) {
        if (!stockMakes(r, order.item) || r.users.empty()) {
            continue;
        }
        if (!couldBench.valid()) {
            couldBench = r.users.front();
        }
        std::vector<std::pair<size_t, Entity>> benches;  // the least busy first
        for (const auto [thing, what, footprint] : reg.view<const Thing, const Footprint>().each()) {
            (void)footprint;
            if (what.category != ThingCategory::Building || reg.any_of<ConstructionSite, Unowned>(thing) || !reg.all_of<Position>(thing) ||
                !bills_.canMake(what.def, r)) {
                continue;
            }
            const BillList* list = bills_.billsOf(thing);
            const bool mine = std::any_of(order.bills.begin(), order.bills.end(), [&](const std::pair<Entity, uint32_t>& b) { return b.first == thing; });
            if (!mine) {
                benches.emplace_back(list != nullptr ? list->bills.size() : 0, thing);
            }
        }
        if (benches.empty()) {
            continue;
        }
        // Of two ways to make it the one with everything at hand is better.
        if (made == nullptr || (missingFor(*made).valid() && !missingFor(r).valid())) {
            made = &r;
        }
        const double work = static_cast<double>(r.work) * (want - have) / std::max(1, r.products.front().count);
        const size_t enough = static_cast<size_t>(std::clamp(static_cast<int>(std::ceil(work / (catchUpHours_ * static_cast<double>(kSecondsPerHour)))), 1, maxBenches_));
        if (order.bills.size() < enough && !missingFor(r).valid()) {
            std::sort(benches.begin(), benches.end());
            for (const auto& [busy, bench] : benches) {
                (void)busy;
                if (order.bills.size() >= enough) {
                    break;
                }
                if (const uint32_t id = bills_.addBill(bench, r.defName, BillMode::UntilHave, want, ignored)) {
                    order.bills.emplace_back(bench, id);
                }
            }
        }
    }

    bool marked = false;
    const int coming = gather(order, want - have, marked);
    if (made != nullptr) {
        const DefId missing = missingFor(*made);
        const std::string work = workOfBench(made->users.front());
        if (!missing.valid() && anyoneDoes(work, made)) {
            order.state = StockState::Working;
        } else if (coming > 0) {
            order.state = StockState::Working;
        } else {
            order.state = missing.valid() ? StockState::NoIngredient : StockState::NobodyWorks;
            order.about = missing.valid() ? easiest(*made, missing) : missing;
        }
        return marked;
    }
    if (coming > 0) {
        const bool dug = workTypeOf(order) == "Mining";
        order.state = anyoneDoes(dug ? "Mining" : "PlantCutting", nullptr) ? StockState::Working : StockState::NobodyWorks;
        return marked;
    }
    if (couldBench.valid() && !natural(order.item)) {
        order.state = StockState::NoBench;
        order.about = couldBench;
        return marked;
    }
    order.state = StockState::NoSource;
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        if (def.has("plant.harvestedThingDef") && defs_.idOf("Things", def.text("plant.harvestedThingDef")) == order.item &&
            (!def.flag("plant.isTree") || def.flag("plant.sowable"))) {
            order.state = StockState::Farmed;
            order.about = id;
            break;
        }
    }
    return marked;
}

bool StockKeeper::step() {
    bool marked = false;
    for (StockOrder& order : orders_) {
        if (order.paused || time_.seconds < order.nextCheck) {
            continue;
        }
        marked = look(order) || marked;
        order.nextCheck = time_.seconds + static_cast<int64_t>(departments_.checkHours(workTypeOf(order)) * static_cast<double>(kSecondsPerHour));
    }
    return marked;
}

bool StockKeeper::restore(const StockSaved& saved, std::string& error) {
    uint32_t last = 0;
    for (const StockOrder& o : saved.orders) {
        if (o.id <= last || o.id >= saved.nextId || !o.item.valid() || o.state > StockState::NoSource || o.amount < 1 || o.amount > kStockMaxAmount) {
            error = "a stock order in the save does not add up";
            return false;
        }
        last = o.id;
    }
    nextId_ = saved.nextId;
    orders_ = saved.orders;
    return true;
}

void StockKeeper::hashState(StateHasher& h) const {
    if (orders_.empty()) {
        return;
    }
    for (const StockOrder& o : orders_) {
        h.add(o.id);
        h.add(o.item.value);
        h.add(o.amount);
        h.add(static_cast<uint8_t>(o.perTen));
        h.add(static_cast<uint8_t>(o.paused));
        h.add(static_cast<uint8_t>(o.state));
        h.add(o.nextCheck);
        for (const auto& [bench, bill] : o.bills) {
            h.add(static_cast<uint32_t>(bench));
            h.add(bill);
        }
    }
}

}  // namespace colony
