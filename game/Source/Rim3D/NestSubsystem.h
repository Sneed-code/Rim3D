#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "NestSubsystem.generated.h"

class AActor;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The harpies' nests (docs/design/harpies.md "Nests"), drawn where the sim has them: one woven nest each, as wide as the sim's,
 * turned its own way and tipped with the ground under it. Cosmetic; the sim says who is home and who is held there.
 */
UCLASS()
class RIM3D_API UNestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** For the smoke test: nests drawn now. */
	int32 GetDrawn() const { return Drawn.Num(); }
	bool HasModel() const { return Model != nullptr; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FNest
	{
		uint32 Id = 0;
		FVector Place = FVector::ZeroVector;
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		bool bSeen = false;
	};

	TArray<FNest> Drawn;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Model;
	bool bLooked = false;
	float UntilLook = 0.0f;
};
