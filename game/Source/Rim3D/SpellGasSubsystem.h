#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SpellCinders.h"

#include <vector>

#include "SpellGasSubsystem.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;

/** What it drew (smoke test `spells`). */
struct FSpellGasStats
{
	int32 Bursts = 0;
	int32 BurstFrames = 0;   // frames x bursts on the screen
	int32 FlightFrames = 0;  // frames x balls in flight
	int32 Cinders = 0;       // thrown out so far
};

/**
 * Fire that was simulated (docs/design/abilities.md, "The gas"): tools/spellfx/gas.cpp worked out how hot gas blows out, rolls up,
 * rises and turns to smoke, the art step spell-art made volume textures of it, and this plays them where they belong, marched
 * through in 3D, so it can be walked round. Three uses: a burst of fire, the ball in flight with its tail along the curve it flew,
 * and the flash of plasma and steam where lightning goes in.
 *
 * With it the cinders: a burst flings out a few hundred, a ball sheds them as it flies. They arc, bounce, lie glowing and go out
 * (SpellCinders.h), all in one mesh that is one draw, however many. And one light a fire, with shadows, so the land glows with it.
 */
UCLASS()
class RIM3D_API USpellGasSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Its textures and materials are there; without them nothing here draws. */
	bool IsReady();
	/** One fireball of its own, its foot at `Foot` (world cm), as far as `RadiusM`; or `bElectric`, a clap of plasma. */
	void Burst(const FVector& Foot, float RadiusM, bool bElectric);
	/** A ball in flight, each frame it flies: how wide, how fast (cm a second) and for how long it has flown. Let go of, its tail thins out. */
	void Fly(uint32 Key, const FVector& At, const FVector& Going, float BallCm, float Power, float FlownSeconds);
	const FSpellGasStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FCloud
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		TWeakObjectPtr<UPointLightComponent> Light;
		FVector At = FVector::ZeroVector;   // the burst's foot; the ball's middle
		FVector Going = FVector::ForwardVector;
		float Size = 1.0f;                  // world metres for one of the simulation's
		float Turn = 0.0f;                  // of a burst, degrees: no two from the same side
		float Age = 0.0f;
		float Clock = 0.0f;
		float Power = 1.0f;
		float Flown = 0.0f;
		float Gone = 0.0f;                  // seconds since a ball in flight was let go of
		uint64 Seen = 0;
		bool bElectric = false;
	};

	bool EnsureScene();
	bool MakeCloud(FCloud& Cloud, UMaterialInterface* Material);
	static void Drop(FCloud& Cloud);
	/** What sun and sky are worth on the screen now, for the smoke. */
	void SetDaylight(UMaterialInstanceDynamic& Material, const FQuat& Box) const;
	static void SetFrame(UMaterialInstanceDynamic& Material, float Frame, int32 Frames, const FIntVector& Tiles, bool bRound);

	void DrawCinders(const USimSubsystem& Source, float Delta);

	TArray<FCloud> Bursts;
	TMap<uint32, FCloud> Flights;
	FSpellGasStats Stats;
	std::vector<spellcinders::Veil> Veils;       // the fires that hide some of them, this frame
	std::vector<spellcinders::Cinder> Cinders;  // metres, seen from the world's origin
	spellcinders::Dice Luck{2463534242u};
	float ShedOwed = 0.0f;
	bool bCindersUp = false;
	bool bArtTried = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BurstMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FlightMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CinderMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> CinderMesh;
	FRandomStream Random{9127};
};
