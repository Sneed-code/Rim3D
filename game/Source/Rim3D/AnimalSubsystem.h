#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ColonySim/Entity.h"

#include "BeyondBodies.h"
#include "MachineRig.h"

#include "AnimalSubsystem.generated.h"

class ASimAnimalActor;
class USimSubsystem;
struct FSimCrossing;
struct FSimPassing;
class UAnimSequence;
class UMaterialInterface;
class USkeletalMesh;
class UTexture2D;
namespace colony { class Sim; struct ThingView; }

/** How far an animal is from the camera decides how often it animates (as pawns do, docs/design/pawns.md). */
enum class ESimAnimalDetail : uint8
{
	Near,    // animation every frame
	Mid,     // updated 8 times a second
	Far,     // pose frozen, no skeleton update; the mesh is still skinned on the GPU
	Hidden   // too far to see anything but a speck
};

/** A sound at a time in a clip, from a bone (assets/mech_sounds.json `events`). */
struct FSimMechClipSound
{
	float Time = 0.0f;
	FString Cue;
	FName Bone;
};

/** A war machine's sounds (assets/mech_sounds.json, tools/astra_mechs/wire_mechs.py): its clip sounds by clip role,
 *  and its state cues (aggro, stagger, stunned, reboot, dome, sparks, fire, leak, wreck ...) by key. */
struct FSimMechSounds
{
	TMap<FName, TArray<FSimMechClipSound>> ByRole;
	TMap<FName, FString> States;
	TArray<FName> FxBones;
	bool IsEmpty() const { return ByRole.IsEmpty() && States.IsEmpty(); }
	const FString* State(const TCHAR* Key) const { return States.Find(FName(Key)); }
};

/** A limb that is on fire for as long as the creature lives: from one bone's joint to another's (none: straight up from it). */
struct FSimLiveFlame
{
	FName Bone;
	FName To;
	float FatCm = 15.0f;  // half as thick as it is, at the model's own size
};

/** One place of a mouth that drool hangs from: the tip of a tooth, the chin under the lip. */
struct FSimDroolPlace
{
	FName Bone;
	FVector FromBoneM = FVector::ZeroVector;  // from that bone's joint in the rest pose, metres at the model's own size: ahead, right, up
	FVector Out = FVector::ForwardVector;     // out of the body there, the same way
	float Wet = 1.0f;
	float FreeM = 9.0f;                       // so far down hangs nothing in its way
	int32 With = INDEX_NONE;                  // the tooth of the other jaw a thread sticks to
};

/** `marks` of a model (tools/monsters/marks.py): the sheet with four kinds of marks, one a channel, and how each looks. */
struct FSimMarks
{
	TObjectPtr<UTexture2D> Sheet;
	TObjectPtr<UMaterialInterface> Material;
	FLinearColor Colours[4] = {FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White};  // A: how much it covers
	FLinearColor Deep = FLinearColor::White;                        // how far each is sunk in (less than 0: it lies on top)
	FLinearColor Rough = FLinearColor(0.8f, 0.8f, 0.8f, 0.8f);
};

/** `vary` of a creature: how much one may differ from the next (docs/design/monster-making.md "No two alike"). */
struct FSimVary
{
	FVector2D Size = FVector2D(1.0, 1.0);
	/** The bones whose names begin with that, and all that hangs on them, are so much bigger or smaller (a `*` behind it: each by itself). */
	TArray<TPair<FString, FVector2D>> Build;
	/** Its colour is a mix of two of these, multiplied into its own. */
	TArray<FLinearColor> Tints;
	/** How much of each of the four kinds of marks on its model's sheet it has. */
	TArray<FVector2D> Marks;
	/** How bright whatever shines in it is, for one with a `lamp`. */
	FVector2D Glow = FVector2D(1.0, 1.0);
	bool IsSet() const { return Build.Num() + Tints.Num() + Marks.Num() > 0; }
	/** 0 to 1, always the same for the same creature and the same question. */
	static float Share(uint32 Id, uint32 What);
	float SizeOf(uint32 Id) const { return static_cast<float>(FMath::Lerp(Size.X, Size.Y, static_cast<double>(Share(Id, 1u)))); }
};

