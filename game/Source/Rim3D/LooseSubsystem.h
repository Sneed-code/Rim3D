#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Loose.h"

#include <array>
#include <memory>
#include <vector>

#include "LooseSubsystem.generated.h"

class UBuildingSubsystem;
class UInstancedStaticMeshComponent;
class UPoseableMeshComponent;
class UPrimitiveComponent;
class USimSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
namespace colony { struct CellPos; struct Event; class Map; class Sim; struct Snapshot; struct ThingView; }

/**
 * The one rule for everything loose, drawn (docs/design/loose-things.md): severed heads and limbs, gibs, organs, machine
 * plates, wreck and wall pieces, clods, glass, and every item lying about. colony::loose::LooseWorld works out how they move from
 * their weight and their own shape; this measures the models, moves what is drawn, and tells it what shoots, blasts, strikes,
 * walks on and drives into them. All cosmetic: an item the sim owns never leaves its place by more than the leash.
 *
 * Anything new that is loose needs one call: TakePart (a mesh component) or Take (a whole actor). Items need none.
 *
 * Console: Loose.Enable (0: every kind of thing goes back to its own older sums), Loose.Stats.
 */
UCLASS()
class RIM3D_API ULooseSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The rule, or null while it is off or no game runs. */
	static ULooseSubsystem* Get(const UWorld* World);

	/**
	 * A whole actor (all its meshes as one body) from now on moves by the rule, thrown with `Velocity` (cm/s) and `Spin`
	 * (degrees a second, about its own axes). `Kg` 0: weighed by its size. Returns its number, or 0 when it can't be taken in
	 * this frame (too many at once, nothing to measure): the caller goes on as it was and asks again.
	 */
	uint32 Take(AActor* Thing, colony::loose::Kind Kind, float Kg, const FVector& Velocity, const FRotator& Spin);
	/** Something made while the game runs (a piece of ice), as wide as `PointsCm` reach (its own space, few are enough). `Spin` in radians a second about
	 *  the world's axes. It costs no measuring, so all the pieces of what breaks can come in one frame. 0: there is no room. */
	uint32 TakeShape(USceneComponent* Moves, const TArray<FVector>& PointsCm, colony::loose::Kind Kind, float Kg, const FVector& Velocity, const FVector& Spin);
	/** One mesh that Unreal's physics has just been given: taken over with the speed, spin and weight it has. False: left to it. */
	bool TakePart(UStaticMeshComponent* Part, colony::loose::Kind Kind);
	/** A whole actor that bends at its joints: `Bones`, its skeleton with the skin on each (metres, the actor's own space). The rule
	 *  finds the joints and their limits by itself. `OutPartOf`: which of its parts each bone went to (GetPartMove). The actor's
	 *  root goes with the first part. */
	uint32 TakeJointed(AActor* Thing, const std::vector<colony::loose::Bone>& Bones, colony::loose::Kind Kind, float Kg, const FVector& Velocity,
		const FRotator& Spin, TArray<int32>& OutPartOf);
	/** How a part has moved against the first one since it was taken in, in the actor's own space (cm). */
	bool GetPartMove(uint32 Id, int32 Part, FTransform& Out) const;
	/** What hangs limp on it from now on: its jaw, its tongue, its ears (colony::loose::readHangs). */
	void Hang(uint32 Id, const colony::loose::Hangs& What);
	/** How far one of them is on now (`Of`: from Hangs::of), else `Without`. */
	float GetHung(uint32 Id, const std::array<int, 2>& Of, float Without) const;
	/** A component with this tag hangs on its actor and is no part of the shape it lies on. */
	static const FName HangsTag;
	/**
	 * A body that lies limp on Unreal's physics bodies (the dead and the downed, animals, machine wrecks), taken over in the pose it
	 * has: from now on the rule moves those physics bodies, until it has lain still for a while and is handed back. A wheel, a boot
	 * or a blast then moves it as it moves everything else loose. Its joints are read from its own skeleton. `Home`: where the sim
	 * has it (the rule's metres).
	 */
	bool TakeLimp(USkeletalMeshComponent* Mesh, colony::loose::Kind Kind, float Kg, const FVector2D& Home);
	/**
	 * The same for a body with no physics bodies of its own, drawn by its bones alone (a dead monster): it goes limp in the pose it
	 * has, as heavy as it is, flung with `Velocity` (cm/s), and keeps the pose it came to rest in. `Skin`: the points on each bone, as
	 * the mesh was made; `Joints`: each bone's name, or the word that says what kind of joint it is. Returns its number; 0: not now.
	 */
	uint32 TakePosed(UPoseableMeshComponent* Mesh, const TArray<TArray<FVector>>& Skin, const TArray<FString>& Joints, colony::loose::Kind Kind, float Kg,
		const FVector2D& Home, const FVector& Velocity);
	bool HoldsPosed(const UPoseableMeshComponent* Mesh) const;
	/** Whether the rule moves this body now: its owner leaves it alone then. */
	bool HoldsLimp(const USkeletalMeshComponent* Mesh) const;
	/** How a ground vehicle rides on what its wheels stand on: how far its body is up (cm) and leaned, to be added where it is drawn. */
	bool GetRide(uint32 Craft, float& OutUpCm, FRotator& OutLean) const;
	/** How far a wheel at (`X`, `Y`) cm of its frame stands from where the body holds it, cm. */
	float GetWheelLift(uint32 Craft, float X, float Y) const;
	/** It is no longer loose, or shrinks away: it stays where it is. */
	void Release(uint32 Id);

	bool Holds(uint32 Id) const { return Id != 0 && Rule && Rule->has(Id); }
	bool IsStill(uint32 Id) const { return !Holds(Id) || Rule->still(Id); }
	/** cm/s. */
	FVector GetVelocity(uint32 Id) const;
	/** How fast a part moves, whoever moves it, cm/s. */
	FVector GetVelocity(const UPrimitiveComponent* Part) const;
	/** How hard it struck something since this was last asked, cm/s; 0: it did not. */
	float TakeStrike(uint32 Id);
	/** How far a limp end hangs behind now, radians about its own axes. */
	FVector GetFlop(uint32 Id) const;
	/** A knock that changes its speed as `Delta` (cm/s) would, at a point in the world. */
	void Knock(uint32 Id, const FVector& Delta, const FVector& At);

	/** An item the sim has on the ground or a floor, let go of with this speed (cm/s) and spin (radians a second, world axes):
	 *  it tumbles to rest near its place, never past the leash (flying to another place is the sim's to do). False: not drawn
	 *  near enough, or on a shelf. */
	bool FlingItem(const colony::ThingView& View, const FVector& Velocity, const FVector& Spin);
	/** The same from a point in the world (its middle; as near that as the leash allows): something let fall just there. */
	bool DropItem(const colony::ThingView& View, const FVector& From, const FVector& Velocity, const FVector& Spin);
	/** Something heavy that moves by its own rules, in this frame only (call each frame while it moves): it shoves whatever
	 *  loose thing it meets, by both weights. In the rule's metres (world minus the map's origin, over 100). */
	void PushWith(const colony::loose::Pusher& Moving) { ExtraPushers.push_back(Moving); }

	/** A bullet's line (world, cm): the first loose thing in its way takes it. True if one did. */
	bool Shot(const FVector& From, const FVector& To, float Damage);
	/** A blast `RadiusM` metres wide: what lies near is thrown, each by how much of the wave it catches and by its weight. */
	int32 Blast(const FVector& At, float RadiusM);
	/** A blow or a kick: what lies in reach flies along it, by weight. Returns how many. */
	int32 Blow(const FVector& At, float ReachCm, const FVector& Direction, float NewtonSeconds);
	const colony::loose::Rules& GetRules() const { return Rules; }

	/** How the pieces of an item lie, once something moved them (UBuildingSubsystem asks when it draws it again). `Piece` of
	 *  the thing standing at (X, Y); false: as laid. In the space the buildings are drawn in. */
	bool GetItemPose(colony::Entity Thing, int32 Piece, float X, float Y, FTransform& Out) const;

	/** For the smoke tests and Loose.Stats. */
	colony::loose::Counts GetCounts() const;
	int32 GetKicked() const { return Kicked; }
	int32 GetItemsMoved() const { return ItemsMoved; }
	float GetMilliseconds() const { return Milliseconds; }
	float GetWorstMilliseconds() const { return WorstMilliseconds; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** What a body moves: a component (an actor's root), or one piece of a drawn item. */
	struct FHeld
	{
		TWeakObjectPtr<USceneComponent> Moves;
		FVector Scale = FVector::OneVector;
		uint32 Item = 0;
		int32 Piece = 0;
		bool bIsItem = false;
		bool bSwollen = false;
	};
	struct FItemPiece
	{
		uint32 Id = 0;
		int32 Index = 0;
		FTransform Now;
	};
	/** An item something has moved: where the sim has it, and how each of its pieces lies. */
	struct FItem
	{
		FVector2f Home = FVector2f::ZeroVector;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Drawn;
		TArray<FItemPiece, TInlineAllocator<4>> Pieces;
	};
	/** Something came loose here in this step: what spawns by it falls from this high. */
	struct FLooseBurst
	{
		FVector2f At = FVector2f::ZeroVector;
		int32 Level = 0;
		float HeightM = 1.0f;
		float ReachM = 2.0f;
	};

	/** A limp body the rule moves, and where each of its physics bodies stood on its part. */
	struct FLimpBody
	{
		FName Bone;
		int32 Part = 0;
		FTransform On;
	};
	struct FLimp
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		/** Or one drawn by its bones alone: `Bodies` are all its bones then, in their order. */
		TWeakObjectPtr<UPoseableMeshComponent> Posed;
		TArray<FLimpBody> Bodies;
		/** What it wears: hangs on it and falls over it (null: nothing). A bone of cloth's `On` is as the mesh was made. */
		std::shared_ptr<colony::loose::Drape> Drape;
		float Still = 0.0f;
	};
	/** A ground vehicle on its springs. */
	struct FRide
	{
		colony::loose::Ride Ride;
		std::vector<float> Lifts;
		std::vector<float> Radii;  // metres
		bool bSeen = false;
	};

	void OnSimEvent(const colony::Event& Event);
	bool IsCurrent() const;
	void Rebuild();
	void Forget();
	/** The item's pieces as bodies, if it lies near enough; null if not (on a shelf, carried, too far). */
	FItem* TouchItem(const colony::ThingView& View);
	void TouchItemsNear(const FVector& AtMetres, float Metres);
	void TouchItemsIn(const colony::CellPos& Cell);
	void DropSpawned(const colony::Snapshot& Snapshot);
	void Walkers(const colony::Snapshot& Snapshot, std::vector<colony::loose::Pusher>& Out);
	void Vehicles(const colony::Snapshot& Snapshot, std::vector<colony::loose::Pusher>& Out);
	void Swings(const colony::Snapshot& Snapshot);
	void Follow(uint32 Id);
	void FollowLimp(uint32 Id, const FLimp& Limp);
	void FollowPosed(uint32 Id, const FLimp& Limp);
	/** The dead and the downed that lie by a vehicle. */
	void TakeLimpsNear(const colony::Snapshot& Snapshot, const FVector& AtMetres, float Metres);
	/** Hands back what has lain still; `bAll`: everything (the game is over). */
	void DropLimps(float Seconds, bool bAll);
	void StepRides(float Seconds);
	/** The robes, capes and sleeves of the limp fall on until they lie. */
	void HangDrapes(float Seconds);
	/** A part's place in the world, cm, no scale. */
	bool PartAt(uint32 Id, int32 Part, FTransform& Out) const;
	void Prune(const colony::Snapshot& Snapshot);
	std::shared_ptr<const colony::loose::Shape> ShapeOf(UStaticMesh* Mesh);
	std::shared_ptr<const colony::loose::Shape> MeasureActor(const AActor& Thing, int32& Cost) const;
	uint32 AddBody(const std::shared_ptr<const colony::loose::Shape>& Shape, colony::loose::Kind Kind, float Kg, const FTransform& World, USceneComponent* Moves);
	colony::loose::V3 ToRule(const FVector& World) const;
	FVector ToWorld(const colony::loose::V3& Metres) const;
	bool IsNear(const FVector& Metres, float Reach) const;

	TWeakObjectPtr<USimSubsystem> Bridge;
	FDelegateHandle EventHandle;
	std::unique_ptr<colony::loose::LooseWorld> Rule;
	colony::loose::Rules Rules;
	TMap<uint32, FHeld> Held;
	TMap<uint32, FItem> Items;
	TMap<uint32, FLimp> Limps;
	TMap<uint32, FRide> Rides;
	TMap<TWeakObjectPtr<const USceneComponent>, uint32> Parts;
	TMap<TWeakObjectPtr<UStaticMesh>, std::shared_ptr<const colony::loose::Shape>> Shapes;
	TMap<int32, float> BodyKg;
	TMap<uint32, uint8> SwingPhases;
	std::vector<colony::loose::Pusher> ExtraPushers;
	TArray<FLooseBurst> Bursts;
	TArray<colony::Entity> Spawned;
	FVector Origin = FVector::ZeroVector;
	FVector EyeMetres = FVector::ZeroVector;
	int32 BuiltGeneration = -1;
	const colony::Map* BuiltMap = nullptr;  // only compared, never read
	uint64 FloorChanges = 0;
	int32 Room = 0;          // measuring left to do in this frame
	int32 Kicked = 0;
	int32 ItemsMoved = 0;
	float PruneIn = 0.0f;
	float Milliseconds = 0.0f;
	float WorstMilliseconds = 0.0f;
};
