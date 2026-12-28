#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"

#include "WildFirePlan.h"

class UTextureRenderTarget2D;
class UTextureRenderTargetVolume;

/** How fire behaves: the numbers it is worked out with (WildFireSolver.ush). */
struct FWildFireNature
{
	float Lift = 13.0f;    // how hard heat pulls it up
	float Whirl = 14.0f;   // small curls given back
	float Rough = 13.0f;   // how much the air is stirred
	float Rich = 9.0f;     // how much vapour comes off what burns
	float Sooty = 0.05f;   // how much of it ends as smoke
};

/** Something that moves through the fire, as a capsule. Metres, in the fire's own space; metres a second. */
struct FWildFireCapsule
{
	FVector3f A = FVector3f::ZeroVector;
	FVector3f B = FVector3f::ZeroVector;
	float Fat = 0.2f;
	FVector3f Speed = FVector3f::ZeroVector;
	float Burn = 0.0f;   // how hard it burns all over
	bool bAir = false;   // no body, only a place where something burns
};

/** What one of the boxes has to do this frame. */
struct FWildFireBoxWork
{
	FVector3f Low = FVector3f::ZeroVector;
	FIntVector Shift = FIntVector::ZeroValue;   // cells it has moved since the last frame
	bool bFresh = false;                        // begin again with still air
	TArray<float, TInlineAllocator<4>> Steps;   // seconds each; none: it stands still
};

/** One frame's work, sent from the game thread to the render thread. */
struct FWildFireFrame
{
	float Clock = 0.0f;
	FVector2f Wind = FVector2f::ZeroVector;     // metres a second
	FVector3f Sun = FVector3f::UpVector;
	FWildFireNature Nature;

	float MapStep = 0.0f;                       // seconds the fire goes on over the ground
	FIntPoint MapShift = FIntPoint::ZeroValue;  // texels
	bool bFreshMap = false;
	FVector2f MapLow = FVector2f::ZeroVector;
	TArray<uint32> Cells;                       // what burns, four bytes a square metre; empty: as it was

	FWildFireBoxWork Near;
	FWildFireBoxWork Stock;
	FWildFireBoxWork Smoke;
	int32 Moment = 0;                           // where the stock's first step goes

	TArray<uint32> Solids;                      // new solid cells for the near box, four to a number; empty: as they were
	FIntVector SolidsShift = FIntVector::ZeroValue;   // cells from the place they were gathered for to where the box is now
	TArray<FWildFireCapsule> Bodies;
};

/** The textures there is to see (WildFireLook.ush reads them). Kept by UWildFireSubsystem. */
struct FWildFireLooks
{
	UTextureRenderTargetVolume* Near = nullptr;
	UTextureRenderTargetVolume* Stock = nullptr;
	UTextureRenderTargetVolume* Smoke = nullptr;
	UTextureRenderTarget2D* Map = nullptr;
	UTextureRenderTarget2D* Reach = nullptr;
};

/** Works a fire out on the graphics card (docs: README.md). All of the game thread's; the work is sent on. */
class FWildFireGpu
{
public:
	static constexpr int32 MostBodies = 24;

	FWildFireGpu();
	~FWildFireGpu();

	static bool IsSupported();
	static UTextureRenderTargetVolume* MakeVolume(UObject* Outer, const FIntVector& Size);
	static UTextureRenderTarget2D* MakeFlat(UObject* Outer, int32 Across);

	void Send(FWildFireFrame&& Frame, const FWildFireLooks& Looks);

private:
	struct FHeld;
	TSharedPtr<FHeld, ESPMode::ThreadSafe> Held;
};
