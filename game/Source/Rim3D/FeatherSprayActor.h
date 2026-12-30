#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "GoreFeathers.h"

#include <vector>

#include "FeatherSprayActor.generated.h"

class UProceduralMeshComponent;
class USkeletalMeshComponent;

/**
 * Feathers knocked out of a wing (docs/design/blood.md "Feathers"): one actor a hit, all its feathers in two meshes (clean and
 * bloody) in the wings' own material and colours. They burst out with the blow, lose their speed to the air at once, rock down on
 * the wind and lie on the ground as long as gibs do. Nothing is worked out once they all lie. Cosmetic. GoreFeathers.h is the rule.
 */
UCLASS(NotBlueprintable)
class RIM3D_API AFeatherSprayActor : public AActor
{
	GENERATED_BODY()

public:
	AFeatherSprayActor();

	/** Feathers out of `Wings` (a harpy's own wing mesh: its colours) at `At`, for a blow of `Damage` along `Dir`; `bWingOff`: a wing
	 *  went with it. Fewer when many are flying. Null when there is nothing to draw them with. */
	static AFeatherSprayActor* Spray(UWorld* World, const USkeletalMeshComponent& Wings, const FVector& At, const FVector& Dir, float Damage, bool bWingOff, bool bSharp);
	/** Feathers in this world now (for the smoke test). */
	static int32 CountLive(const UWorld* World);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Draw(bool bFirst);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Meshes[2];  // clean, bloody
	std::vector<gorefeather::Feather> Feathers;      // cm from the actor
	float Age = 0.0f;
	bool bLying = false;
};
