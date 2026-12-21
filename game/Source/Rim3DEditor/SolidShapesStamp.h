#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

/** What the SolidShapes art step remembers of each model it measured (docs/design/solids.md), so it only does new ones. A step
 *  that saves a measured model again without changing its shape (BuildingDetail) writes the new stamp, or it is measured anew. */
namespace SolidShapesStamp
{
	/** Lines of "mesh path|stamp". */
	inline FString MeasuredFile()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SolidShapes"), TEXT("Measured.txt"));
	}

	/** A model's package file: its size and time. */
	inline FString Of(const UStaticMesh* Mesh)
	{
		const FString File = FPackageName::LongPackageNameToFilename(Mesh->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		return FString::Printf(TEXT("%lld@%s"), IFileManager::Get().FileSize(*File), *IFileManager::Get().GetTimeStamp(*File).ToString());
	}
}
