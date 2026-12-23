#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ArenaShowSubsystem.generated.h"

class AActor;
class ASimPawnActor;
class UCanvas;
class UDistrictSubsystem;
class USceneCaptureComponent2D;
class USimPawnSubsystem;
class USimSubsystem;
class UTextureRenderTarget2D;

namespace colony
{
	struct ArenaView;
}

/** What the arena's show does (smoke test `devtravel`, phase devtravel_arena). */
struct FArenaShowStats
{
	int32 Sheets = 0;      // times the screens' picture was drawn
	int32 PitShots = 0;    // pictures the pit's camera took
	int32 Cuts = 0;        // times it changed its place
	int32 Portraits = 0;   // fighters' faces taken
	int32 NearFans = 0;    // spectators who are real pawns now
	double SheetMs = 0.0;  // the last one, game thread
};

/**
 * The stadium's show (docs/design/arena.md): its lamp screens follow the match the sim plays (Snapshot::arena), and the
 * spectators nearest the camera are the game's own dressed pawns.
 *
 * Screens: one 512 x 512 picture, a pixel per lamp, in the layout of tools/citygen/district/venue_broadcast.py; drawn four times
 * a second and only while a screen is in sight. A small camera over the sand gives its moving picture (8 a second, cutting
 * between fixed places), from the Medium setting up. Without a match the screens keep their own still picture.
 *
 * Spectators: the stands are filled with cheap figures (UDistrictSubsystem). Those a few metres from the camera are swapped for
 * pawns of the same sex, skin and clothes colours, seated with the same clips; how many, by the graphics setting.
 */
UCLASS()
class RIM3D_API UArenaShowSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	const FArenaShowStats& GetStats() const { return Stats; }
	/** Whether a lamp screen is in the camera's view and near enough to read. */
	bool IsScreenInSight() const { return bScreenInSight; }

	virtual void Tick(float DeltaTime) override;
	virtual void Deinitialize() override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One of the pawns in the stands. */
	struct FFan
	{
		TWeakObjectPtr<ASimPawnActor> Pawn;
		int32 Figure = -1;
		int32 Seat = -1;  // in the district's list, -1 while waiting
		bool bLooks = false;
		bool bDressed = false;
		bool bSeated = false;  // its clip runs
		bool bHidesFigure = false;
		bool bNew = true;
		float SeatedFor = 0.0f;
		FVector Shift = FVector::ZeroVector;  // brings its hips over the seat: every clip sits a little off the pawn's own spot
	};

	void UpdateScreens(const UDistrictSubsystem& District, const USimSubsystem& Bridge, const colony::ArenaView& Arena, float DeltaTime);
	void DrawSheet(const colony::ArenaView& Arena);
	void DrawWide(UCanvas& Canvas, const colony::ArenaView& Arena);
	void DrawTall(UCanvas& Canvas, const colony::ArenaView& Arena);
	void DrawCard(UCanvas& Canvas, const colony::ArenaView& Arena);
	void TakePit(const USimSubsystem& Bridge, const colony::ArenaView& Arena);
	bool TakePortrait(int32 Side, const ASimPawnActor& Fighter);
	void MakeCamera();
	UTextureRenderTarget2D* MakeTarget(int32 Width, int32 Height, bool bMips);

	void UpdateFans(const UDistrictSubsystem& District, const FVector& Eye, int32 Quality);
	void PrepareFan(FFan& Fan, USimPawnSubsystem& Pawns);
	void ShowFigure(const UDistrictSubsystem& District, int32 Seat, bool bShow) const;
	void DropFans();

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Sheet;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Pit;

	UPROPERTY()
	TArray<TObjectPtr<UTextureRenderTarget2D>> Faces;

	UPROPERTY()
	TObjectPtr<AActor> CameraActor;

	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> Camera;

	TArray<FFan> Fans;
	FArenaShowStats Stats;
	int32 SeenGeneration = -1;
	int32 FacesBout = -1;
	bool bFace[2] = {false, false};
	bool bScreenInSight = false;
	bool bPitTaken = false;
	int32 Shot = 0;
	float ShotLeft = 0.0f;
	float SinceSheet = 1.0f;
	float SincePit = 1.0f;
	float SinceFans = 1.0f;
	float Clock = 0.0f;
	bool bCheering = false;
};