/** One animal model from assets/animal_art.json: the skeletal mesh and the clips it needs. */
struct FSimAnimalModel
{
	TObjectPtr<USkeletalMesh> Mesh;
	/** Extra parts (eyes, teeth, fur cards) on the same skeleton, when the import kept them apart (<model>_Part<N>). */
	TArray<TObjectPtr<USkeletalMesh>> Parts;
	TObjectPtr<UAnimSequence> Idle;
	TObjectPtr<UAnimSequence> Walk;
	TObjectPtr<UAnimSequence> Gallop;
	TObjectPtr<UAnimSequence> Eat;
	TObjectPtr<UAnimSequence> Death;
	/** One-shot fight clips, null when the model has none: a melee strike and a shot (the remnants' own models). */
	TObjectPtr<UAnimSequence> Attack;
	TObjectPtr<UAnimSequence> Shoot;
	/** More strikes taken in turn with Attack (the reaper's `AttackL`, `AttackStab`), and the pounce's leap (`Charge`). */
	TArray<TObjectPtr<UAnimSequence>> AttackAlts;
	TObjectPtr<UAnimSequence> Charge;
	/** A burrower's dive into the ground and its burst out of it (`Burrow`, `Emerge`: the tunnel wyrm). */
	TObjectPtr<UAnimSequence> Burrow;
	TObjectPtr<UAnimSequence> Emerge;
	/** The art table's names for AttackAlts, in the same order (`AttackL`, `AttackStab`). */
	TArray<FString> AttackAltRoles;
	/** A flinch as a blow or a shot lands (`Hit`), null when the model has none. */
	TObjectPtr<UAnimSequence> Hit;
	/** `strikeAt` in the art table: seconds into each strike clip (by its name: Attack, AttackL ...) where the blade or
	 *  fist is at the end of its blow, so the clip can be timed to land on the sim's hit step. */
	TMap<FString, float> StrikeAt;
	/** `strikes` in the art table: the strike clip for each of the def's melee tools, by tool index (the reaper's left
	 *  blade slashes with its left arm). Empty: strikes are taken in turn. */
	TArray<FString> StrikeByTool;
	/** Half the model's size in cm, from its bounds (for the log and the tests). */
	FVector Extent = FVector::ZeroVector;
	/** Scale that makes the imported mesh as long as the animal really is (`lengthM` in the art table). */
	float FitScale = 1.0f;
	/** `lengthM` in cm (0: none), and true for an import with `"fit": "pose"`: its file carries a unit scale that the
	 *  mesh's bounds miss (Sketchfab's FBX conversions: a 0.01 node above the skeleton), so each actor measures its
	 *  skeleton in the idle pose instead and fits that to the length. */
	float WantedLengthCm = 0.0f;
	bool bFitFromPose = false;
	/** `sizeFix` in the art table: a last multiplier on the fit, for a file whose skin and skeleton disagree (the wolf spider). */
	float SizeFix = 1.0f;
	/** `"recentre": true` in the art table (with `"fit": "pose"`): the file's body sits away from its origin (the
	 *  Animated3D leopard stands 28 m off it), so each actor moves its body back over the actor by the middle of its
	 *  skeleton in the idle pose. */
	bool bRecentre = false;
	/** Degrees the mesh is turned so it faces the actor's forward (`yaw` in the art table's imports; Quaternius -90). */
	float YawOffset = -90.0f;
	/** How far the walk and gallop clips go per second at scale 1, in cm (`walkCm`, `gallopCm`). */
	float WalkClipSpeed = 140.0f;
	float GallopClipSpeed = 450.0f;
	/** How its rider sits (`rider` in the art table's imports, docs/design/riding.md), in metres at the model's own size, x
	 *  ahead, y right, z up from between its feet: the seat, a foot and a hand on the right side (the left mirrored), and
	 *  the bone of its back the seat moves with. Unset: a seat at the def's `riding.seatHeight` that doesn't bob. */
	bool bRideSeat = false;
	/** Its head and lower jaw (`mouth` in the art table), for one that takes people in its jaws (docs/design/thrown-bodies.md
	 *  "The grab"): the held body lies across them as they are drawn, and they open to its size. */
	FName MouthHead;
	FName MouthJaw;
	/** How that head is turned in the model's rest pose, in degrees: to the right (`turn`) and up (`tip`). */
	float MouthTurnDeg = 0.0f;
	float MouthTipDeg = 0.0f;
	/** Where the gap between its lips is (`lips`), in metres at the model's own size: how far to each side of the middle, and
	 *  how far over the hinge of the jaw, by the head's own up. Zero: unknown. */
	FVector2D MouthLipsM = FVector2D::ZeroVector;
	/** A lamp in it (`lamp` in the art table): the bone it hangs on, its colour, how bright (candela) and how far it reaches
	 *  (metres). It goes out while the creature strikes or holds somebody, and when it is dead; so do its materials that
	 *  shine by themselves. */
	FName LampBone;
	FLinearColor LampColour = FLinearColor::White;
	float LampCandela = 0.0f;
	float LampReachM = 0.0f;
	bool bLampSteady = false;  // a fire in its belly: it only goes out when it dies
	/** Its eyes that look about by themselves (`gaze` in the art table, docs/design/onlooker.md), in the order of its def's
	 *  `gaze.eyes`, and the great one in the middle. */
	TArray<FName> GazeEyes;
	FName GazeGreat;
	/** Its rays come out of its hands (`gaze.hands`), which nothing turns but its clips. */
	bool bGazeHands = false;
	/** Where its drool hangs from (`drool` in the art table, docs/design/drool.md), and how wet its mouth is while it is after nobody. */
	TArray<FSimDroolPlace> Drool;
	float DroolRest = 0.5f;
	/** What it is made of besides its body (`live` in the art table, docs/design/elementals.md): limbs that burn, and bones that lightning
	 *  leaps between, so many times a second. */
	TArray<FSimLiveFlame> LiveFlames;
	TArray<FName> LiveArcs;
	float LiveArcsASecond = 0.0f;
	/** What may have happened to it; each one has its own share of it (FSimVary::Marks). */
	FSimMarks Marks;
	FName RideBone;
	FVector RideSeatM = FVector::ZeroVector;
	FVector RideFootM = FVector::ZeroVector;
	FVector RideHandM = FVector::ZeroVector;
	/** Its saddle and harness (`tack` in the art table, tools/animals/tack.py), drawn on the body's pose: near, middling and
	 *  far off, and the reins in the rider's hands or lying on the neck. Null for one without. */
	TObjectPtr<USkeletalMesh> Tack[3];
	TObjectPtr<USkeletalMesh> ReinsHeld;
	TObjectPtr<USkeletalMesh> ReinsRest;
	/** What it carries or draws in a goods convoy (`packs` in the art table, tools/wagon/fit_packs.py). Null for one without. */
	TObjectPtr<USkeletalMesh> PackLoad;
	TObjectPtr<USkeletalMesh> Harness;
	/** Speeds (cm/s) it breaks into a trot (a `Trot` clip, `trotFrom`, `trotCm`) and a gallop (`gallopFrom`). */
	float TrotFrom = 0.0f;
	float TrotClipSpeed = 300.0f;
	float GallopFrom = 280.0f;
	/** False when the model has no death clip: a dead one lies still on its side. */
	bool bHasDeath = true;
	/** A war machine's procedural rig (`rig` in the art table's imports; MachineRig.h), unset for the rest. */
	FSimMachineRig Rig;
	/** Every other clip the import has, by role (the Astra machines: Idle_Alert, Aggro, Hit_Front, Stagger_Back,
	 *  Stunned, Stunned_Recover, Stomp_Downed, EMP pulse ...; docs/design/mech-warfare.md). */
	TMap<FName, TObjectPtr<UAnimSequence>> Extra;
	/** The machine's sounds (assets/mech_sounds.json), empty for the rest. */
	FSimMechSounds Sounds;
	bool bLoaded = false;
};

