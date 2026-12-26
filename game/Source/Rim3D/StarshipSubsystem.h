#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/ShipGuns.h"

#include "StarshipSubsystem.generated.h"

class AActor;
class FJsonObject;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class USceneComponent;
class USimSubsystem;
class UStaticMeshComponent;
namespace colony { struct AircraftView; struct Event; }

/** What was drawn (smoke test `starship`). */
struct FStarshipStats
{
	TArray<FString> Missing;
	int32 Pieces = 0;
	int32 Shown = 0;
	int32 Shots = 0;
	/** The furthest a drawn barrel's tip was from where its shell left, in metres. */
	double WorstTipM = 0.0;
	bool bInDock = false;
	bool bFlying = false;
	int32 PartsOff = 0;   // shot off and not drawn where they were
	int32 PartsLain = 0;  // that fell and lie on the ground
};

/**
 * Draws the colony's own starship (docs/design/starship.md). data/ships/starship.json says which model stands where and which
 * section of the build it belongs to; the meshes come from the art step starship-art. While it is being built it stands in its
 * dock, the finished sections only, on its bare frame; whole, it goes where the sim's flying machine is (Snapshot::aircraft).
 * The guns stand as Snapshot::starship says, the engines burn by how it flies. All cosmetic.
 *
 * It also gives the camera its place behind the ship and the pilot's crosshair its point in the world, and holding the "to
 * orbit" key sends StarshipCommand ToOrbit.
 */
UCLASS()
class RIM3D_API UStarshipSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether this flying machine is the starship (UAircraftSubsystem leaves it to us). */
	static bool IsStarship(const USimSubsystem& Source, const colony::AircraftView& View);
	/** While `Pawn` flies the ship: the middle of the hull, for the camera to look past. */
	bool GetPilotView(colony::Entity Pawn, FVector& OutMiddle) const;
	/** The models' frame of the ship as it is drawn now, and its actors, for the picture its bridge windows show. False if it isn't. */
	bool GetModelFrame(FTransform& OutFrame, TArray<AActor*>& OutActors) const;
	/** Where the pilot's crosshair meets the world (sim metres): the ground or whatever is in the way, else far along the view. */
	bool GetPilotAim(const FVector& Eye, const FVector& Way, FVector& OutSimMetres) const;
	/** A shot of the ship's own guns: flash and place are ours. False if the shot isn't the ship's. */
	bool DrawShot(const colony::Event& Event, const FVector& Muzzle);
	/** How long the "to orbit" key has been held, 0 to 1. */
	float GetOrbitHeld() const { return OrbitHeld; }

	const FStarshipStats& GetStats() const { return Stats; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FPiece
	{
		TObjectPtr<UStaticMeshComponent> Mesh;
		int32 Section = INDEX_NONE;
		bool bScaffold = false;  // stands only until the plating is on
		int32 Gun = INDEX_NONE;
		colony::ShipGunPiece Part = colony::ShipGunPiece::Base;
		int32 Barrel = 0;
		bool bLeg = false;
		int32 Lost = INDEX_NONE;  // what of the battery it goes with when that is shot off
		bool bTorn = false;       // stands only where that part was
		FVector Size = FVector::OneVector;  // its scale with the gear down
	};
	struct FJet
	{
		FVector At = FVector::ZeroVector;
		FVector Way = FVector::YAxisVector;
		double Radius = 1.0;
		float Power = 1.0f;
		bool bLift = false;
		int32 Part = INDEX_NONE;  // the engine it comes out of
	};
	/** Something shot off, on its way down or lying there. */
	struct FLoose
	{
		TWeakObjectPtr<USceneComponent> Root;
		int32 Part = INDEX_NONE;
		FVector Velocity = FVector::ZeroVector;
		FVector Axis = FVector::XAxisVector;
		float Spin = 0.0f;
		float RestCm = 50.0f;  // how high its middle lies over the ground
		float SizeM = 1.0f;
		float Age = 0.0f;
		bool bLies = false;
	};

	bool Build(const USimSubsystem& Source);
	void Clear();
	void AddPiece(const FString& Model, const colony::ShipFrame& Frame, const FPiece& Like);
	void ShowSections(const USimSubsystem& Source, bool bWhole, float Gear);
	void PoseGuns(const USimSubsystem& Source);
	void WatchParts(const USimSubsystem& Source, float DeltaTime);
	void ThrowOff(int32 Part);
	void FallDown(float DeltaTime);
	bool IsOff(int32 Part) const { return PartsNow.IsValidIndex(Part) && PartsNow[Part] <= 0.0f; }
	void DrawJets(float Main, float Lift);
	void OrbitKey(USimSubsystem& Source, const colony::AircraftView* Craft, float DeltaTime);

	UPROPERTY()
	TObjectPtr<AActor> Stage;
	UPROPERTY()
	TObjectPtr<USceneComponent> Model;  // the models' frame: bow to the actor's +X, the middle of the hull over it
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Jets;
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> JetLights;

	TWeakObjectPtr<USimSubsystem> Bridge;
	TArray<FPiece> Pieces;
	TArray<FJet> Fires;
	TArray<FLoose> Loose;
	TArray<float> PartsNow;   // Snapshot::starship.parts as last drawn
	TArray<float> SparkWait;
	FRandomStream Dice{7};
	colony::ShipBattery Battery;
	FStarshipStats Stats;
	int32 BuiltGeneration = -1;
	bool bTried = false;
	float MainNow = 0.0f;
	float LiftNow = 0.0f;
	float OrbitHeld = 0.0f;
};
