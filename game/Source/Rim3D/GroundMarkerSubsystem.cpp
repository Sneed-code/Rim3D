#include "GroundMarkerSubsystem.h"
#include "FrameCost.h"

#include "Components/DecalComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// The art step's assets (FightMaterials commandlet, GroundMarkerPattern.h version 1).
	const TCHAR* const GmMaterialPath = TEXT("/Game/Rim3D/Generated/Markers/M_GroundMarker1.M_GroundMarker1");
	const TCHAR* const GmRimPath = TEXT("/Game/Rim3D/Generated/Markers/T_GroundMarkerRim1.T_GroundMarkerRim1");
	const TCHAR* const GmRunesPath = TEXT("/Game/Rim3D/Generated/Markers/T_GroundMarkerRunes1.T_GroundMarkerRunes1");
	/** How deep the decal reaches above and below the centre (cm): over bumps and down slopes. */
	const float GmHalfDepthCm = 160.0f;
	/** The runes' turn (degrees a second) and the glow's slow breath. */
	const float GmRunesTurnDegPerSecond = 14.0f;
	const float GmGlow = 6.0f;
	const float GmBreath = 0.12f;
	const float GmBreathHz = 0.8f;
	/** A new marker grows in over this long (seconds), as WoW's do. */
	const float GmGrowSeconds = 0.12f;
	/** Above blood and scorch decals. */
	const int32 GmSortOrder = 50;
}

bool UGroundMarkerSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGroundMarkerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGroundMarkerSubsystem, STATGROUP_Tickables);
}

void UGroundMarkerSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Markers.Reset();
	Super::Deinitialize();
}

FLinearColor UGroundMarkerSubsystem::StyleColor(EGroundMarkerStyle Style)
{
	switch (Style)
	{
		case EGroundMarkerStyle::Friendly:
			return FLinearColor(0.25f, 0.6f, 1.0f);
		case EGroundMarkerStyle::Danger:
			return FLinearColor(1.0f, 0.18f, 0.1f);
		case EGroundMarkerStyle::Target:
		default:
			return FLinearColor(0.22f, 1.0f, 0.32f);
	}
}

bool UGroundMarkerSubsystem::LoadArt()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Material = LoadObject<UMaterialInterface>(nullptr, GmMaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		RimTexture = LoadObject<UTexture>(nullptr, GmRimPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		RunesTexture = LoadObject<UTexture>(nullptr, GmRunesPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material || !RimTexture || !RunesTexture)
		{
			UE_LOG(LogTemp, Warning, TEXT("Ground marker art is missing (the fight-materials art step makes it): drawing plain circles"));
		}
	}
	return Material && RimTexture && RunesTexture;
}

bool UGroundMarkerSubsystem::HasMaterial()
{
	return LoadArt();
}

UDecalComponent* UGroundMarkerSubsystem::MakeDecal(UTexture* Mask, int32 Sort, TWeakObjectPtr<UMaterialInstanceDynamic>& OutMaterial)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return nullptr;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	UDecalComponent* Decal = NewObject<UDecalComponent>(Holder);
	Decal->SetupAttachment(Holder->GetRootComponent());
	Decal->SetUsingAbsoluteLocation(true);
	Decal->SetUsingAbsoluteRotation(true);
	Decal->SetUsingAbsoluteScale(true);
	Decal->SetFadeScreenSize(0.0f);  // a leap is aimed far off: never fade out with distance
	Decal->SortOrder = Sort;
	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Material, Decal);
	Instance->SetTextureParameterValue(TEXT("Mask"), Mask);
	Decal->SetDecalMaterial(Instance);
	Decal->SetVisibility(false);
	Decal->RegisterComponent();
	OutMaterial = Instance;
	return Decal;
}

