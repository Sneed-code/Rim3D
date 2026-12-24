#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "OverseerMapSubsystem.generated.h"

class USimSubsystem;
class UTexture2D;

/** What the small map drew and did (smoke test `quests`). */
struct FOverseerMapStats
{
	int32 Frames = 0;
	int32 PicturesMade = 0;
	/** In the last frame drawn. */
	int32 PlaceMarks = 0;
	int32 PeopleDots = 0;
};

/**
 * The small map in the overseer view (docs/design/world-quests.md "Markers"), bottom right above the bar: the ground, what is
 * built, your people, enemies, and a diamond with a name for every place you know of on the map you look at. Click or drag
 * on it to look there. North (the world map's) is up. The button over it folds it away. Console: OverseerMap.UI 0|1.
 */
UCLASS()
class RIM3D_API UOverseerMapSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool IsFolded() const { return bFolded; }
	void SetFolded(bool bInFolded) { bFolded = bInFolded; }
	/** Moves the overseer camera over a point of the map looked at (metres). */
	bool LookAt(float SimX, float SimY);
	const FOverseerMapStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Draw(const USimSubsystem& Bridge);
	/** The ground and the buildings as a picture: made again every few seconds, and at once for another map or game. */
	void MakePicture(const USimSubsystem& Bridge);

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Picture;

	bool bFolded = false;
	double MadeAt = -1.0;
	int32 MadeForGeneration = -1;
	int32 MadeForTile = MIN_int32;

	FOverseerMapStats Stats;
};
