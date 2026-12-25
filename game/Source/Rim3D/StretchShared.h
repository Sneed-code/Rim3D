#pragma once

#include "CoreMinimal.h"

/** Names shared by USkinStretchSubsystem and the art commandlets that put the stretching skin in a material (docs/design/skin-stretch.md). */
namespace StretchShared
{
	/** A row for each body something moves in (ColonySim/StretchTable.h). Made by StretchMaterials::Table. */
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/MakeHuman");
	inline const TCHAR* const TableName = TEXT("T_MH_Stretch");
	inline const TCHAR* const TablePath = TEXT("/Game/Rim3D/Generated/MakeHuman/T_MH_Stretch.T_MH_Stretch");
	/** Custom primitive data slot of the body's row and one; 0 nothing moves in it. The same on skin and on what is worn over it. */
	constexpr int32 RowDataIndex = 32;
}