void UGroundMarkerSubsystem::Draw(FName Key, const FVector& Centre, float RadiusCm, EGroundMarkerStyle Style, const FVector& Normal)
{
	UWorld* World = GetWorld();
	if (!World || RadiusCm <= 0.0f)
	{
		return;
	}
	const FLinearColor Color = StyleColor(Style);
	FMarker& Marker = Markers.FindOrAdd(Key);
	if (Marker.DrawnFrame + 1 < GFrameCounter)
	{
		Marker.Age = 0.0f;  // shown again after a gap: grow in again
	}
	Marker.DrawnFrame = GFrameCounter;
	const float Grow = FMath::InterpEaseOut(0.6f, 1.0f, FMath::Clamp(Marker.Age / GmGrowSeconds, 0.0f, 1.0f), 2.0f);
	const float Radius = RadiusCm * Grow;
	if (!LoadArt())
	{
		// The stand-in: fine rings in the style's colour.
		const FColor Line = Color.ToFColor(true);
		const FVector At = Centre + Normal * 6.0;
		const FVector Side = FVector::CrossProduct(Normal, FMath::Abs(Normal.X) < 0.9 ? FVector::XAxisVector : FVector::YAxisVector).GetSafeNormal();
		const FVector Other = FVector::CrossProduct(Normal, Side);
		DrawDebugCircle(World, At, Radius, 64, Line, false, -1.0f, SDPG_World, 1.5f, Side, Other, false);
		DrawDebugCircle(World, At, Radius * 0.92f, 64, Line, false, -1.0f, SDPG_World, 0.8f, Side, Other, false);
		DrawDebugCircle(World, At, Radius * 0.6f, 48, Line, false, -1.0f, SDPG_World, 0.6f, Side, Other, false);
		return;
	}
	if (!Marker.Rim.IsValid())
	{
		Marker.Rim = MakeDecal(RimTexture, GmSortOrder, Marker.RimMaterial);
		Marker.Runes = MakeDecal(RunesTexture, GmSortOrder + 1, Marker.RunesMaterial);
	}
	UDecalComponent* Rim = Marker.Rim.Get();
	UDecalComponent* Runes = Marker.Runes.Get();
	if (!Rim || !Runes)
	{
		return;
	}
	// The decal projects along its X: straight down, or into the wall it lies on. Its Y and Z span the picture; turning about X turns the picture.
	const FVector Off = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FQuat Down = Off.Z > 0.999 ? FRotator(-90.0f, 0.0f, 0.0f).Quaternion() : FRotationMatrix::MakeFromX(-Off).ToQuat();
	const FVector Size(GmHalfDepthCm, Radius, Radius);
	const float Breath = GmGlow * (1.0f + GmBreath * FMath::Sin(Marker.Age * 2.0f * PI * GmBreathHz));
	Rim->SetWorldLocationAndRotation(Centre, Down);
	Rim->DecalSize = Size;
	Runes->SetWorldLocationAndRotation(Centre, Down * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Marker.Turn)));
	Runes->DecalSize = Size;
	for (UMaterialInstanceDynamic* Instance : {Marker.RimMaterial.Get(), Marker.RunesMaterial.Get()})
	{
		if (Instance)
		{
			Instance->SetVectorParameterValue(TEXT("Color"), Color);
			Instance->SetScalarParameterValue(TEXT("Glow"), Breath);
		}
	}
	Rim->MarkRenderStateDirty();
	Runes->MarkRenderStateDirty();
	if (!Marker.bVisible)
	{
		Rim->SetVisibility(true);
		Runes->SetVisibility(true);
		Marker.bVisible = true;
	}
}

void UGroundMarkerSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("ground marker");
	Super::Tick(DeltaTime);
	Shown = 0;
	for (TPair<FName, FMarker>& Pair : Markers)
	{
		FMarker& Marker = Pair.Value;
		// Drawn this frame or the last (the caller may tick before or after this subsystem).
		const bool bLive = Marker.DrawnFrame + 1 >= GFrameCounter;
		if (bLive)
		{
			++Shown;
			Marker.Age += DeltaTime;
			Marker.Turn = FMath::Fmod(Marker.Turn + GmRunesTurnDegPerSecond * DeltaTime, 360.0f);
		}
		else if (Marker.bVisible)
		{
			for (UDecalComponent* Decal : {Marker.Rim.Get(), Marker.Runes.Get()})
			{
				if (Decal)
				{
					Decal->SetVisibility(false);
				}
			}
			Marker.bVisible = false;
		}
	}
}
