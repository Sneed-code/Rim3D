#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ColonySim/Entity.h"

#include "AircraftSubsystem.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UAnimSequence;
class UPrimitiveComponent;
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
	/** A skinned walker's clip playing now by role ("Walk", "Enter"; "" none), and its wreck pieces drawn. */
	FString GetClip(uint32 Id) const
	{
		const FMachine* M = Machines.Find(Id);
		return M ? M->ClipNow : FString();
	}
	int32 GetWreckPieces(uint32 Id) const
	{
		const FMachine* M = Machines.Find(Id);
		return M ? FMath::Max(0, M->WreckBodies.Num() - 1) : 0;
	}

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
	};
	bool GetRiderSeat(colony::Entity Rider, FRiderSeat& Out) const;
	/** A warsuit's pilot climbing in or out (the Vanguard): the pilot's own clip, the time in it now, and the frame it
	 *  plays in (the suit's: the clip's origin is the suit's, facing its nose). False when no such clip plays. */
	bool GetRiderClip(colony::Entity Rider, class UAnimSequence*& OutClip, float& OutSeconds, FTransform& OutFrame) const;
	/** A warsuit's damage stage now (0 whole, 1 plates gone, 2 burning), and whether its weapon is in its hand (smoke). */
	int32 GetSuitStage(uint32 Id) const
	{
		const FMachine* M = Machines.Find(Id);
		return M ? M->SuitStage : -1;
	}
	bool IsSuitWeaponDrawn(uint32 Id) const
	{
		const FMachine* M = Machines.Find(Id);
		return M && M->bWeaponInHand;
	}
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
		/**
		 * A skinned walker (the Goliath piloted mech, sneed 2026-12-13): `skeletal` is the mesh, `clips` the prefix of its
		 * clips by role (<prefix><Role>: Idle, IdleOff, Walk, WalkFire, Gallop, Sprint, TurnL, TurnR, Fire, Enter, Exit),
		 * played by how the sim moves it; the rider's anchors are bones (`riderBones`), the gun glow at `muzzleBones`, and
		 * shot down it breaks into its `wreck` pieces (SM_<art>_Wreck_<piece>) under physics.
		 */
		FString Skeletal;
		FString ClipPrefix;
		float MeshScale = 1.0f;
		float WalkMps = 1.0f;
		float RunMps = 2.5f;
		float SprintMps = 3.8f;
		float TurnDps = 45.0f;   // the turn clips' own turn, degrees a second
		float HipAboveSeatCm = 8.0f;
		TArray<FName> RiderBones;  // hip, foot L, foot R, hand L, hand R
		TArray<FName> MuzzleBones;
		TArray<FString> Wreck;
		/**
		 * A warsuit (the Vanguard, sneed 2026-12-15, `suit` in assets/aircraft.json): its one weapon (`weapon`: Sword,
		 * Hammer, Axe, Rifle, Plasma) is a static mesh on its back (`holsterBone`) or in its right hand (`gripBone`), the
		 * rifle's magazine on `magBone`; its clips by role add <Weapon>_Draw, _Idle, _Walk, _Run, _Attack1..3, _Heavy,
		 * _Fire, _Reload, _Charge and HatchOpen, Eject, Death, HitBack; the `platesStage1` and `platesStage2` bones are
		 * hidden as it breaks, with sparks at `sparkBones` and live fire at `fireBones`; the pilot's own climb in and out
		 * clips (`pawnEnter`, `pawnExit`) play on the pilot in the suit's frame.
		 */
		bool bSuit = false;
		FString SuitWeapon;
		FString WeaponMesh;
		FString MagMesh;
		FName GripBone = TEXT("Grip_R");
		FName HolsterBone = TEXT("Holster_Back");
		FName MagBone = TEXT("Mag_Bone");
		TArray<FName> PlatesStage1;
		TArray<FName> PlatesStage2;
		TArray<FName> SparkBones;
		TArray<FName> FireBones;
		FString PawnEnter;
		FString PawnExit;
		float DrawShare = 0.45f;  // where in the draw clip the weapon leaves the back for the hand
		float WeaponKg = 200.0f;
		TMap<FString, float> WreckMassKg;  // `wreckMassKg`: each wreck piece's mass
	};
	FString MachineSound(const colony::AircraftView& View, const char* Slot) const;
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
		// A skinned walker's state (FMachineConfig::Skeletal).
		TObjectPtr<USkeletalMeshComponent> Skel;
		TMap<FString, TObjectPtr<UAnimSequence>> Clips;
		FString ClipNow;
		float OneShotLeft = 0.0f;   // Enter or Exit still playing (seconds)
		float LatchAt = -1.0f;      // the hatch's second latch (OneShotLeft when it sounds)
		bool bRidden = false;
		bool bWrecked = false;
		float LastHp = -1.0f;
		float LastClipShare = 0.0f; // where in its clip it was last frame (0 to 1), for footfalls
		bool bTurning = false;
		TArray<TObjectPtr<UPrimitiveComponent>> WreckBodies;
		// A warsuit's (FMachineConfig::bSuit).
		TObjectPtr<UStaticMeshComponent> Weapon;
		TObjectPtr<UStaticMeshComponent> Mag;
		TObjectPtr<UAnimSequence> PawnEnter;
		TObjectPtr<UAnimSequence> PawnExit;
		bool bWeaponInHand = false;
		bool bDrawing = false;
		uint8 LastBoard = 0;
		uint8 LastAct = 0;
		float LastActShare = 0.0f;
		uint64 LastBlows = 0;
		int32 SuitStage = 0;
		float SparkIn = 0.0f;
		float WreckAge = 0.0f;
		float BreatheIn = 2.0f;
	};
	struct FDustPuff
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float SizeCm = 100.0f;
	};

	/** A skinned walker's clips, rider and wreck (PoseMachine for a FMachineConfig::Skeletal). */
	void MakeSkeletal(FMachine& M);
	void PoseSkeletal(FMachine& M, const colony::AircraftView& View, const USimSubsystem& Source, float Along, float Delta);
	void PlayClip(FMachine& M, const FString& Role, bool bLoop, float Rate);
	void BreakApart(FMachine& M, const colony::AircraftView& View);
	void MakeSuit(FMachine& M);
	void PoseSuit(FMachine& M, const colony::AircraftView& View, float Along, float Delta);
	void HoldSuitWeapon(FMachine& M, bool bInHand);
	/** Which suit clip plays at a share of a climb in or out, how far into it, and how far into the pilot's own clip. */
	static void SuitBoardClip(const FMachine& M, uint8 Board, float BoardShare, FString& OutRole, float& OutShare, float* OutPawnShare);
	void ReadConfig();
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
