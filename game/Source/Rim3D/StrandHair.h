#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "StrandHair.generated.h"

class UGroomAsset;
class UGroomComponent;
class USkeletalMeshComponent;

/**
 * Strand hair on MakeHuman bodies (docs/design/hair-physics.md "Strand hair" and "Growing our own grooms").
 *
 * Two kinds of groom:
 * - A groom made for the MetaHuman head (the PawnFaces copies, GA_Hair_*), moved onto this body's head (its head bone
 *   where the MetaHuman's is, scaled by the two heads' neck-to-head lengths): the creator's -CreatorGroom= test.
 * - Our own grooms, grown on the creator bases by tools/makehuman/grow_hair.py and imported by the HairGrooms
 *   commandlet (GA_<base>_<Style> in /Game/Rim3D/Generated/Grooms): their curves are already relative to that base's
 *   head bone, so they only need scaling by the neck-to-head lengths.
 * Either rides on the head bone, so it turns and moves with it; Unreal's groom physics swings the strands and keeps them
 * off the body: our own grooms through shapes fitted inside the skin (grow_hair.py) and grown out to the worn clothes,
 * the MetaHuman ones through the mannequin physics asset (same bone names). Cosmetic only.
 *
 * Tuning (console): Pawns.StrandHairScale (times the fitted size), Pawns.StrandHairOffsetX/Y/Z (cm, the body's
 * component axes), Pawns.StrandHairYaw (degrees, if a body faces another way than the MetaHuman meshes).
 */
UGroomComponent* StrandHairAttach(USkeletalMeshComponent* Body, UGroomAsset* Groom, UGroomComponent* Existing);

/** The groom asset of that name in the PawnFaces folder (e.g. "GA_Hair_Long"), or null. */
UGroomAsset* StrandHairFind(const FString& Name);

/** How thick each guide strand is to the groom physics' collision (cm, the same the whole length of the strand; the
 *  HairGroomsCommandlet sets it on every groom). Unreal's default tapered from 1 mm at the root to 0.1 mm at the tips,
 *  so the lower half of long hair passed 0.1 mm from the shapes. The physics asset's shapes are made this much smaller
 *  than grow_hair.py's, so shape plus thickness lands exactly on the barrier grow_hair.py fitted (just outside the skin). */
inline constexpr float StrandHairGuideRadiusCm = 0.2f;

/** Where the HairGrooms commandlet puts our own grooms, and their names. */
inline const TCHAR* const StrandHairGrownFolder = TEXT("/Game/Rim3D/Generated/Grooms");
inline FString StrandHairGrownName(const FString& Base, const FString& Style) { return TEXT("GA_") + Base + TEXT("_") + Style; }

/** Our own groom grown on the creator base Base (e.g. "CreatorFemale") for the creator hair style CreatorStyle (e.g.
 *  "Long", mapped through assets/hair_grooms.json), or null (no such style, or not imported). bUnderHat picks the
 *  style's under-a-hat version (pressed flat above the brim, hanging below it) where there is one. */
UGroomAsset* StrandHairFindGrown(const FString& Base, const FString& CreatorStyle, bool bUnderHat = false);
/** Keeps Groom loaded for Pawns.StrandHairHoldSeconds (from now): Unreal may still be fetching its strand data from the
 *  derived data cache, and a groom freed meanwhile crashed the game (PC 2026-12-23). The finders and every swap call it;
 *  UStrandHairSubsystem's tick lets them go. */
void StrandHairHold(UGroomAsset* Groom);
/** Lets the held grooms go: those past their time, or all of them. */
void StrandHairReleaseHeld(bool bAll);

/** Puts our own groom (grown on the mesh Base's head) on Body, grown or shrunk with this person's head sliders (the
 *  skull change grow_hair.py measured per slider, game/Saved/Grooms/<base>/grooms.json). Existing is reused if given. */
UGroomComponent* StrandHairAttachGrown(USkeletalMeshComponent* Body, UGroomAsset* Groom, const USkeletalMesh* Base, UGroomComponent* Existing);

/**
 * Natural colour and dye on top of the hair colour (sneed 2026-12-08, t2: sun-lightened ends and streaks, "accepts dyes";
 * a colour setting, no new hair): the MetaHuman hair material's own ombre (towards the tips), highlights (streaks) and
 * dye colour. All off by default.
 */
struct FStrandHairTint
{
	float Ombre = 0.0f;    // 0 .. 1: the ends lighter than the roots, as sun does
	float Streaks = 0.0f;  // 0 .. 1: lighter strands through it
	bool bDyed = false;
	FLinearColor Dye = FLinearColor::White;  // linear

