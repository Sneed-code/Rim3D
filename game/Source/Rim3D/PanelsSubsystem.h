#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/BillMode.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Snapshot.h"

#include "PanelsSubsystem.generated.h"

class USimSubsystem;
namespace colony { class Sim; }
struct ImVec2;

/** Which big table is open in the middle of the screen. */
enum class EColonyTab : uint8
{
	None,
	/** Work tab: a row for each colonist, a column for each kind of work, a priority in each cell. */
	Work,
	/** Schedule tab: a row for each colonist, a column for each hour of the day. */
	Schedule,
};

/** The tabs over a selected colonist's box, bottom left (RimWorld's inspect tabs, sneed 2026-12-05). */
enum class EPawnTab : uint8
{
	None,
	Log,
	Gear,
	Social,
	Bio,
	Needs,
	Health,
};

/** One line of a colonist's own log: a talk with someone, or a blow or shot that hit or was dealt (the Log tab). */
struct FPawnLogLine
{
	int64 GameSeconds = 0;
	FString Text;
	colony::Entity A = colony::kNoEntity;
	colony::Entity B = colony::kNoEntity;
	bool bCombat = false;
};

/** One line of the message log, and the short alert it shows on the right while it is fresh (docs/design/ui-layout.md "Alerts"). */
struct FColonyLogLine
{
	int64 GameSeconds = 0;
	/** The whole message, as the log and the alert's pop-up show it. */
	FString Text;
	/** The alert's one to three words ("Colonist down"). */
	FString Title;
	/** What kind of alert it is, for turning that kind off for good ("ColonistDown"). */
	FString Kind;
	/** Danger (red), trouble (orange), good news (green) or plain. */
	uint8 Severity = 0;
	/** The pawn it is about, to jump to it with a click. */
	colony::Entity Subject = colony::kNoEntity;
	/** Real time it came in (FPlatformTime::Seconds), for the alert's fade. */
	double RealSeconds = 0.0;
	/** Shown as an alert at all (a finished craft only goes in the log). */
	bool bAlert = true;
	/** Read (its pop-up opened) or turned off with a right click: no longer on the right. */
	bool bRead = false;
	bool bDismissed = false;
	/** The same alert again within a few seconds is counted on this one ("x3") instead of stacking. */
	int32 Repeats = 1;
};

/** What the panels drew and did (smoke test `panels`). */
struct FPanelsStats
{
	int32 FramesDrawn = 0;
	int32 WorkTabFrames = 0;
	int32 ScheduleTabFrames = 0;
	int32 ColonistPanelFrames = 0;
	int32 BillDetailFrames = 0;
	int32 BillPanelFrames = 0;
	int32 LogPanelFrames = 0;
	int32 ThermostatPanelFrames = 0;
	/** The selected colonist's tab windows drawn (any tab), and the colonist bar's state marks drawn (brackets, Zzz, downed, hurt, dead). */
	int32 PawnTabFrames = 0;
	int32 BarMarksDrawn = 0;
	/** Commands the panels sent since the sim started. */
	int32 CommandsSent = 0;
};

/**
 * The colony panels (task U8, docs/design/panels.md), all ImGui, all through USimSubsystem:
 *
 * - Top left: buttons for the Work and Schedule tabs and the message log, and a bar of colonists
 *   (name, coloured by mood; click selects, double click centres the camera).
 * - Work tab: every colonist against every kind of work. A click on a cell goes 0 (off), 1 (first),
 *   2, 3, 4 (last) and round again; a right click goes back. Work a colonist can never do is X.
 *   Sends SetWorkPriorityCommand.
 * - Schedule tab: every colonist against the 24 hours of the day, each Anything, Work, Joy or Sleep.
 *   Sends SetScheduleCommand. The current hour is marked.
 * - Colonist panel, with a colonist selected: who they are (name, age, backstory, traits), what they
 *   are doing, food and rest, mood with the thoughts behind it and the break lines, skills and
 *   passions, health (pain, bleeding, injuries, abilities) and their bed (which sends AssignBedCommand).
 * - Bills panel, with a work building (the stove) selected: its bills in order with mode, count,
 *   pause, order and remove, and a form to add one; Details opens who may do it, from how far the ingredients come, where
 *   the products go and which ingredients it may use. Sends AddBill, SetBill, MoveBill, SetBillOptions and RemoveBillCommand.
 * - Thermostat panel, with a heater or cooler selected (task U19): a slider for its target temperature (sent when
 *   let go), -1 and +1 buttons, the room's temperature now and a reset to the building's own limit. Sends
 *   SetThermostatCommand.
 * - Message log, right side under the alarm: what happened (deaths, wounds, mood trouble, finished
 *   bills, refused orders), newest last, click to centre on the colonist; the Log button opens more lines.
 *
 * It only draws while the overseer view is the one in use. Commands given while the game is paused
 * make the sim step once, so the change shows at once. Console: Panels.Tab 0|1|2 (none, work, schedule).
 */
