#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SpellGuideSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;

/** What the guide is made of. The numbers are the shader's Look (Rim3DEditor/SpellGuideShader.h). */
enum class ESpellLook : uint8
{
	/** Telekinesis: a braid of bright nerves, an iris where it lands. */
	Mind = 0,
	/** Fireball: flames that stream along the way it flies, a cracked, burning ring where it bursts. */
	Fire = 1,
	/** Thunderbolt: thin leaders that never strike the same way twice, sparks creeping over the ground; the ring closes with Charge. */
	Storm = 2,
	/** No spell: anything thrown or lobbed by hand or gun (UFightSubsystem::DrawThrowPath). Plain chalk dashes, a scuffed ring. */
	Throw = 3,
	/** Frostbolt: a straight line of rime with needles off it, feathers of ice where it strikes. */
	Frost = 4,
	/** Starless maw: only the ground, where the light goes out of it. */
	Maw = 5,
	/** Blink: threads that run ahead over the floor the way feet would go, and the place they will stand. */
	Blink = 6,
	/** Knell: bows of trembling air, and rings round whoever a pulse is for. */
	Knell = 7,
	/** Dimensional door: a cord of threads with a mark at every metre, and the ring it will open in. */
	Door = 8,
	/** Shadowbolt: a line of ink that light can't cross, torn at its edges, and a blot where it breaks. */
	Shadow = 9,
};

/** One spell's aim this frame. Leave out what it has none of: no Line, no RadiusCm (nothing where it lands), no TargetCm. */
struct FSpellGuide
{
	ESpellLook Look = ESpellLook::Mind;
	/** The way it will fly, world cm, from the hand (or the thing held) to where it strikes. */
	TArray<FVector> Line;
	/** Half as wide as the stream round it, up close. */
	float WideCm = 32.0f;
	/** Where it comes down: drawn flat on the surface there, following the ground if that is what it is. */
	FVector At = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	float RadiusCm = 0.0f;
	/** Round whoever it will strike, facing the eye. */
	FVector Target = FVector::ZeroVector;
	float TargetCm = 0.0f;
	/** 0 to 1: how far the spell is charged. */
	float Charge = 1.0f;
	/** False: it can't get there. The colour goes out of it and it gutters. */
	bool bReaches = true;
	/** All of it fainter (0 to 1). */
	float Strength = 1.0f;
};

/**
 * The aim of a spell, drawn in the world as something of the spell's own kind instead of a line and a circle
 * (docs/design/abilities.md, "The aim guide"). One piece for every spell: a stream along the way it will fly, a seal on the surface where
 * it comes down, a halo round whoever it will strike. Cosmetic only; the way itself comes from the sim.
 *
 * Immediate mode, like UGroundMarkerSubsystem: call Draw every frame it should show, with the same Key; it fades in, and away
 * when the calls stop. All fine detail is in one material, M_SpellGuide (art step mind-art); without it a plain debug line stands in.
 */
UCLASS()
class RIM3D_API USpellGuideSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void Draw(FName Key, const FSpellGuide& Guide);

	/** Guides on the screen in the last frame, and whether the material is there (smoke tests). */
	int32 GetShown() const { return Shown; }
	bool HasMaterial();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	static constexpr int32 PartCount = 3;

	struct FShownGuide
	{
		TWeakObjectPtr<UProceduralMeshComponent> Mesh[PartCount];
		TWeakObjectPtr<UMaterialInstanceDynamic> Material[PartCount];
		bool bPart[PartCount] = {false, false, false};
		uint64 DrawnFrame = 0;
		float Clock = 0.0f;
		float Fade = 0.0f;
		float Strength = 1.0f;
		bool bUp = false;
	};

	bool EnsureHolder();
	bool EnsureGuide(FShownGuide& Shows);
	void BuildWay(UProceduralMeshComponent& Mesh, const FSpellGuide& Guide, const FVector& Eye) const;
	void BuildSeal(UProceduralMeshComponent& Mesh, const FSpellGuide& Guide) const;
	void BuildHalo(UProceduralMeshComponent& Mesh, const FSpellGuide& Guide, const FVector& Eye) const;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;
	bool bArtTried = false;
	TMap<FName, FShownGuide> Guides;
	int32 Shown = 0;
};
