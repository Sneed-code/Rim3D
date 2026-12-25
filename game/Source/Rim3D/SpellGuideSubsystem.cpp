#include "SpellGuideSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

#include "MindArtData.h"
#include "SimSubsystem.h"

namespace
{
	// The shader's Part numbers, and the order they are laid over each other.
	constexpr int32 SpellGuideWay = 0;
	constexpr int32 SpellGuideSeal = 1;
	constexpr int32 SpellGuideHalo = 2;
	/** Always as many points, so the mesh only moves and is never built again. */
	constexpr int32 SpellGuideWayPoints = 72;
	constexpr int32 SpellGuideSealSide = 17;
	/** In and out, seconds. */
	constexpr float SpellGuideIn = 0.16f;
	constexpr float SpellGuideOut = 0.12f;
	/** The stream is this wide on the screen up to here (cm from the eye); beyond it widens, so it can still be read far off. */
	constexpr float SpellGuideNearCm = 900.0f;
	constexpr float SpellGuideWidest = 3.5f;
	/** How far below the seal the drawn ground may lie, or above it, and still show it (cm along the look). */
	constexpr float SpellGuideSlackCm[3] = {5.0f, 32.0f, 60.0f};
	constexpr double SpellGuideLiftCm = 5.0;

	void SpellGuidePut(UProceduralMeshComponent& Mesh, const TArray<FVector>& Points, const TArray<FVector2D>& Places, const TArray<FVector2D>& Shares, int32 Across)
	{
		TArray<FVector> Normals;
		Normals.Init(FVector::UpVector, Points.Num());
		const TArray<FVector2D> None;
		const TArray<FProcMeshTangent> NoTangents;
		const FProcMeshSection* Section = Mesh.GetProcMeshSection(0);
		if (Section && Section->ProcVertexBuffer.Num() == Points.Num())
		{
			Mesh.UpdateMeshSection(0, Points, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents);
			return;
		}
		TArray<int32> Triangles;
		const int32 Along = Points.Num() / Across;
		Triangles.Reserve((Along - 1) * (Across - 1) * 6);
		for (int32 I = 0; I + 1 < Along; ++I)
		{
			for (int32 J = 0; J + 1 < Across; ++J)
			{
				const int32 A = I * Across + J;
				Triangles.Append({A, A + 1, A + Across, A + 1, A + Across + 1, A + Across});
			}
		}
		Mesh.CreateMeshSection(0, Points, Triangles, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents, false);
	}
}

bool USpellGuideSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USpellGuideSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USpellGuideSubsystem, STATGROUP_Tickables);
}

void USpellGuideSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Guides.Reset();
	Super::Deinitialize();
}

bool USpellGuideSubsystem::HasMaterial()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Material = LoadObject<UMaterialInterface>(nullptr, MindArtData::GuideMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step mind-art): spells are aimed with a plain line"), MindArtData::GuideMaterial);
		}
	}
	return Material != nullptr;
}

