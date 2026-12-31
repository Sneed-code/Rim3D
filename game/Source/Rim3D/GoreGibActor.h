#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Loose.h"

#include "GoreRag.h"
#include "GoreSlack.h"

#include "GoreGibActor.generated.h"

class UProceduralMeshComponent;

/**
 * One chunk of a body whose trunk burst (docs/design/body-health.md part F, "Trunks burst"): a lump of meat, a bone
 * shard, a rib or a dark wet lump (GoreMakeGibChunk), thrown out from where the trunk lay. It flies by its own small
 * sums like a severed piece (the drawn ground has no physics shape): gravity, bounces on the sim's ground, tumbling,
 * a splat of blood where it first comes down. It lies as long as blood does (`Gore.GibSeconds`, 5 minutes, sneed's
 * blood fade) and then shrinks away. At most `Gore.GibMax` lie at once (the oldest go first). Cosmetic: the sim
 * keeps no gibs.
 */
UCLASS(NotBlueprintable)
class RIM3D_API AGoreGibActor : public AActor
{
	GENERATED_BODY()

public:
	AGoreGibActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The clothes left on it hang, flutter and settle by themselves until they lie still (GoreRag.h). */
	void SetRag(TUniquePtr<FGoreRag> InRag) { Rag = MoveTemp(InRag); }
	bool HasRag() const { return Rag.IsValid(); }
	/** Its jaw, tongue and ears hang limp (GoreSlack.h). */
	void SetSlack(TUniquePtr<FGoreSlack> InSlack);
	bool HasSlack() const { return Slack.IsValid(); }
	/** Thrown: a speed in cm/s and a spin in degrees a second. `InRadius`: how far its middle rests over the ground, cm.
	 *  `bInSplat`: it leaves a splat of blood where it first lands. */
	void Throw(const FVector& InVelocity, const FRotator& InSpin, float InRadius, bool bInSplat);
	/** Knocked by a bullet or blast: a change of speed in cm/s; one at rest flies again. */
	void Push(const FVector& DeltaVelocity);
	void SetChunk(UProceduralMeshComponent* InChunk) { Chunk = InChunk; }
	/** The axis (actor space) that ends up pointing up or down when it comes to rest: a slab of flesh lies on its skin or
	 *  its raw side, an organ on its flattest side, not balanced on an edge. Zero: wherever it stops. `bUp`: only up (what
	 *  sticks out on the other side, a tail, would be under the ground). */
	void SetRestAxis(const FVector& InAxis, bool bUp = false) { RestAxis = InAxis.GetSafeNormal(); bRestUp = bUp; }
	/** How high its middle lies when it rests on that side, cm, where that was measured (0: not): a giant's trunk is twice as deep
	 *  as a slight one's, a wing hardly anything. */
	void SetRestHeight(float InHeight) { RestHeight = InHeight; }
	float GetRestHeight() const { return RestHeight; }
	/** Heavy, soft and wet: it slaps down and slides to a stop instead of bouncing, smearing blood as it goes. */
	void SetWet(bool bSmears) { bSoft = true; Smears = bSmears ? 5 : 0; }
	/** What it is made of, for the one rule loose things move by (ULooseSubsystem): flesh unless said. `InKg` 0: by its size. */
	void SetMade(colony::loose::Kind InKind, float InKg = 0.0f) { MadeOf = InKind; Kg = InKg; }
	/** That rule moves it: shots, blows, blasts and feet reach it there. */
	bool IsLoose() const { return LooseId != 0; }
	bool IsAtRest() const { return bAtRest; }
	/** Roughly how far it reaches from its middle, cm (a bullet passing this close knocks it). */
	float GetReachCm() const { return FMath::Max(Radius * 2.5f, 8.0f); }
	/** Each gib in this world. */
	static void GetLive(const UWorld* World, TArray<AGoreGibActor*>& Out);
	/** One more gib counted for the cap (the oldest go first when there are too many). */
	static void Track(AGoreGibActor* Gib);
	/** Room for `Count` more under Gore.GibMax: the oldest go. */
	static void MakeRoom(int32 Count);
	bool HasLanded() const { return bLanded; }

	/** How many gibs lie in this world now (for the tests and the cap). */
	static int32 CountLive(const UWorld* World);

	/**
	 * A trunk bursts: `Count` (Gore.GibCount) chunks thrown out from `Centre` (world cm), harder for a bigger `Strength`
	 * (about 1; the damage that burst it over 25), sized by `BodyScale`, with sprays of the victim's blood all round.
	 * Returns how many chunks were made. `bRibs`/`bOffal` false: none of those kinds (meat instead); `SizeScale` sizes them
	 * all; `bSprays` false: no blood sprays of its own (the caller makes them).
	 */
	static int32 Burst(UWorld* World, const FVector& Centre, float BodyScale, float Strength, const FLinearColor& Skin, int32 Seed, colony::Entity Victim,
		int32 CountOverride = -1, bool bRibs = true, bool bOffal = true, float SizeScale = 1.0f, bool bSprays = true);

private:
	/** Moved by the one rule for loose things; false when that is off or can't take it yet: it flies by its own sums. */
	bool FollowLoose();
	void TickRag(float DeltaSeconds);
	void Splat(const FVector& At);
	void Smear(const FVector& At, const FVector& Flat);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Chunk;
	FVector Velocity = FVector::ZeroVector;
	FRotator Spin = FRotator::ZeroRotator;
	FVector RestAxis = FVector::ZeroVector;
	float RestHeight = 0.0f;
	bool bRestUp = false;
	float Radius = 4.0f;
	float Age = 0.0f;
	bool bAtRest = false;
	bool bLanded = false;
	bool bSplat = false;
	bool bSoft = false;
	int32 Smears = 0;               // smears of blood it has left to leave
	FVector Smeared = FVector::ZeroVector;  // where the last one was
	colony::loose::Kind MadeOf = colony::loose::Kind::Flesh;
	float Kg = 0.0f;
	uint32 LooseId = 0;
	TUniquePtr<FGoreRag> Rag;
	TUniquePtr<FGoreSlack> Slack;
};
