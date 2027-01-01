#include "CreatorHairCommandlet.h"

#include "Dom/JsonObject.h"
#include "GroomAsset.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/MemoryWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogCreatorHair, Log, All);

namespace
{
	FString CreatorHairOutDir()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MetaHumanHair"));
	}

	// How many different places the strands start at, of Counts.Num() strands. A head of hair has nearly as many as strands.
	int32 CreatorHairRoots(const TArray<int32>& Counts, const TArray<float>& Points)
	{
		TSet<FIntVector> Roots;
		int64 First = 0;
		for (const int32 Count : Counts)
		{
			if (Count < 1 || (First + Count) * 3 > Points.Num())
			{
				return 0;
			}
			const float* P = &Points[First * 3];
			Roots.Add(FIntVector(FMath::RoundToInt32(P[0] * 1000.0f), FMath::RoundToInt32(P[1] * 1000.0f), FMath::RoundToInt32(P[2] * 1000.0f)));
			First += Count;
		}
		return Roots.Num();
	}

	bool CreatorHairIsHair(int32 Roots, int32 Strands)
	{
		return Strands > 0 && Roots * 20 > Strands;
	}

	/** A strands file written before is one head of hair, and not the same strand over and over (every one before 2027-01 may be). */
	bool CreatorHairGroomFileGood(const FString& File)
	{
		TArray<uint8> Bytes;
		int32 Head[3] = {};
		if (!FFileHelper::LoadFileToArray(Bytes, *File, FILEREAD_Silent) || Bytes.Num() < static_cast<int32>(sizeof(Head)))
		{
			return false;
		}
		FMemory::Memcpy(Head, Bytes.GetData(), sizeof(Head));
		const int64 Curves = Head[1];
		const int64 Floats = static_cast<int64>(Head[2]) * 3;
		if (Curves < 1 || Floats < 1 || Bytes.Num() != static_cast<int64>(sizeof(Head)) + (Curves + Floats) * 4)
		{
			return false;
		}
		TArray<int32> Counts;
		TArray<float> Points;
		Counts.SetNumUninitialized(static_cast<int32>(Curves));
		Points.SetNumUninitialized(static_cast<int32>(Floats));
		FMemory::Memcpy(Counts.GetData(), Bytes.GetData() + sizeof(Head), Curves * 4);
		FMemory::Memcpy(Points.GetData(), Bytes.GetData() + sizeof(Head) + Curves * 4, Floats * 4);
		return CreatorHairIsHair(CreatorHairRoots(Counts, Points), Counts.Num());
	}

	// One groom's strands, every group, as Unreal has them before any build (centimetres, the groom's own space, which is
	// the MetaHuman head's component space): "RHS1", curve count, point count (int32), the points per curve (int32 each),
	// then x, y, z per point (float32). grow_hair.py moves them onto the creator's heads.
	bool CreatorHairWriteGroom(const FString& AssetPath, const FString& File)
	{
		UGroomAsset* Groom = LoadObject<UGroomAsset>(nullptr, *AssetPath);
		if (!Groom)
		{
			UE_LOG(LogCreatorHair, Error, TEXT("Groom %s did not load"), *AssetPath);
			return false;
		}
		const FHairDescriptionGroups& Groups = Groom->GetHairDescriptionGroups();
		TArray<int32> Counts;
		TArray<float> Points;
		for (const FHairDescriptionGroup& Group : Groups.HairGroups)
		{
			const FHairStrandsRawDatas& Strands = Group.Strands;
			const int32 Curves = static_cast<int32>(Strands.GetNumCurves());
			// The strands lie one after the other. CurvesOffset is only filled in when Unreal builds the groom: read before that it
			// is 0 for every strand, and the whole head became one strand 78,000 times over (bald people, 2027-01-01).
			int32 Next = 0;
			for (int32 c = 0; c < Curves; ++c)
			{
				const int32 Count = static_cast<int32>(Strands.StrandsCurves.CurvesCount[c]);
				const int32 Offset = Next;
				Next += Count;
				if (Count < 2 || Offset + Count > Strands.StrandsPoints.PointsPosition.Num())
				{
					continue;
				}
				Counts.Add(Count);
				for (int32 k = 0; k < Count; ++k)
				{
					const FVector3f& P = Strands.StrandsPoints.PointsPosition[Offset + k];
					Points.Add(P.X);
					Points.Add(P.Y);
					Points.Add(P.Z);
				}
			}
		}
		if (Counts.IsEmpty())
		{
			UE_LOG(LogCreatorHair, Error, TEXT("Groom %s has no strands in its hair description"), *AssetPath);
			return false;
		}
		if (const int32 Roots = CreatorHairRoots(Counts, Points); !CreatorHairIsHair(Roots, Counts.Num()))
		{
			UE_LOG(LogCreatorHair, Error, TEXT("Groom %s: %d strands start at only %d places, that is no head of hair"), *AssetPath, Counts.Num(), Roots);
			return false;
		}
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		const char Magic[4] = {'R', 'H', 'S', '1'};
		Writer.Serialize(const_cast<char*>(Magic), 4);
		int32 CurveCount = Counts.Num();
		int32 PointCount = Points.Num() / 3;
		Writer << CurveCount << PointCount;
		Writer.Serialize(Counts.GetData(), Counts.Num() * sizeof(int32));
		Writer.Serialize(Points.GetData(), Points.Num() * sizeof(float));
		if (!FFileHelper::SaveArrayToFile(Bytes, *File))
		{
			UE_LOG(LogCreatorHair, Error, TEXT("Could not write %s"), *File);
			return false;
		}
		UE_LOG(LogCreatorHair, Display, TEXT("groom %s: %d groups, %d strands, %d points -> %s"), *Groom->GetName(), Groups.HairGroups.Num(), CurveCount, PointCount, *File);
		return true;
	}

	int32 CreatorHairStrands(bool bForce)
	{
		const FString ConfigPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/metahuman_hair.json"));
		FString Text;
		TSharedPtr<FJsonObject> Config;
		if (!FFileHelper::LoadFileToString(Text, *ConfigPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Config) || !Config)
		{
			UE_LOG(LogCreatorHair, Error, TEXT("Could not read %s"), *ConfigPath);
			return 1;
		}
		IFileManager::Get().MakeDirectory(*CreatorHairOutDir(), true);
		int32 Failures = 0;
		const FString Folder = Config->GetStringField(TEXT("folder"));
		const TSharedPtr<FJsonObject>* Styles = nullptr;
		if (Config->TryGetObjectField(TEXT("styles"), Styles))
		{
			for (const auto& Pair : (*Styles)->Values)
			{
				const TSharedPtr<FJsonObject>* Entry = nullptr;
				if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Entry))
				{
					continue;
				}
				const FString GroomName = (*Entry)->GetStringField(TEXT("groom"));
				const FString File = CreatorHairOutDir() / GroomName + TEXT(".strands");
				if (!bForce && CreatorHairGroomFileGood(File))
				{
					continue;
				}
				// UE 5.8 keeps each groom in a folder of its own (Hair/Hair_S_BuzzCut/Hair_S_BuzzCut, beside its cards and
				// helmet meshes); older layouts had it straight in Hair/. Use whichever exists.
				const FString Object = GroomName + TEXT(".") + GroomName;
				FString AssetPath = Folder / GroomName / Object;
				if (!FPackageName::DoesPackageExist(Folder / GroomName / GroomName) && FPackageName::DoesPackageExist(Folder / GroomName))
				{
					AssetPath = Folder / Object;
				}
				Failures += CreatorHairWriteGroom(AssetPath, File) ? 0 : 1;
			}
		}
		UE_LOG(LogCreatorHair, Display, TEXT("MetaHuman strands done, %d failures -> %s"), Failures, *CreatorHairOutDir());
		return Failures;
	}
}

UCreatorHairCommandlet::UCreatorHairCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UCreatorHairCommandlet::Main(const FString& Params)
{
	return CreatorHairStrands(Params.Contains(TEXT("-force"))) ? 1 : 0;
}
