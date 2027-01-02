#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "Templates/SharedPointer.h"

#include "LiveGasPlan.h"

class UObject;
class UTextureRenderTargetVolume;

/** A stretch of the world a fire is worked out in: a cube of LiveGasPlan::Cells cells each way, but for a miasma. Metres, seen from the burst's place. */
struct FLiveGasBox
{
	FVector3f Low = FVector3f::ZeroVector;
	float Cell = 0.1f;

	FIntVector Cells = FIntVector(LiveGasPlan::Cells);

	float Wide() const { return Cell * static_cast<float>(Cells.X); }
	float High() const { return Cell * static_cast<float>(Cells.Z); }
};

/** Something that moves through the fire, as a capsule: a body, an animal, a crate in flight. Metres, metres a second. */
struct FLiveGasBody
{
	FVector3f A = FVector3f::ZeroVector;
	FVector3f B = FVector3f::ZeroVector;
	float Fat = 0.2f;
	FVector3f Speed = FVector3f::ZeroVector;
};

/** Icy wind that is blown out of somewhere, in place of a burst (docs/design/abilities.md "Cone of cold"). Metres, seen from its place. */
struct FLiveGasBlast
{
	FVector3f Mouth = FVector3f(0.0f, 0.0f, 1.3f);
	FVector3f Way = FVector3f::ForwardVector;
	float HalfWide = 0.55f;
	float Speed = 46.0f;   // metres a second as it comes out
};

/**
 * Fire that is driven, in place of a burst: breathed out of a mouth, or a ring that runs out over the ground from whoever stands in its
 * middle (docs/design/abilities.md "Dragon's breath", "Blast wave"). Metres, seen from its place.
 */
struct FLiveGasFlame
{
	bool bRing = false;
	FVector3f Mouth = FVector3f(0.0f, 0.0f, 1.5f);   // a ring: the foot it runs out from
	FVector3f Way = FVector3f::ForwardVector;
	float HalfWide = 0.07f;   // the mouth...
	float WideAtEnd = 1.9f;   // ...and the cone at its reach
	float Speed = 30.0f;      // metres a second as it comes out
	float Seconds = 0.7f;     // a breath lasts
	float Slows = 0.5f;       // a ring: the share of its speed it still has at its reach
};

/** Living black that stands over a spot until it is shut, in place of a burst (docs/design/abilities.md "Starless maw"). */
struct FLiveGasInk
{
	float HeartUp = 0.5f;
};

/** Ink thrown out where a shadowbolt breaks, in place of a burst (docs/design/abilities.md "Shadowbolt"). Metres, seen from its place on the ground. */
struct FLiveGasGloom
{
	float HeartUp = 1.2f;
	FVector3f Way = FVector3f::ForwardVector;  // the way the bolt came
};

/** Cold that runs out over the ground as a ring, in a miasma's low box (docs/design/abilities.md "Frost nova"). */
struct FLiveGasNova
{
	float Speed = 18.0f;   // metres a second its front runs, as the sim's does
	float GroundLow = 0.0f;
	float GroundSpan = 0.05f;
};

/** Heavy vapour that wells up out of a hole in the ground and lies about it until it is shut (docs/design/void-rift.md). */
struct FLiveGasMiasma
{
	float Hole = 2.0f;     // metres from the hole's middle to its edge, once it is open
	/** The lowest ground in its box, metres from its place, and how much higher the highest is. */
	float GroundLow = 0.0f;
	float GroundSpan = 0.05f;
};

/**
 * One burst of fire, worked out live on the graphics card (docs/design/abilities.md "Live fire"): how the hot gas is flung out, goes
 * round walls and people, through doors and windows, burns, rolls up, rises and turns to smoke. Nothing of it is played back; the
 * same burst comes out differently wherever it goes off.
 *
 * The game says what stands there (SetCells, once for each of the four boxes it grows through, and again when something changed)
 * and what moves (Advance, each frame). What there is to see is in two volume textures, which LiveGasLook.ush marches through.
 * All of the game thread's; the work is sent on to the render thread.
 */
class LIVEGAS_API FLiveGasFire
{
public:
	static constexpr int32 MostBodies = 24;

	/** The two textures a fire is seen by: heat, soot, sky and glow; dust and sun. Keep them in a UPROPERTY; they can be used
	 *  again. `bLow`: for a miasma, whose box is another shape and which has its ground in the second as well. */
	static bool MakeTargets(UObject* Outer, UTextureRenderTargetVolume*& Look, UTextureRenderTargetVolume*& More, bool bLow = false);
	/** This graphics card can do it. */
	static bool IsSupported();