bool USpellGuideSubsystem::EnsureHolder()
{
	if (Holder)
	{
		return true;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SpellGuideRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

bool USpellGuideSubsystem::EnsureGuide(FShownGuide& Shows)
{
	for (int32 Part = 0; Part < PartCount; ++Part)
	{
		if (Shows.Mesh[Part].IsValid() && Shows.Material[Part].IsValid())
		{
			continue;
		}
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->TranslucencySortPriority = Part == SpellGuideSeal ? 0 : Part == SpellGuideWay ? 1 : 2;
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Material, Mesh);
		if (!Own)
		{
			return false;
		}
		Own->SetScalarParameterValue(TEXT("Part"), static_cast<float>(Part));
		Own->SetScalarParameterValue(TEXT("Slack"), SpellGuideSlackCm[Part]);
		Mesh->SetMaterial(0, Own);
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		Shows.Mesh[Part] = Mesh;
		Shows.Material[Part] = Own;
	}
	return true;
}

void USpellGuideSubsystem::BuildWay(UProceduralMeshComponent& Mesh, const FSpellGuide& Guide, const FVector& Eye) const
{
	const TArray<FVector>& Line = Guide.Line;
	double Whole = 0.0;
	for (int32 I = 1; I < Line.Num(); ++I)
	{
		Whole += FVector::Dist(Line[I - 1], Line[I]);
	}
	Whole = FMath::Max(Whole, 1.0);
	const auto Widened = [&Eye](const FVector& At) { return FMath::Clamp(static_cast<float>(FVector::Dist(At, Eye)) / SpellGuideNearCm, 0.75f, SpellGuideWidest); };
	// Its pattern is stretched as much as it is widened, by one measure for the whole way: a bend in that would make it swim.
	const float Stretch = FMath::Clamp(0.5f * (Widened(Line[0]) + Widened(Line.Last())), 0.75f, 2.0f);
	const FVector Origin = Line[0];
	TArray<FVector> Points;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	Points.Reserve(SpellGuideWayPoints * 3);
	Places.Reserve(SpellGuideWayPoints * 3);
	Shares.Reserve(SpellGuideWayPoints * 3);
	int32 Leg = 1;
	double Behind = 0.0;
	FVector LastSide = FVector::ZeroVector;
	for (int32 I = 0; I < SpellGuideWayPoints; ++I)
	{
		const double Share = static_cast<double>(I) / (SpellGuideWayPoints - 1);
		const double Gone = Whole * Share;
		double Long = FVector::Dist(Line[Leg - 1], Line[Leg]);
		while (Leg + 1 < Line.Num() && Gone > Behind + Long)
		{
			Behind += Long;
			++Leg;
			Long = FVector::Dist(Line[Leg - 1], Line[Leg]);
		}
		const FVector At = FMath::Lerp(Line[Leg - 1], Line[Leg], Long > 0.0 ? FMath::Clamp((Gone - Behind) / Long, 0.0, 1.0) : 1.0);
		// Which way it runs: over the points on both sides, so the band doesn't kink at each.
		const FVector Way = (Line[FMath::Min(Leg + 1, Line.Num() - 1)] - Line[FMath::Max(Leg - 2, 0)]).GetSafeNormal();
		FVector Side = FVector::CrossProduct(Way, At - Eye).GetSafeNormal(1e-4);
		if (Side.IsNearlyZero())
		{
			// Looked at from straight behind.
			Side = LastSide.IsNearlyZero() ? FVector::CrossProduct(FVector::UpVector, At - Eye).GetSafeNormal(1e-4, FVector::RightVector) : LastSide;
		}
		if (!LastSide.IsNearlyZero())
		{
			Side = (Side + LastSide).GetSafeNormal(1e-4, LastSide);
		}
		LastSide = Side;
		const double Half = Guide.WideCm * Widened(At);
		for (int32 J = -1; J <= 1; ++J)
		{
			Points.Add(At + Side * (Half * J) - Origin);
			Places.Emplace(Gone * 0.01 / Stretch, J);
			Shares.Emplace(Share, 0.0);
		}
	}
	Mesh.SetWorldLocation(Origin);
	SpellGuidePut(Mesh, Points, Places, Shares, 3);
}

void USpellGuideSubsystem::BuildSeal(UProceduralMeshComponent& Mesh, const FSpellGuide& Guide) const
{
	const FVector Normal = Guide.Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Side = FVector::CrossProduct(Normal, FMath::Abs(Normal.X) < 0.9 ? FVector::XAxisVector : FVector::YAxisVector).GetSafeNormal();
	const FVector Other = FVector::CrossProduct(Normal, Side);
	const UWorld* World = GetWorld();
	const USimSubsystem* Source = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const FVector Origin = Source ? Source->GetWorldOrigin() : FVector::ZeroVector;
	const auto Ground = [Sim, &Origin](const FVector& At)
	{
		const FVector Place = (At - Origin) * 0.01;
		return static_cast<double>(Sim->map().heightAt(static_cast<float>(Place.X), static_cast<float>(Place.Y))) * 100.0 + Origin.Z;
	};
	// On the open ground it follows the ground; on a wall, a roof or a floor above it lies flat.
	const bool bGround = Sim && Normal.Z > 0.5 && FMath::Abs(Ground(Guide.At) - Guide.At.Z) < 40.0;
	TArray<FVector> Points;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	for (int32 I = 0; I < SpellGuideSealSide; ++I)
	{
		for (int32 J = 0; J < SpellGuideSealSide; ++J)
		{
			const FVector2D Spot(2.0 * I / (SpellGuideSealSide - 1) - 1.0, 2.0 * J / (SpellGuideSealSide - 1) - 1.0);
			FVector At = Guide.At + (Side * Spot.X + Other * Spot.Y) * Guide.RadiusCm;
			if (bGround)
			{
				// Never up a cliff or down one: only as far as the seal is wide.
				At.Z = FMath::Clamp(Ground(At), Guide.At.Z - Guide.RadiusCm, Guide.At.Z + Guide.RadiusCm);
			}
			Points.Add(At + Normal * SpellGuideLiftCm - Guide.At);
			Places.Add(Spot);
			Shares.Emplace(0.0, 0.0);
		}
	}
	Mesh.SetWorldLocation(Guide.At);
	SpellGuidePut(Mesh, Points, Places, Shares, SpellGuideSealSide);
}

void USpellGuideSubsystem::BuildHalo(UProceduralMeshComponent& Mesh, const FSpellGuide& Guide, const FVector& Eye) const
{
	const FVector To = (Guide.Target - Eye).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, To).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
	const FVector Up = FVector::CrossProduct(To, Side);
	TArray<FVector> Points;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector2D Place(I < 2 ? -1.0 : 1.0, I % 2 == 0 ? -1.0 : 1.0);
		Points.Add((Side * Place.X + Up * Place.Y) * Guide.TargetCm);
		Places.Add(Place);
		Shares.Emplace(0.0, 0.0);
	}
	Mesh.SetWorldLocation(Guide.Target);
	SpellGuidePut(Mesh, Points, Places, Shares, 2);
}

