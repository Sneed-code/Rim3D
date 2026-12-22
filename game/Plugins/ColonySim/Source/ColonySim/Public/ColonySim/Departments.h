#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Needs.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class ApparelSystem;
class DefDatabase;
class DrugSystem;
class HealthSystem;
class JobSystem;
class StateHasher;
class Things;
struct Colonist;
struct WorkSettings;
struct GameTime;

// Departments (sneed 2026-12-22, a colony of hundreds; docs/design/departments.md): the player sets work, hours, area, clothes
// and drugs for a group of people once instead of for each of them. A department is a work group (Colonist::workGroup, the Work
// tab's Group column) with orders of its own: whoever is in the group of that name follows them. New people are placed by rule,
// somebody is in charge whose skill matters, and each department can run in shifts. A colony that never makes a department
// plays exactly as it did.

// Work a department does and how soon, 1 first to 4 last. Named by defName so it saves as it is.
struct DepartmentWork {
    std::string workType;
    uint8_t priority = 1;
};

// What a department's people did in one hour of the day, counted once a game minute.
struct DepartmentHour {
    uint32_t working = 0;
    uint32_t idle = 0;
    uint32_t off = 0;     // asleep, eating, their free hours
    uint32_t unable = 0;  // down, in bed ill, drafted or away
};

struct Department {
    uint32_t id = 0;  // 1, 2, 3... never used again
    std::string name;  // the work group's name
    std::string preset;  // the Departments def it was made from, or empty
    std::vector<DepartmentWork> work;  // in the order they were added
    bool helps = true;                 // hauls and cleans when its own work is done
    std::array<ScheduleKind, 24> hours{};  // the first shift's day; later shifts have it moved on by 24 / shifts hours
    int shifts = 1;
    AreaId area = kNoArea;
    uint32_t outfit = 0;     // 0: each keeps their own
    std::string drugPolicy;  // empty: each keeps their own
    // Who joins by themselves: people good at `skill` (empty: anyone), at least `minLevel`, until the department has its
    // share of the colony (`share` parts of all departments' shares together).
    bool joins = true;
    std::string skill;
    int minLevel = 0;
    int share = 1;
    Entity head = kNoEntity;
    bool headChosen = false;  // the player picked the head: it is not replaced while it lives
    std::array<DepartmentHour, 24> day{};
    float lead = 0.0f;  // what the head adds to the members' work speed now, looked at each game minute
    float cost = 0.0f;  // what leading takes off the head's own
};

// On a colonist who is (or was taken out of) a department. `department` 0: the player took them out, so no rule puts them back.
struct DepartmentMember {
    uint32_t department = 0;
    uint8_t shift = 0;
    uint8_t own = 0;  // kOwn...: what the player set for this one person, which the department leaves alone
    // Auto assign's choice (WorkTypes defNames, or empty): the work this person does first, and the work they are best at,
    // which comes second when somebody was needed elsewhere.
    std::string first;
    std::string second;
};
inline constexpr uint8_t kOwnWork = 1;
inline constexpr uint8_t kOwnHours = 2;
inline constexpr uint8_t kOwnArea = 4;
inline constexpr uint8_t kOwnOutfit = 8;
inline constexpr uint8_t kOwnDrugs = 16;
inline constexpr uint8_t kOwnPlace = 32;  // the player put them in this department: evening out leaves them there
inline constexpr uint8_t kOwnAll = 63;

// The numbers in the DepartmentRules def (with these values when it is missing).
struct DepartmentNumbers {
    int unlockAt = 8;     // people the colony must have had before departments are offered
    int headFrom = 5;     // members (the head too) before a head makes a difference
    int spanBase = 5;     // people a head with no Social skill can look after
    int spanPerSocial = 2;
    float headBonusPerLevel = 0.01f;  // work speed for the members, per level of the head's leading (headLevel)
    float headBonusMax = 0.2f;
    float headCostPerMember = 0.02f;  // off the head's own work speed
    float headCostMax = 0.4f;
    double checkHours = 12.0;  // how often stock orders are looked at with nobody in charge
    double checkHoursPerLevel = 0.5;
    double checkHoursMin = 2.0;
    int maxShifts = 3;
    int maxDepartments = 24;
    int uncoveredPriority = 3;
    std::vector<DepartmentWork> everyone;  // work everyone does
    std::vector<DepartmentWork> helpWith;  // what `helps` adds
};

// Auto assign (sneed 2026-12-22, docs/design/departments.md "Auto assign"): everyone does what they are best at first, gaps in
// needed work are filled before anything else, and the roles are kept even or in the ratios the player set.
struct WorkRole {
    std::string name;   // "Cook"
    std::string skill;  // empty: anyone
    std::vector<DepartmentWork> work;  // its main work first
    int ratio = 100;    // percent of an ordinary role's people, before the player's own number
    bool needed = false;
    bool skilled = false;
    bool onCall = false;
    std::string when;  // "animals", "prisoners": counts only while the colony has some
};

