#include "BuildingDetailCommandlet.h"

#include "ColonySim/Defs.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "SolidShapesStamp.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogBuildingDetail, Log, All);

namespace
{
	// Below this many triangles there is nothing worth thinning.
	constexpr int32 BuildingDetailMinTriangles = 1000;

	bool BuildingDetailSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogBuildingDetail, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** Its materials can be drawn by Nanite: solid or cut-out surfaces that are ours to mark for it (or marked already). */
	bool BuildingDetailMaterials(const UStaticMesh* Mesh, TArray<UMaterial*>& OutBases)
	{
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			UMaterial* Base = Slot.MaterialInterface ? Slot.MaterialInterface->GetMaterial() : nullptr;
			if (!Base)
			{
				return false;
			}
			const EBlendMode Blend = Slot.MaterialInterface->GetBlendMode();
			if (Base->MaterialDomain != MD_Surface || (Blend != BLEND_Opaque && Blend != BLEND_Masked))
			{
				return false;
			}
			if (!Base->bUsedWithNanite && !Base->GetOutermost()->GetName().StartsWith(TEXT("/Game/")))
			{
				return false;
			}
			OutBases.AddUnique(Base);
		}
		return !OutBases.IsEmpty();
	}
}

UBuildingDetailCommandlet::UBuildingDetailCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBuildingDetailCommandlet::Main(const FString& Params)
{
	const FString DataRoot = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), TEXT("data")));
	colony::DefDatabase Defs;
	std::vector<std::string> Errors;
	if (!colony::DefDatabase::loadDirectory(TCHAR_TO_UTF8(*DataRoot), Defs, Errors))
	{
		for (const std::string& Error : Errors)
		{
			UE_LOG(LogBuildingDetail, Error, TEXT("%s"), UTF8_TO_TCHAR(Error.c_str()));
		}
		return 1;
	}

	TArray<FString> Paths;
	const auto AddPath = [&Paths](const std::string& Path)
	{
		if (!Path.empty())
		{
			Paths.AddUnique(UTF8_TO_TCHAR(Path.c_str()));
		}
	};
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const colony::Def& Def = Defs.get(Id);
		if (Def.text("category") != "Building" || Def.text("thingClass") == "Building_Door" || !Def.text("visual.drawnBy").empty() || Def.has("aircraft"))
		{
			continue;
		}
		AddPath(Def.text("visual.mesh"));
		AddPath(Def.text("visual.frameMesh"));
		AddPath(Def.text("visual.footMesh"));
		AddPath(Def.text("visual.finishBoard"));
		AddPath(Def.text("visual.cableArt.arm"));
		AddPath(Def.text("visual.cableArt.hub"));
		for (const std::string& Stuff : Def.keys("visual.stuffMesh"))
		{
			AddPath(Def.text(("visual.stuffMesh." + Stuff).c_str()));
		}
	}

	// The shape does not change, so the models SolidShapes measured stay measured (their files are saved again here).
	TArray<FString> MeasuredLines;
	FFileHelper::LoadFileToStringArray(MeasuredLines, *SolidShapesStamp::MeasuredFile());
	TMap<FString, int32> MeasuredAt;
	for (int32 I = 0; I < MeasuredLines.Num(); ++I)
	{
		FString Path, Stamp;
		if (MeasuredLines[I].Split(TEXT("|"), &Path, &Stamp))
		{
			MeasuredAt.Add(Path, I);
		}
	}

	int32 Done = 0;
	int32 Already = 0;
	int32 Left = 0;
	int32 Failed = 0;
	bool bStamps = false;
	TSet<UMaterial*> Marked;
	for (const FString& Path : Paths)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			++Left;  // not made on this PC
			continue;
		}
		TArray<UMaterial*> Bases;
		if (!BuildingDetailMaterials(Mesh, Bases) || (!Mesh->IsNaniteEnabled() && Mesh->GetNumTriangles(0) < BuildingDetailMinTriangles))
		{
			++Left;
			continue;
		}
		// The materials first: a game run does not add the mark itself, it would draw the model in the grey default.
		bool bMarked = true;
		for (UMaterial* Base : Bases)
		{
			if (Base->bUsedWithNanite || Marked.Contains(Base))
			{
				continue;
			}
			Base->bUsedWithNanite = true;
			Base->PostEditChange();
			Marked.Add(Base);
			if (!BuildingDetailSave(Base))
			{
				bMarked = false;
				++Failed;
			}
		}
		if (Mesh->IsNaniteEnabled())
		{
			++Already;
			continue;
		}
		if (!bMarked)
		{
			continue;
		}
		const FString StampBefore = SolidShapesStamp::Of(Mesh);
		Mesh->Modify();
		FMeshNaniteSettings Settings = Mesh->GetNaniteSettings();
		Settings.bEnabled = true;
		Mesh->SetNaniteSettings(Settings);
		Mesh->PostEditChange();
		if (!BuildingDetailSave(Mesh))
		{
			++Failed;
			continue;
		}
		if (const int32* Line = MeasuredAt.Find(Path); Line && MeasuredLines[*Line] == Path + TEXT("|") + StampBefore)
		{
			MeasuredLines[*Line] = Path + TEXT("|") + SolidShapesStamp::Of(Mesh);
			bStamps = true;
		}
		++Done;
	}
	if (bStamps)
	{
		FFileHelper::SaveStringArrayToFile(MeasuredLines, *SolidShapesStamp::MeasuredFile());
	}
	UE_LOG(LogBuildingDetail, Display, TEXT("BuildingDetail: %d models done, %d done before, %d left as they are, %d materials marked, %d failed"), Done, Already, Left, Marked.Num(), Failed);
	return Failed > 0 ? 1 : 0;
}
