#include "PawnEyes.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// How far an eye turns at a curve's full weight (degrees), as MetaHuman's own faces do.
	constexpr float PawnEyesSide = 30.0f;
	constexpr float PawnEyesUp = 22.0f;
	constexpr float PawnEyesDown = 28.0f;
	// The eye material's parameter (EyeTurnGaze in Rim3DEditor's EyeTurn.h).
	const FName PawnEyesGaze(TEXT("Gaze"));
}

FPawnEyes FPawnEyes::Take(const FPawnFaceMocapLibrary& Library, float (&Curves)[FPawnFaceMocapLibrary::Channels])
{
	const auto Out = [&Library, &Curves](const TCHAR* Name)
	{
		const int32 Channel = Library.ChannelIndex(Name);
		if (Channel == INDEX_NONE)
		{
			return 0.0f;
		}
		const float Value = FMath::Clamp(Curves[Channel], 0.0f, 1.0f);
		Curves[Channel] = 0.0f;
		return Value;
	};
	// Each eye's turn towards the person's right.
	const float Left = Out(TEXT("eyeLookInLeft")) - Out(TEXT("eyeLookOutLeft"));
	const float Right = Out(TEXT("eyeLookOutRight")) - Out(TEXT("eyeLookInRight"));
	const float Up = 0.5f * (Out(TEXT("eyeLookUpLeft")) + Out(TEXT("eyeLookUpRight")));
	const float Down = 0.5f * (Out(TEXT("eyeLookDownLeft")) + Out(TEXT("eyeLookDownRight")));
	FPawnEyes Eyes;
	Eyes.Yaw = 0.5f * (Left + Right) * PawnEyesSide;
	Eyes.Verge = FMath::Clamp(0.5f * (Left - Right) * PawnEyesSide, 0.0f, 7.0f);
	Eyes.Pitch = Up * PawnEyesUp - Down * PawnEyesDown;
	return Eyes;
}

void FPawnEyes::Show(USkeletalMeshComponent& Mesh) const
{
	const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
	if (!Asset)
	{
		return;
	}
	const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
	for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
	{
		const FString Name = Slots[Slot].MaterialSlotName.ToString();
		if (!Name.Contains(TEXT("high_poly")) && !Name.Contains(TEXT("low_poly")))
		{
			continue;
		}
		UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Mesh.GetMaterial(Slot));
		if (!Material)
		{
			Material = Mesh.CreateDynamicMaterialInstance(Slot);
		}
		if (Material)
		{
			Material->SetVectorParameterValue(PawnEyesGaze, FLinearColor(FMath::DegreesToRadians(Yaw), FMath::DegreesToRadians(Pitch), FMath::DegreesToRadians(Verge), Fear));
		}
	}
}
