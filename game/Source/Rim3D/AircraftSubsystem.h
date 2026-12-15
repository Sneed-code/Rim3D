#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ColonySim/Entity.h"

#include "AircraftSubsystem.generated.h"

class AActor;
class FJsonObject;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
namespace colony { struct AircraftView; }

/**
 * The flying machines on screen (docs/design/aircraft.md): the kestrel gunship and the skyrider drone. The sim flies them
 * (Snapshot::aircraft: where each is, its heading, pitch and bank, how far its fan rings are tilted, its gear, the fans'
 * spin, the turret's aim); this draws them, all cosmetic: the model's moving parts (rings tilting from hover to cruise,
 * fans spinning, gear folding, the chin turret and its barrels), a downwash of dust low over the ground and a glow
 * from the guns while they fire.
 *
 * The models are the Neon gunship and the Codex drone, prepped with their parts (tools/codex_prep.py, assets/codex_art.json):
 * the body is /Game/Rim3D/Generated/Buildings/<art>/SM_<art> and each part SM_<art>_<part>, all in the model's frame. How
 * each part moves and where its pivot is are in assets/aircraft.json (read at start and on F6); a pivot missing there is
 * read from the prep's assets/raw/codex/<art>/<art>_info.json. Without a model, boxes stand in.
 *
 * It also takes the F key for getting on and off a rideable machine near the player (the HandsOn hold skips it then).
 *
 * Console: Aircraft.Enable (0 draws nothing), Aircraft.Debug (1 logs each machine once a second).
 */
UCLASS()
class RIM3D_API UAircraftSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void ReloadConfig();

	/** The player rides, or a rideable machine is within reach: F is ours (get on or off), not the HandsOn hold's. */
	bool WantsInteract() const;

	// --- For the smoke test ---
	int32 GetDrawn() const { return Machines.Num(); }
	bool HasArt(uint32 Id) const;
	bool GetLocation(uint32 Id, FVector& Out) const;
	/** A drawn part's angle (degrees) by name, e.g. "NacelleL"; false if there is none. */
	bool GetPartAngle(uint32 Id, const FString& Part, float& OutDegrees) const;
	int32 GetMounts() const { return MountsSent; }
	/** A tank's look (docs/design/tank.md "Looks"): its colour scheme (index into the config's, -1 none), plates drawn,
	 *  plates knocked off, track links drawn, and the barrel's recoil now (cm back). False if it is not a drawn tank. */
	bool GetTankLook(uint32 Id, int32& OutScheme, int32& OutPlates, int32& OutPlatesOff, int32& OutLinks, float& OutRecoilCm) const;

	/**
	 * Where a rider sits (sneed 2026-12-03, aircraft.md "The seat"): the machine's frame this frame (the same blend the
	 * machine is drawn with, so the body never lags it) and, in the world, the hip joint's spot over the saddle, the foot
	 * pads and the hand grips. Any machine with a seat has them (assets/aircraft.json `rider`, else from the def's seat),
	 * and the body is fitted to them whatever its size (UMakeHumanAnimInstance::SetSeat). False if it isn't riding.
	 */
	struct FRiderSeat
	{
		FTransform Frame;  // the machine's: +X its nose, +Z its up
		FVector Hip = FVector::ZeroVector;
		FVector FootL = FVector::ZeroVector;
		FVector FootR = FVector::ZeroVector;
		FVector HandL = FVector::ZeroVector;
		FVector HandR = FVector::ZeroVector;
		bool bInside = false;  // inside a tank's hull (docs/design/tank.md): the body is not drawn
	};
	bool GetRiderSeat(colony::Entity Rider, FRiderSeat& Out) const;
	/** The ridden machine's gun line this frame (world), its spread now (the sim's share) and wind-up (0 to 1). */
	bool GetRiderGun(colony::Entity Rider, FVector& OutFrom, FVector& OutDir, float& OutSpread, float& OutSpinUp, bool& bOutFiring) const;

