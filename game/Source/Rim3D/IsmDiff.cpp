#include "IsmDiff.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Hash/CityHash.h"

namespace
{
	TAutoConsoleVariable<int32> GIsmDiffOn(TEXT("Bases.Incremental"), 1,
		TEXT("Bases redraw only the pieces that changed (docs/design/big-bases.md); 0 redraws whole chunks as before, for measuring."), ECVF_Default);

	uint64 IsmDiffHash(const FTransform& Transform, float Value, float Second)
	{
		const FVector At = Transform.GetTranslation();
		const FQuat Turn = Transform.GetRotation();
		const FVector Size = Transform.GetScale3D();
		// Copied out: the transform's own memory has unused lanes.
		const double Parts[12] = {At.X, At.Y, At.Z, Turn.X, Turn.Y, Turn.Z, Turn.W, Size.X, Size.Y, Size.Z, static_cast<double>(Value), static_cast<double>(Second)};
		return CityHash64(reinterpret_cast<const char*>(Parts), sizeof(Parts));
	}
}

bool FIsmDiff::IsOn()
{
	return GIsmDiffOn.GetValueOnGameThread() != 0;
}

uint64 FIsmDiff::HashOf(const TArray<FTransform>& Transforms, const TArray<float>* Values, const TArray<float>* Seconds)
{
	uint64 Hash = static_cast<uint64>(Transforms.Num()) + 1ULL;
	for (int32 I = 0; I < Transforms.Num(); ++I)
	{
		Hash = CityHash128to64({Hash, IsmDiffHash(Transforms[I], Values && Values->IsValidIndex(I) ? (*Values)[I] : 0.0f, Seconds && Seconds->IsValidIndex(I) ? (*Seconds)[I] : 0.0f)});
	}
	return Hash;
}

FIsmDiff::FResult FIsmDiff::Apply(UInstancedStaticMeshComponent& Component, const TArray<FTransform>& Transforms, const TArray<float>* Values, int32 ValueIndex,
	const TArray<float>* Seconds, int32 SecondIndex)
{
	FResult Result;
	const auto ValueOf = [Values](int32 I) { return Values && Values->IsValidIndex(I) ? (*Values)[I] : 0.0f; };
	const auto SecondOf = [Seconds](int32 I) { return Seconds && Seconds->IsValidIndex(I) ? (*Seconds)[I] : 0.0f; };
	int32 HeldCount = 0;
	for (const auto& Pair : Held)
	{
		HeldCount += Pair.Value.Num();
	}
	if (!IsOn() || HeldCount != Component.GetInstanceCount())
	{
		// The old way, or its instances are not the ones this put there.
		Held.Reset();
		Result.Removed = Component.GetInstanceCount();
		Component.ClearInstances();
	}

	TMap<uint64, TArray<FPrimitiveInstanceId, TInlineAllocator<1>>> Next;
	Next.Reserve(Transforms.Num());
	TArray<FTransform> New;
	TArray<uint64> NewHashes;
	TArray<float> NewValues;
	TArray<float> NewSeconds;
	for (int32 I = 0; I < Transforms.Num(); ++I)
	{
		const uint64 Hash = IsmDiffHash(Transforms[I], ValueOf(I), SecondOf(I));
		TArray<FPrimitiveInstanceId, TInlineAllocator<1>>* Same = Held.Find(Hash);
		if (Same && !Same->IsEmpty())
		{
			Next.FindOrAdd(Hash).Add(Same->Pop(EAllowShrinking::No));
			++Result.Kept;
			continue;
		}
		New.Add(Transforms[I]);
		NewHashes.Add(Hash);
		NewValues.Add(ValueOf(I));
		NewSeconds.Add(SecondOf(I));
	}
	TArray<FPrimitiveInstanceId> Gone;
	for (const auto& Pair : Held)
	{
		Gone.Append(Pair.Value.GetData(), Pair.Value.Num());
	}
	Result.Removed += Gone.Num();
	Result.Added = New.Num();
	if (!Gone.IsEmpty())
	{
		if (Result.Kept == 0)
		{
			Component.ClearInstances();
		}
		else
		{
			Component.RemoveInstancesById(Gone, false);
		}
	}
	if (!New.IsEmpty())
	{
		const TArray<FPrimitiveInstanceId> Ids = Component.AddInstancesById(New, false, false);
		const bool bValues = Values && Component.NumCustomDataFloats > ValueIndex;
		const bool bSeconds = Seconds && Component.NumCustomDataFloats > SecondIndex;
		for (int32 I = 0; I < Ids.Num(); ++I)
		{
			Next.FindOrAdd(NewHashes[I]).Add(Ids[I]);
			if (bValues && NewValues[I] != 0.0f)
			{
				Component.SetCustomDataValueById(Ids[I], ValueIndex, NewValues[I]);
			}
			if (bSeconds && NewSeconds[I] != 0.0f)
			{
				Component.SetCustomDataValueById(Ids[I], SecondIndex, NewSeconds[I]);
			}
		}
	}
	Held = MoveTemp(Next);
	return Result;
}
