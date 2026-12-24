#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Defs.h"

#include "PowersPanelSubsystem.generated.h"

class APlayerController;
class USimSubsystem;
struct FSimPick;

namespace colony
{
	class Sim;
}

namespace PowersPanel
{
	/** A machine of the colony, alive (docs/design/binders.md): it is selected and ordered like a drafted colonist. */
	bool IsColonyMachine(const colony::Sim& Sim, colony::Entity Thing);
	/** One that works (hauls, builds...) until it is drafted, unlike a war machine, which is always on duty. */
	bool IsWorkerMachine(const colony::Sim& Sim, colony::Entity Thing);
}

/** What the window drew and did (smoke test `binders`). */
struct FPowersPanelStats
{
	int32 WindowFrames = 0;
	int32 HintFrames = 0;
	int32 PowerRows = 0;
	int32 MachineRows = 0;
	int32 WreckRows = 0;
	int32 ItemRows = 0;
	int32 CommandsSent = 0;
};

/**
 * Resonance and machines on screen (docs/design/resonance.md, binders.md), ImGui: one window, Caps Lock.
 *
 * - Whose: the colonist the player walks, else the one selected in the overseer view.
 * - Powers: level, strain and focus, a button for each power they know; Meditate; the seeds, primers and binder links in
 *   the bag or lying about, with Use.
 * - Machines: bandwidth, orders to all (guard, follow, recharge) and to each one, dead Remnant machines near enough to raise,
 *   and mending.
 * - Using a power, walking: pick it in the window or with the next-power key, then Left Alt uses it on what the crosshair is on
 *   (or the enemy locked on to). In the overseer view a click on a power waits for a click on its target; right click or
 *   Esc calls it off.
 *
 * Console: Powers.UI 0|1, Powers.Open.
 */
UCLASS()
class RIM3D_API UPowersPanelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsOpen() const { return bOpen; }
	void SetOpen(bool bInOpen) { bOpen = bInOpen; }
	bool HasCursor() const { return bCursorTaken; }
	/** True while the window or an aim is up, or on the frame Esc closed it (so that Esc does not open the menu too). */
	bool TakesEscape() const;

	/** The colonist the window is about, or kNoEntity. */
	colony::Entity GetActor() const;
	/** The power Left Alt uses; the first one known until another is picked. Not valid when they know none. */
	colony::DefId GetChosenPower() const;
	void ChoosePower(colony::DefId Power) { Chosen = Power; }
	void NextPower();
	/** Uses the chosen power at what the ray meets. False when there is nothing it could be used on. */
	bool CastAlong(const FVector& Origin, const FVector& Direction);
	/** The overseer view: the next left click picks the target. */
	void BeginAim(colony::DefId Power);
	bool IsAiming() const { return bAiming; }
	void CancelAim() { bAiming = false; }
	/** A left click while aiming. True when it was taken. */
	bool HandleAimClick(const FSimPick& Pick);

	/** SpecialOrderCommand for the actor: "use", "raise", "mend", "meditate", "stop". */
	bool Order(const char* Action, colony::Entity Target = colony::kNoEntity);
	/** "machine:guard" and so on for one machine, "machines:guard" for all. */
	void OrderMachine(const FString& Action, colony::Entity Machine = colony::kNoEntity);

	const FPowersPanelStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	bool IsWalking() const;
	void Submit(colony::Command Command);
	bool CastAt(colony::DefId Power, colony::Entity Target, colony::CellPos Cell);
	void UpdateCursor(bool bWant);
	void DrawWindow(USimSubsystem& Bridge, colony::Entity Pawn);
	void DrawPowers(USimSubsystem& Bridge, colony::Entity Pawn, float Scale);
	void DrawMachines(USimSubsystem& Bridge, colony::Entity Pawn, float Scale);
	void DrawHint(USimSubsystem& Bridge, colony::Entity Pawn);

	bool bOpen = false;
	bool bCursorTaken = false;
	bool bAiming = false;
	uint64 EscFrame = 0;
	colony::DefId Chosen;
	FPowersPanelStats Stats;
};
