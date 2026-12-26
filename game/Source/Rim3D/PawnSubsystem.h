#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BeyondBodies.h"
#include "PawnAnimInstance.h"

#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WorkMotions.h"

struct FSimCrossing;
struct FSimPassing;
class UMaterialInstanceDynamic;

#include "PawnSubsystem.generated.h"

class ASimPawnActor;
class UAnimSequence;
class UMaterialInterface;
class UPoseSearchDatabase;
class UStaticMesh;
class USimSubsystem;
class USkeletalMesh;
namespace colony { class DefDatabase; class Sim; }

/** A tattoo or scar on the skin (the sim's LooksMark): a body region (colony::BodyRegion), a style index, where on the
 *  region (0 to 1 around and along it) and a size factor. */
struct FSimPawnMark
{
	uint8 Region = 0;
	uint8 Style = 0;
	float U = 0.5f;
	float V = 0.5f;
	float Size = 1.0f;

	bool operator==(const FSimPawnMark& Other) const
	{
		return Region == Other.Region && Style == Other.Style && U == Other.U && V == Other.V && Size == Other.Size;
	}
};

/**
 * How a pawn looks, from the sim's PawnLooksView and its lineage's def, in Unreal's terms
 * (docs/design/looks.md). Colours are linear.
 */
struct FSimPawnLooks
{
	float Height = 1.0f;  // scale of the whole body
	float Weight = 0.0f;  // -1 thin to 1 heavy
	float Stature = 0.0f;  // -1 short to 1 tall for the gender (from the height), picks short / medium / tall body types
	bool bFemale = false;
	FLinearColor Skin = FLinearColor(0.15f, 0.08f, 0.06f);
	FLinearColor Hair = FLinearColor(0.02f, 0.015f, 0.01f);
	float HornLength = 0.0f;  // cm; 0 for no horns
	float HornRadius = 0.0f;  // cm, at the base
	float HornSpread = 0.0f;  // cm from the middle of the forehead
	FLinearColor HornColor = FLinearColor::Black;
	// V2: the face sliders (0.5 average), eye colour (sRGB, as the sim has it), hair style and beard. An empty hair
	// style is a pawn from an older save: it keeps Kellan's face, hair and eyes.
	float FaceShape = 0.5f;
	float Brow = 0.5f;
	float Nose = 0.5f;
	float Jaw = 0.5f;
	FColor Eyes = FColor::Black;
	FString HairStyle;
	FString Beard;
	// V3: body hair (0 none to 1 thick) and the marks on the skin.
	float BodyHair = 0.0f;
	// The face skin (V2b) by its number among the gender's MI_FaceSkin_* instances; -1 picks one by the face sliders.
	int32 FaceSkin = -1;
	// A whole Creator preset face by its name (assets/pawn_faces.json presets, of the pawn's gender), instead of the
	// four sliders on Kellan's face; empty: the sliders.
	FString FacePreset;
	// A MakeHuman character (docs/design/makehuman.md) drawn instead of the MetaHuman, by its name in assets/makehuman.json;
	// empty: the MetaHuman. Its own mesh has its height, so Height should be 1 for it.
	FString MakeHuman;
	TArray<FSimPawnMark> Tattoos;
	TArray<FSimPawnMark> Scars;

	bool operator==(const FSimPawnLooks& Other) const
	{
		return Height == Other.Height && Weight == Other.Weight && Stature == Other.Stature && bFemale == Other.bFemale && Skin == Other.Skin && Hair == Other.Hair
			&& HornLength == Other.HornLength && HornRadius == Other.HornRadius && HornSpread == Other.HornSpread && HornColor == Other.HornColor
			&& FaceShape == Other.FaceShape && Brow == Other.Brow && Nose == Other.Nose && Jaw == Other.Jaw && Eyes == Other.Eyes
			&& HairStyle == Other.HairStyle && Beard == Other.Beard && BodyHair == Other.BodyHair && FaceSkin == Other.FaceSkin && FacePreset == Other.FacePreset && MakeHuman == Other.MakeHuman && Tattoos == Other.Tattoos && Scars == Other.Scars;
	}

	/** Whether the pawn has V1 face numbers (not an older save's pawn). */
	bool HasFace() const { return !HairStyle.IsEmpty(); }