UCLASS()
class RIM3D_API UPanelsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	EColonyTab GetTab() const { return Tab; }
	void SetTab(EColonyTab NewTab) { Tab = NewTab; }
	bool IsLogOpen() const { return bLogOpen; }
	void SetLogOpen(bool bOpen) { bLogOpen = bOpen; }

	// ---- What a click does (the panels call these; the smoke test calls them too) ---------------
	/** Moves a colonist's priority for the work type at `WorkIndex` (JobSystem::workTypes order) one step: forward 0, 1, 2, 3, 4, 0; back the other way. False if the work can't be done or the colonist has no work. */
	bool CyclePriority(colony::Entity Pawn, int32 WorkIndex, bool bForward);
	/** Moves one hour of a colonist's schedule one step through Anything, Work, Joy, Sleep. */
	bool CycleSchedule(colony::Entity Pawn, int32 Hour, bool bForward);
	/** Puts a bill on a work building. `Recipe` is a Recipes defName. */
	bool AddBill(colony::Entity Building, const FString& Recipe, colony::BillMode Mode, int32 Count);
	bool RemoveBill(colony::Entity Building, uint32 BillId);
	// God mode: one run of a recipe comes out beside the bench at once (docs/design/god-mode.md).
	void MakeInstantly(colony::Entity Building, const std::string& Recipe);
	bool ChangeBill(colony::Entity Building, uint32 BillId, colony::BillMode Mode, int32 Count, bool bSuspended);
	/** Replaces a bill's details (who may take it, where its ingredients come from and its products go...). */
	bool SetBillOptions(colony::Entity Building, const colony::BillView& Bill);
	/** Moves a bill to a place in the building's list (0 is tried first). */
	bool MoveBill(colony::Entity Building, uint32 BillId, int32 Index);
	/** The bill whose details window is open beside the bills panel, or 0. */
	/** Opens the details of a bench's bill (as its Details button does), also before the bench's panel was ever drawn. */
	void OpenBillDetails(colony::Entity Bench, uint32 BillId)
	{
		DetailsBill = BillId;
		DetailsBench = Bench;
	}
	uint32 GetBillDetails() const { return DetailsBill; }
	bool AssignBed(colony::Entity Bed, colony::Entity Pawn);
	/** Sets a heater's or cooler's target temperature (SetThermostatCommand), or with `bClear` goes back to the def's own limit. False if the building has no thermostat (nothing is sent). */
	bool SetThermostat(colony::Entity Building, float Celsius, bool bClear);

	// ---- State for tests --------------------------------------------------------------------
	const FPanelsStats& GetStats() const { return Stats; }
	/** Where the menu and colonist bar at the top left ended (px from the top of the view) if they were drawn in the last
	 *  two frames, else 0: the kill feed starts below them. */
	float GetTopLeftBottom() const { return GFrameCounter - TopLeftFrame <= 2 ? TopLeftBottom : 0.0f; }
	const TArray<FColonyLogLine>& GetLog() const { return Log; }
	/** The alerts showing on the right now (fresh, not read, not turned off), newest first: indexes into GetLog. */
	void GetLiveAlerts(TArray<int32>& Out) const;
	/** How long an alert of this severity stays on the right before it fades out, real seconds (sneed: a minute for now). */
	static double AlertSeconds(uint8 Severity);
	/** Opens an alert's pop-up in the middle of the screen; that reads it, so it leaves the right side. */
	void OpenAlert(int32 LogIndex);
	/** Right click: the alert goes. Shift right click: its kind is turned off for good (back on from the message log). */
	void DismissAlert(int32 LogIndex, bool bForGood);
	bool IsAlertKindOff(const FString& Kind) const { return ExcludedKinds.Contains(Kind); }
	void SetAlertKindOff(const FString& Kind, bool bOff);
	const TArray<FString>& GetExcludedKinds() const { return ExcludedKinds; }
	/** The colonists the tabs list, in the order of the snapshot. `bWithDead`: the colonist bar keeps the dead (drawn grey). */
	void GetColonists(TArray<colony::Entity>& Out, bool bWithDead = false) const;
	/** The tab open over the selected colonist's box (None: just the box). */
	EPawnTab GetPawnTab() const { return PawnTab; }
	void SetPawnTab(EPawnTab NewTab) { PawnTab = NewTab; }
	void SetHealthOperations(bool bOn) { bHealthOperations = bOn; }
	const TArray<FPawnLogLine>& GetPawnLog() const { return PawnLog; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	bool IsOverseerActive() const;
	void Submit(colony::Command Command);
	void OnSimEvent(const colony::Event& Event);
	void OnStarshipChanged(const colony::Event& Event);
	void AddLog(const FString& Text, uint8 Severity, colony::Entity Subject = colony::kNoEntity);
	/** A log line with its alert: one to three words of title, the kind (for turning it off) and the whole message. */
	void AddAlert(const FString& Title, const FString& Kind, const FString& Text, uint8 Severity, colony::Entity Subject = colony::kNoEntity, bool bAlert = true);
	void LoadAlertPrefs();
	void SaveAlertPrefs() const;
	void DrawAlerts(USimSubsystem& Bridge, float Scale);
	void DrawAlertPopup(USimSubsystem& Bridge, float Scale);
	void DrawLogWindow(USimSubsystem& Bridge, float Scale);
	FString NameOf(colony::Entity Pawn) const;
	void ResetForNewSim();

	void DrawPanels(USimSubsystem& Bridge);
	void DrawMenuAndColonistBar(USimSubsystem& Bridge, float Scale, float Margin, float& OutBottom);
	void DrawWorkTab(USimSubsystem& Bridge, float Scale);
	void DrawScheduleTab(USimSubsystem& Bridge, float Scale);
	/** The selected colonist, bottom left over the bar (PanelsPawnInspect.cpp): who and what, its tab row, the tab open
	 *  above it and the draft / take control buttons to its right. */
	void DrawPawnInspect(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void DrawPawnNeeds(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void DrawPawnBio(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void DrawPawnSocial(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void DrawPawnGear(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void DrawPawnLogTab(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void DrawPawnHealth(USimSubsystem& Bridge, const colony::ThingView& View, float Scale);
	void AddPawnLog(const FString& Text, colony::Entity A, colony::Entity B, bool bCombat);
	/** Talks, blows and shots that go in a colonist's Log tab. */
	void PawnLogEvent(const colony::Sim& Sim, const colony::Event& Event);
	/** The colonist bar's marks over one mugshot (sneed 2026-12-05). */
	void DrawBarMarks(USimSubsystem& Bridge, const colony::ThingView& View, const ImVec2& Min, const ImVec2& Max, bool bSelected, float Scale);
	void DrawBillsPanel(USimSubsystem& Bridge, const colony::ThingView& View, float Left, float Top, float Scale);
	/** The window beside the bills panel with one bill's details (PanelsBillDetails.cpp). */
	void DrawBillDetails(USimSubsystem& Bridge, const colony::ThingView& View, const colony::BillView& Bill, float Left, float Top, float Scale);
	void DrawThermostatPanel(USimSubsystem& Bridge, const colony::ThingView& View, float Left, float Top, float Scale);
	void DrawLog(USimSubsystem& Bridge, float Scale, float Margin);

	EColonyTab Tab = EColonyTab::None;
	bool bLogOpen = false;
	/** The Work tab: the work group shown (empty: everyone), and a new group's name being typed. */
	FString WorkGroupFilter;
	char NewGroupName[32] = {};
	/** The Work tab's Alt view: each box shows the colonist's skill for that work (with passion flames) instead of the
	 *  priority. A toggle that goes back to priorities whenever the tab is closed and opened again (sneed 2026-12-04). */
	bool bWorkShowSkills = false;
	/** GFrameCounter of the last frame the Work tab was drawn, to see it was closed in between. */
	uint64 WorkTabLastFrame = 0;
	bool bWorkAutoAssign = false;  // the Work tab shows the auto assign page instead of the squares
	TArray<FColonyLogLine> Log;
	/** Alert kinds turned off for good (shift right click), kept in the player's settings. */
	TArray<FString> ExcludedKinds;
	bool bAlertPrefsLoaded = false;
	/** The alert whose pop-up is open, as a log index, or -1. */
	int32 PopupLine = -1;
	FDelegateHandle EventHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;
	int32 ContentGeneration = -1;
	int32 LastLogCountShown = 0;

	// The "add a bill" form of the bills panel.
	uint32 DetailsBill = 0;
	colony::Entity DetailsBench = colony::kNoEntity;
	int32 NewRecipe = 0;
	int32 NewMode = 0;
	int32 NewCount = 1;
	colony::Entity NewBillBuilding = colony::kNoEntity;

	// The thermostat slider: the value being dragged is held here and sent when the mouse is let go.
	colony::Entity ThermoBuilding = colony::kNoEntity;
	float ThermoDragValue = 0.0f;
	bool bThermoDragging = false;

	EPawnTab PawnTab = EPawnTab::None;
	/** Bio tab: a thin experience bar under each skill's name (sneed 2026-12-07, "Show XP", on at the start). */
	bool bShowSkillXp = true;
	bool bHealthOperations = false;
	bool bPawnLogSocial = true;
	bool bPawnLogCombat = true;
	colony::Entity LastInspected = colony::kNoEntity;
	TArray<FPawnLogLine> PawnLog;
	/** Who fired each projectile still in the air (ShotFired), so its hit names the shooter. */
	TMap<uint32, colony::Entity> ShotBy;
	TMap<uint32, colony::DefId> ShotGun;

	FPanelsStats Stats;
	float TopLeftBottom = 0.0f;
	uint64 TopLeftFrame = 0;
};