void USpellGuideSubsystem::Draw(FName Key, const FSpellGuide& Guide)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!HasMaterial())
	{
		for (int32 I = 1; I < Guide.Line.Num(); ++I)
		{
			DrawDebugLine(World, Guide.Line[I - 1], Guide.Line[I], Guide.bReaches ? FColor(190, 200, 255) : FColor(230, 80, 60), false, -1.0f, SDPG_World, 1.5f);
		}
		return;
	}
	if (!EnsureHolder())
	{
		return;
	}
	FShownGuide& Shows = Guides.FindOrAdd(Key);
	if (!EnsureGuide(Shows))
	{
		return;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	Shows.DrawnFrame = GFrameCounter;
	Shows.Strength = FMath::Clamp(Guide.Strength, 0.0f, 1.0f);
	Shows.bPart[SpellGuideWay] = Guide.Line.Num() >= 2 && Guide.WideCm > 0.0f;
	Shows.bPart[SpellGuideSeal] = Guide.RadiusCm > 0.0f;
	Shows.bPart[SpellGuideHalo] = Guide.TargetCm > 0.0f;
	if (Shows.bPart[SpellGuideWay])
	{
		BuildWay(*Shows.Mesh[SpellGuideWay], Guide, Eye);
	}
	if (Shows.bPart[SpellGuideSeal])
	{
		BuildSeal(*Shows.Mesh[SpellGuideSeal], Guide);
	}
	if (Shows.bPart[SpellGuideHalo])
	{
		BuildHalo(*Shows.Mesh[SpellGuideHalo], Guide, Eye);
	}
	for (int32 Part = 0; Part < PartCount; ++Part)
	{
		Shows.Mesh[Part]->SetVisibility(Shows.bPart[Part]);
		UMaterialInstanceDynamic& Own = *Shows.Material[Part];
		Own.SetScalarParameterValue(TEXT("Look"), static_cast<float>(Guide.Look));
		Own.SetScalarParameterValue(TEXT("Charge"), FMath::Clamp(Guide.Charge, 0.0f, 1.0f));
		Own.SetScalarParameterValue(TEXT("Reach"), Guide.bReaches ? 1.0f : 0.0f);
		Own.SetScalarParameterValue(TEXT("Fade"), Shows.Fade * Shows.Strength);
	}
	Shows.bUp = true;
}

void USpellGuideSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Shown = 0;
	for (TPair<FName, FShownGuide>& Pair : Guides)
	{
		FShownGuide& Shows = Pair.Value;
		if (!Shows.bUp)
		{
			continue;
		}
		// Drawn this frame or the last (the caller may tick before or after this one).
		const bool bLive = Shows.DrawnFrame + 1 >= GFrameCounter;
		Shown += bLive ? 1 : 0;
		Shows.Fade = FMath::Clamp(Shows.Fade + (bLive ? DeltaTime / SpellGuideIn : -DeltaTime / SpellGuideOut), 0.0f, 1.0f);
		Shows.Clock = FMath::Fmod(Shows.Clock + DeltaTime, 600.0f);
		const bool bGone = !bLive && Shows.Fade <= 0.0f;
		for (int32 Part = 0; Part < PartCount; ++Part)
		{
			if (UMaterialInstanceDynamic* Own = Shows.Material[Part].Get())
			{
				Own->SetScalarParameterValue(TEXT("Clock"), Shows.Clock);
				Own->SetScalarParameterValue(TEXT("Fade"), Shows.Fade * Shows.Strength);
			}
			if (UProceduralMeshComponent* Mesh = Shows.Mesh[Part].Get(); Mesh && bGone)
			{
				Mesh->SetVisibility(false);
			}
		}
		Shows.bUp = !bGone;
	}
}
