#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/SkinStretch.h"

#include <vector>

#include "SkinStretchSubsystem.generated.h"

class UMeshComponent;
class USkeletalMeshComponent;
class UTexture2D;

/**
 * Skin that stretches over something moving under it (docs/design/skin-stretch.md): an egg in a belly, a meal in a throat, a grub
 * under a hide. Whoever moves something calls Show every frame; the skin follows by colony::stretch and settles by itself when the
 * calls stop. Four bodies at a time, near the camera. With none it does nothing at all, and the materials do one comparison a point.
 * Pure looks: nothing here reaches the sim.
 */
UCLASS()
class RIM3D_API USkinStretchSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** This frame these things lie on `Way` under Body's skin. `Way` must outlive the call by a second or two (it is a rule's own, static). */
	void Show(USkeletalMeshComponent* Body, const TArray<TObjectPtr<UMeshComponent>>& Worn, const colony::stretch::Way& Way, const std::vector<colony::stretch::Load>& Loads,
		const colony::stretch::Skin& Skin);

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return !Bodies.IsEmpty(); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USkinStretchSubsystem, STATGROUP_Tickables); }

	/** How far the skin over this body is lifted now at the most (cm), for the tests. */
	float GetSwellCm(const USkeletalMeshComponent* Body) const;

private:
	struct FStretched
	{
		TWeakObjectPtr<USkeletalMeshComponent> Body;
		TArray<TWeakObjectPtr<UMeshComponent>> Worn;
		const colony::stretch::Way* Way = nullptr;
		colony::stretch::Tube Tube{1.0f};
		colony::stretch::Skin Skin;
		std::vector<colony::stretch::Load> Loads;  // since the last tick
		int32 Row = 0;
	};
	static void SetRow(const FStretched& One, float Value);
	bool Fill(const FStretched& One, TArray<FLinearColor>& Texels) const;

	TArray<FStretched> Bodies;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Table;
};
