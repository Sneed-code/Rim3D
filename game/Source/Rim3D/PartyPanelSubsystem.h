#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"

#include "PartyPanelSubsystem.generated.h"

class USimSubsystem;

/** What the window drew and did (smoke test `party`). */
struct FPartyPanelStats
{
	int32 WindowFrames = 0;
	int32 LineFrames = 0;
	int32 Rows = 0;
	int32 CommandsSent = 0;
};

/**
 * The player's party on screen (sneed 2027-01-01, docs/design/party.md), ImGui. The sim decides everything (PlayerParty.h);
 * this only sends PartyCommand.
 *
 * - P (ERim3DAction::Party): the selected colonists (however they were selected) go into the party, or out of it when they
 *   are all in it. Walking: the colonist you look at. Nobody selected or looked at: the party window.
 * - Shift+P: come with me / go about your business, which only matters on the colony's own map.
 * - The window: that toggle, wait here, come along, send home, let go; the quick groups 1 to 9; everybody in it with what
 *   they are at, wherever they are.
 *
 * Console: Party.UI 0|1, Party.Open.
 */
UCLASS()
class RIM3D_API UPartyPanelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsOpen() const { return bOpen; }
	void SetOpen(bool bInOpen) { bOpen = bInOpen; }
	/** True while the window is up, or on the frame Esc closed it (so that Esc does not open the menu too). */
	bool TakesEscape() const;

	/** The P key's work: see above. */
	void PressPartyKey();
	/** These go into the party, or out of it when all of them are in. */
	void ToggleMembers(const TArray<colony::Entity>& Pawns);
	/** They come along at home too, or live their own lives there. */
	void SetCalled(bool bCalled);

	const FPartyPanelStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	USimSubsystem* GetBridge() const;
	bool IsWalking() const;
	/** The colonists the player has selected, or the one looked at while walking. */
	void GetPicked(TArray<colony::Entity>& Out) const;
	void Submit(colony::PartyCommand Command);
	void UpdateCursor(bool bWant);
	void DrawWindow(USimSubsystem& Bridge);
	void DrawGroups(USimSubsystem& Bridge, float Scale);
	void DrawMembers(USimSubsystem& Bridge, float Scale);
	void DrawLine(USimSubsystem& Bridge);

	bool bOpen = false;
	bool bCursorTaken = false;
	uint64 EscFrame = 0;
	FPartyPanelStats Stats;
};
