#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RobotSubsystem.generated.h"

class AActor;
class UBlastFxSubsystem;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USimSubsystem;
class USoundSubsystem;
class UStaticMesh;
namespace colony { struct AircraftView; }

/**
 * Guard robots and gun drones on screen (sneed 2026-12-22, docs/design/robots.md). The sim moves them (Snapshot::aircraft);
 * this draws them, all cosmetic: tracks and wheels running, legs taking up the ground, rotors spinning, lift rings and
 * ducts leaning, turrets, guns kicking back, cooling fins opening, an antenna whipping. Shot up, they lose plates, pods and
 * arms (thrown off, tumbling and lying where they land), change to a battered surface, spark and trail smoke; wrecked, they
 * are burnt black and burn for a while.
 *
 * Made for many at once: nothing here is one component per robot. Every part of a kind in each of its three looks (clean,
 * battered, burnt) is one instanced mesh, and a robot is a row of transforms in them. Far ones skip the small motion.
 *
 * What each part is, where it turns and when it comes off is assets/robots.json (written by tools/robots/make_config.py from
 * the models themselves; read at start and on F6).
 *
 * Console: Robots.Enable (0 draws nothing), Robots.Debug (1 logs each once a second).
 */
UCLASS()
class RIM3D_API URobotSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** The sim fires a robot's gun from where its barrel is with the turret straight ahead. The same barrel as it is drawn,
	 *  turned and raised, for the flash (docs/design/gun-flash.md); false when no robot is there. */
	bool FindMuzzle(const FVector& SimMuzzle, FVector& Out) const;

	// --- For the smoke test ---
	int32 GetDrawn() const { return Robots.Num(); }
	int32 GetInstances() const { return InstancesDrawn; }
	int32 GetPiecesThrown() const { return PiecesThrown; }
	int32 GetMissingArt() const { return MissingArt; }
	/** The world place of a drawn part by name; false if it isn't drawn (or was shot off). */
	bool GetPart(uint32 Id, const FString& Part, FTransform& Out) const;

private:
	enum class ERole : uint8
	{
		Fixed, Yaw, Pitch, Barrel, Barrels, Spin, Tilt, Gear, Track, Leg, Wheel, Scan, Sway, Vane, Heat,
	};
	enum class ELook : uint8 { Clean, Damaged, Burnt, Count };
	struct FPartConfig
	{
		FString Name;
		ERole Role = ERole::Fixed;
		int32 Parent = INDEX_NONE;
		FVector Pivot = FVector::ZeroVector;  // cm, the machine's frame: +X nose, +Y right, +Z up
		float Shed = 0.0f;                    // comes off below this share of health (0: never)
		float Amount = 0.0f;                  // recoil cm, spin sense, a track's phase
		float Side = 1.0f;                    // +1 on the right, -1 on the left
	};
	struct FConfig
	{
		FString Art;
		TArray<FPartConfig> Parts;
		TArray<FVector> Muzzles;
		TArray<FVector> Smoke;
		TArray<FVector> Spark;
		TArray<FVector> Fire;
		TArray<FVector> Exhaust;
		float TrackPitchCm = 0.0f;   // one link; four drawn phases a quarter of it apart
		float TrackWidthM = 0.8f;
		float WheelRadiusM = 0.2f;
		float Rpm = 0.0f;            // rotors at full spin
		float RingDegrees = 0.0f;    // lift rings and ducts, leant right over
		float GearDegrees = 0.0f;
		float SizeM = 1.0f;          // about how big: how large its flames, bursts and flashes are
		FString AlertCue;            // the def's visual.sound slots
		FString ServoCue;
		FString HitCue;
		FString SparkCue;
		FString PartOffCue;
		FString FailCue;
		FString CrashCue;
		// The instanced meshes, by part and look (made when the first one is drawn).
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes[static_cast<int32>(ELook::Count)];
		TArray<TArray<FTransform>> Rows[static_cast<int32>(ELook::Count)];
		bool bMade = false;
		bool bArt = false;
	};
	struct FRobot
	{
		FConfig* Config = nullptr;
		bool bSeen = false;
		float Clock = 0.0f;
		float RunL = 0.0f;        // cm each track (or side's wheels) has run
		float RunR = 0.0f;
		float LastYaw = 0.0f;
		float Rotor = 0.0f;       // degrees
		float Barrels = 0.0f;
		float BarrelSpeed = 0.0f; // degrees a second
		float Kick[2] = {0.0f, 0.0f};  // each barrel's recoil now, 1 fully back
		int32 NextBarrel = 0;
		float Heat = 0.0f;
		float Sway = 0.0f;
		float SwaySpeed = 0.0f;
		float LastSpeed = 0.0f;
		float LastHealth = 1.0f;
		uint8 LastPhase = 0;
		bool bHadTarget = false;
		uint32 Off = 0;           // a bit for every part gone
		float SparkIn = 0.0f;
		float SmokeDebt = 0.0f;
		float BurnFor = 0.0f;
		float HitQuiet = 0.0f;
		float LastTurret = 0.0f;
		float ServoQuiet = 0.0f;
		TArray<FTransform> Placed; // every part's place this frame (the machine's frame to the world)
	};
	struct FPiece
	{
		FConfig* Config = nullptr;
		int32 Part = 0;
		ELook Look = ELook::Damaged;
		FTransform At;             // the machine's frame to the world, as it was when it broke off, then moved
		FVector Centre = FVector::ZeroVector;  // world: what it tumbles about
		FVector Velocity = FVector::ZeroVector;
		FVector Spin = FVector::ZeroVector;    // radians a second
		float Age = 0.0f;
		bool bResting = false;
	};

	void ReadConfig();
	void MakeMeshes(FConfig& C);
	void Animate(FRobot& R, const colony::AircraftView& View, float Speed, float Delta);
	void Place(FRobot& R, const colony::AircraftView& View, const colony::AircraftView* Before, float Alpha, const USimSubsystem& Source, bool bNear);
	void Effects(FRobot& R, const colony::AircraftView& View, float Delta, bool bNear);
	void BreakOff(FRobot& R, int32 Part, const FVector& Way);
	void MovePieces(const USimSubsystem& Source, float Delta);
	void Flush();
	void ClearAll();
	float NextRandom();

	TWeakObjectPtr<USimSubsystem> Bridge;
	TMap<FString, TUniquePtr<FConfig>> Configs;  // by def name
	bool bConfigRead = false;
	TMap<uint32, FRobot> Robots;
	TArray<FPiece> Pieces;
	UPROPERTY()
	TObjectPtr<AActor> Holder;
	UPROPERTY()
	TArray<TObjectPtr<UObject>> Keep;
	uint32 RandomState = 0x6D2B79F5u;
	uint64 BuiltGeneration = 0;
	int64 LastStep = -1;     // the snapshot drawn last frame
	bool bNewStep = false;
	int32 InstancesDrawn = 0;
	int32 PiecesThrown = 0;
	int32 MissingArt = 0;
	float DebugClock = 0.0f;
};
