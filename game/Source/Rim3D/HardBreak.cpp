#include "HardBreak.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Loose.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "BlastFxSubsystem.h"
#include "GoreGibActor.h"

namespace
{
	// Bits lie about half a minute, then go; the filth the sim leaves is what stays.
	constexpr float HardBitSeconds = 30.0f;
	// Never more than this from one break, whatever it is.
	constexpr int32 HardMostBits = 60;

	/** One kind of bit: its sides (cm, least and most), its colour and what it falls like. */
	struct FHardBit
	{
		FVector Least;
		FVector Most;
		FLinearColor Colour;
		colony::loose::Kind Falls = colony::loose::Kind::Hard;
		float Share = 1.0f;  // of the bits
		bool bRound = false;
	};

	const TArray<FHardBit>& HardBits(EHardStuff Stuff)
	{
		using colony::loose::Kind;
		static const TArray<FHardBit> China = {
			{FVector(1.5, 1.0, 0.25), FVector(5.0, 3.2, 0.45), FLinearColor(0.62f, 0.61f, 0.56f), Kind::Glass, 0.62f, false},
			{FVector(1.5, 1.0, 0.25), FVector(4.0, 2.6, 0.45), FLinearColor(0.045f, 0.085f, 0.26f), Kind::Glass, 0.22f, false},
			{FVector(0.8, 0.5, 0.15), FVector(3.0, 0.9, 0.25), FLinearColor(0.72f, 0.46f, 0.12f), Kind::Metal, 0.16f, false},
		};
		static const TArray<FHardBit> Wood = {
			{FVector(3.0, 0.5, 0.3), FVector(14.0, 1.8, 0.9), FLinearColor(0.50f, 0.36f, 0.21f), Kind::Wood, 0.6f, false},
			{FVector(2.0, 0.8, 0.4), FVector(7.0, 2.6, 0.9), FLinearColor(0.16f, 0.13f, 0.10f), Kind::Wood, 0.4f, false},
		};
		static const TArray<FHardBit> Stone = {
			{FVector(1.5, 1.2, 1.0), FVector(8.0, 6.0, 4.5), FLinearColor(0.36f, 0.34f, 0.29f), Kind::Stone, 0.75f, false},
			{FVector(1.0, 0.8, 0.6), FVector(3.5, 3.0, 2.0), FLinearColor(0.20f, 0.19f, 0.16f), Kind::Stone, 0.25f, false},
		};
		static const TArray<FHardBit> Nothing;
		switch (Stuff)
		{
			case EHardStuff::China: return China;
			case EHardStuff::Wood: return Wood;
			case EHardStuff::Stone: return Stone;
			default: return Nothing;
		}
	}

	EImpactDust HardDust(EHardStuff Stuff)
	{
		return Stuff == EHardStuff::Wood ? EImpactDust::Wood : EImpactDust::Stone;
	}

	void HardThrow(UWorld& World, const FHardBit& Bit, const FVector& At, const FVector& Velocity, float Size)
	{
		UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, Bit.bRound ? TEXT("/Engine/BasicShapes/Cylinder.Cylinder") : TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Shape)
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		const FRotator Turn(FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(0.0f, 360.0f));
		AGoreGibActor* Piece = World.SpawnActor<AGoreGibActor>(AGoreGibActor::StaticClass(), FTransform(Turn, At), Params);
		if (!Piece)
		{
			return;
		}
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Piece);
		Mesh->SetupAttachment(Piece->GetRootComponent());
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Shape);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->CastShadow = false;
		FVector Sides;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Sides[Axis] = FMath::Lerp(Bit.Least[Axis], Bit.Most[Axis], static_cast<double>(FMath::Square(FMath::FRand()))) * Size;  // many small, few big
		}
		if (Bit.bRound)
		{
			Sides.Y = Sides.X;
		}
		Mesh->SetRelativeScale3D(Sides / 100.0);
		Mesh->RegisterComponent();
		if (UMaterialInstanceDynamic* Own = Paint ? UMaterialInstanceDynamic::Create(Paint, Mesh) : nullptr)
		{
			Own->SetVectorParameterValue(TEXT("Color"), Bit.Colour * FMath::FRandRange(0.7f, 1.15f));
			Mesh->SetMaterial(0, Own);
		}
		Piece->SetRestAxis(FVector::UpVector);
		Piece->SetMade(Bit.Falls);
		const float Spin = Bit.Falls == colony::loose::Kind::Stone ? 500.0f : 1100.0f;
		Piece->Throw(Velocity, FRotator(FMath::FRandRange(-Spin, Spin), FMath::FRandRange(-Spin, Spin), FMath::FRandRange(-Spin, Spin)), static_cast<float>(0.5 * Sides.Z), false);
		Piece->SetLifeSpan(HardBitSeconds * FMath::FRandRange(0.7f, 1.2f));
		AGoreGibActor::Track(Piece);
	}

	void HardScatter(UWorld& World, const TArray<FHardBit>& Bits, const FVector& At, const FVector& Out, int32 Count, float Speed, float Spread, float Size)
	{
		if (Bits.IsEmpty())
		{
			return;
		}
		const int32 Most = FMath::Min(Count, HardMostBits);
		AGoreGibActor::MakeRoom(Most);
		for (int32 I = 0; I < Most; ++I)
		{
			float Pick = FMath::FRand();
			int32 Which = 0;
			while (Which + 1 < Bits.Num() && Pick >= Bits[Which].Share)
			{
				Pick -= Bits[Which].Share;
				++Which;
			}
			const FVector Way = (Out + FMath::VRand() * Spread + FVector(0.0, 0.0, 0.35)).GetSafeNormal();
			HardThrow(World, Bits[Which], At + Way * 4.0, Way * Speed * FMath::FRandRange(0.35f, 1.0f), Size);
		}
	}
}