/** Which model and size a def uses (assets/animal_art.json). */
struct FSimAnimalArt
{
	FName Model;
	float Scale = 1.0f;
	bool bStandIn = false;
	/** `femaleModel` and `femaleScale`: what its grown females are drawn with, none for the same as the males. */
	FName FemaleModel;
	float FemaleScale = 1.0f;
	/** `variants`: more models of the same animal (other coats), one picked for each animal; Model is among the choices. */
	TArray<FName> Variants;
	FSimVary Vary;
};

/** Animals at each detail level this frame (USimAnimalSubsystem). */
struct FSimAnimalDetailCounts
{
	int32 Near = 0;
	int32 Mid = 0;
	int32 Far = 0;
	int32 Hidden = 0;
};

/**
 * Draws the sim's animals (task U15, docs/design/animal-life.md): one ASimAnimalActor per animal
 * in the snapshot (a pawn whose life stage is 0 to 2), on the skeletal mesh and clips A4 imported
 * for its def. Animation cost goes by distance to the camera: every frame within Animals.NearDistance
 * (40 m), 8 times a second within Animals.MidDistance (120 m), a frozen pose within
 * Animals.HideDistance (400 m), nothing beyond.
 * Console: Animals.NearDistance, Animals.MidDistance, Animals.HideDistance.
 */
