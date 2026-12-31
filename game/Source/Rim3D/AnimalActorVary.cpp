// No two alike (docs/design/monster-making.md): how big each part of one creature is, its colour and what has happened to it, all drawn from
// its id out of its kind's `vary` in assets/animal_art.json. Nothing of it is saved: the same one always looks the same.
#include "AnimalActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ReferenceSkeleton.h"

namespace
{
	constexpr float VaryMarksSeenCm = 4500.0f;  // further off nobody can tell a scar from the skin
}

float FSimVary::Share(uint32 Id, uint32 What)
{
	return static_cast<float>(HashCombineFast(GetTypeHash(Id * 2654435761u), GetTypeHash(What * 40503u + 977u)) % 65536u) / 65535.0f;
}

void ASimAnimalActor::SetVary(const FSimVary& Vary, uint32 Id)
{
	OwnBuild.Reset();
	OwnGlow = static_cast<float>(FMath::Lerp(Vary.Glow.X, Vary.Glow.Y, static_cast<double>(FSimVary::Share(Id, 5u))));
	UMeshComponent* Shown = Posed ? static_cast<UMeshComponent*>(Posed.Get()) : static_cast<UMeshComponent*>(Body.Get());
	if (!Vary.IsSet() || !Shown || !Model.Mesh)
	{
		return;
	}
	// Each part by its name; what hangs on it grows with it, so only the first bone of a part is turned bigger or smaller.
	const FReferenceSkeleton& Ref = Model.Mesh->GetRefSkeleton();
	for (int32 Part = 0; Posed && Part < Vary.Build.Num(); ++Part)
	{
		FString Begins = Vary.Build[Part].Key;
		const bool bEach = Begins.RemoveFromEnd(TEXT("*"));
		const FVector2D& Range = Vary.Build[Part].Value;
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			const int32 Up = Ref.GetParentIndex(Bone);
			if (Ref.GetBoneName(Bone).ToString().StartsWith(Begins) && (Up == INDEX_NONE || !Ref.GetBoneName(Up).ToString().StartsWith(Begins)))
			{
				const uint32 Asked = 100u + static_cast<uint32>(Part) * 256u + (bEach ? static_cast<uint32>(Bone) + 1u : 0u);
				OwnBuild.Emplace(Bone, static_cast<float>(FMath::Lerp(Range.X, Range.Y, static_cast<double>(FSimVary::Share(Id, Asked)))));
			}
		}
	}
	if (const int32 Tints = Vary.Tints.Num(); Tints > 0)
	{
		const auto Pick = [&](uint32 What) { return Vary.Tints[FMath::Min(static_cast<int32>(FSimVary::Share(Id, What) * static_cast<float>(Tints)), Tints - 1)]; };
		const FLinearColor Mine = FMath::Lerp(Pick(2u), Pick(3u), FSimVary::Share(Id, 4u));
		for (int32 Slot = 0; Slot < Shown->GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Skin = Shown->GetMaterial(Slot);
			FLinearColor Had;
			const FHashedMaterialParameterInfo Colour(FName(TEXT("BaseColorFactor")));
			if (!Skin || !Skin->GetVectorParameterValue(Colour, Had))
			{
				continue;
			}
			if (UMaterialInstanceDynamic* Own = Shown->CreateDynamicMaterialInstance(Slot))
			{
				Own->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(Had.R * Mine.R, Had.G * Mine.G, Had.B * Mine.B, Had.A));
			}
		}
	}
	if (Vary.Marks.Num() == 4 && Model.Marks.Sheet && Model.Marks.Material)
	{
		const auto Much = [&](int32 Kind)
		{
			return static_cast<float>(FMath::Lerp(Vary.Marks[Kind].X, Vary.Marks[Kind].Y, static_cast<double>(FSimVary::Share(Id, 10u + static_cast<uint32>(Kind)))));
		};
		UMaterialInstanceDynamic* Marked = UMaterialInstanceDynamic::Create(Model.Marks.Material, this);
		Marked->SetTextureParameterValue(TEXT("Sheet"), Model.Marks.Sheet);
		Marked->SetVectorParameterValue(TEXT("Much"), FLinearColor(Much(0), Much(1), Much(2), Much(3)));
		Marked->SetVectorParameterValue(TEXT("Deep"), Model.Marks.Deep);
		Marked->SetVectorParameterValue(TEXT("Rough"), Model.Marks.Rough);
		const FName Kinds[4] = {TEXT("First"), TEXT("Second"), TEXT("Third"), TEXT("Fourth")};
		for (int32 Kind = 0; Kind < 4; ++Kind)
		{
			Marked->SetVectorParameterValue(Kinds[Kind], Model.Marks.Colours[Kind]);
		}
		Shown->SetOverlayMaterial(Marked);
		Shown->SetOverlayMaterialMaxDrawDistance(VaryMarksSeenCm);
	}
}

void ASimAnimalActor::ApplyBuild()
{
	if (OwnBuild.IsEmpty() || !Posed || Posed->BoneSpaceTransforms.IsEmpty())
	{
		return;
	}
	for (const TPair<int32, float>& Part : OwnBuild)
	{
		if (Posed->BoneSpaceTransforms.IsValidIndex(Part.Key))
		{
			FTransform& Bone = Posed->BoneSpaceTransforms[Part.Key];
			Bone.SetScale3D(Bone.GetScale3D() * static_cast<double>(Part.Value));
		}
	}
	// (The mesh's own call for the first of them, so that it knows it has been posed again.)
	Posed->SetBoneTransformByName(Posed->GetBoneName(0), FTransform(Posed->BoneSpaceTransforms[0]), EBoneSpaces::ComponentSpace);
}
