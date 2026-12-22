#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/GroundSurface.h"

#include <vector>

#include "GroundSurfaceSubsystem.generated.h"

namespace colony
{
class Sim;
}

class USimSubsystem;
class UTexture2D;

/**
 * Wet muddy ground (docs/design/ground-surface.md), all cosmetic: puddles that fill hollows and worn ruts while it rains
 * and dry after, and tracks worn into soft ground where pawns and animals walk. The numbers live in colony::GroundSurface
 * (plain C++, tested with the sim), fed here with the weather's rain, the outdoor temperature and the paths the sim keeps
 * (colony::BaseWear). Each
 * update writes one texel per cell into T_GroundState (made at run time, B8G8R8A8: R puddle, G wear, B the ground's own
 * mud, A damp) and hands it to the terrain material with its graphics levels.
 *
 * Graphics options (each Off, Low, High; docs/design/graphics-options.md): Gfx.GroundDetail (scanned mud layer and height
 * blending; High adds parallax depth), Gfx.Puddles (High adds rain rings on the water), Gfx.MudTracks (Low updates every
 * 4 real seconds, High every second). Ground.Dump logs the state; Ground.Rain forces rain for looking at.
 */
UCLASS()
class RIM3D_API UGroundSurfaceSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& InCollection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	const colony::GroundSurface& GetSurface() const { return Surface; }
	/** Updates run and texture uploads since the map was built; cells with water and with tracks now. */
	int32 GetUpdates() const { return Updates; }
	int32 GetUploads() const { return Uploads; }
	/** The graphics levels in use now (0 Off, 1 Low, 2 High). */
	int32 GetDetailLevel() const;
	int32 GetPuddleLevel() const;
	int32 GetTrackLevel() const;
	/** One line on the state of things, for the log (Ground.Dump) and smoke tests. */
	FString Describe() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Rebuild();
	// The paths feet have worn, from the sim (BaseWear).
	void ReadPaths(const colony::Sim& Sim);
	void Update(float GameSeconds);
	void Upload();
	void PushToTerrain();
	void LoadTuning();

	TWeakObjectPtr<USimSubsystem> Bridge;
	colony::GroundSurface Surface;
	UPROPERTY()
	TObjectPtr<UTexture2D> StateTexture;
	TArray<uint8> Texels;
	int32 BuiltGeneration = -1;
	const void* BuiltSim = nullptr;
	double LastGameSeconds = -1.0;
	float PendingGameSeconds = 0.0f;
	float SinceUpdate = 0.0f;
	bool bWasActive = false;
	bool bTuningLoaded = false;
	std::vector<float> Paths;
	int32 Updates = 0;
	int32 Uploads = 0;
	float LastStepMs = 0.0f;
};