	/** The body shape morphs' weights (PawnLooks.h names) for this gender, weight and stature: the four nearest of the
	 * gender's 3 x 3 grid of MetaHuman body types, blended bilinearly; every morph is listed (unused ones at 0). */
	TArray<TPair<FName, float>> MorphWeights() const;
	/** The face shape morphs' weights (PawnFaces.h names). */
	TArray<TPair<FName, float>> FaceMorphWeights() const;
};

/** One mesh of a worn piece: a skinned mesh (follows the body) or, with a bone, a prop on that bone (a hat). */
struct FSimWornMesh
{
	FString Path;
	FName Bone;

	bool operator==(const FSimWornMesh& Other) const { return Path == Other.Path && Bone == Other.Bone; }
};

/** A piece of apparel a pawn wears, from the snapshot's ApparelView and its def's `visual.worn` (docs/design/clothes-draw.md). */
struct FSimWornPiece
{
	uint32 Item = 0;
	uint32 Def = 0;
	uint32 Stuff = 0xFFFFFFFFu;
	TArray<FSimWornMesh> Meshes;
	/** The colour of the stuff it is made of (linear); without one the mesh's own colour stays. */
	bool bHasTint = false;
	FLinearColor Tint = FLinearColor::White;
	/** `visual.wornColor` (sRGB 0..1, linear here): the colour a MakeHuman garment is always drawn in (armour: marine green,
	 *  cataphract steel), in place of the clothing colour picked from the item. */
	bool bFixedColour = false;
	FLinearColor FixedColour = FLinearColor::White;
	/** 0 whole to 1 in tatters, in sixteenths: how many holes the cloth has. */
	float Wear = 0.0f;
	bool bHidesHair = false;
	/** Worn on the skin or middle layer over the legs (trousers, not a duster): a MakeHuman body's pubic hair hides under it. */
	bool bCoversCrotch = false;
	/** On the overhead layer (hats and helmets): a MakeHuman body's strand hair takes its under-a-hat groom. */
	bool bHeadwear = false;
	/** cm a MakeHuman garment is pushed out along its normals everywhere, so a jacket hangs over a shirt and trousers over
	 *  the skin (all made to sit on the skin): 0.8 for legwear, plus 0.6 a layer above the skin. */
	float Puff = 0.0f;
	/** cm more round the waist and hips only (MakeHumanGarmentPuffWaistIndex): 1.5 for a piece over the torso, so a top
	 *  goes over the waistband and a belt, but sits on the shoulders and chest. */
	float PuffWaist = 0.0f;
	/** A top worn on the skin over the torso (not the legs): tucked into the trousers worn with it, never drawn below
	 *  their top edge (MakeHumanGarmentTuckIndex; sneed 2026-12-06: "shirts go over pants", on every body shape). */
	bool bTuckIn = false;
	/** Trousers, shorts or a skirt (over the legs, not the torso, not a shell layer): the tops tuck into them. */
	bool bLegwear = false;
	/** How it tears (goreshape::TearKind, docs/design/body-health.md "Torn clothes"): 1 woven, 2 knitted, 3 leather, 4 plate. */
	uint8 Tear = 1;
	/** The cuts a MakeHuman body can wear this piece as (`visual.cuts`, docs/design/clothes-draw.md "MakeHuman bodies"):
	 *  each one or more garment names joined by '+'; the pawn draws one of them, picked by the item. */
	TArray<FString> Cuts;
	/** Drawn as an outfit's look (ColonySim/OutfitLook.h): the cuts of what is really worn, for a body the look isn't made for. */
	TArray<FString> RealCuts;
	/** A rigid model worn on a MakeHuman body's head in place of a cut (`visual.headProp`, the Neon cowboy hat): its static
	 *  mesh, where its bottom middle sits from the head bone in the body's rest pose (cm, the body's own axes), a turn about
	 *  up (degrees) and a size. Empty: the cuts are drawn. */
	FString HeadProp;
	FVector HeadPropAt = FVector::ZeroVector;
	float HeadPropYaw = 0.0f;
	float HeadPropScale = 1.0f;
	/** `visual.headProp.keepHair`: a face piece (goggles, masks, a headset) that leaves the hair drawn. */
	bool bHeadPropKeepsHair = false;
	/** A rigid model worn on the back (`visual.backProp`, the jump pack, docs/design/aircraft.md): its static mesh on a spine
	 *  bone, placed like the head prop, and the meshes of its flames (same frame), shown only while it burns. */
	FString BackProp;
	FName BackPropBone = TEXT("spine_03");
	FVector BackPropAt = FVector::ZeroVector;
	FRotator BackPropTurn = FRotator::ZeroRotator;
	float BackPropScale = 1.0f;
	TArray<FString> BackPropFlames;

