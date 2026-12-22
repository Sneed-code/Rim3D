// DepartmentCommand: departments and stock orders in the sim (docs/design/departments.md, sneed 2026-12-22).
#include "ColonySim/Areas.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StockKeeper.h"

#include <string>

namespace colony {

void Sim::applyDepartmentCommand(const DepartmentCommand& c, uint64_t id) {
    std::string error;
    bool ok = true;
    DepartmentSystem& d = *departments_;
    switch (c.action) {
        case DepartmentAction::SetUp: ok = d.setUp(error); break;
        case DepartmentAction::Create: ok = d.create(c.text, error) != 0; break;
        case DepartmentAction::Rename: ok = d.rename(c.id, c.text, error); break;
        case DepartmentAction::Delete: ok = d.remove(c.id, error); break;
        case DepartmentAction::Work: ok = d.setWork(c.id, c.text, c.value, error); break;
        case DepartmentAction::Helps: ok = d.setHelps(c.id, c.value != 0, error); break;
        case DepartmentAction::Hour:
            ok = c.value2 >= 0 && c.value2 <= static_cast<int>(ScheduleKind::Sleep);
            error = "no such kind of hour";
            ok = ok && d.setHour(c.id, c.value, static_cast<ScheduleKind>(c.value2), error);
            break;
        case DepartmentAction::Shifts: ok = d.setShifts(c.id, c.value, error); break;
        case DepartmentAction::Area: ok = d.setArea(c.id, static_cast<AreaId>(c.value), error); break;
        case DepartmentAction::Outfit: ok = d.setOutfit(c.id, static_cast<uint32_t>(c.value), error); break;
        case DepartmentAction::Drugs: ok = d.setDrugs(c.id, c.text, error); break;
        case DepartmentAction::Rule: ok = d.setJoins(c.id, c.value2 != 0, c.text, c.value, error); break;
        case DepartmentAction::Share: ok = d.setShare(c.id, c.value, error); break;
        case DepartmentAction::Head: ok = d.setHead(c.id, c.pawn, error); break;
        case DepartmentAction::Join: ok = d.join(c.pawn, c.id, true, error); break;
        case DepartmentAction::Match: ok = d.match(c.pawn, error); break;
        case DepartmentAction::Shift: ok = d.setShift(c.pawn, c.value, error); break;
        case DepartmentAction::Placing: d.setPlacing(c.value != 0); break;
        case DepartmentAction::EvenOut:
            ok = d.evenOut() > 0;
            error = "everyone is where the departments' shares put them";
            break;
        case DepartmentAction::OrderAdd: ok = stock_->add(c.text, c.value, c.value2 != 0, error) != 0; break;
        case DepartmentAction::OrderSet: ok = stock_->set(c.id, c.value, c.value2 != 0, error); break;
        case DepartmentAction::OrderRemove: ok = stock_->remove(c.id, error); break;
        case DepartmentAction::OrderPause: ok = stock_->setPaused(c.id, c.value != 0, error); break;
        case DepartmentAction::AutoAssign: ok = d.autoAssign(c.pawn, c.value != 0, error); break;
        case DepartmentAction::AutoUndo: ok = d.undoAssign(error); break;
        case DepartmentAction::AutoNew: d.setAssignNew(c.value != 0); break;
        case DepartmentAction::Ratio: ok = d.setRatio(c.text, c.value, error); break;
    }
    if (!ok) {
        commandFailed(id, error);
    }
}

}  // namespace colony