	/** `ReachM` how far the fire goes in the open; `HeartUpM` how high over the ground it goes off; `ToSun` for the smoke's shadows. */
	FLiveGasFire(float ReachM, float HeartUpM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	/** The same for a blast of icy wind that goes `ReachM` far. It has one box from first to last. */
	FLiveGasFire(const FLiveGasBlast& Blast, float ReachM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	/** The same for a starless maw `ReachM` wide each way. It has one box, and lasts until Shut and a little over. */
	FLiveGasFire(const FLiveGasInk& Ink, float ReachM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	/** The same for the miasma of a void rift, `ReachM` wide each way. It has one box, and lasts until Shut and a little over. */
	FLiveGasFire(const FLiveGasMiasma& Miasma, float ReachM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	/** The same for where a shadowbolt breaks, whose ink goes `ReachM` far. It has one box from first to last. */
	FLiveGasFire(const FLiveGasGloom& Gloom, float ReachM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	/** The same for a frost nova whose ring runs `ReachM` far. It has one low box, as a miasma, and the same two textures (MakeTargets, bLow). */
	FLiveGasFire(const FLiveGasNova& Nova, float ReachM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	/** The same for a breath or a ring of fire that goes `ReachM` far. It has one box from first to last. */
	FLiveGasFire(const FLiveGasFlame& Flame, float ReachM, uint32 Seed, const FVector2f& Wind, const FVector3f& ToSun);
	~FLiveGasFire();
	UE_NONCOPYABLE(FLiveGasFire);

	/** The box it is worked out in from LiveGasPlan::StageAt[Stage] on. */
	FLiveGasBox BoxOf(int32 InStage) const;
	/** What is solid in that box, a byte a cell (above 127: solid), x first, then y, then z. */
	void SetCells(int32 InStage, TArray<uint8>&& Solid);
	bool HasCells(int32 InStage) const { return InStage >= 0 && InStage < LiveGasPlan::Stages && !Cells[InStage].IsEmpty(); }

	/** Goes on by that long and leaves what is to be seen in the two textures. False if it can't: no cells for its box yet. */
	bool Advance(float Seconds, TConstArrayView<FLiveGasBody> Bodies, UTextureRenderTargetVolume& Look, UTextureRenderTargetVolume& More);

	float GetAge() const { return Age; }
	float GetReach() const { return Reach; }
	const FVector2f& GetWind() const { return Wind; }
	bool IsOver() const;
	/** A starless maw closes: what is there is drawn back in. */
	void Shut();
	bool IsInk() const { return bInk; }
	bool IsMiasma() const { return bMiasma; }
	bool IsGloom() const { return bGloom; }
	bool IsNova() const { return bNova; }
	/** Its box is a miasma's: wide, low, counted from the ground. */
	bool IsLow() const { return bMiasma || bNova; }
	const FLiveGasNova& GetNova() const { return Nova; }
	const FVector3f& GetHeart() const { return Heart; }
	/** How far open the hole is now, 0 to 1; and what its ground is, when it was dug or built on. */
	void SetOpen(float Share) { Open = FMath::Clamp(Share, 0.0f, 1.0f); }
	void SetGround(float InLow, float InSpan) { Miasma.GroundLow = Nova.GroundLow = InLow; Miasma.GroundSpan = Nova.GroundSpan = InSpan; }
	const FLiveGasMiasma& GetMiasma() const { return Miasma; }
	/** The hole's ragged edge is its own (RiftEdge). */
	uint32 GetSeed() const { return Seed; }
	float GetOpen() const { return Open; }
	/** Seconds since it was shut; below 0: it stands open. */
	float GetShutAge() const { return ShutAt < 0.0f ? -1.0f : Age - ShutAt; }
	bool IsCold() const { return bCold; }
	bool IsFlame() const { return bFlame; }
	const FLiveGasFlame& GetFlame() const { return Flame; }
	/** How many boxes it is worked out in, one after the other. */
	int32 GetBoxes() const { return bCold || bInk || bMiasma || bFlame || bGloom || bNova ? 1 : LiveGasPlan::Stages; }
	const FLiveGasBlast& GetBlast() const { return Blast; }
	/** The mouth moves with the hands; `bBlows` false: broken off, what is out goes on. */
	void MoveMouth(const FVector3f& Mouth, bool bBlows);
	/** The box the textures show now. */
	const FLiveGasBox& GetBox() const { return Shown; }
	/** Steps worked out so far, for the smoke test. */
	int32 GetSteps() const { return Steps; }

private:
	struct FHeld;

	bool SolidAt(float X, float Y, float Z) const;

	TSharedPtr<FHeld, ESPMode::ThreadSafe> Held;  // what the graphics card keeps from one frame to the next
	TStaticArray<TArray<uint8>, LiveGasPlan::Stages> Cells;
	LiveGasPlan::FPiece Pieces[LiveGasPlan::Pieces];
	FLiveGasBox Shown;
	FVector3f Heart = FVector3f::ZeroVector;
	FVector3f Sun = FVector3f::UpVector;
	FVector2f Wind = FVector2f::ZeroVector;
	uint32 Seed = 1;
	float Reach = 4.5f;
	float Age = 0.0f;
	float Owed = 0.0f;
	int32 Stage = INDEX_NONE;
	int32 Steps = 0;
	bool bCellsNew = true;
	bool bCold = false;
	bool bInk = false;
	bool bMiasma = false;
	bool bFlame = false;
	bool bGloom = false;
	bool bNova = false;
	FLiveGasGloom Gloom;
	FLiveGasNova Nova;
	FLiveGasFlame Flame;
	FLiveGasMiasma Miasma;
	float Open = 0.0f;
	float ShutAt = -1.0f;
	bool bBlowing = true;
	FLiveGasBlast Blast;
	FVector3f ColdFrom = FVector3f::ZeroVector;  // where the mouth was at first: the box stays there
};
