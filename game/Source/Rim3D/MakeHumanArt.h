#pragma once

#include "CoreMinimal.h"

// Names shared by the MakeHuman art importer (Rim3DEditor's MakeHumanArt commandlet) and the game. See
// docs/design/makehuman.md.

/** Where the imported MakeHuman characters go (not in Git: export with tools/makehuman, then run the commandlet). */
inline const TCHAR* const MakeHumanFolder = TEXT("/Game/Rim3D/Generated/MakeHuman");
/** Local-only comparison models (other people's characters): never in Git, never shipped. */
inline const TCHAR* const MakeHumanLocalFolder = TEXT("/Game/ThirdParty/Local/MakeHuman");

inline FString MakeHumanMeshName(const FString& Name) { return TEXT("SK_MH_") + Name; }
inline FString MakeHumanSkinName(const FString& Name) { return TEXT("MI_MH_") + Name + TEXT("_Skin"); }
/** The body base a mesh name stands for: a MetaHuman-layout variant (<base>MH, "variantOf" in assets/makehuman.json) is
 *  its base with another head, so it wears the base's skin and grown hair. */
inline FString MakeHumanBaseOf(const FString& Name) { return Name.Len() > 2 && Name.EndsWith(TEXT("MH"), ESearchCase::CaseSensitive) ? Name.LeftChop(2) : Name; }
inline FString MakeHumanRigName(const FString& Name) { return TEXT("IK_MH_") + Name; }
inline FString MakeHumanRetargeterName(const FString& Name) { return TEXT("RTG_UEFN_to_MH_") + Name; }

/** Garments for the MakeHuman bodies (docs/design/clothes-draw.md "MakeHuman bodies"): one skinned mesh per garment per
 *  creator base, on that base's skeleton and with its slider morphs (tools/makehuman/mh_export.py "garments"). */
inline const TCHAR* const MakeHumanGarmentFolder = TEXT("/Game/Rim3D/Generated/MakeHuman/Garments");
inline FString MakeHumanGarmentName(const FString& Base, const FString& Garment) { return TEXT("SK_MHG_") + Base + TEXT("_") + Garment; }
/** Custom primitive data on a garment (M_MH_Garment): the stuff's colour (RGB at 0), the wear 0 to 1 at 3, and how much
 *  the colour replaces the garment's own (0 keeps its texture's colours, 1 takes the stuff's, keeping its shading) at 4. */
inline constexpr int32 MakeHumanGarmentTintIndex = 0;
inline constexpr int32 MakeHumanGarmentWearIndex = 3;
inline constexpr int32 MakeHumanGarmentTintAmountIndex = 4;
/** Custom primitive data on a garment at 5: cm pushed out along its normals (FSimWornPiece::Puff). */
inline constexpr int32 MakeHumanGarmentPuffIndex = 5;
/** Custom primitive data on a garment at 6: cm pushed out round the waist and hips only (FSimWornPiece::PuffWaist), fading
 *  out between these rest heights (cm up the unscaled body): a top over trousers, still on the skin at the chest. */
inline constexpr int32 MakeHumanGarmentPuffWaistIndex = 6;
inline constexpr float MakeHumanPuffWaistFullCm = 104.0f;
inline constexpr float MakeHumanPuffWaistNoneCm = 116.0f;
/** Custom primitive data on a garment at 7: the rest height (cm up the unscaled body, pre-skinned) below which the garment
 *  is not drawn: a top tucked into the trousers worn with it, so it can never poke through them on any body (sneed
 *  2026-12-06, a heavy-set woman's hips and seat). -10000 (the default) draws it all. */
inline constexpr int32 MakeHumanGarmentTuckIndex = 7;
inline constexpr float MakeHumanGarmentNoTuck = -10000.0f;
/** Custom primitive data on a garment at 9: how it tears (goreshape::TearKind: 1 woven, 2 knitted, 3 leather, 4 plate;
 *  FSimWornPiece::Tear). 0 (the default): not a garment. No material reads it: the gore does, off whatever mesh it cuts. */
inline constexpr int32 MakeHumanGarmentTearIndex = 9;
/** How far below the trousers' top edge a tucked top still goes (cm), so no skin shows between them. */
inline constexpr float MakeHumanTuckOverlapCm = 3.0f;
/** Custom primitive data on a MakeHuman body: the cover bits of the garments worn (low 16 at 30, high 16 at 31); the skin
 *  material hides the skin where its GarmentCover texture has one of them (docs/design/clothes-draw.md "Skin under clothes"). */
inline constexpr int32 MakeHumanCoverLowIndex = 30;
inline constexpr int32 MakeHumanCoverHighIndex = 31;
/** The cover texture's last bit marks the crotch (genitals, pubic area, inner thighs), hidden under any trousers. */
inline constexpr int32 MakeHumanCrotchCoverBit = 31;
/** The cover bits of the natural limbs' skin (tools/makehuman/mh_limbs.py LIMB_COVER_BITS): this plus colony::LimbSlot
 *  (left arm 27, right arm 28, left leg 29, right leg 30), hidden under a wooden, prosthetic or mechanical limb. */
inline constexpr int32 MakeHumanLimbCoverBit = 27;
inline FString MakeHumanCoverTextureName(const FString& Base) { return TEXT("T_MHG_") + Base + TEXT("_Cover"); }

/** Worn suits (docs/design/suit-body.md, `visual.suit`): skinned plate and cloth on the creator's skeleton, one set for every
 *  base (the SuitArt commandlet makes them from assets/raw/suits). Not under MakeHumanFolder, which its own importer empties. */
inline const TCHAR* const MakeHumanSuitFolder = TEXT("/Game/Rim3D/Generated/Suits");
inline FString MakeHumanSuitName(const FString& Piece) { return TEXT("SK_Suit_") + Piece; }
/** The base whose skeleton the suits are made on, and the morph that gives the thin suits a woman's shape. */
inline const TCHAR* const MakeHumanSuitBase = TEXT("CreatorMale");
inline const TCHAR* const MakeHumanSuitWomanMorph = TEXT("Womens");

/** "/Game/.../Name.Name" in a folder. */
inline FString MakeHumanAssetPath(const TCHAR* Folder, const FString& Name)
{
	return FString(Folder) / Name + TEXT(".") + Name;
}

/** One character to import: its FBX, its skin colour map, and whether it is a local-only comparison model. */
struct FMakeHumanCharacterFiles
{
	FString Name;
	FString Fbx;
	FString SkinTexture;
	bool bLocalOnly = false;
};
