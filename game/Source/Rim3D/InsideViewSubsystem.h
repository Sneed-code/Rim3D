#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "InsideViewSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class USimSubsystem;
namespace colony { class Sim; }

/**
 * What is inside some buildings (docs/design/lab-grave-art.md): the machine body growing in a vat, the wrapped dead in a mass
 * grave or on a pyre, the earth over a filled one, the embers of a lit one. The sim's rules say which model lies where
 * (colony::insidePieces); here each model is one instanced mesh for all of them. Only looks: nothing collides or is saved.
 * Worked out a few times a second and drawn again only when something changed.
 *
 * Console: Inside.Draw (0 draws none).
 */
UCLASS()
class RIM3D_API UInsideViewSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Pieces drawn now, and pieces whose model is missing (smoke tests). */
	int32 GetPieces() const { return Pieces; }
	int32 GetMissing() const { return Missing; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Clear();
	void Draw(const colony::Sim& Core);

	TWeakObjectPtr<USimSubsystem> Bridge;
	UPROPERTY(Transient)
	TObjectPtr<AActor> DrawActor;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Components;
	TSet<FName> NoModel;       // looked for once and not there
	const colony::Sim* BuiltSim = nullptr;
	int32 BuiltGeneration = -1;
	uint64 BuiltPieces = 0;    // what was drawn, as one number
	float Waited = 0.0f;
	int32 Pieces = 0;
	int32 Missing = 0;
};
