#include "HardBreak.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Loose.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "BlastFxSubsystem.h"
#include "BodyShards.h"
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
	};

	const TArray<FHardBit>& HardBits(EHardStuff Stuff)
	{
		using colony::loose::Kind;
		static const TArray<FHardBit> China = {
			{FVector(1.5, 1.0, 0.25), FVector(5.0, 3.2, 0.45), FLinearColor(0.62f, 0.61f, 0.56f), Kind::Glass, 0.62f},
			{FVector(1.5, 1.0, 0.25), FVector(4.0, 2.6, 0.45), FLinearColor(0.045f, 0.085f, 0.26f), Kind::Glass, 0.22f},
			{FVector(0.8, 0.5, 0.15), FVector(3.0, 0.9, 0.25), FLinearColor(0.72f, 0.46f, 0.12f), Kind::Metal, 0.16f},
		};
		static const TArray<FHardBit> Wood = {
			{FVector(3.0, 0.5, 0.3), FVector(14.0, 1.8, 0.9), FLinearColor(0.50f, 0.36f, 0.21f), Kind::Wood, 0.6f},
			{FVector(2.0, 0.8, 0.4), FVector(7.0, 2.6, 0.9), FLinearColor(0.16f, 0.13f, 0.10f), Kind::Wood, 0.4f},
		};
		static const TArray<FHardBit> Stone = {
			{FVector(1.5, 1.2, 0.8), FVector(7.0, 5.0, 3.6), FLinearColor(0.24f, 0.225f, 0.20f), Kind::Stone, 0.7f},
			{FVector(1.0, 0.8, 0.5), FVector(4.0, 3.0, 2.0), FLinearColor(0.40f, 0.38f, 0.34f), Kind::Stone, 0.3f},
		};
		static const TArray<FHardBit> Iron = {
			{FVector(1.8, 1.8, 1.2), FVector(3.2, 3.2, 1.8), FLinearColor(0.10f, 0.085f, 0.075f), Kind::Metal, 0.45f},  // rivet heads
			{FVector(2.0, 1.0, 0.2), FVector(9.0, 5.0, 0.4), FLinearColor(0.21f, 0.085f, 0.04f), Kind::Metal, 0.25f},   // rust in flakes
			{FVector(1.5, 1.2, 1.0), FVector(5.0, 4.0, 3.2), FLinearColor(0.018f, 0.017f, 0.016f), Kind::Stone, 0.3f},  // coal
		};
		static const TArray<FHardBit> Clay = {
			{FVector(1.5, 1.2, 0.8), FVector(8.0, 6.0, 4.0), FLinearColor(0.21f, 0.165f, 0.12f), Kind::Stone, 0.8f},
			{FVector(5.0, 0.3, 0.2), FVector(14.0, 0.5, 0.3), FLinearColor(0.42f, 0.31f, 0.13f), Kind::Cloth, 0.2f},    // straw
		};
		static const TArray<FHardBit> Ice = {
			{FVector(1.0, 0.8, 0.5), FVector(6.0, 3.6, 2.6), FLinearColor(0.52f, 0.66f, 0.72f), Kind::Glass, 0.75f},
			{FVector(1.5, 0.6, 0.4), FVector(9.0, 1.6, 1.2), FLinearColor(0.75f, 0.83f, 0.86f), Kind::Glass, 0.25f},
		};
		static const TArray<FHardBit> Glass = {
			{FVector(0.8, 0.5, 0.3), FVector(5.0, 2.0, 1.2), FLinearColor(0.30f, 0.26f, 0.19f), Kind::Glass, 0.7f},
			{FVector(0.6, 0.5, 0.2), FVector(3.0, 1.6, 0.5), FLinearColor(0.07f, 0.09f, 0.08f), Kind::Glass, 0.3f},
		};
		static const TArray<FHardBit> Slag = {
			{FVector(1.2, 1.0, 0.7), FVector(6.0, 4.4, 3.0), FLinearColor(0.035f, 0.032f, 0.031f), Kind::Stone, 0.8f},
			{FVector(0.8, 0.8, 0.5), FVector(3.0, 2.4, 1.6), FLinearColor(0.19f, 0.17f, 0.15f), Kind::Stone, 0.2f},
		};
		static const TArray<FHardBit> Bone = {
			{FVector(1.2, 0.8, 0.4), FVector(5.0, 1.8, 0.9), FLinearColor(0.50f, 0.42f, 0.29f), Kind::Wood, 0.75f},
			{FVector(0.8, 0.6, 0.4), FVector(2.4, 1.4, 1.0), FLinearColor(0.24f, 0.18f, 0.11f), Kind::Wood, 0.25f},
		};
		static const TArray<FHardBit> Shroud = {
			{FVector(3.0, 1.5, 0.08), FVector(11.0, 4.5, 0.14), FLinearColor(0.030f, 0.030f, 0.036f), Kind::Cloth, 0.8f},
			{FVector(3.0, 1.5, 0.08), FVector(7.0, 3.0, 0.12), FLinearColor(0.12f, 0.118f, 0.122f), Kind::Cloth, 0.2f},
		};
		static const TArray<FHardBit> Nothing;
		switch (Stuff)
		{
			case EHardStuff::China: return China;
			case EHardStuff::Wood:
			case EHardStuff::Cask: return Wood;
			case EHardStuff::Stone:
			case EHardStuff::Statue: return Stone;
			case EHardStuff::Iron: return Iron;
			case EHardStuff::Clay: return Clay;
			case EHardStuff::Ice: return Ice;
			case EHardStuff::Glass: return Glass;
			case EHardStuff::Slag: return Slag;
			case EHardStuff::Bone: return Bone;
			case EHardStuff::Shroud: return Shroud;
			default: return Nothing;
		}
	}

	EImpactDust HardDust(EHardStuff Stuff)
	{
		switch (Stuff)
		{
			case EHardStuff::Wood:
			case EHardStuff::Cask: return EImpactDust::Wood;
			case EHardStuff::Iron: return EImpactDust::Metal;
			case EHardStuff::Clay: return EImpactDust::Soil;
			case EHardStuff::Ice: return EImpactDust::Snow;
			case EHardStuff::Glass: return EImpactDust::Sand;
			default: return EImpactDust::Stone;
		}
	}

	void HardThrow(UWorld& World, const FHardBit& Bit, const FVector& At, const FVector& Velocity, float Size)
	{
		UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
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
		Mesh->SetRelativeScale3D(Sides / 100.0);
		Mesh->RegisterComponent();
		if (UMaterialInstanceDynamic* Own = Paint ? UMaterialInstanceDynamic::Create(Paint, Mesh) : nullptr)
		{
			Own->SetVectorParameterValue(TEXT("Color"), Bit.Colour * FMath::FRandRange(0.7f, 1.15f));
			Mesh->SetMaterial(0, Own);
		}
		Piece->SetRestAxis(FVector::UpVector);
		Piece->SetMade(Bit.Falls);
		constexpr float Spin = 1100.0f;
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
	static const TMap<FString, EHardStuff> Names = {
		{TEXT("china"), EHardStuff::China}, {TEXT("wood"), EHardStuff::Wood}, {TEXT("stone"), EHardStuff::Stone}, {TEXT("statue"), EHardStuff::Statue},
		{TEXT("iron"), EHardStuff::Iron}, {TEXT("clay"), EHardStuff::Clay}, {TEXT("ice"), EHardStuff::Ice}, {TEXT("glass"), EHardStuff::Glass},
		{TEXT("bone"), EHardStuff::Bone}, {TEXT("shroud"), EHardStuff::Shroud}, {TEXT("slag"), EHardStuff::Slag}, {TEXT("cask"), EHardStuff::Cask}};
	const EHardStuff* Found = Names.Find(Name);
	return Found ? *Found : EHardStuff::None;
}

