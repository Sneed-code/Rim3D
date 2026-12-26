#include "AnimalBodyCommandlet.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogAnimalBody, Log, All);

namespace
{
	/** A place in the mesh (cm, y to the right) as Blender has it (metres, y the other way). */
	FVector AnimalBodyPoint(const FVector& P)
	{
		return FVector(P.X, -P.Y, P.Z) * 0.01;
	}

	/** The mesh's first level of detail as JSON: bones where they rest, vertices, triangles and what each vertex hangs on. */
	bool AnimalBodyWrite(const USkeletalMesh& Mesh, const FString& File)
	{
		const FSkeletalMeshModel* Model = Mesh.GetImportedModel();
		if (!Model || Model->LODModels.Num() == 0)
		{
			UE_LOG(LogAnimalBody, Error, TEXT("%s has no imported model"), *Mesh.GetName());
			return false;
		}
		const FSkeletalMeshLODModel& Lod = Model->LODModels[0];
		const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
		FString Bones;
		TArray<FTransform> Rest;
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			const int32 Parent = Ref.GetParentIndex(Bone);
			Rest.Add(Parent == INDEX_NONE ? Ref.GetRefBonePose()[Bone] : Ref.GetRefBonePose()[Bone] * Rest[Parent]);
			const FVector At = AnimalBodyPoint(Rest[Bone].GetLocation());
			Bones += FString::Printf(TEXT("%s{\"name\":\"%s\",\"parent\":%d,\"at\":[%.5f,%.5f,%.5f]}"), Bone ? TEXT(",") : TEXT(""), *Ref.GetBoneName(Bone).ToString(),
				Parent, At.X, At.Y, At.Z);
		}
		// Vertices split along the edges of the UV map are one again here: the skin has to be whole.
		TMap<FIntVector, int32> Known;
		TArray<FVector> Places;
		FString Weights;
		TArray<FIntVector> Triangles;
		for (const FSkelMeshSection& Section : Lod.Sections)
		{
			TArray<int32> Kept;
			Kept.Reserve(Section.SoftVertices.Num());
			for (const FSoftSkinVertex& Vertex : Section.SoftVertices)
			{
				const FVector Place(Vertex.Position);
				const FIntVector Key(FMath::RoundToInt32(Place.X * 100.0), FMath::RoundToInt32(Place.Y * 100.0), FMath::RoundToInt32(Place.Z * 100.0));
				if (const int32* Same = Known.Find(Key))
				{
					Kept.Add(*Same);
					continue;
				}
				double Sum = 0.0;
				for (int32 K = 0; K < MAX_TOTAL_INFLUENCES; ++K)
				{
					Sum += static_cast<double>(Vertex.InfluenceWeights[K]);
				}
				FString Row;
				for (int32 K = 0; K < MAX_TOTAL_INFLUENCES; ++K)
				{
					const double Share = Sum > 0.0 ? static_cast<double>(Vertex.InfluenceWeights[K]) / Sum : 0.0;
					const int32 Slot = static_cast<int32>(Vertex.InfluenceBones[K]);
					if (Share > 0.0 && Section.BoneMap.IsValidIndex(Slot))
					{
						Row += FString::Printf(TEXT("%s[%d,%.4f]"), Row.IsEmpty() ? TEXT("") : TEXT(","), static_cast<int32>(Section.BoneMap[Slot]), Share);
					}
				}
				Weights += FString::Printf(TEXT("%s[%s]"), Places.Num() ? TEXT(",") : TEXT(""), *Row);
				Known.Add(Key, Places.Num());
				Kept.Add(Places.Num());
				Places.Add(AnimalBodyPoint(Place));
			}
			for (uint32 T = 0; T < Section.NumTriangles; ++T)
			{
				FIntVector Corner;
				bool bWhole = true;
				for (int32 K = 0; K < 3; ++K)
				{
					const int32 At = static_cast<int32>(Lod.IndexBuffer[Section.BaseIndex + T * 3 + K]) - static_cast<int32>(Section.BaseVertexIndex);
					bWhole = bWhole && Kept.IsValidIndex(At);
					Corner[K] = bWhole ? Kept[At] : 0;
				}
				if (bWhole && Corner.X != Corner.Y && Corner.Y != Corner.Z && Corner.Z != Corner.X)
				{
					Triangles.Add(Corner);
				}
			}
		}
		// The skin's outside has to look out: the space the triangles enclose is positive when they turn that way.
		double Volume = 0.0;
		for (const FIntVector& T : Triangles)
		{
			Volume += FVector::DotProduct(Places[T.X], FVector::CrossProduct(Places[T.Y], Places[T.Z]));
		}
		FString Verts, Faces;
		FBox Box(ForceInit);
		for (int32 I = 0; I < Places.Num(); ++I)
		{
			Box += Places[I];
			Verts += FString::Printf(TEXT("%s[%.5f,%.5f,%.5f]"), I ? TEXT(",") : TEXT(""), Places[I].X, Places[I].Y, Places[I].Z);
		}
		for (int32 I = 0; I < Triangles.Num(); ++I)
		{
			const FIntVector& T = Triangles[I];
			Faces += FString::Printf(TEXT("%s[%d,%d,%d]"), I ? TEXT(",") : TEXT(""), T.X, Volume < 0.0 ? T.Z : T.Y, Volume < 0.0 ? T.Y : T.Z);
		}
		UE_LOG(LogAnimalBody, Display, TEXT("%s: %d bones, %d vertices, %d triangles, %.2f x %.2f x %.2f m"), *Mesh.GetName(), Ref.GetNum(), Places.Num(), Triangles.Num(),
			Box.GetSize().X, Box.GetSize().Y, Box.GetSize().Z);
		if (Places.Num() < 100 || Triangles.Num() < 100)
		{
			UE_LOG(LogAnimalBody, Error, TEXT("%s: hardly any body in it"), *Mesh.GetName());
			return false;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		return FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"bones\":[%s],\n\"verts\":[%s],\n\"faces\":[%s],\n\"weights\":[%s]}\n"), *Bones, *Verts, *Faces, *Weights), *File,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}