// What auto assign would do with one person.
struct AssignChange {
    Entity pawn = kNoEntity;
    int before = -1;  // the role they have now (roles()), -1: none in particular
    int role = -1;    // the one they get
    int best = -1;    // the one they are best at, when that is another
    uint32_t departmentBefore = 0;
    uint32_t department = 0;
    std::vector<uint8_t> work;  // the priorities they get, by JobSystem::workTypes()
    bool changes = false;       // anything is different from now
};

// What one person had before the last auto assign, and what it gave them.
struct AssignUndo {
    Entity pawn = kNoEntity;
    std::vector<uint8_t> before;
    std::vector<uint8_t> after;
    uint32_t departmentBefore = 0;  // as in DepartmentMember; the same as `department` when they did not move
    uint32_t department = 0;
    uint8_t shift = 0;
    uint8_t own = 0;
    std::string first;
    std::string second;
    bool byHand = false;
};

struct DepartmentsSaved {
    uint32_t nextId = 1;
    int peak = 0;
    bool placing = false;
    std::vector<Department> departments;
    std::vector<std::pair<Entity, DepartmentMember>> members;  // by pawn id
    bool assignNew = true;
    bool knowsPeople = false;
    std::vector<std::pair<std::string, int>> ratios;  // by role name: the player's own percentages
    std::vector<Entity> known;                        // people who are not new any more
    std::vector<Entity> byHand;                       // people whose work the player set
    std::vector<AssignUndo> undo;
};

class COLONY_API DepartmentSystem {
public:
    DepartmentSystem(Things& things, JobSystem& jobs, Areas& areas, ApparelSystem& apparel, DrugSystem& drugs, const HealthSystem& health,
                     const DefDatabase& defs, const GameTime& time);

    const DepartmentNumbers& numbers() const { return numbers_; }
    const std::vector<Department>& departments() const { return departments_; }  // by id
    const Department* find(uint32_t id) const;
    const Department* named(const std::string& name) const;
    // The department a pawn is in, or null.
    const Department* of(Entity pawn) const;
    // The colony's own people in id order (free colonists and slaves, not prisoners or the dead).
    std::vector<Entity> people() const;
    std::vector<Entity> membersOf(uint32_t id) const;
    // What a pawn is doing, for the tallies: at work, free or asleep, with nothing to do in working hours, or out of action.
    enum class Doing : uint8_t { Working, Off, Idle, Unable };
    Doing doingNow(Entity pawn) const;
    // Whether the colony has ever been big enough to be offered departments.
    bool unlocked() const { return peak_ >= numbers_.unlockAt || !departments_.empty(); }
    bool placing() const { return placing_; }  // new people are put in a department by the rules
    // How many people the rules aim to have in it (0 for one nobody joins by rule).
    int target(const Department& d) const;

    // The head's level at leading: the average of Social and the department's own skill (Social alone when it has none).
    int headLevel(const Department& d) const;
    // How many people the head can look after.
    int headSpan(const Department& d) const;
    // What a pawn's work speed is multiplied by: its head's bonus, or what leading costs the head.
    float workFactor(Entity pawn) const;
    // Game hours between two looks at the stock orders whose work `workType` is, by how good that department's head is.
    double checkHours(const std::string& workType) const;
    // The department that does this work first (lowest priority number, then id), or null.
    const Department* doing(const std::string& workType) const;