UCLASS()
class RIM3D_API USimAnimalSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void RemoveAll();

	/** The animal of the map the bridge shows (the drawn one, or one over the line inside an FSimBeyondLook). */
	ASimAnimalActor* FindAnimal(colony::Entity Thing) const;
	int32 GetBeyondCount() const;
	const TMap<uint32, TObjectPtr<ASimAnimalActor>>& GetAnimals() const { return Animals; }
	const FSimAnimalDetailCounts& GetDetailCounts() const { return DetailCounts; }

	/** The model a def is drawn with, or null (the log says why once). Loads it on first use. */
	const FSimAnimalModel* GetModelFor(FName DefName, FSimAnimalArt& OutArt);
	/** The same for one animal: its sex and its own variant (docs/design/animal-ways.md "Looks"); its kind's model when
	 *  that one isn't imported. */
	const FSimAnimalModel* GetModelForAnimal(FName DefName, const colony::ThingView& View, FSimAnimalArt& OutArt);
	/** True for a pawn that is no animal but has its own model in the art table's `defs` (the remnant war machines,
	 *  docs/design/codex-models.md): this subsystem draws it, not USimPawnSubsystem. Loads the model on first use. */
	bool DrawsMachine(FName DefName);
	/** Models loaded so far. */
	int32 GetModelsLoaded() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void LoadArtTable();
	/** The model of that name, loaded on first use; null if it isn't imported (the log says so once). */
	const FSimAnimalModel* LoadModel(FName ModelName);
	void AssignDetail(const FVector& CameraLocation);
	void OnCrossed(const FSimCrossing& Crossing);
	void OnPassed(const FSimPassing& Passing);
	/** Every animal of the map the bridge shows, onto the bodies in Animals. */
	void DrawShown(USimSubsystem& Bridge, float DeltaTime);
	/** Its saddle, bridle and reins, and (for a model without `rider`) where the saddle says its rider sits. */
	void LoadTack(const FString& Name, FSimAnimalModel& Model);

	UPROPERTY()
	TMap<uint32, TObjectPtr<ASimAnimalActor>> Animals;
	/** The same for the maps over the line. While one of them is drawn its list is in Animals (bBodiesSwapped). */
	TBeyondBodies<TObjectPtr<ASimAnimalActor>> BeyondAnimals;
	bool bBodiesSwapped = false;
	TWeakObjectPtr<USimSubsystem> EventSource;
	FDelegateHandle CrossedHandle;
	FDelegateHandle PassedHandle;

	TMap<FName, FSimAnimalArt> Art;
	TMap<FName, float> LengthsCm;
	/** Per model from the art table's `imports`: yaw, walkCm, gallopCm. */
	TMap<FName, FVector3f> ImportLooks;
	/** `heavyWalk.walkCm` by model: the speed of the walk the HeavyWalk commandlet makes for it. */
	TMap<FName, float> HeavyWalkCm;
	/** Imports whose size is measured on the posed skeleton (`"fit": "pose"`). */
	TSet<FName> FitFromPose;
	/** Imports with `"recentre": true`. */
	TSet<FName> Recentred;
	/** `rider`, `trotFrom`, `trotCm` and `gallopFrom` by model (only those fields are set). */
	TMap<FName, FSimAnimalModel> ImportRides;
	TMap<FName, FSimAnimalModel> ImportDrools;  // only those two fields are set
	TMap<FName, FSimAnimalModel> ImportLives;   // only LiveFlames, LiveArcs and LiveArcsASecond
	TMap<FName, FSimMarks> ImportMarks;       // without its sheet and material...
	TMap<FName, FName> ImportMarkSheets;      // ...whose name this is
	TMap<FName, TArray<FName>> ImportGazes;  // the great eye first
	TSet<FName> ImportGazeHands;
	/** Models with `tack`. */
	TSet<FName> ImportTacks;
	TSet<FName> ImportPacks;
	/** `sizeFix` by model. */
	TMap<FName, float> SizeFixes;
	/** Models already in Unreal's format (Fab packs): `assets` (mesh and clip object paths by role) and `parts`. */
	TMap<FName, TMap<FString, FString>> ImportAssets;
	TMap<FName, TArray<FString>> ImportParts;
	/** `rig` by model (the Codex war machines). */
	TMap<FName, FSimMachineRig> Rigs;
	TMap<FName, TMap<FString, float>> ImportStrikeAt;
	TMap<FName, TArray<FString>> ImportStrikes;
	/** Every clip role in the import's `clips` (the Astra machines' Aggro, Stagger_Front, Stomp_Downed ...). */
	TMap<FName, TArray<FString>> ImportRoles;
	/** assets/mech_sounds.json by model (the Astra machines' clip and state sounds). */
	TMap<FName, FSimMechSounds> MechSounds;
	TMap<FName, FSimAnimalModel> Models;

	/** Keeps every loaded mesh and clip alive (the models above are not a UPROPERTY). */
	UPROPERTY()
	TArray<TObjectPtr<UObject>> KeepAlive;

	TSet<FName> Warned;
	/** DrawsMachine's answer by def. */
	TMap<FName, bool> MachineDefs;
	bool bArtTried = false;
	const colony::Sim* LastSim = nullptr;
	FSimAnimalDetailCounts DetailCounts;
};
