#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Entity.h"
#include "ColonySim/SurgeFront.h"

#include "SurgeSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class USimSubsystem;

/** What it drew (smoke test `spells`). */
struct FSurgeStats
{
	int32 Shocks = 0;
	int32 Rings = 0;
	int32 Breaths = 0;
	int32 ShockFrames = 0;   // frames x shockwaves on the screen
	int32 LiveFires = 0;     // rings and breaths the graphics card worked out live
	float MostFront = 0.0f;  // metres the farthest front was drawn at
};

/**
 * What rushes away from a caster, drawn (docs/design/abilities.md "Shockwave", "Blast wave", "Dragon's breath"). The sim decides whom it
 * throws, burns and breaks and when (colony::SurgeSystem); this shows it by the same formula (ColonySim/SurgeFront.h): the bent air of a
 * shockwave's front with the earth it carries (SurgeLook.ush), the wind that goes with it for leaves, hair, cloth and smoke, and fire
 * that USpellGasSubsystem works out live, a ring of it or a breath out of the drawn mouth. With their sounds and the ground that shakes.
 */
UCLASS()
class RIM3D_API USurgeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its material is there. */
	bool IsReady();
	/** Each frame one of them is being readied, 0 to 1 grown: what the air and the dust round the caster do. */
	void Gather(colony::Entity Caster, colony::AbilityKind Kind, const FVector& Palm, float Grown, float Delta);

	const FSurgeStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FLook
	{
		colony::SurgeView View;    // as the sim had it last
		float Age = 0.0f;          // seconds, as it is drawn
		float Blown = 0.0f;        // metres the wind has been sent out to
		uint32 Gas = 0;            // USpellGasSubsystem's number
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		bool bSeen = false;
	};

	bool EnsureScene();
	void Forget();
	static void Drop(FLook& Look);
	void Start(FLook& Look, const USimSubsystem& Source);
	void DrawShock(FLook& Look, const USimSubsystem& Source);
	/** Where the breath comes out of the head that is drawn, or where the sim has the mouth. World cm. */
	FVector MouthOf(const FLook& Look, const FVector& Origin) const;
	void Shake(const FVector& At, float Hard, float Seconds, float Pace, float FarM) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	TMap<uint32, FLook> Looks;
	FSurgeStats Stats;
	FRandomStream Random{7717};
	int32 BuiltGeneration = -1;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ShockMaterial;
};