EHardStuff HardBreak::FromName(const FString& Name)
{
	return Name == TEXT("china") ? EHardStuff::China : Name == TEXT("wood") ? EHardStuff::Wood : Name == TEXT("stone") ? EHardStuff::Stone : EHardStuff::None;
}

EHardStuff HardBreak::Of(const colony::Def& Def)
{
	return FromName(UTF8_TO_TCHAR(Def.text("race.madeOf").c_str()));
}

void HardBreak::Hit(UWorld& World, EHardStuff Stuff, const FVector& At, const FVector& Direction, float Damage)
{
	if (Stuff == EHardStuff::None)
	{
		return;
	}
	const FVector Back = (-Direction.GetSafeNormal() + FVector(0.0, 0.0, 0.25)).GetSafeNormal();
	const float Force = FMath::Clamp(Damage / 14.0f, 0.4f, 2.0f);
	HardScatter(World, HardBits(Stuff), At, Back, FMath::RoundToInt((Stuff == EHardStuff::China ? 7.0f : 5.0f) * Force), 380.0f * FMath::Sqrt(Force), 0.7f, Stuff == EHardStuff::China ? 0.7f : 0.6f);
	if (UBlastFxSubsystem* Blast = World.GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->AddSurfaceImpact(At, Back, Back, 0.6f * Force, HardDust(Stuff));
	}
}

void HardBreak::Burst(UWorld& World, EHardStuff Stuff, const FVector& At, const FVector& Out, int32 Count, float BodyScale)
{
	if (Stuff == EHardStuff::None)
	{
		return;
	}
	const float Speed = Stuff == EHardStuff::Stone ? 260.0f : Stuff == EHardStuff::Wood ? 420.0f : 520.0f;
	HardScatter(World, HardBits(Stuff), At, Out, Count, Speed, 1.0f, FMath::Clamp(BodyScale, 0.6f, 2.0f));
	if (UBlastFxSubsystem* Blast = World.GetSubsystem<UBlastFxSubsystem>())
	{
		Blast->AddSurfaceImpact(At, Out, Out, FMath::Clamp(0.8f * BodyScale, 0.6f, 2.5f), HardDust(Stuff));
	}
}

void HardBreak::Spill(UWorld& World, EHardStuff Stuff, const FVector& At, int32 Count)
{
	using colony::loose::Kind;
	static const TArray<FHardBit> Leaves = {
		{FVector(4.0, 2.0, 0.08), FVector(10.0, 5.0, 0.12), FLinearColor(0.045f, 0.10f, 0.022f), Kind::Cloth, 0.8f, false},
		{FVector(4.0, 2.0, 0.08), FVector(9.0, 4.5, 0.12), FLinearColor(0.32f, 0.20f, 0.035f), Kind::Cloth, 0.2f, false},
	};
	static const TArray<FHardBit> Coins = {
		{FVector(2.2, 2.2, 0.18), FVector(3.4, 3.4, 0.28), FLinearColor(0.42f, 0.27f, 0.09f), Kind::Metal, 0.6f, true},
		{FVector(2.2, 2.2, 0.18), FVector(3.0, 3.0, 0.26), FLinearColor(0.10f, 0.20f, 0.15f), Kind::Metal, 0.4f, true},
	};
	if (Stuff == EHardStuff::Wood)
	{
		HardScatter(World, Leaves, At, FVector(0.0, 0.0, 0.2), Count, 240.0f, 1.0f, 1.0f);
	}
	else if (Stuff == EHardStuff::Stone)
	{
		HardScatter(World, Coins, At, FVector(0.0, 0.0, 0.3), Count, 220.0f, 1.0f, 1.0f);
	}
}
