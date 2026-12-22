#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/ShipGuns.h"

#include "ImperialShipSubsystem.generated.h"

class AActor;
class FJsonObject;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class UStaticMesh;

/** What the ship did since it was shown (smoke test `imperial`). */
struct FImperialShipStats
{
	TArray<FString> Missing;
	int32 Models = 0;
	int32 Instances = 0;
	int32 Lamps = 0;
	int32 Shots = 0;
	int32 FighterHits = 0;
	int32 FightersDown = 0;
	int32 ShipHits = 0;
	int32 PartsBroken = 0;
	int32 PartsLanded = 0;
	bool bFar = false;
	double ShowMs = 0.0;
	/** The furthest any drawn barrel's tip was from where its shell left, in metres. */
	double WorstTipM = 0.0;
};

/**
 * Draws the imperial cruiser (docs/design/imperial-ship.md): data/ships/imperial_cruiser.json says which model stands where,
 * the meshes come from the ImperialArt commandlet, and the sim's colony::ShipBattery decides what every gun and loose part does.
 * Beyond 3 km one light model stands in for all the pieces. The engine fire is cards that turn to the camera, the gas in them
 * from the game's own fire simulation. A part shot off falls as its own model until it meets something.
 *
 * Until the game itself has a use for the ship, a drill gives the guns something to do: two fighters circle and shoot back.
 */
UCLASS()
class RIM3D_API UImperialShipSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Puts the ship at Origin (world cm, under its bow at the lower edge of the hull's side), its bow along -y turned by Yaw. */
	bool Show(const FVector& Origin, float YawDegrees = 0.0f);
	void Hide();
	bool IsShown() const { return Stage != nullptr; }
	/** Moves the whole ship, guns and fire with it (hovering, climbing to orbit). */
	void MoveTo(const FVector& Origin, const FRotator& Turn);
	/** How hard the engines burn, 0 (off) to 1 and a little over. */
	void SetEnginePower(float Power);

	/** Two fighters circle the ship and are shot at; with bShootBack they shoot the parts in PartsToHit's order, all if empty. */
	void StartDrill(bool bShootBack);
	void StopDrill();
	/** Every part as new and back in its place. */
	void Repair();

	/** One of the rooms (corridor, hangar, bridge) by itself with its lamps lit. */
	bool ShowRoom(const FString& Name, const FVector& Origin);
	void HideRoom();

	/** A point of the ship's own frame (metres, x to port, y aft, z up) in the world. */
	FVector ToWorld(const colony::ShipPoint& Point) const;
	const colony::ShipBattery& GetBattery() const { return Battery; }
	const FImperialShipStats& GetStats() const { return Stats; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate() && Stage != nullptr; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** One instance of one model. */
	struct FSlot
	{
		FString Model;
		bool bMirror = false;
		int32 Index = 0;
		FTransform At;
		// For a gun's piece: which.
		colony::ShipGunPiece Piece = colony::ShipGunPiece::Base;
		int32 Barrel = 0;
	};
	struct FJet
	{
		colony::ShipPoint At;
		double Radius = 1.0;
		float Power = 1.0f;
	};
	struct FFighter
	{
		double Angle = 0.0;
		double Turn = 0.0;  // radians a second
		double Radius = 0.0;
		double Height = 0.0;
		double Health = 0.0;
		double Away = 0.0;  // seconds until the next one comes
		double Reload = 0.0;
		colony::ShipPoint At;
		colony::ShipPoint Velocity;  // metres a second
	};
	struct FShell
	{
		colony::ShipPoint At;
		colony::ShipPoint Way;
		double Speed = 0.0;  // metres a second
		double Left = 0.0;   // metres
		double Damage = 0.0;
		float LengthM = 3.0f;
		float WidthM = 0.12f;
		bool bEnemy = false;
	};
	struct FFalling
	{
		TWeakObjectPtr<USceneComponent> Root;
		FVector Velocity = FVector::ZeroVector;
		FVector Axis = FVector::UpVector;
		float Spin = 0.0f;
		float Age = 0.0f;
		float SizeM = 1.0f;
	};
	struct FReload
	{
		FString Cue;
		FVector At = FVector::ZeroVector;
		double Wait = 0.0;
	};

	bool ReadLayout();
	UStaticMesh* Mesh(const FString& Name);
	UInstancedStaticMeshComponent* Component(UStaticMesh* Model, bool bMirror, bool bShadow, int32 DataFloats);
	/** Puts one more instance of a model down and says which it is. */
	FSlot Add(const FString& Model, const colony::ShipFrame& Frame);
	void Move(FSlot& Slot, const colony::ShipFrame& Frame);
	void SetSlotShown(const FSlot& Slot, bool bShown);
	void PoseGuns(bool bAll);
	void DrawJets(const FVector& EyeLocal);
	void DrawShells();
	void Step(double Seconds);
	void StepDrill(double Seconds);
	void FlyShells(double Seconds);
	void Fire(const colony::ShipShot& Shot);
	void Break(int32 Part);
	void Fall(float DeltaTime);
	void Smoulder(float DeltaTime);
	void Sounds(const FVector& Eye);
	void SetFar(bool bFar);

	UPROPERTY()
	TObjectPtr<AActor> Stage;
	UPROPERTY()
	TObjectPtr<AActor> RoomStage;
	UPROPERTY()
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Drawn;  // "model", or "model*" for the mirrored ones
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FarShip;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Jets;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FighterDraw;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> ShellDraw;
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> JetLights;

	colony::ShipBattery Battery;
	TSharedPtr<FJsonObject> Layout;
	TArray<TArray<FSlot>> PartSlots;  // for each part of the battery
	TArray<FVector2D> LastPose;       // each gun's yaw and pitch as drawn
	TArray<double> LastRecoil;
	TArray<FJet> ShipJets;
	FJet FighterJet;
	TArray<FFighter> Fighters;
	TArray<FShell> Shells;
	TArray<FFalling> Falling;
	TArray<FReload> Reloads;
	TArray<float> SparkWait;  // for each part
	TMap<FString, FString> ShotCues;
	TMap<FString, FString> TurnCues;
	TMap<FString, FString> ReloadCues;
	FString EngineCue;
	FRandomStream Random;
	FImperialShipStats Stats;
	float EnginePower = 1.0f;
	double StepDebt = 0.0;
	int32 Victim = 0;
	int32 ShotSounds = 0;  // this frame
	bool bDrill = false;
	bool bShootBack = false;
};