EHardStuff HardBreak::Of(const colony::Def& Def)
{
	return FromName(UTF8_TO_TCHAR(Def.text("race.madeOf").c_str()));
}

const bodyshards::FFall* HardBreak::FallOf(EHardStuff Stuff)
{
	switch (Stuff)
	{
		case EHardStuff::Stone: return bodyshards::FindFall("stone");
		case EHardStuff::Statue: return bodyshards::FindFall("statue");
		case EHardStuff::Iron: return bodyshards::FindFall("iron");
		case EHardStuff::Clay: return bodyshards::FindFall("clay");
		case EHardStuff::Ice: return bodyshards::FindFall("ice");
		case EHardStuff::Glass: return bodyshards::FindFall("glass");
		case EHardStuff::Slag: return bodyshards::FindFall("slag");
		case EHardStuff::Cask: return bodyshards::FindFall("cask");
		default: return nullptr;
	}
}

colony::loose::Kind HardBreak::KindOf(EHardStuff Stuff)
{
	switch (Stuff)
	{
		case EHardStuff::None:
		case EHardStuff::Shroud: return colony::loose::Kind::Flesh;
		case EHardStuff::Bone:
		case EHardStuff::Wood:
		case EHardStuff::Cask: return colony::loose::Kind::Wood;
		case EHardStuff::Iron: return colony::loose::Kind::Metal;
		case EHardStuff::China:
		case EHardStuff::Ice:
		case EHardStuff::Glass: return colony::loose::Kind::Glass;
		default: return colony::loose::Kind::Stone;
	}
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
	const bodyshards::FFall* Fall = FallOf(Stuff);
	const float Speed = Fall ? 90.0f + 0.9f * Fall->Fast : Stuff == EHardStuff::China ? 520.0f : Stuff == EHardStuff::Shroud ? 260.0f : 420.0f;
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
		{FVector(4.0, 2.0, 0.08), FVector(10.0, 5.0, 0.12), FLinearColor(0.045f, 0.10f, 0.022f), Kind::Cloth, 0.8f},
		{FVector(4.0, 2.0, 0.08), FVector(9.0, 4.5, 0.12), FLinearColor(0.32f, 0.20f, 0.035f), Kind::Cloth, 0.2f},
	};
	if (Stuff == EHardStuff::Wood)
	{
		HardScatter(World, Leaves, At, FVector(0.0, 0.0, 0.2), Count, 240.0f, 1.0f, 1.0f);
	}
}
