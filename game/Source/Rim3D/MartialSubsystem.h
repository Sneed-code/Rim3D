#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include "KeyBindings.h"

#include "MartialSubsystem.generated.h"

class AProtagonistPawn;
class USimSubsystem;
struct FAbilityTile;

namespace colony
{
	struct AbilityDef;
	struct AbilityView;
	struct MartialView;
	struct Snapshot;
}

/** What it drew and did (smoke test `spells`). */
struct FMartialStats
{
	int32 CommandsSent = 0;
	int32 MarkerFrames = 0;   // frames the place of a leap or the marks of a steel wind strike were shown
	int32 MoveFrames = 0;     // frames the player was at a move
	int32 Landings = 0;
	int32 Punches = 0;        // of a flurry, kicks too
	int32 KickFrames = 0;     // frames a last kick was up at a head
	int32 GuardFrames = 0;    // frames a guard's wall was drawn
	int32 Guarded = 0;        // what struck one
	int32 Hits = 0;           // blows, breaks and shoves that were heard and felt
	float MostBlur = 0.0f;    // the strongest speed blur asked for
};

/**
 * The martial arts on screen (docs/design/martial-arts.md). The sim decides everything (colony::MartialSystem); this reads the keys
 * while you walk your character, sends the commands and adds what is seen, heard and felt:
 *
 * - Dash (Num 1): at once, the way the crosshair points or at whoever you are locked on to.
 * - Heroic leap (Num 2) and steel wind strike (Num 0): hold the key and it shows where you land, or whom you will strike and in
 *   which order; let go and you do it. The right mouse button thinks better of it. A tap goes at once.
 * - Whirlwind (Num 3): the key, and the key again to end it early.
 * - Flurry of blows and guard: at once, the same way as a dash; the key again breaks it off. A guard turns after the crosshair.
 *
 * The body itself is ASimPawnActor's (the clip, the turning), the blur UShooterFeelSubsystem's, with a switch of its own.
 */
UCLASS()
class RIM3D_API UMartialSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The bar's tile of a martial art: its colour, the uses it has left, whether it is under way. False: not one. */
	bool FillTile(int32 Slot, FAbilityTile& Tile) const;
	/** The key of a leap or a steel wind strike is held: the right mouse button is this one's. */
	bool IsAiming() const { return AimSlot >= 0; }

	/** Somebody's move in this snapshot, or none. */
	static const colony::MartialView* Find(const colony::Snapshot& Snapshot, colony::Entity Pawn);
	/** The move takes the body along, not their own feet (a whirlwind leaves the feet to them). */
	static bool IsBareHanded(uint8 Kind) { return colony::abilityBareHands(static_cast<colony::AbilityKind>(Kind)); }
	static bool Carries(const colony::Snapshot& Snapshot, colony::Entity Pawn);
	/** In a flurry or a guard. */
	static bool Moves(const colony::Snapshot& Snapshot, colony::Entity Pawn);
	/** Which way somebody who whirls, or whose move turns them, faces now, degrees, between the last two steps. False: they don't. */
	static bool GetWhirlYaw(const USimSubsystem& Source, colony::Entity Pawn, float& OutYaw);

	/** For the smoke test: that slot's move at a point (metres), as the key would. */
	void UseForTest(int32 Slot, const FVector& At);
	const FMartialStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	const colony::AbilityView* FindMine() const;
	AProtagonistPawn* GetWalker() const;
	const colony::AbilityDef* DefOf(int32 Slot) const;
	ERim3DAction KeyOf(int32 Slot) const;
	void Press(int32 Slot);
	void Aim(int32 Slot);
	void Send(colony::AbilityAction Action, int32 Slot);
	void StopAiming();
	void DrawAim(int32 Slot);
	void OnSimEvent(const colony::Event& Event);
	void DrawMoves(float DeltaTime);
	void DrawKicks(float DeltaTime);
	void DrawGuard(const colony::MartialView& View, float DeltaTime);
	void DrawCover(const colony::MartialView& View, float DeltaTime);
	void Shake(const FVector& At, float Degrees, float Seconds) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	FMartialStats Stats;
	/** What the key was pressed for, till it is let go. */
	int32 AimSlot = -1;
	FVector AimPoint = FVector::ZeroVector;
	bool bOpen = false;
	bool bMouseTaken = false;
	colony::Entity Lock = colony::kNoEntity;
	float SprayIn = 0.0f;
	/** Where the player's guard was last told to face. */
	FVector2D GuardWay = FVector2D::ZeroVector;
	/** Seconds since a guard was struck, by whose it is. */
	TMap<uint32, float> Struck;
	/** Whoever is under a flurry: which blow came last, and how long ago. */
	struct FCover
	{
		int32 Blow = 0;
		float Since = 9.0f;
	};
	TMap<uint32, FCover> Covered;
	/** Whose leg is on its way to somebody's head, how high (metres over their ground) and how far it is. */
	TMap<uint32, FVector2f> Kicks;
};