    // ---- Commands (false with `error` in plain words) ---------------------------------------------------------------
    // Makes the suggested departments for a colony this size, puts everyone in one and turns placing on.
    bool setUp(std::string& error);
    uint32_t create(const std::string& name, std::string& error);
    bool rename(uint32_t id, const std::string& name, std::string& error);
    bool remove(uint32_t id, std::string& error);  // its people keep their settings and are in no department
    bool setWork(uint32_t id, const std::string& workType, int priority, std::string& error);  // 0 takes it off
    bool setHelps(uint32_t id, bool on, std::string& error);
    bool setHour(uint32_t id, int hour, ScheduleKind kind, std::string& error);
    bool setShifts(uint32_t id, int shifts, std::string& error);
    bool setArea(uint32_t id, AreaId area, std::string& error);
    bool setOutfit(uint32_t id, uint32_t outfit, std::string& error);
    bool setDrugs(uint32_t id, const std::string& policy, std::string& error);
    bool setJoins(uint32_t id, bool on, const std::string& skill, int minLevel, std::string& error);
    bool setShare(uint32_t id, int share, std::string& error);
    bool setHead(uint32_t id, Entity pawn, std::string& error);  // kNoEntity: the best one, picked again when lost
    bool join(Entity pawn, uint32_t id, bool byPlayer, std::string& error);  // 0: out of its department
    bool match(Entity pawn, std::string& error);  // the person's own settings go: they follow the department again
    bool setShift(Entity pawn, int shift, std::string& error);
    void setPlacing(bool on) { placing_ = on; }
    // ---- Auto assign ------------------------------------------------------------------------------------------------
    const std::vector<WorkRole>& roles() const { return roles_; }
    int ratio(int role) const;  // percent; 100 is an ordinary role's share of the people, 0 none
    int ratioMax() const { return ratioMax_; }
    int ratioStep() const { return ratioStep_; }  // one press of the button
    bool roleOpen(int role) const;  // it has a ratio, and the colony has a use for it now
    int roleOf(Entity pawn) const;  // what they do first, or -1
    bool assignsNew() const { return assignNew_; }  // new people are assigned when they join
    bool canUndoAssign() const { return !undo_.empty(); }
    bool setByHand(Entity pawn) const;  // the player set this person's work
    // What auto assign would do with one person, or with everyone (kNoEntity) but the player's own colonist and, unless
    // `byHandToo`, the people whose work the player set. In id order, those who stay as they are too.
    std::vector<AssignChange> planAssign(Entity only, bool byHandToo) const;
    bool autoAssign(Entity only, bool byHandToo, std::string& error);
    bool undoAssign(std::string& error);  // hand changes made since stay
    bool setRatio(const std::string& role, int percent, std::string& error);
    void setAssignNew(bool on) { assignNew_ = on; }

    // Moves people from departments over their share to ones under it, the best fitted first. Returns how many moved.
    int evenOut();

    // ---- Called by the sim ------------------------------------------------------------------------------------------
    // The player changed one person's own setting (kOwn...).
    void noteOwn(Entity pawn, uint8_t what);
    // The player put the pawn in a work group by name (SetWorkGroupCommand), or took it out.
    void groupChanged(Entity pawn);
    // An area or outfit is gone: departments that used it let it go.
    void areaRemoved(AreaId area);
    void outfitRemoved(uint32_t outfit);
    // Once a calendar step: counts what people do each game minute, and each hour fills empty posts, places newcomers and
    // hands on changed orders.
    void step();

    DepartmentsSaved saved() const;
    bool restore(const DepartmentsSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    Department* findMutable(uint32_t id);
    Department* need(uint32_t id, std::string& error);
    bool nameFree(const std::string& name, uint32_t except, std::string& error) const;
    void apply(Entity pawn, const std::vector<bool>& covered);
    // The work priorities a department's orders come to for a person.
    std::vector<uint8_t> workIn(const Department& d, const DepartmentMember& member, const WorkSettings& now, const std::vector<bool>& covered) const;
    int roleFit(const Colonist& person, int role) const;  // -1: can't
    int roleFor(const std::string& workType) const;       // whose main work it is, or -1
    int bestRole(const Colonist& person) const;
    bool isOwnColonist(Entity pawn) const;  // the player's own: nobody assigns it
    void welcome();                         // once a game hour: people who are new are assigned
    void applyOne(Entity pawn) { apply(pawn, coverage()); }
    bool enter(Entity pawn, uint32_t id, bool byPlayer, std::string& error);  // join, without handing on the orders yet
    void weighHeads();
    void applyAll(uint32_t id);
    void applyEveryone();
    int fit(const Colonist& person, const Department& d) const;  // -1: can't
    bool canLead(Entity pawn) const;
    Entity bestHead(const Department& d) const;
    int size(uint32_t id) const;
    void place(Entity pawn);
    uint8_t freeShift(const Department& d, Entity except) const;
    std::vector<bool> coverage() const;
    void count(int hour);

    Things& things_;
    JobSystem& jobs_;
    Areas& areas_;
    ApparelSystem& apparel_;
    DrugSystem& drugs_;
    const HealthSystem& health_;
    const DefDatabase& defs_;
    const GameTime& time_;
    DepartmentNumbers numbers_;
    std::vector<Department> departments_;
    uint32_t nextId_ = 1;
    int peak_ = 0;
    bool placing_ = false;
    std::vector<WorkRole> roles_;
    int secondPriority_ = 2;
    int otherPriority_ = 3;
    int poorLevel_ = 4;
    int ratioMax_ = 500;
    int ratioStep_ = 25;
    bool assignNew_ = true;
    bool knowsPeople_ = false;
    std::vector<std::pair<std::string, int>> ratios_;
    std::vector<Entity> known_;
    std::vector<Entity> byHand_;
    std::vector<AssignUndo> undo_;
};

}  // namespace colony
