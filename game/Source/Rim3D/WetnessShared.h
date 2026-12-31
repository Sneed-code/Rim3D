#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectGlobals.h"

/** Names shared by UWetnessSubsystem, UBuildingSubsystem and the WetLook commandlet (docs/design/wetness.md, destruction.md). */
namespace WetnessShared
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Weather");
	inline const TCHAR* const CollectionName = TEXT("MPC_Weather");
	inline const TCHAR* const CoverName = TEXT("T_WeatherCover");
	inline const TCHAR* const CollectionPath = TEXT("/Game/Rim3D/Generated/Weather/MPC_Weather.MPC_Weather");
	inline const TCHAR* const CoverPath = TEXT("/Game/Rim3D/Generated/Weather/T_WeatherCover.T_WeatherCover");
	/** Our copy of the engine's VertexColorMaterial (a mesh's own vertex colours, lit), made and made wet by -run=WetLook:
	 * what stuff without a surface material (plain colour walls, floors, wreck pieces) is drawn with. */
	inline const TCHAR* const SolidName = TEXT("M_WetSolid");
	inline const TCHAR* const SolidPath = TEXT("/Game/Rim3D/Generated/Weather/M_WetSolid.M_WetSolid");
	inline const TCHAR* const EngineSolidPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	inline const FName WetnessParam(TEXT("Wetness"));
	inline const FName CoverMapParam(TEXT("CoverMap"));
	/** Cells along each side of the cover texture: maps up to 1024 m across are covered whole. */
	constexpr int32 CoverSize = 1024;
	/** The cover texel of a cell with open sky over it. */
	constexpr float OpenSky = -1000.0f;
	/** Custom primitive data slot of a worn mesh's wetness (the MakeHuman materials' MhAddWetness uses the same). */
	constexpr int32 WornDataIndex = 12;
	/** The same slot on anything else says it is wet by itself, whatever the weather: 0 dry .. 1 wet (a fresh egg). */
	constexpr int32 OwnDataIndex = WornDataIndex;
	/** Per-instance custom data slot of a building's damage look (0 whole .. 1 nearly gone; docs/design/destruction.md):
	 * UBuildingSubsystem writes it, the materials patched by -run=WetLook read it (0 for anything else). */
	constexpr int32 DamageDataIndex = 7;

	/** Wear on bases (docs/design/base-wear.md), written by UBaseWearSubsystem and read by the WetLookWear node: two textures
	 * of marks (blended, B8G8R8A8), the ground's height with what each cell
	 * is made of (single floats: kind + 64 x height in 1/128 m) and where they lie. All CoverSize across, cell (0, 0)
	 * at CoverMap's corner; the storeys lie WearMap.y cells apart, two by two. */
	inline const TCHAR* const WearPiecesName = TEXT("T_WearPieces");
	inline const TCHAR* const WearGroundName = TEXT("T_WearGround");
	inline const TCHAR* const WearHeightName = TEXT("T_WearHeight");
	inline const TCHAR* const WearPiecesPath = TEXT("/Game/Rim3D/Generated/Weather/T_WearPieces.T_WearPieces");
	inline const TCHAR* const WearGroundPath = TEXT("/Game/Rim3D/Generated/Weather/T_WearGround.T_WearGround");
	inline const TCHAR* const WearHeightPath = TEXT("/Game/Rim3D/Generated/Weather/T_WearHeight.T_WearHeight");
	/** The scanned moss, rust, earth and grime (tools/wear_textures.py), as texture arrays. */
	inline const TCHAR* const WearLayersName = TEXT("TA_WearLayers");
	inline const TCHAR* const WearMasksName = TEXT("TA_WearMasks");
	inline const TCHAR* const WearBumpsName = TEXT("TA_WearBumps");
	/** x how strong the wear is drawn (0 none), y cells between the storeys' parts of the textures (0: ground level only),
	 * z how much surface detail new builds have (0 none, 0.6 low, 1 high). */
	inline const FName WearMapParam(TEXT("WearMap"));
	/** How strong the close-up grain of models is drawn (docs/design/micro-surfaces.md): 0 none, 1 full, from Gfx.SurfaceDetail. */
	inline const FName MicroParam(TEXT("MicroDetail"));
	/** Custom primitive data slot that says "a piece of a base, draw its wear": materials are shared with guns and animals. */
	constexpr int32 BasePieceDataIndex = 35;
	inline void MarkBasePiece(UPrimitiveComponent* Component)
	{
		if (Component)
		{
			Component->SetCustomPrimitiveDataFloat(BasePieceDataIndex, 1.0f);
		}
	}

	/** The vertex colour material that gets wet and shows damage (M_WetSolid), or the engine's own before -run=WetLook. */
	inline UMaterialInterface* LoadSolidMaterial()
	{
		if (UMaterialInterface* Ours = LoadObject<UMaterialInterface>(nullptr, SolidPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Ours;
		}
		return LoadObject<UMaterialInterface>(nullptr, EngineSolidPath);
	}
}
