#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include "KeyBindings.h"

#include "TalentMovesSubsystem.generated.h"

class USimSubsystem;
struct FAbilityTile;

namespace colony
{
	struct TalentView;
}

/** What the bar drew and did (smoke test `profile`). */
struct FTalentMovesStats
{
	int32 BarFrames = 0;
	int32 MovesUsed = 0;   // keys pressed that sent a command
	int32 MovesSeen = 0;   // TalentMoveUsed events that came back
};

/**
 * The main character's talent moves in play (docs/design/talents.md, "Moves"): one a tree, on the number keys 1 to 4 in the
 * order of the trees (rebindable), their tiles on the abilities' bar (UAbilitySubsystem, abilities.md), and how they look going off.
 *
 * - A tile shows the talent's picture, its key, a dark cover that runs down while it comes back, and a bright edge while it works.
 * - While one works the edges of the screen glow in its colour; the field barrier has a bar of what it still holds under the health and stamina bars.
 * - The force wave throws a ring of dust out along the ground (UBlastFxSubsystem::AddSlamImpact).
 *
 * Nothing is drawn, and the number keys do what they always did, until a move is learned. Console: Talents.Bar 0|1.
 */
UCLASS()
class RIM3D_API UTalentMovesSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Uses the move of the tree at this place (0 to 3). False (nothing sent) when it isn't learned. */
	bool UseMove(int32 TreeIndex);
	/** True when this key is a learned move's while walking: the speed keys 1 to 3 stay quiet then (USimSubsystem::HandleKey). */
	bool TakesKey(const FKey& Key) const;
	/** The key action of the tree at this place (0 to 3). */
	static ERim3DAction ActionOf(int32 TreeIndex);

	/** The learned moves' tiles for the bar at the foot of the screen (UAbilitySubsystem draws it), in the order of their keys. */
	void GetTiles(TArray<FAbilityTile>& Out) const;

	const FTalentMovesStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void OnSimEvent(const colony::Event& Event);
	/** The walked main character's talents, or null (not walking, or another colonist). */
	const colony::TalentView* FindTalents() const;
	void DrawWorking(const USimSubsystem& Source, const colony::TalentView& Talents);

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FTalentMovesStats Stats;
};