private:
	struct FPartConfig
	{
		FString Name;
		FString Parent;          // another part it rides on ("" the body)
		FString Role;            // tilt, spin, gear, yaw, pitch, barrels, steer, wheel, fixed
		FVector PivotCm = FVector::ZeroVector;
		bool bHasPivot = false;
		FVector Axis = FVector(1.0, 0.0, 0.0);  // in the model's frame
		float Rest = 0.0f;       // degrees at rest (hover, gear down)
		float Full = 0.0f;       // degrees at full (cruise tilt, gear up)
		float Rpm = 0.0f;        // spin: turns a minute at full spin
		float Lean = 0.0f;       // tilt: extra degrees per m/s of forward speed (the drone's ducts lean into the way)
		float RadiusCm = 0.0f;   // trackL/trackR: the wheel's radius (it turns as far as its track runs)
	};
	/** A tank's extras (assets/aircraft.json `tank`, docs/design/tank.md "How it is drawn"). */
	struct FTankConfig
	{
		bool bOn = false;
		/** Colour schemes: each one's base colour maps, by `textures` with {mat} and {scheme} filled in. */
		TArray<FString> Schemes;
		FString Burnt;
		FString TextureFormat;
		TArray<FString> Materials;
		/** The model's material slots (codex_prep names them <art>_<n>) to the material each came from (M_Hull...). */
		TMap<FString, FString> SlotFrom;
		/** The track: one link mesh (SM_<art>_<link>) laid round each side's loop (cm, the model's frame), `count` links
		 *  `pitchCm` apart, moved along by the sim's track distance. */
		FString LinkPart;
		float LinkPitchCm = 0.0f;
		int32 LinkCount = 0;
		TArray<FVector> PathL;
		TArray<FVector> PathR;
		TArray<FVector> Exhausts;  // cm, model frame
		FVector Engine = FVector::ZeroVector;
		FVector Ammo = FVector::ZeroVector;
		FVector MuzzleCm = FVector::ZeroVector;
		FString TextureParam = TEXT("BaseColorMap");
		float RecoilCm = 45.0f;
		/** Parts thrown off when the ammunition cooks off (the turret, with its gun on it). */
		TArray<FString> Toss;
		/** Share of plates that are shot off as it is hurt (the rest stay on to the end). */
		float PlatesOffShare = 0.5f;
	};
	struct FMachineConfig
	{
		FString Art;
		/** A folder of part meshes all in the model's frame (the VTOL shuttle's): every static mesh in it is drawn as one
		 *  rigid model, in place of `art`'s SM_<art> and its parts. */
		FString ArtFolder;
		float NoseYaw = -90.0f;  // turns the model so its nose is +X (the brief has it at Blender -Y, Unreal +Y)
		float GroundLift = 0.0f; // cm
		TArray<FPartConfig> Parts;
		TArray<FVector> Muzzles;      // cm in the model's frame, for the gun glow
		float DustFromM = 12.0f;
		float DustPerSecond = 40.0f;
		float DustRadiusM = 6.0f;
		FVector BoxSizeM = FVector(6.0, 6.0, 2.0);
		// The rider's anchors in the machine's frame (cm, +X nose, +Y right, +Z up): `rider` in assets/aircraft.json.
		bool bRider = false;
		FVector RiderHip = FVector::ZeroVector;
		FVector RiderFootL = FVector::ZeroVector;
		FVector RiderFootR = FVector::ZeroVector;
		FVector RiderHandL = FVector::ZeroVector;
		FVector RiderHandR = FVector::ZeroVector;
		FTankConfig Tank;
	};
	/** The machine's drawn frame between two steps (PoseMachine's place and turn). */
	static FTransform MachineFrame(const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source);
	const colony::AircraftView* RiddenBy(colony::Entity Rider, const colony::AircraftView** OutBefore) const;
	struct FPart
	{
		FString Name;
		FString Role;
		TObjectPtr<USceneComponent> Pivot;
		TObjectPtr<UStaticMeshComponent> Mesh;
		FVector PivotCm = FVector::ZeroVector;   // relative to its parent pivot
		FVector Axis = FVector(1.0, 0.0, 0.0);
		float Rest = 0.0f;
		float Full = 0.0f;
		float Rpm = 0.0f;
		float Lean = 0.0f;
		float Angle = 0.0f;  // degrees now
		float RadiusCm = 0.0f;
		FString Slot;        // a plate's slot (Plate_<Slot>_<Variant>)
		float FallAt = -1.0f;  // a plate knocked off once health drops below this
		bool bFallen = false;
	};
	struct FTankState
	{
		int32 Scheme = -1;
		int32 Applied = -2;  // the scheme on it now (-1 burnt)
		int32 LastAmmo = -1;
		float SinceShot = 99.0f;
		float RecoilCm = 0.0f;
		float Rock = 0.0f;        // degrees the hull rocks back on a shot, settling
		float RockSpeed = 0.0f;
		float AntennaSway = 0.0f;
		float AntennaSpeed = 0.0f;
		float LastAlong = 0.0f;
		float Scan = 0.0f;        // the cupola sight's slow sweep
		float Hatch = 0.0f;       // 0 shut, 1 open
		float ExhaustDebt = 0.0f;
		float SmokeDebt = 0.0f;
		bool bTossed = false;
		float LastHealth = 1.0f;
		int32 PlatesOff = 0;
		TArray<TObjectPtr<class UMaterialInstanceDynamic>> Mids;
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Links;  // left, right
		struct FThrown
		{
			TObjectPtr<USceneComponent> Piece;  // detached from the model, flying on its own
			FVector Velocity = FVector::ZeroVector;  // cm/s
			FVector Spin = FVector::ZeroVector;      // axis * degrees a second
			float RestZ = 0.0f;
			bool bResting = false;
			bool bLanded = false;
		};
		TArray<FThrown> Thrown;  // the turret and plates flying off
		FVector Muzzle = FVector::ZeroVector;  // cm, the barrel part's frame
		int32 Barrel = -1;  // index into Parts
		int32 Turret = -1;
	};
	struct FMachine
	{
		TObjectPtr<AActor> Actor;
		TObjectPtr<USceneComponent> Model;
		TObjectPtr<UPointLightComponent> GunLight;
		TArray<FPart> Parts;
		const FMachineConfig* Config = nullptr;
		bool bArt = false;
		bool bSeen = false;
		float SpinAngle = 0.0f;
		float BarrelAngle = 0.0f;
		/** A motorcycle stand's share of the way down (0 folded, 1 parked on it). */
		float StandShare = 0.0f;
		float Clock = 0.0f;
		FTankState Tank;
	};
	struct FDustPuff
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float SizeCm = 100.0f;
	};

	void ReadConfig();
	// AircraftTank.cpp: the tank's extras (docs/design/tank.md).
	static void ReadTankConfig(const TSharedPtr<FJsonObject>& J, FMachineConfig& C, const FString& Repo);
	void MakeTank(FMachine& M, const colony::AircraftView& View);
	void PoseTank(FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source, float Delta);
	static void ThrowPart(FMachine& M, USceneComponent* Pivot, const FVector& Velocity, const FVector& Spin, float RestZ);
	void EnsureScene();
	void MakeMachine(FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source);
	void PoseMachine(FMachine& M, const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source, float Delta);
	void EmitDust(const FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source, float Delta);
	void DrawDust(float Delta);
	void UpdateMountKey(const USimSubsystem& Source);
	void ClearAll();

	TWeakObjectPtr<USimSubsystem> Bridge;
	TMap<FString, FMachineConfig> Configs;  // by def name
	bool bConfigRead = false;
	TMap<uint32, FMachine> Machines;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> DustMesh;
	UPROPERTY()
	TArray<TObjectPtr<UObject>> Keep;
	TArray<FDustPuff> Dust;
	float DustCarry = 0.0f;
	uint32 RandomState = 0x2545F491u;
	uint64 BuiltGeneration = 0;
	float DebugClock = 0.0f;
	int32 MountsSent = 0;
	bool bWantsInteract = false;
};