	/** A whole suit made for a larger body (`visual.suit`, docs/design/suit-body.md): its skinned pieces, the garments whose
	 *  skin cover it borrows to hide the body inside, what it does to that body, and how far it stands out behind the back
	 *  (cm). Drawn in place of the cuts and the head model once all its pieces are imported. */
	TArray<FString> SuitMeshes;
	TArray<FString> SuitHides;
	colony::SuitBody SuitBody;
	float SuitBackCm = 0.0f;

	/** Same item, def, stuff and meshes (what a rebuild of the components is for); wear and tint change in place. */
	bool SameStructure(const FSimWornPiece& Other) const { return Item == Other.Item && Def == Other.Def && Stuff == Other.Stuff && Meshes == Other.Meshes && Cuts == Other.Cuts && HeadProp == Other.HeadProp && BackProp == Other.BackProp; }
};

struct FSimPawnApparel
{
	TArray<FSimWornPiece> Pieces;

	bool SameStructure(const FSimPawnApparel& Other) const
	{
		if (Pieces.Num() != Other.Pieces.Num())
		{
			return false;
		}
		for (int32 I = 0; I < Pieces.Num(); ++I)
		{
			if (!Pieces[I].SameStructure(Other.Pieces[I]))
			{
				return false;
			}
		}
		return true;
	}
};

/** Pawns at each detail level this frame (USimPawnSubsystem). */
struct FSimPawnDetailCounts
{
	int32 Full = 0;
	int32 Near = 0;
	int32 Far = 0;
};

/**
 * Draws the sim's pawns: one ASimPawnActor per pawn in the snapshot, spawned when a pawn
 * appears and removed when it leaves, moved every frame to the blended sim position. Picks each
 * pawn's animation detail by distance to the camera: full motion matching for the nearest
 * (Pawns.FullDetail, 20), loops updated 20 times a second out to Pawns.NearDistance (40 m),
 * 8 times a second beyond; strand hair only at full detail. Sim PawnAction events play short
 * action animations. See docs/design/pawns.md.
 * Console: Pawns.FullDetail, Pawns.NearDistance, Pawns.MetaHumans (0 mannequins, 1 MetaHumans),
 * Pawns.ShowDetail (coloured marks over heads: green full, yellow near, red far).
 */
