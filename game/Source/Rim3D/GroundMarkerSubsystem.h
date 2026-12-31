#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "GroundMarkerSubsystem.generated.h"

class AActor;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture;

/** What a ground marker is for: its colour and how it turns (docs/design/ground-markers.md). */
enum class EGroundMarkerStyle : uint8
{
	/** Where something will land or strike: the K heroic leap (WoW green). */
	Target,
	/** A friendly area (soft blue). */
	Friendly,
	/** Danger: where a blast or a strike will fall (red). */
	Danger,
};

/**
 * Glowing World of Warcraft style circles on the ground (docs/design/ground-markers.md): a still rim (double ring with a
 * glow, fine tick marks, four chevrons pointing in) and a turning inner layer (a band of rune glyphs, an eight-pointed
 * figure, a dashed ring), projected onto the ground as decals so they lie over slopes, rocks and floors. Cosmetic only.
 *
 * Immediate mode, like DrawDebugCircle: call Draw every frame the marker should show; one not drawn for a frame goes
 * away. Each call site passes its own Key so several markers can show at once and each keeps turning smoothly.
 * Without the art step's material (fight-materials) it falls back to fine debug circles in the same colour.
 */
UCLASS()
class RIM3D_API UGroundMarkerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Shows marker `Key` this frame, centred at `Centre` (world cm, on the ground) and `RadiusCm` across to its edge.
	 *  `Normal`: the way the surface under it faces, for one lying on a wall or a ceiling. */
	void Draw(FName Key, const FVector& Centre, float RadiusCm, EGroundMarkerStyle Style = EGroundMarkerStyle::Target,
		const FVector& Normal = FVector::UpVector);

	/** The tint of a style (linear colour, emissive). */
	static FLinearColor StyleColor(EGroundMarkerStyle Style);
	/** How many markers were drawn last frame (smoke tests). */
	int32 GetShown() const { return Shown; }
	/** True if the decal material is there (else the debug circle stand-in is drawn). */
	bool HasMaterial();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FMarker
	{
		TWeakObjectPtr<UDecalComponent> Rim;
		TWeakObjectPtr<UDecalComponent> Runes;
		TWeakObjectPtr<UMaterialInstanceDynamic> RimMaterial;
		TWeakObjectPtr<UMaterialInstanceDynamic> RunesMaterial;
		uint64 DrawnFrame = 0;
		float Turn = 0.0f;
		float Age = 0.0f;
		bool bVisible = false;
	};

	bool LoadArt();
	UDecalComponent* MakeDecal(UTexture* Mask, int32 Sort, TWeakObjectPtr<UMaterialInstanceDynamic>& OutMaterial);

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(Transient)
	TObjectPtr<UTexture> RimTexture;
	UPROPERTY(Transient)
	TObjectPtr<UTexture> RunesTexture;
	bool bArtTried = false;
	TMap<FName, FMarker> Markers;
	int32 Shown = 0;
};
