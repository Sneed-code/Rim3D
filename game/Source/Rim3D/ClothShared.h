#pragma once

#include "CoreMinimal.h"

/** Names shared by UClothSubsystem and the ClothArt commandlet (docs/design/cloth.md). */
namespace ClothShared
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Cloth");
	inline const TCHAR* const FilmName = TEXT("T_ClothFilm");
	inline const TCHAR* const LiveName = TEXT("T_ClothLive");
	inline const TCHAR* const MarksName = TEXT("T_ClothMarks");
	inline const TCHAR* const CreaseName = TEXT("T_ClothCrease");
	/** The wind's own collection (UFoliageMaterialsCommandlet makes it, with GoParam): a material may read two collections at most,
	 *  and cloth reads the wind and the weather. With a third the engine draws it in its plain default material. */
	inline const TCHAR* const CollectionPath = TEXT("/Game/Rim3D/Generated/Foliage/MPC_Wind.MPC_Wind");
	inline const TCHAR* const FilmPath = TEXT("/Game/Rim3D/Generated/Cloth/T_ClothFilm.T_ClothFilm");
	inline const TCHAR* const LivePath = TEXT("/Game/Rim3D/Generated/Cloth/T_ClothLive.T_ClothLive");
	/** What tore, burnt and wore the garments near the camera: a row each (ColonySim/ClothWorn.h damageTexels). */
	inline const TCHAR* const MarksPath = TEXT("/Game/Rim3D/Generated/Cloth/T_ClothMarks.T_ClothMarks");
	inline const TCHAR* const CreasePath = TEXT("/Game/Rim3D/Generated/Cloth/T_ClothCrease.T_ClothCrease");
	/** x the cloth's clock, y the same a frame ago, z 0 off (no assets in use), 1 hanging still, 2 moving, w live slots in use. */
	inline const FName GoParam(TEXT("ClothGo"));
	/** Beside the assets, in Content/Rim3D/Generated/Cloth: which models have cloth and where on them, and the film as floats. */
	inline const TCHAR* const ModelsFile = TEXT("Rim3D/Generated/Cloth/cloth_models.json");
	inline const TCHAR* const FilmFile = TEXT("Rim3D/Generated/Cloth/cloth_film.bin");
	/** What the cloth's own copy of a material is called: the material's name and this. */
	inline const TCHAR* const MaterialSuffix = TEXT("_Cloth");
	/** The mesh's texture coordinates the cloth's numbers are in (ColonySim/ClothPiece.h): this one and the next two. */
	constexpr int32 FirstCoordinate = 1;
	/** Custom primitive data slot of a worn mesh's first place in the live picture and one, 0 for none, plus 64 times its row of marks and one
	 *  (ClothWorn.hlsl, ClothText.h). */
	constexpr int32 WornSlotDataIndex = 34;
	/** Which models have cloth and which garments are loose, from the repository's folder. */
	inline const TCHAR* const PiecesFile = TEXT("../assets/cloth_pieces.json");
}