UCLASS()
class RIM3D_API USimPawnSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

	/** Removes every pawn actor; they come back next frame (with the current look). */
	void RemoveAll();

	/** The pawn of the map the bridge shows (the drawn one, or one over the line inside an FSimBeyondLook). */
	ASimPawnActor* FindPawn(colony::Entity Thing) const;
	/** One of another joined map, null if it isn't drawn. */
	ASimPawnActor* FindBeyond(int32 Tile, colony::Entity Thing) const;
	int32 GetBeyondCount() const;
	/** Draws the pawn with these looks instead of the sim's (smoke tests' showcases; later the character creator's preview). */
	void SetLooksOverride(colony::Entity Thing, const FSimPawnLooks& Looks);
	void ClearLooksOverrides() { LooksOverrides.Reset(); }
	/** The character screen's "clothes on" (docs/design/new-game.md): the pawn is drawn wearing these pieces instead of
	 *  what it wears in the sim ("Apparel_TShirt:Cloth", def and stuff), through the same clothes path. Cosmetic only. */
	void SetApparelPreview(colony::Entity Thing, const TArray<FString>& Pieces);
	void ClearApparelPreview(colony::Entity Thing);
	void ClearApparelPreviews() { ApparelPreviews.Reset(); }
	bool HasApparelPreview(colony::Entity Thing) const { return ApparelPreviews.Contains(static_cast<uint32>(entt::to_integral(Thing))); }
	/** Every pawn actor, by the sim entity's number (entt::to_integral). */
	const TMap<uint32, TObjectPtr<ASimPawnActor>>& GetPawns() const { return Pawns; }
	const FSimPawnDetailCounts& GetDetailCounts() const { return DetailCounts; }
	/** PawnAction events heard, and how many of them started an animation. */
	int32 GetActionEvents() const { return ActionEvents; }
	int32 GetActionsStarted() const { return ActionsStarted; }
	/** False if a needed asset (mesh, databases, loops) did not load; the log says which. */
	bool AreAssetsLoaded() const { return bAssetsLoaded; }

	USkeletalMesh* GetBodyMesh() const { return BodyMesh; }
	const TArray<TObjectPtr<const UPoseSearchDatabase>>& GetDatabases() const { return Databases; }
	/** The first standing idle (for the smoke test), and all of them with the footprint each stands on (same number:
	 *  the feet stand in the same place, so a pawn may blend from one to the other without a foot sliding). */
	UAnimSequence* GetIdleLoop() const { return IdleLoop; }
	const TArray<TObjectPtr<UAnimSequence>>& GetIdleLoops() const { return IdleLoops; }
	/** The crouched idle loop (a crouching pawn standing still); null if the sample's clip is missing. */
	UAnimSequence* GetCrouchIdle() const { return CrouchPose; }
	const TArray<int32>& GetIdleFeet() const { return IdleFeet; }
	UAnimSequence* GetWalkLoop() const { return WalkLoop; }
	UAnimSequence* GetRunLoop() const { return RunLoop; }
	float GetWalkLoopSpeed() const { return WalkLoopSpeed; }
	float GetRunLoopSpeed() const { return RunLoopSpeed; }
	UAnimSequence* GetActionAnimation(colony::PawnAction Action) const;
	/** The everyday motions (data/defs/Motions, docs/design/mocap-clips.md "In the game"), read once from the defs. */
	const colony::MotionBook& GetMotionBook();
	/** One of the book's clips, loaded the first time it is asked for; null (told once) if it isn't on this machine. */
	UAnimSequence* GetMotionClip(int32 Take);
	UClass* GetMetaHumanClass() const { return MetaHumanClass; }

	/** Looks assets from the PawnLooks commandlet (docs/design/looks.md); null if it hasn't been run. */
	USkeletalMesh* GetMorphMesh(const USkeletalMesh* Original);
	UMaterialInterface* GetSkinMaterial(const UMaterialInterface* Original);
	/** Clothes materials that may be used with the body shape morphs. */
	UMaterialInterface* GetClothMaterial(const UMaterialInterface* Original);
	UStaticMesh* GetHornMesh();
	/** Faces, grooms and marks from the PawnFaces commandlet (PawnFaces.h names); null if it hasn't been run or there is none. */
	UObject* GetFacesAsset(const FString& Name);
	/** A MakeHuman character's mesh and retargeter (MakeHumanArt.h names), from the generated or the local-only folder; null if not imported. */
	USkeletalMesh* GetMakeHumanMesh(const FString& Name, class UIKRetargeter*& OutRetargeter);
	/** A garment made for a MakeHuman creator base (MakeHumanArt.h names); null if not imported. Cached. */
	USkeletalMesh* GetGarmentMesh(const FString& Base, const FString& Garment);
	/** A worn suit's skinned piece (`visual.suit.meshes`), or null if it is not imported. */
	USkeletalMesh* GetSuitMesh(const FString& Piece);
	/** A skin material with the skin shine (data/look.json "skin": roughness and specular, docs/design/graphics-options.md) on a
	 * dynamic instance shared by every pawn that uses it; the material itself when it isn't a skin with those parameters. */
	UMaterialInterface* GetShinySkin(UMaterialInterface* Skin);
	/** Puts the skin shine on a pawn's own skin instance (the bare skin under clothes). */
	void ApplySkinShine(UMaterialInstanceDynamic* Instance);
	/** The creator's random person seed for a person the sim made with no creator look: stable, from its looks (0 and up). */
	static int32 RandomPersonSeed(const colony::PawnLooksView& View);
	/** The looks a pawn's sim looks and lineage add up to. */
	static FSimPawnLooks MakeLooks(const colony::PawnLooksView& View, const colony::DefDatabase* Defs);
	/** What a pawn wears, from the snapshot (U16), and a number that changes whenever any of it does (cheap: no allocation). */
	static FSimPawnApparel MakeApparel(const colony::Snapshot& Snapshot, const colony::ThingView& View, const colony::DefDatabase* Defs);
	static uint64 ApparelKey(const colony::Snapshot& Snapshot, const colony::ThingView& View);
	/** A clothes mesh made by the ClothesArt commandlet, by its object path (null, logged once, if it is missing). */
	UObject* GetClothesAsset(const FString& Path);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	colony::MotionBook MotionBook;
	const colony::DefDatabase* MotionBookDefs = nullptr;
	UPROPERTY()
	TMap<int32, TObjectPtr<UAnimSequence>> MotionClips;  // by take; null: tried and missing
	void LoadAssets();
	void OnSimEvent(const colony::Event& Event);
	void OnCrossed(const FSimCrossing& Crossing);
	void OnPassed(const FSimPassing& Passing);
	/** Every pawn of the map the bridge shows, onto the bodies in Pawns. */
	void DrawShown(USimSubsystem& Bridge, float DeltaTime);
	void AssignDetail(const FVector& CameraLocation);

	UPROPERTY()
	TMap<uint32, TObjectPtr<ASimPawnActor>> Pawns;
	TMap<uint32, FSimPawnLooks> LooksOverrides;
	/** What a pawn's sim looks came to, kept until any of them change (docs/design/crowd-fps.md): working it out again
	 *  every frame read the creator's text and rolled the whole random person for every pawn. */
	struct FLooksMemo
	{
		bool bRandomPeople = false;
		colony::PawnLooksView View;
		FSimPawnLooks Looks;
		/** The creator look to put on (empty: none). */
		FString CreatorText;
	};
	TMap<uint32, TUniquePtr<FLooksMemo>> LooksMemos;
	/** The same for the maps over the line. While one of them is drawn its lists are in Pawns and LooksMemos (bBodiesSwapped). */
	TBeyondBodies<TObjectPtr<ASimPawnActor>> BeyondPawns;
	TBeyondBodies<TUniquePtr<FLooksMemo>> BeyondMemos;
	bool bBodiesSwapped = false;
	void WorkOutLooks(const colony::PawnLooksView& View, const colony::DefDatabase* Defs, bool bRandomPeople, FLooksMemo& Out) const;
	TMap<uint32, TArray<FString>> ApparelPreviews;
	/** The character screen hides the landing pods its people sit in (they stand on the spot there, crash-landing.md). */
	bool bHidingPregamePods = false;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> BodyMesh;

	UPROPERTY()
	TArray<TObjectPtr<const UPoseSearchDatabase>> Databases;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleLoop;

	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> IdleLoops;
	TArray<int32> IdleFeet;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkLoop;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RunLoop;

	UPROPERTY()
	TObjectPtr<UAnimSequence> CrouchPose;

	UPROPERTY()
	TObjectPtr<UClass> MetaHumanClass;

	/** Looks assets by the name of the sample asset they replace; null where there is none. */
	UPROPERTY()
	TMap<FName, TObjectPtr<USkeletalMesh>> MorphMeshes;

	UPROPERTY()
	TMap<FName, TObjectPtr<UMaterialInterface>> SkinMaterials;

	UPROPERTY()
	TMap<FName, TObjectPtr<UMaterialInterface>> ClothMaterials;

	/** Skin materials with the skin shine, by the material they were made from. */
	UPROPERTY()
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> ShinySkins;
	float SkinRoughness = -1.0f;
	float SkinSpecular = -1.0f;
	bool bSkinShineRead = false;
	void ReadSkinShine();

	UPROPERTY()
	TObjectPtr<UStaticMesh> HornMesh;

	/** Clothes meshes by path; null where a mesh is missing. */
	UPROPERTY()
	TMap<FString, TObjectPtr<UObject>> ClothesAssets;
	/** GetGarmentMesh's cache by base and garment name (null for one that is not imported). */
	UPROPERTY()
	TMap<FString, TObjectPtr<USkeletalMesh>> GarmentMeshes;

	/** PawnFaces assets by name; null where one is missing. */
	UPROPERTY()
	TMap<FString, TObjectPtr<UObject>> FacesAssets;
	bool bFacesMissingLogged = false;

	bool bHornTried = false;
	bool bLooksMissingLogged = false;

	float WalkLoopSpeed = 150.0f;
	float RunLoopSpeed = 400.0f;
	bool bAssetsTried = false;
	bool bAssetsLoaded = false;
	bool bMetaHumansShown = false;
	const colony::Sim* LastSim = nullptr;
	FDelegateHandle EventHandle;
	FDelegateHandle CrossedHandle;
	FDelegateHandle PassedHandle;
	TWeakObjectPtr<USimSubsystem> EventSource;
	FSimPawnDetailCounts DetailCounts;
	int32 ActionEvents = 0;
	int32 ActionsStarted = 0;
};