	bool operator==(const FStrandHairTint& Other) const
	{
		return Ombre == Other.Ombre && Streaks == Other.Streaks && bDyed == Other.bDyed && (!bDyed || Dye.Equals(Other.Dye));
	}
	bool operator!=(const FStrandHairTint& Other) const { return !(*this == Other); }
};

/** The pawn's hair colour (linear) on a groom's MetaHuman hair material (melanin and redness), with its tint. */
void StrandHairSetColour(UGroomComponent* Groom, const FLinearColor& Hair, const FStrandHairTint& Tint = FStrandHairTint());
/** The MetaHuman hair material's melanin (1 black .. 0 white) for a hair colour's linear luminance: black 1, brown 0.64,
 *  light brown 0.43, blond 0.2, platinum 0.08, the Drow's white 0. */
float StrandHairMelanin(float Luminance);

/**
 * Who wears strands (docs/design/hair-physics.md "Near and far"). Strands cost GPU time per person, so only the people
 * nearest the camera wear them: up to Pawns.StrandHairMax people within Pawns.StrandHairNear metres (a metre's grace
 * before they switch back). Everyone else wears their wig mesh, which is shown again as their strands go. Bodies ask
 * with Want (the creator's apply does, for every MakeHuman person); a style with no grown groom keeps its wig.
 * Pawns.StrandHair 0 puts everyone in wigs.
 */
UCLASS()
class RIM3D_API UStrandHairSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Body wants strands for the creator hair style CreatorStyle (e.g. "Long") in this colour (linear); WigSections are
	 *  the body's material sections of that style's wig (hidden while the strands show). Base is the creator base the
	 *  body is built on. An empty style (bald) or a style with no grown groom leaves the wig as it is. bUnderHat: the
	 *  person wears a hat or helmet that leaves hair showing (the style's under-a-hat groom); one that covers all the
	 *  hair should pass an empty style. */
	void Want(USkeletalMeshComponent* Body, const FString& Base, const FString& CreatorStyle, const FLinearColor& Colour, const TArray<int32>& WigSections,
		bool bUnderHat = false, const FStrandHairTint& Tint = FStrandHairTint());

	/** Body's strands handed over (a severed head takes them with it, still simulated): the groom, which this
	 *  subsystem no longer moves, hides or resets; null if Body wears none now. */
	UGroomComponent* Release(const USkeletalMeshComponent* Body);

	/** How many people wear strands now (for tests and notes). */
	int32 NumWearing() const;

	/** The wig sections Body hides because it wears strands now (a severed head's piece shows them: strands can't be
	 *  copied onto it). False if Body wears no strands. */
	bool GetHiddenWig(const USkeletalMeshComponent* Body, TArray<int32>& OutSections) const;

	/** Frames (summed over wearers) a fast turn eased someone's hair off the body's spin (Pawns.StrandHairSpinEase), for notes. */
	int32 GetTurnHoldFrames() const { return TurnHoldFrames; }
	/** Times the strand hair was put back to its resting shape in play, for notes: none since 2026-12-07 (a hitch carries it instead). */
	int32 GetHairResets() const { return HairResets; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FWearer
	{
		TWeakObjectPtr<USkeletalMeshComponent> Body;
		TWeakObjectPtr<UGroomAsset> Groom;
		TWeakObjectPtr<const USkeletalMesh> Base;
		TWeakObjectPtr<UGroomComponent> Strands;
		FLinearColor Colour = FLinearColor::Black;
		FStrandHairTint Tint;
		TArray<int32> WigSections;
		bool bStrands = false;
		uint32 ClothKey = 0;  // the outfit (garments and puff) the strands' collision was made for
		uint32 HeadKey = 0;  // the head and face sliders the strands were fitted to
		FQuat LastFrame = FQuat::Identity;  // the simulation frame's bone (spine_03) last tick, world, for Pawns.StrandHairSpinEase
		bool bHaveFrame = false;
		float Spin = 1.0f;  // the share of the frame's turning the hair feels now (eased; 1 standing or walking)
		FVector LastHead = FVector::ZeroVector;  // the head bone last tick, world, for Pawns.StrandHairStillSpeed
		FQuat LastHeadTurn = FQuat::Identity;
		float StillFor = 0.0f;  // seconds the head has been still
		float Rest = 0.0f;  // how settled the hair is (0 its own physics, 1 fully settled)
		int32 ForcedLod = -2;  // the LOD last forced on its strands (-1 Unreal's own pick by screen size, -2 not set yet)
	};
	TArray<FWearer> Wearers;
	float SinceSort = 1.0f;
	int32 TurnHoldFrames = 0;
	int32 HairResets = 0;
	int32 HairHitchFrames = 0;  // frames the hair rode a hitch along with the body (Pawns.StrandHairHitch)

	void Show(FWearer& Wearer, bool bStrands);
};