UAnimalBodyCommandlet::UAnimalBodyCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UAnimalBodyCommandlet::Main(const FString& Params)
{
	const FString Top = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("..")));
	FString Text;
	TSharedPtr<FJsonObject> Table;
	if (!FFileHelper::LoadFileToString(Text, *(Top / TEXT("assets/animal_art.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Table) || !Table.IsValid())
	{
		UE_LOG(LogAnimalBody, Error, TEXT("Cannot read assets/animal_art.json"));
		return 1;
	}
	int32 Failed = 0;
	int32 Written = 0;
	for (const TSharedPtr<FJsonValue>& Value : Table->GetArrayField(TEXT("imports")))
	{
		const TSharedPtr<FJsonObject> Entry = Value->AsObject();
		const TSharedPtr<FJsonObject>* Tack = nullptr;
		const TSharedPtr<FJsonObject>* Assets = nullptr;
		FString Out, Path;
		if (!Entry->TryGetObjectField(TEXT("tack"), Tack) || !(*Tack)->TryGetStringField(TEXT("body"), Out) || !Entry->TryGetObjectField(TEXT("assets"), Assets) ||
			!(*Assets)->TryGetStringField(TEXT("mesh"), Path))
		{
			continue;
		}
		const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *(Path + TEXT(".") + FPaths::GetBaseFilename(Path)));
		if (!Mesh)
		{
			UE_LOG(LogAnimalBody, Error, TEXT("Cannot load %s"), *Path);
			++Failed;
			continue;
		}
		if (AnimalBodyWrite(*Mesh, Top / Out))
		{
			++Written;
		}
		else
		{
			++Failed;
		}
	}
	UE_LOG(LogAnimalBody, Display, TEXT("AnimalBody %s: %d written"), Failed ? TEXT("FAILED") : TEXT("done"), Written);
	return Failed ? 1 : 0;
}
