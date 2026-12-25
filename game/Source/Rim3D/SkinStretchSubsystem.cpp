#include "SkinStretchSubsystem.h"

#include "AnimationRuntime.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "StretchShared.h"

#include "ColonySim/StretchTable.h"

namespace
{
	TAutoConsoleVariable<float> GSkinStretchFar(TEXT("Pawns.SkinStretchFar"), 4000.0f,
		TEXT("Something moving under a skin shows on bodies within this many cm of the camera (four at most); 0 off."), ECVF_Default);

	/** The rule's resting body (x to its left, y behind it, metres) in the mesh's own space (cm, facing +y). */
	FVector SkinStretchRest(const colony::stretch::V3& At)
	{
		return FVector(At.x, -At.y, At.z) * 100.0;
	}
}

void USkinStretchSubsystem::Show(USkeletalMeshComponent* Body, const TArray<TObjectPtr<UMeshComponent>>& Worn, const colony::stretch::Way& Way,
	const std::vector<colony::stretch::Load>& Loads, const colony::stretch::Skin& Skin)
{
	const UWorld* World = GetWorld();
	if (!World || !Body || !Body->GetSkeletalMeshAsset() || Loads.empty())
	{
		return;
	}
	FStretched* One = Bodies.FindByPredicate([Body](const FStretched& Known) { return Known.Body == Body; });
	const float Far = GSkinStretchFar.GetValueOnGameThread();
	if (World->ViewLocationsRenderedLastFrame.IsEmpty() || FVector::DistSquared(World->ViewLocationsRenderedLastFrame[0], Body->GetComponentLocation()) > FMath::Square(static_cast<double>(Far)))
	{
		return;
	}
	if (!One)
	{
		if (Bodies.Num() >= colony::stretch::kRows)
		{
			return;
		}
		if (!Table)
		{
			Table = LoadObject<UTexture2D>(nullptr, StretchShared::TablePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Table)
			{
				return;  // the art step has not run yet: her skin stays as it is
			}
		}
		int32 Row = 1;
		while (Bodies.ContainsByPredicate([Row](const FStretched& Known) { return Known.Row == Row; }))
		{
			++Row;
		}
		One = &Bodies.AddDefaulted_GetRef();
		One->Body = Body;
		One->Row = Row;
	}
	if (One->Way != &Way)
	{
		One->Way = &Way;
		One->Tube = colony::stretch::Tube(Way.length);
	}
	One->Skin = Skin;
	One->Loads = Loads;
	// Something put on or taken off meanwhile: what is worn now goes with the skin.
	One->Worn.Reset();
	for (const TObjectPtr<UMeshComponent>& Piece : Worn)
	{
		if (Cast<USkeletalMeshComponent>(Piece.Get()))
		{
			One->Worn.Add(Piece.Get());
		}
	}
}

void USkinStretchSubsystem::SetRow(const FStretched& One, float Value)
{
	if (USkeletalMeshComponent* Body = One.Body.Get())
	{
		Body->SetCustomPrimitiveDataFloat(StretchShared::RowDataIndex, Value);
	}
	for (const TWeakObjectPtr<UMeshComponent>& Piece : One.Worn)
	{
		if (UMeshComponent* Mesh = Piece.Get())
		{
			Mesh->SetCustomPrimitiveDataFloat(StretchShared::RowDataIndex, Value);
		}
	}
}

bool USkinStretchSubsystem::Fill(const FStretched& One, TArray<FLinearColor>& Texels) const
{
	const USkeletalMeshComponent* Body = One.Body.Get();
	const FReferenceSkeleton& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	const FVector Middle = Body->GetComponentLocation();
	const double Size = FMath::Max(Body->GetComponentScale().Z, 0.01);
	colony::stretch::Frame Frame;
	Frame.middle = {static_cast<float>(Middle.X), static_cast<float>(Middle.Y), static_cast<float>(Middle.Z)};
	Frame.size = static_cast<float>(Size);
	std::vector<colony::stretch::V3> Points;
	for (size_t I = 0; I < One.Way->knots.size(); ++I)
	{
		const colony::stretch::Knot& Knot = One.Way->knots[I];
		const FName Name(UTF8_TO_TCHAR(Knot.bone));
		const int32 Bone = Ref.FindBoneIndex(Name);
		if (Bone == INDEX_NONE)
		{
			return false;
		}
		const FTransform Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
		const FTransform Now = Body->GetSocketTransform(Name);
		const FVector At = (Now.TransformPosition(Rest.InverseTransformPosition(SkinStretchRest(Knot.rest))) - Middle) / (100.0 * Size);
		Points.push_back({static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z)});
		if (I == One.Way->knots.size() / 2)
		{
			const FQuat Back = (Rest.GetRotation() * Now.GetRotation().Inverse()).GetNormalized();
			Frame.back = {static_cast<float>(Back.X), static_cast<float>(Back.Y), static_cast<float>(Back.Z), static_cast<float>(Back.W)};
		}
	}
	const auto Row = colony::stretch::texels(One.Tube, One.Way->posed(Points), *One.Way, One.Skin, Frame);
	FMemory::Memcpy(&Texels[(One.Row - 1) * colony::stretch::kTexels], Row.data(), Row.size() * sizeof(float));
	return true;
}

void USkinStretchSubsystem::Tick(float DeltaTime)
{
	TArray<FLinearColor>* Texels = new TArray<FLinearColor>();
	Texels->SetNumZeroed(colony::stretch::kTexels * colony::stretch::kRows);
	for (int32 I = Bodies.Num() - 1; I >= 0; --I)
	{
		FStretched& One = Bodies[I];
		const USkeletalMeshComponent* Body = One.Body.Get();
		const bool bThere = Body && Body->GetSkeletalMeshAsset() && One.Way;
		if (bThere)
		{
			One.Tube.step(FMath::Min(DeltaTime, 0.1f), One.Loads, One.Skin);
			One.Loads.clear();
		}
		if (!bThere || One.Tube.still() || !Fill(One, *Texels))
		{
			SetRow(One, 0.0f);
			Bodies.RemoveAtSwap(I);
			continue;
		}
		SetRow(One, static_cast<float>(One.Row));
	}
	if (Bodies.IsEmpty() || !Table || !Table->GetResource())
	{
		delete Texels;
		return;
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, colony::stretch::kTexels, colony::stretch::kRows);
	Table->UpdateTextureRegions(0, 1, Region, colony::stretch::kTexels * sizeof(FLinearColor), sizeof(FLinearColor), reinterpret_cast<uint8*>(Texels->GetData()),
		[Texels](uint8*, const FUpdateTextureRegion2D* Regions)
		{
			delete Texels;
			delete Regions;
		});
}

float USkinStretchSubsystem::GetSwellCm(const USkeletalMeshComponent* Body) const
{
	const FStretched* One = Bodies.FindByPredicate([Body](const FStretched& Known) { return Known.Body == Body; });
	float Most = 0.0f;
	if (One)
	{
		for (const float Swell : One->Tube.swells())
		{
			Most = FMath::Max(Most, 100.0f * Swell);
		}
	}
	return Most;
}
