#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "JoinedPictures.generated.h"

class AActor;

namespace JoinedPictures
{
	enum class EKind : uint8
	{
		Plain,
		Dress,         // the land's dressing, all of it
		DressHalfDone  // the same, left before all of it was drawn
	};
}

/**
 * One connected world (docs/design/joined-world.md): what stands still on the map you just walked off (its buildings, water,
 * roads, wrecks) stays in the world as a picture while the next map is drawn, so looking back shows the place you left.
 *
 * A drawing system hands its actor here where it used to destroy it (`JoinedPictures::Leave`). If its map was left over the
 * line, the actor is kept, still, until that map is drawn again (its own fresh drawing takes over) or is let go; else it is
 * destroyed at once, as before. The land's dressing takes some seconds to be drawn again, so its picture stays until that is done.
 */
UCLASS()
class RIM3D_API UJoinedPictureSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void Leave(AActor* Actor, int32 BuiltGeneration, JoinedPictures::EKind Kind);
	int32 GetKeptCount() const { return Kept.Num(); }
	/** Whether the tile's picture is kept here right now (the horizon leaves its water out there). */
	bool HasPicture(int32 Tile) const;
	/** Pictures of a tile not walked on yet, made ahead (JoinedAhead.h). */
	int32 GetAheadCount(int32 Tile) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FKept
	{
		TWeakObjectPtr<AActor> Actor;
		int32 Tile = -1;
		bool bAhead = false;
		/** The land's vines, logs and rubble (UProcDressSubsystem): drawn a little every frame, so it is waited for. */
		bool bDress = false;
		int32 LandGeneration = 0;
		/** Seconds the tile has been the one drawn again. */
		float Shown = 0.0f;
	};
	TArray<FKept> Kept;

	/** Keeps the actor as a picture of a tile; of its dressing only the best one. */
	void Keep(AActor* Actor, int32 Tile, bool bAhead, int32 LandGeneration, JoinedPictures::EKind Kind);
};

namespace JoinedPictures
{
	/** Keeps or destroys `Actor`, whose drawing was made at `BuiltGeneration` (USimSubsystem::GetSimGeneration). */
	void Leave(AActor* Actor, int32 BuiltGeneration, EKind Kind = EKind::Plain);

	/** While it lives, what is handed to Leave is a picture of this tile made ahead, not of the map walked off. */
	struct FAheadOf
	{
		explicit FAheadOf(int32 Tile);
		~FAheadOf();
		FAheadOf(const FAheadOf&) = delete;
		FAheadOf& operator=(const FAheadOf&) = delete;
	};
}
