#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SpellSightSubsystem.generated.h"

class AActor;
class UMaterialInterface;
class UPostProcessComponent;
class UPrimitiveComponent;
class USimSubsystem;
class UStaticMeshComponent;

/**
 * What the caster's side sees in a starless maw (sneed 2026-12-26, docs/design/abilities.md): the black is there for them too, but whoever is
 * in it stands out of it as an outline, red for enemies, green for their own and their allies, pale for animals that mean no harm, yellow for what is built.
 * A custom stencil on each (MindArtData.h) and one post process for every camera; nothing is marked while no maw stands.
 */
UCLASS()
class RIM3D_API USpellSightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Outlined in the last frame that had any (smoke test `spells`). */
	int32 GetPeople() const { return People; }
	int32 GetBuilt() const { return Built; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FWas
	{
		bool bDrawn = false;
		int32 Stencil = 0;
		uint64 Seen = 0;
	};

	bool EnsureScene();
	void Mark(UPrimitiveComponent* Part, int32 Stencil);
	void MarkActor(const AActor* Actor, int32 Stencil);
	void MarkInside(const USimSubsystem& Source);
	void Clear(bool bAll);

	TMap<TWeakObjectPtr<UPrimitiveComponent>, FWas> Marks;
	int32 GhostsUsed = 0;
	int32 People = 0;
	int32 Built = 0;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Picture;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Outline;
	/** Built things are instances among many: stand-ins in their places, drawn only into the outline. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Ghosts;
};
