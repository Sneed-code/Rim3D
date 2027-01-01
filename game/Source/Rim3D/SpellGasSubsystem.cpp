#include "SpellGasSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SlowTime.h"
#include "SpellFxData.h"
#include "SpellGasShape.h"
#include "WindSubsystem.h"

#include "ColonySim/Cover.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

namespace
{
	TAutoConsoleVariable<float> GSpellGasSteps(
		TEXT("Spells.GasSteps"), 60.0f, TEXT("Steps the eye takes through a spell's fire (24 rough, 60 as made, 100 at most)."), ECVF_Default);

	TAutoConsoleVariable<float> GSpellCinders(
		TEXT("Spells.Cinders"), 1.0f, TEXT("How many glowing cinders a spell's fire throws out, times the usual (0 none)."), ECVF_Default);

	TAutoConsoleVariable<int32> GSpellLiveFires(
		TEXT("Spells.LiveFires"), 2, TEXT("How many bursts of fire at once the graphics card works out live, round what stands there (0 none, 4 at most); the others are played."), ECVF_Default);

	TAutoConsoleVariable<float> GSpellLiveMetres(
		TEXT("Spells.LiveMetres"), 70.0f, TEXT("Metres from the eye past which a burst of fire is played instead of worked out live."), ECVF_Default);

	constexpr float GasLiveFades = 3.4f;       // seconds into a live one its smoke starts to thin out
	constexpr int32 GasMostCinders = 900;      // at once, whatever burns
	constexpr float GasShutter = 0.016f;       // seconds a cinder is drawn out over
	constexpr int32 GasMostBursts = 6;
	constexpr int32 GasMostRifts = 2;          // worked out live at once
	constexpr float GasBurstFades = 3.3f;      // seconds into a burst its smoke starts to thin out, so it doesn't hide a fight
	constexpr float GasBurstSeconds = 4.7f;
	constexpr float GasClapSeconds = 2.3f;     // the clap where lightning goes in
	constexpr float GasTailSeconds = 1.3f;     // a ball's tail after the ball
	constexpr float GasMostBend = 2.6f;        // metres of the simulation's a tail may bend: past that it ends
	const TCHAR* const GasCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** Where to look for what stands in its way: the middle of the last box it fills (X, Y), and how far each way (Z). Metres. */
	FVector3f GasAbout(const FLiveGasFire& Gas, const FVector3f& Foot)
	{
		const FLiveGasBox Box = Gas.BoxOf(Gas.GetBoxes() - 1);
		if (!Gas.IsCold() && !Gas.IsInk() && !Gas.IsLow() && !Gas.IsFlame() && !Gas.IsGloom())
		{
			return FVector3f(Foot.X, Foot.Y, 0.55f * Box.Wide());
		}
		return FVector3f(Foot.X + Box.Low.X + 0.5f * Box.Wide(), Foot.Y + Box.Low.Y + 0.5f * Box.Wide(), 0.55f * Box.Wide());
	}
}

bool USpellGasSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId USpellGasSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USpellGasSubsystem, STATGROUP_Tickables);
}

void USpellGasSubsystem::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Bursts.Reset();
	Flights.Reset();
	LiveTaken.Reset();
	LiveLow.Reset();
	LiveLook.Reset();
	LiveMore.Reset();
	Cinders.clear();
	Super::Deinitialize();
}

bool USpellGasSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, GasCubePath);
		BurstMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::BurstMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		FlightMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::FlightMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		LiveMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::LiveMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		ColdMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::ColdMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		InkMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::InkMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		GloomMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::GloomMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		NovaMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::NovaMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!GloomMaterial || !NovaMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s or %s (art step spell-art): a shadowbolt leaves no ink, a frost nova no mist"), SpellFxData::GloomMaterial, SpellFxData::NovaMaterial);
		}
		MiasmaMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::MiasmaMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!MiasmaMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): a void rift has no miasma"), SpellFxData::MiasmaMaterial);
		}
		CinderMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::CinderMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!BurstMaterial || !FlightMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step spell-art): a fireball bursts as a molotov does"), SpellFxData::BurstMaterial);
		}
	}
	return Cube && BurstMaterial && FlightMaterial;
}

bool USpellGasSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (!IsReady())
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SpellGasRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

bool USpellGasSubsystem::MakeCloud(FCloud& Cloud, UMaterialInterface* Material)
{
	if (!EnsureScene())
	{
		return false;
	}
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->TranslucencySortPriority = 2;
	UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Material, Mesh);
	Mesh->SetMaterial(0, Own);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetVisibility(false);  // until its first frame is set
	Mesh->RegisterComponent();
	Cloud.Mesh = Mesh;
	Cloud.Material = Own;
	return true;
}

void USpellGasSubsystem::Drop(FCloud& Cloud)
{
	if (UStaticMeshComponent* Mesh = Cloud.Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	if (UPointLightComponent* Light = Cloud.Light.Get())
	{
		Light->DestroyComponent();
	}
	if (LiveTaken.IsValidIndex(Cloud.Slot))
	{
		LiveTaken[Cloud.Slot] = false;
	}
	Cloud.Slot = INDEX_NONE;
	Cloud.Live.Reset();
}

void USpellGasSubsystem::AddLight(FCloud& Cloud, float RadiusM)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.0f);
	Light->SetLightColor(FLinearColor(1.0f, 0.52f, 0.19f));
	Light->SetAttenuationRadius(1200.0f + 700.0f * RadiusM);
	Light->SetSourceRadius(35.0f * RadiusM);
	Light->SetCastShadows(true);
	Light->SetupAttachment(Holder->GetRootComponent());
	Light->RegisterComponent();
	Cloud.Light = Light;
}

void USpellGasSubsystem::FlingCinders(const FVector& Foot, float RadiusM, float PerMetre)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const int32 Room = GasMostCinders - static_cast<int32>(Cinders.size());
	const int32 Count = FMath::Min(Room, FMath::RoundToInt32(FMath::Clamp(PerMetre * RadiusM, 30.0f, 420.0f) * GSpellCinders.GetValueOnGameThread()));
	if (Source && Count > 0)
	{
		const FVector From = (Foot - Source->GetWorldOrigin()) * 0.01;
		spellcinders::Fling(Cinders, static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z), RadiusM, Count, Luck);
		Stats.Cinders += Count;
	}
}

void USpellGasSubsystem::Burst(const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level)
{
	BurstAs(Floor, RadiusM, Heart, Level, false);
}

bool USpellGasSubsystem::BurstBare(const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level)
{
	// One more would make the oldest vanish: a blast then burns in the old way.
	if (!EnsureScene() || Bursts.Num() >= GasMostBursts - 1)
	{
		return false;
	}
	BurstAs(Floor, RadiusM, Heart, Level, true);
	return true;
}

void USpellGasSubsystem::BurstAs(const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level, bool bBare)
{
	FCloud Cloud;
	// Off the ground a played one's middle is where it went off; on it, it sits on the ground.
	const double Lift = FMath::Max(0.0, Heart.Z - Floor.Z - 60.0 * static_cast<double>(RadiusM) / 4.5);
	const FVector Foot(Heart.X, Heart.Y, Floor.Z + Lift);
	if (!StartLive(Cloud, Floor, RadiusM, Heart, Level))
	{
		if (!MakeCloud(Cloud, BurstMaterial))
		{
			return;
		}
		Cloud.At = Foot;
	}
	Cloud.Size = FMath::Clamp(RadiusM, 0.5f, 12.0f) / spellgas::BurstReach;
	Cloud.Turn = Random.FRandRange(0.0f, 360.0f);
	Cloud.Clock = Random.FRandRange(0.0f, 50.0f);
	if (!bBare)
	{
		AddLight(Cloud, RadiusM);
		FlingCinders(Foot, RadiusM, 70.0f);
	}
	// The blast tears the tail of the ball that brought it to shreds, and is drawn over what is left.
	for (TPair<uint32, FCloud>& Flight : Flights)
	{
		Flight.Value.bBlown |= FVector::Dist(Flight.Value.At, Heart) < 150.0 * static_cast<double>(RadiusM);
	}
	if (UStaticMeshComponent* Mesh = Cloud.Mesh.Get())
	{
		Mesh->SetTranslucentSortPriority(3);
	}
	AddBurst(MoveTemp(Cloud));
	++Stats.Bursts;
}

void USpellGasSubsystem::Clap(const FVector& Foot, float RadiusM)
{
	if (Bursts.Num() >= GasMostBursts)
	{
		Drop(Bursts[0]);
		Bursts.RemoveAt(0);
	}
	FCloud Cloud;
	if (!MakeCloud(Cloud, BurstMaterial))
	{
		return;
	}
	Cloud.At = Foot;
	Cloud.Size = FMath::Clamp(RadiusM, 0.5f, 12.0f) / spellgas::BurstReach;
	Cloud.Turn = Random.FRandRange(0.0f, 360.0f);
	Cloud.Clock = Random.FRandRange(0.0f, 50.0f);
	Cloud.bElectric = true;
	// Crumbs of the ground it has melted.
	FlingCinders(Foot, RadiusM, 28.0f);
	Bursts.Add(MoveTemp(Cloud));
	++Stats.Bursts;
}

bool USpellGasSubsystem::TakeSlot(FCloud& Cloud, const FVector& Where, UMaterialInterface* Material, bool bLow)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const int32 Most = FMath::Clamp(GSpellLiveFires.GetValueOnGameThread(), 0, 4);
	if (!Source || !Source->GetSim() || !Material || Most == 0 || !FLiveGasFire::IsSupported() || !PC || !PC->PlayerCameraManager ||
		FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Where) > FMath::Max(0.0f, GSpellLiveMetres.GetValueOnGameThread()) * (bLow ? 200.0 : 100.0))
	{
		return false;
	}
	// Rifts and bursts have numbers of their own: a rift that stands for a minute must not leave the fireballs none.
	int32 Slot = INDEX_NONE;
	int32 Taken = 0;
	for (int32 I = 0; I < LiveTaken.Num(); ++I)
	{
		if (LiveLow[I] == bLow)
		{
			Taken += LiveTaken[I] ? 1 : 0;
			Slot = LiveTaken[I] || Slot != INDEX_NONE ? Slot : I;
		}
	}
	if (Taken >= (bLow ? FMath::Min(Most, GasMostRifts) : Most))
	{
		return false;
	}
	if (Slot == INDEX_NONE)
	{
		UTextureRenderTargetVolume* Look = nullptr;
		UTextureRenderTargetVolume* More = nullptr;
		if (!FLiveGasFire::MakeTargets(this, Look, More, bLow))
		{
			return false;
		}
		Slot = LiveTaken.Add(false);
		LiveLook.Add(Look);
		LiveMore.Add(More);
		LiveLow.Add(bLow);
	}
	if (!MakeCloud(Cloud, Material))
	{
		return false;
	}
	LiveTaken[Slot] = true;
	Cloud.Slot = Slot;
	if (UMaterialInstanceDynamic* Own = Cloud.Material.Get())
	{
		Own->SetTextureParameterValue(TEXT("LookCells"), LiveLook[Slot]);
		Own->SetTextureParameterValue(TEXT("MoreCells"), LiveMore[Slot]);
	}
	return true;
}

uint32 USpellGasSubsystem::Blow(const FVector& Floor, const FVector& Mouth, const FVector& Way, float ReachM, float HalfWideM, float SpeedMps, int32 Level)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	FCloud Cloud;
	if (!IsReady() || !Source || !TakeSlot(Cloud, Mouth, ColdMaterial))
	{
		return 0;
	}
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(ReachM, 1.0f, 14.0f);
	Cloud.At = FVector(Mouth.X, Mouth.Y, Floor.Z);
	FLiveGasBlast Blast;
	Blast.Mouth = FVector3f((Mouth - Cloud.At) * 0.01);
	Blast.Way = FVector3f(Way);
	Blast.HalfWide = HalfWideM;
	Blast.Speed = SpeedMps;
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Mouth) * 0.01 : FVector::ZeroVector;
	const uint32 Seed = static_cast<uint32>(Random.RandRange(1, 1 << 24));
	Cloud.Live = MakeShared<FLiveGasFire>(Blast, Cloud.Reach, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	Cloud.Number = ++LastBlow;
	AddBurst(MoveTemp(Cloud));
	++Stats.ColdBlasts;
	return LastBlow;
}

uint32 USpellGasSubsystem::OpenMaw(const FVector& Floor, float ReachM, int32 Level)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	FCloud Cloud;
	if (!IsReady() || !Source || !TakeSlot(Cloud, Floor, InkMaterial))
	{
		return 0;
	}
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(ReachM, 1.0f, 12.0f);
	Cloud.At = Floor;
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Floor) * 0.01 : FVector::ZeroVector;
	const uint32 Seed = static_cast<uint32>(Random.RandRange(1, 1 << 24));
	Cloud.Live = MakeShared<FLiveGasFire>(FLiveGasInk(), Cloud.Reach, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	Cloud.Number = ++LastBlow;
	AddBurst(MoveTemp(Cloud));
	++Stats.Maws;
	return LastBlow;
}

uint32 USpellGasSubsystem::Gloom(const FVector& Floor, const FVector& Heart, const FVector& Way, float ReachM, int32 Level)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	FCloud Cloud;
	if (!IsReady() || !Source || !TakeSlot(Cloud, Heart, GloomMaterial))
	{
		return 0;
	}
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(ReachM, 0.5f, 6.0f);
	Cloud.At = FVector(Heart.X, Heart.Y, FMath::Min(Floor.Z, Heart.Z));
	FLiveGasGloom Ink;
	Ink.HeartUp = static_cast<float>(Heart.Z - Cloud.At.Z) * 0.01f;
	Ink.Way = FVector3f(Way);
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Heart) * 0.01 : FVector::ZeroVector;
	const uint32 Seed = static_cast<uint32>(Random.RandRange(1, 1 << 24));
	Cloud.Live = MakeShared<FLiveGasFire>(Ink, Cloud.Reach, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	Cloud.Number = ++LastBlow;
	AddBurst(MoveTemp(Cloud));
	++Stats.Glooms;
	return LastBlow;
}

uint32 USpellGasSubsystem::Nova(const FVector& Floor, float ReachM, float SpeedMps, int32 Level)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	FCloud Cloud;
	if (!IsReady() || !Source || !TakeSlot(Cloud, Floor, NovaMaterial, true))
	{
		return 0;
	}
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(ReachM, 2.0f, 12.0f);
	Cloud.At = Floor;
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Floor) * 0.01 : FVector::ZeroVector;
	const uint32 Seed = static_cast<uint32>(Random.RandRange(1, 1 << 24));
	FLiveGasNova Cold;
	Cold.Speed = SpeedMps;
	Cloud.Live = MakeShared<FLiveGasFire>(Cold, Cloud.Reach, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	Cloud.Number = ++LastBlow;
	AddBurst(MoveTemp(Cloud));
	++Stats.Novas;
	return LastBlow;
}

void USpellGasSubsystem::AddBurst(FCloud&& Cloud)
{
	const int32 Oldest = Bursts.IndexOfByPredicate([](const FCloud& Other) { return !Other.Live || !Other.Live->IsMiasma(); });
	if (Bursts.Num() >= GasMostBursts && Oldest != INDEX_NONE)
	{
		Drop(Bursts[Oldest]);
		Bursts.RemoveAt(Oldest);
	}
	Bursts.Add(MoveTemp(Cloud));
}

uint32 USpellGasSubsystem::Flame(const FVector& Floor, const FVector& Mouth, FLiveGasFlame Flame, float ReachM, int32 Level)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	FCloud Cloud;
	if (!IsReady() || !Source)
	{
		return 0;
	}
	if (!TakeSlot(Cloud, Mouth, LiveMaterial))
	{
		// Far off, or the graphics card has enough to do: a burst that was worked out before, where most of its fire would be.
		const FVector Heart = Flame.bRing ? Floor + FVector(0.0, 0.0, 80.0) : Mouth + FVector(Flame.Way) * (45.0 * static_cast<double>(ReachM));
		Burst(FVector(Heart.X, Heart.Y, Floor.Z), Flame.bRing ? ReachM : 0.32f * ReachM, Heart, Level);
		return 0;
	}
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(ReachM, 1.0f, 12.0f);
	Cloud.At = FVector(Mouth.X, Mouth.Y, Floor.Z);
	Flame.Mouth = FVector3f((Mouth - Cloud.At) * 0.01);
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Mouth) * 0.01 : FVector::ZeroVector;
	const uint32 Seed = static_cast<uint32>(Random.RandRange(1, 1 << 24));
	Cloud.Live = MakeShared<FLiveGasFire>(Flame, Cloud.Reach, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	Cloud.Number = ++LastBlow;
	AddLight(Cloud, Cloud.Reach);
	FlingCinders(Flame.bRing ? Floor : Mouth + FVector(Flame.Way) * (55.0 * static_cast<double>(ReachM)), Flame.bRing ? ReachM : 0.4f * ReachM, Flame.bRing ? 60.0f : 45.0f);
	AddBurst(MoveTemp(Cloud));
	++Stats.Flames;
	return LastBlow;
}

float USpellGasSubsystem::GroundOf(const USimSubsystem& Source, const FCloud& Cloud, float X, float Y) const
{
	return Cloud.Level == 0 ? Source.GetSim()->map().heightAt(X, Y) : static_cast<float>((Cloud.At.Z - Source.GetWorldOrigin().Z) * 0.01);
}

uint32 USpellGasSubsystem::OpenRift(const FVector& Floor, float ReachM, float HoleM, int32 Level, uint32 Seed, const FLinearColor& Light)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	FCloud Cloud;
	if (!IsReady() || !Source || !TakeSlot(Cloud, Floor, MiasmaMaterial, true))
	{
		return 0;
	}
	Cloud.Glow = Light * 0.95f;
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(ReachM, 2.0f, 12.0f);
	Cloud.At = Floor;
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Floor) * 0.01 : FVector::ZeroVector;
	FLiveGasMiasma Miasma;
	Miasma.Hole = HoleM;
	Cloud.Live = MakeShared<FLiveGasFire>(Miasma, Cloud.Reach, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	Cloud.Number = ++LastBlow;
	AddBurst(MoveTemp(Cloud));
	++Stats.Rifts;
	return LastBlow;
}

bool USpellGasSubsystem::KeepRift(uint32 Number, float Open)
{
	for (FCloud& Cloud : Bursts)
	{
		if (Number != 0 && Cloud.Number == Number && Cloud.Live && Cloud.Live->IsMiasma())
		{
			Cloud.Live->SetOpen(Open);
			return true;
		}
	}
	return false;
}

void USpellGasSubsystem::ShutRift(uint32 Number)
{
	ShutMaw(Number);
}

bool USpellGasSubsystem::KeepMaw(uint32 Number, bool bOwn)
{
	for (FCloud& Cloud : Bursts)
	{
		if (Number != 0 && Cloud.Number == Number && Cloud.Live && Cloud.Live->IsInk())
		{
			Cloud.See = bOwn ? 1.0f : 0.0f;
			return true;
		}
	}
	return false;
}

void USpellGasSubsystem::ShutMaw(uint32 Number)
{
	for (FCloud& Cloud : Bursts)
	{
		if (Number != 0 && Cloud.Number == Number && Cloud.Live)
		{
			Cloud.Live->Shut();
		}
	}
}

void USpellGasSubsystem::MoveBlow(uint32 Number, const FVector& Mouth, bool bBlows)
{
	for (FCloud& Cloud : Bursts)
	{
		if (Number != 0 && Cloud.Number == Number && Cloud.Live)
		{
			Cloud.Live->MoveMouth(FVector3f((Mouth - Cloud.At) * 0.01), bBlows);
		}
	}
}

bool USpellGasSubsystem::StartLive(FCloud& Cloud, const FVector& Floor, float RadiusM, const FVector& Heart, int32 Level)
{
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Source || !TakeSlot(Cloud, Heart, LiveMaterial))
	{
		return false;
	}
	Cloud.Level = Level;
	Cloud.Reach = FMath::Clamp(RadiusM, 0.5f, 12.0f);
	// Its box stands on the ground, or hangs in the air when it goes off high up; where it goes off is that much over its foot.
	const FVector Foot(Heart.X, Heart.Y, FMath::Max(Floor.Z, Heart.Z - 120.0 * static_cast<double>(Cloud.Reach)));
	Cloud.At = Foot;
	const float Up = FMath::Clamp(static_cast<float>(Heart.Z - Foot.Z) * 0.01f, 0.1f * Cloud.Reach, 1.2f * Cloud.Reach);
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	const FVector Air = Wind ? Wind->GetVelocityAt(Foot) * 0.01 : FVector::ZeroVector;
	const uint32 Seed = static_cast<uint32>(Random.RandRange(1, 1 << 24));
	Cloud.Live = MakeShared<FLiveGasFire>(Cloud.Reach, Up, Seed, FVector2f(static_cast<float>(Air.X), static_cast<float>(Air.Y)), FVector3f(ToSun()));
	GatherSolids(Cloud, *Source);
	FillBox(Cloud, *Source, 0);
	Cloud.SolidsUpTo = 1;
	++Stats.LiveBursts;
	Stats.LiveSolids = FMath::Max(Stats.LiveSolids, static_cast<int32>(Cloud.Solids.size()));
	return true;
}

void USpellGasSubsystem::GatherSolids(FCloud& Cloud, const USimSubsystem& Source) const
{
	const FVector3f Foot((Cloud.At - Source.GetWorldOrigin()) * 0.01);
	const FVector3f About = GasAbout(*Cloud.Live, Foot);
	colony::fireBlocks(*Source.GetSim(), About.X, About.Y, About.Z, Cloud.Level, Cloud.Solids);
	Cloud.SolidsKey = colony::fireBlocksKey(*Source.GetSim(), About.X, About.Y, About.Z, Cloud.Level);
	// What is over its head, for its light to stay under.
	Cloud.Ceiling = 100.0f;
	for (const colony::FireBlock& Block : Cloud.Solids)
	{
		float X0 = Block.x[0], X1 = Block.x[0], Y0 = Block.y[0], Y1 = Block.y[0];
		for (int32 C = 1; C < Block.corners; ++C)
		{
			X0 = FMath::Min(X0, Block.x[static_cast<size_t>(C)]);
			X1 = FMath::Max(X1, Block.x[static_cast<size_t>(C)]);
			Y0 = FMath::Min(Y0, Block.y[static_cast<size_t>(C)]);
			Y1 = FMath::Max(Y1, Block.y[static_cast<size_t>(C)]);
		}
		if (Foot.X >= X0 && Foot.X <= X1 && Foot.Y >= Y0 && Foot.Y <= Y1 && Block.zMin > Foot.Z + 1.2f)
		{
			Cloud.Ceiling = FMath::Min(Cloud.Ceiling, Block.zMin - Foot.Z);
		}
	}
}

void USpellGasSubsystem::FillBox(FCloud& Cloud, const USimSubsystem& Source, int32 Stage) const
{
	constexpr int32 Net = 33;
	const FVector3f Foot((Cloud.At - Source.GetWorldOrigin()) * 0.01);
	const FLiveGasBox Box = Cloud.Live->BoxOf(Stage);
	const FVector3f Low = Foot + Box.Low;
	std::vector<float> Ground(static_cast<size_t>(Net * Net), Foot.Z);
	for (int32 Y = 0; Y < Net; ++Y)
	{
		for (int32 X = 0; X < Net; ++X)
		{
			const float Step = Box.Wide() / static_cast<float>(Net - 1);
			Ground[static_cast<size_t>(Y * Net + X)] = GroundOf(Source, Cloud, Low.X + Step * static_cast<float>(X), Low.Y + Step * static_cast<float>(Y));
		}
	}
	std::vector<uint8_t> Cells;
	if (Cloud.Live->IsLow())
	{
		// Its box follows the ground, and it has to know how that falls.
		const colony::FireGround About = colony::fireCellsOver(Cloud.Solids, Ground, Net, Low.X, Low.Y, Box.Cell, Box.Cells.X, Box.Cells.Z, Cells);
		Cloud.Live->SetGround(About.low - Foot.Z, About.span);
	}
	else
	{
		colony::fireCells(Cloud.Solids, Ground, Net, Low.X, Low.Y, Low.Z, Box.Cell, LiveGasPlan::Cells, Cells);
	}
	TArray<uint8> Solid;
	Solid.Append(Cells.data(), static_cast<int32>(Cells.size()));
	Cloud.Live->SetCells(Stage, MoveTemp(Solid));
}

void USpellGasSubsystem::GatherClimbers(FCloud& Cloud, float Delta, TArray<TPair<float, FLiveGasBody>>& Near) const
{
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	if (!Animals)
	{
		return;
	}
	TMap<uint32, FVector> Now;
	for (const TPair<uint32, TObjectPtr<ASimAnimalActor>>& Pair : Animals->GetAnimals())
	{
		const ASimAnimalActor* Animal = Pair.Value;
		if (!Animal || Animal->IsHidden() || FVector::Dist(Animal->GetActorLocation(), Cloud.At) > 80.0 * Cloud.Live->GetBox().Wide())
		{
			continue;
		}
		const USceneComponent* Drawn = Animal->GetPosed();
		if (!Drawn)
		{
			Drawn = Animal->GetBody();
		}
		if (!Drawn)
		{
			continue;
		}
		const FVector Middle = Drawn->Bounds.Origin;
		const FVector Half = Drawn->Bounds.BoxExtent;
		// Along its longest side: a beast lies along its back, one that rears up out of the ground stands. The box holds its
		// legs and arms too, so the body is a good deal thinner than that.
		const double Flat = FMath::Max(Half.X, Half.Y);
		const bool bUpright = Half.Z > Flat;
		const double Long = bUpright ? Half.Z : Flat;
		const double Fat = FMath::Clamp(0.45 * FMath::Min3(Half.X, Half.Y, Half.Z), 8.0, 150.0);
		const FVector Along = (bUpright ? FVector::UpVector : Animal->GetActorForwardVector()) * FMath::Max(Long - Fat, 0.0);
		FLiveGasBody Beast;
		Beast.A = FVector3f((Middle - Along - Cloud.At) * 0.01);
		Beast.B = FVector3f((Middle + Along - Cloud.At) * 0.01);
		Beast.Fat = static_cast<float>(Fat * 0.01);
		if (const FVector* Then = Cloud.Beasts.Find(Pair.Key); Then && Delta > 0.001f)
		{
			// Not faster than anything runs, however long the last frame was.
			Beast.Speed = FVector3f(((Middle - *Then) * 0.01 / static_cast<double>(Delta)).GetClampedToMaxSize(8.0));
		}
		Now.Add(Pair.Key, Middle);
		Near.Emplace(static_cast<float>(FVector::Dist(Middle, Cloud.At)) * 0.01f, Beast);
	}
	Cloud.Beasts = MoveTemp(Now);
}

bool USpellGasSubsystem::TickLive(FCloud& Cloud, const USimSubsystem& Source, float Delta, float Day)
{
	UStaticMeshComponent* Mesh = Cloud.Mesh.Get();
	UMaterialInstanceDynamic* Material = Cloud.Material.Get();
	if (!Mesh || !Material || !LiveLook.IsValidIndex(Cloud.Slot) || !LiveLook[Cloud.Slot] || !LiveMore[Cloud.Slot] || Cloud.Live->IsOver())
	{
		return false;
	}
	FLiveGasFire& Fire = *Cloud.Live;
	// The boxes it will grow into, one a frame and always before it needs them.
	for (int32 Stage = Cloud.SolidsUpTo; Stage < Fire.GetBoxes(); ++Stage)
	{
		FillBox(Cloud, Source, Stage);
		Cloud.SolidsUpTo = Stage + 1;
		if (LiveGasPlan::StageAt[Stage] > Fire.GetAge() + 0.15f)
		{
			break;
		}
	}
	// A door that opens, a window or a wall that breaks: it finds the way out.
	if (Fire.GetAge() >= Cloud.NextLook)
	{
		Cloud.NextLook = Fire.GetAge() + 0.1f;
		const FVector3f About = GasAbout(Fire, FVector3f((Cloud.At - Source.GetWorldOrigin()) * 0.01));
		if (colony::fireBlocksKey(*Source.GetSim(), About.X, About.Y, About.Z, Cloud.Level) != Cloud.SolidsKey)
		{
			GatherSolids(Cloud, Source);
			for (int32 Stage = Fire.GetBoxes() == 1 ? 0 : LiveGasPlan::StageOf(Fire.GetAge()); Stage < Cloud.SolidsUpTo; ++Stage)
			{
				FillBox(Cloud, Source, Stage);
			}
		}
	}
	// Whoever stands in it or runs through it, the nearest first: the gas goes round them and is dragged along.
	TArray<TPair<float, FLiveGasBody>> Near;
	if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
	{
		for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
		{
			const ASimPawnActor* Pawn = Pair.Value;
			if (!Pawn || Pawn->IsHidden())
			{
				continue;
			}
			FVector Low = Pawn->GetActorLocation();
			FVector High = Low + Pawn->GetActorUpVector() * (Pawn->GetActorScale3D().Z * 150.0);
			Low += Pawn->GetActorUpVector() * (Pawn->GetActorScale3D().Z * 30.0);
			if (FVector Lying; Pawn->GetRagdollPelvis(Lying))
			{
				Low = Lying - Pawn->GetActorForwardVector() * 30.0;
				High = Lying + Pawn->GetActorForwardVector() * 30.0;
			}
			const float Away = static_cast<float>(FVector::Dist(Low, Cloud.At)) * 0.01f;
			if (Away < (Fire.IsCold() ? 1.1f : 0.6f) * Fire.GetBox().Wide())
			{
				FLiveGasBody Body;
				Body.A = FVector3f((Low - Cloud.At) * 0.01);
				Body.B = FVector3f((High - Cloud.At) * 0.01);
				Body.Fat = 0.24f * static_cast<float>(Pawn->GetActorScale3D().Z);
				Body.Speed = FVector3f(Pawn->GetActorForwardVector() * (Pawn->GetGroundSpeed() * 0.01));
				Near.Emplace(Away, Body);
			}
		}
	}
	if (Fire.IsMiasma())
	{
		GatherClimbers(Cloud, Delta, Near);
	}
	if (Fire.IsLow())
	{
		// Its box follows the ground: how high they are over theirs.
		for (TPair<float, FLiveGasBody>& One : Near)
		{
			const FVector3f Foot((Cloud.At - Source.GetWorldOrigin()) * 0.01);
			const float Under = GroundOf(Source, Cloud, Foot.X + One.Value.A.X, Foot.Y + One.Value.A.Y) - Foot.Z;
			One.Value.A.Z -= Under;
			One.Value.B.Z -= Under;
		}
	}
	Near.Sort([](const TPair<float, FLiveGasBody>& A, const TPair<float, FLiveGasBody>& B) { return A.Key < B.Key; });
	TArray<FLiveGasBody> Bodies;
	for (int32 I = 0; I < FMath::Min(Near.Num(), FLiveGasFire::MostBodies); ++I)
	{
		Bodies.Add(Near[I].Value);
	}
	const int32 Before = Fire.GetSteps();
	const bool bShown = Fire.Advance(Delta, Bodies, *LiveLook[Cloud.Slot], *LiveMore[Cloud.Slot]);
	Stats.LiveSteps += Fire.GetSteps() - Before;
	Cloud.Clock += Delta;
	const float T = Fire.GetAge();
	const FLiveGasBox& Box = Fire.GetBox();
	const double Wide = static_cast<double>(Box.Wide());
	Mesh->SetWorldTransform(FTransform(FQuat::Identity, Cloud.At + (FVector(Box.Low) + FVector(0.5 * Wide)) * 100.0, FVector(Wide)));
	SetDaylight(*Material, FQuat::Identity);
	Material->SetVectorParameterValue(TEXT("Low"), FLinearColor(Box.Low.X, Box.Low.Y, Box.Low.Z));
	Material->SetScalarParameterValue(TEXT("Wide"), Box.Wide());
	if (Fire.IsGloom())
	{
		const FVector3f& Heart = Fire.GetHeart();
		Material->SetVectorParameterValue(TEXT("Heart"), FLinearColor(Heart.X, Heart.Y, Heart.Z));
		Material->SetScalarParameterValue(TEXT("Reach"), Fire.GetReach());
		Material->SetScalarParameterValue(TEXT("Age"), T);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.4f, 16.0f, 160.0f));
		Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(LiveGasPlan::Gloom::Lasts - 0.7f, LiveGasPlan::Gloom::Lasts, T));
		Mesh->SetVisibility(bShown);
		Stats.GloomFrames += bShown ? 1 : 0;
		return true;
	}
	if (Fire.IsNova())
	{
		const FLiveGasNova& Cold = Fire.GetNova();
		const float Tall = Cold.GroundSpan + Box.High() + 0.6f;
		const FVector Middle(0.0, 0.0, static_cast<double>(Box.Low.Z + Cold.GroundLow - 0.3f + 0.5f * Tall));
		Mesh->SetWorldTransform(FTransform(FQuat::Identity, Cloud.At + Middle * 100.0, FVector(Wide, Wide, static_cast<double>(Tall))));
		Material->SetScalarParameterValue(TEXT("High"), Box.High());
		Material->SetScalarParameterValue(TEXT("GroundLow"), Cold.GroundLow);
		Material->SetScalarParameterValue(TEXT("GroundSpan"), Cold.GroundSpan);
		Material->SetScalarParameterValue(TEXT("Front"), LiveGasPlan::Nova::FrontAt(T, Fire.GetReach(), Cold.Speed));
		Material->SetScalarParameterValue(TEXT("Runs"), LiveGasPlan::Nova::RushAt(T, Fire.GetReach(), Cold.Speed));
		Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Fire.GetSeed() % 61u));
		Material->SetScalarParameterValue(TEXT("Age"), T);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.4f, 16.0f, 160.0f));
		Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(LiveGasPlan::Nova::Lasts - 1.6f, LiveGasPlan::Nova::Lasts, T));
		Mesh->SetVisibility(bShown);
		Stats.NovaFrames += bShown ? 1 : 0;
		return true;
	}
	if (Fire.IsMiasma())
	{
		// As high as its ground is uneven and the vapour over it, from a little under the lowest (SpellArtMiasmaCode has the same).
		const FLiveGasMiasma& Rift = Fire.GetMiasma();
		const float Tall = Rift.GroundSpan + Box.High() + 0.6f;
		const FVector Middle(0.0, 0.0, static_cast<double>(Box.Low.Z + Rift.GroundLow - 0.3f + 0.5f * Tall));
		Mesh->SetWorldTransform(FTransform(FQuat::Identity, Cloud.At + Middle * 100.0, FVector(Wide, Wide, static_cast<double>(Tall))));
		Material->SetScalarParameterValue(TEXT("High"), Box.High());
		Material->SetScalarParameterValue(TEXT("GroundLow"), Rift.GroundLow);
		Material->SetScalarParameterValue(TEXT("GroundSpan"), Rift.GroundSpan);
		Material->SetVectorParameterValue(TEXT("Glow"), Cloud.Glow);
		Material->SetScalarParameterValue(TEXT("Throat"), Rift.Hole * Fire.GetOpen());
		Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Fire.GetSeed()));
		Material->SetScalarParameterValue(TEXT("Grain"), LiveGasPlan::Miasma::Grain);
		Material->SetScalarParameterValue(TEXT("Age"), T);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.4f, 16.0f, 160.0f));
		Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(0.6f * LiveGasPlan::Miasma::Shuts, LiveGasPlan::Miasma::Shuts, Fire.GetShutAge()));
		Mesh->SetVisibility(bShown);
		Stats.RiftFrames += bShown ? 1 : 0;
		return true;
	}
	if (Fire.IsInk())
	{
		Material->SetScalarParameterValue(TEXT("Grain"), LiveGasPlan::Ink::GrainOf(Fire.GetReach()));
		Material->SetScalarParameterValue(TEXT("Age"), T);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.4f, 16.0f, 160.0f));
		Material->SetScalarParameterValue(TEXT("See"), Cloud.See);
		Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(0.6f * LiveGasPlan::Ink::Shuts, LiveGasPlan::Ink::Shuts, Fire.GetShutAge()));
		Mesh->SetVisibility(bShown);
		Stats.MawFrames += bShown ? 1 : 0;
		return true;
	}
	if (Fire.IsCold())
	{
		const FVector3f Way = Fire.GetBlast().Way;
		Material->SetVectorParameterValue(TEXT("Blows"), FLinearColor(Way.X, Way.Y, Way.Z));
		Material->SetScalarParameterValue(TEXT("Gone"), LiveGasPlan::Cold::GoneAt(T));
		Material->SetScalarParameterValue(TEXT("Rush"), LiveGasPlan::Cold::RushAt(T));
		Material->SetScalarParameterValue(TEXT("Grain"), LiveGasPlan::Cold::GrainOf(Fire.GetReach()));
		Material->SetScalarParameterValue(TEXT("Age"), T);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.5f, 16.0f, 160.0f));
		Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(LiveGasPlan::Cold::Lasts - 1.4f, LiveGasPlan::Cold::Lasts, T));
		Mesh->SetVisibility(bShown);
		Stats.ColdFrames += bShown ? 1 : 0;
		return true;
	}
	if (Fire.IsFlame())
	{
		const FLiveGasFlame& Flame = Fire.GetFlame();
		const float Blows = Flame.bRing ? 0.35f : Flame.Seconds;
		// One box from first to last: round toward its sides, never square.
		Material->SetVectorParameterValue(TEXT("Veil"), FLinearColor(Box.Low.X + 0.5f * Box.Wide(), Box.Low.Y + 0.5f * Box.Wide(), 0.5f * Box.Wide()));
		Material->SetScalarParameterValue(TEXT("VeilTop"), Box.Low.Z + Box.Wide());
		Material->SetScalarParameterValue(TEXT("Grain"), LiveGasPlan::Flame::GrainOf(Fire.GetReach(), Flame.bRing));
		Material->SetScalarParameterValue(TEXT("Age"), T);
		Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.4f, 16.0f, 160.0f));
		Material->SetScalarParameterValue(TEXT("Sooty"), 0.12f + 0.75f * FMath::SmoothStep(0.15f, 1.3f, T));
		Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(LiveGasPlan::Flame::Lasts - 1.6f, LiveGasPlan::Flame::Lasts, T));
		Mesh->SetVisibility(bShown);
		Stats.FlameFrames += bShown ? 1 : 0;
		if (UPointLightComponent* Light = Cloud.Light.Get())
		{
			// In the thick of its flames, gone with them; a ring's stands over whoever it bursts from.
			const float Glow = LiveGasPlan::Flame::FlameAt(T, Blows, Flame.bRing) * (1.0f + 0.13f * FMath::PerlinNoise1D(Cloud.Clock * 13.0f));
			const float ReachCm = Cloud.Reach * 100.0f;
			const double Along = static_cast<double>(ReachCm) * static_cast<double>(FMath::Min(0.45f, 0.12f + T));
			Light->SetWorldLocation(Flame.bRing ? Cloud.At + FVector(0.0, 0.0, 250.0) : Cloud.At + FVector(Fire.GetBlast().Mouth) * 100.0 + FVector(Flame.Way) * Along + FVector(0.0, 0.0, 30.0));
			Light->SetIntensity((Flame.bRing ? 0.60f : 0.22f) * ReachCm * ReachCm * Glow * Day);
			Light->SetVisibility(Glow > 0.001f);
		}
		return true;
	}
	// Smoothly wider, whatever the box does: nothing drawn may jump when it grows.
	const LiveGasPlan::FVeil Veil = LiveGasPlan::VeilAt(T, Fire.GetReach(), Fire.GetWind().X, Fire.GetWind().Y);
	Material->SetVectorParameterValue(TEXT("Veil"), FLinearColor(Veil.MidX, Veil.MidY, Veil.Rim));
	Material->SetScalarParameterValue(TEXT("VeilTop"), Veil.Top);
	Material->SetScalarParameterValue(TEXT("Grain"), LiveGasPlan::GrainOf(Fire.GetReach()));
	Material->SetScalarParameterValue(TEXT("Age"), T);
	Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread() * 1.2f, 16.0f, 160.0f));
	// The skin of a fuel fire cools to black soot in patches, more of it as it ages.
	const float Sooty = T < 0.12f ? T : T < 0.45f ? FMath::Lerp(0.12f, 0.6f, (T - 0.12f) / 0.33f) : FMath::Min(1.0f, FMath::Lerp(0.6f, 1.0f, (T - 0.45f) / 0.75f));
	Material->SetScalarParameterValue(TEXT("Sooty"), Sooty);
	Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(GasLiveFades, LiveGasPlan::Lasts, T));
	Mesh->SetVisibility(bShown);
	Stats.LiveFrames += bShown ? 1 : 0;
	++Stats.BurstFrames;
	if (T < GasBurstFades)
	{
		const FVector3f Foot((Cloud.At - Source.GetWorldOrigin()) * 0.01);
		const float Ball = Cloud.Reach * FMath::Min(0.75f, 0.25f + 5.0f * T);
		Veils.push_back({Foot.X, Foot.Y, Foot.Z + FMath::Min(0.35f * Cloud.Reach + 1.2f * T, 0.5f * Cloud.Ceiling), Ball, FMath::Min(0.7f * Ball, 0.6f * Cloud.Ceiling)});
	}
	if (UPointLightComponent* Light = Cloud.Light.Get())
	{
		// As bright as its flames, gone with them; it goes up as the ball does, but never through a roof.
		const float Flame = LiveGasPlan::FlameAt(T);
		const float Flicker = 1.0f + 0.13f * FMath::PerlinNoise1D(Cloud.Clock * 13.0f);
		const float Up = FMath::Min(Cloud.Reach * FMath::Lerp(0.2f, 1.0f, FMath::Min(T, 1.0f)), 0.75f * Cloud.Ceiling);
		const float ReachCm = Cloud.Reach * 100.0f;
		Light->SetWorldLocation(Cloud.At + FVector(0.0, 0.0, static_cast<double>(Up) * 100.0));
		Light->SetLightColor(FMath::Lerp(FLinearColor(1.0f, 0.76f, 0.46f), FLinearColor(1.0f, 0.46f, 0.15f), FMath::Min(T / 0.5f, 1.0f)));
		Light->SetIntensity(0.95f * ReachCm * ReachCm * Flame * Flicker * Day);
		Light->SetVisibility(Flame > 0.001f);
	}
	return true;
}

void USpellGasSubsystem::Fly(uint32 Key, const FVector& At, const FVector& Going, float BallCm, float Power, float FlownSeconds, bool bOwnTime)
{
	FCloud* Cloud = Flights.Find(Key);
	if (!Cloud)
	{
		FCloud Fresh;
		if (!MakeCloud(Fresh, FlightMaterial))
		{
			return;
		}
		Fresh.Clock = static_cast<float>(Key % 7u) * 0.31f;
		Cloud = &Flights.Add(Key, MoveTemp(Fresh));
	}
	Cloud->At = At;
	Cloud->Going = Going;
	// In flight the wind feeds it: it flares up to well over the size it had in the hand, and gets there big and white-hot.
	const float Flare = 1.0f + 0.7f * FMath::SmoothStep(0.15f, 0.9f, FlownSeconds);
	Cloud->Size = FMath::Max(BallCm * 0.0105f * Flare, 0.03f) / spellgas::FlightBall;
	Cloud->Power = Power;
	Cloud->Flown = FlownSeconds;
	Cloud->Seen = GFrameCounter;
	Cloud->bOwnTime = bOwnTime;
}

void USpellGasSubsystem::SetFrame(UMaterialInstanceDynamic& Material, float Frame, int32 Frames, const FIntVector& Tiles, bool bRound)
{
	const int32 Now = FMath::Clamp(FMath::FloorToInt32(Frame), 0, Frames - 1);
	const int32 Next = bRound ? (Now + 1) % Frames : FMath::Min(Now + 1, Frames - 1);
	const auto Corner = [&Tiles](int32 Index)
	{
		return FLinearColor(static_cast<float>(Index % Tiles.X) / static_cast<float>(Tiles.X), static_cast<float>((Index / Tiles.X) % Tiles.Y) / static_cast<float>(Tiles.Y),
			static_cast<float>(Index / (Tiles.X * Tiles.Y)) / static_cast<float>(Tiles.Z), 0.0f);
	};
	Material.SetVectorParameterValue(TEXT("TileA"), Corner(Now));
	Material.SetVectorParameterValue(TEXT("TileB"), Corner(Next));
	Material.SetScalarParameterValue(TEXT("Mix"), FMath::Clamp(Frame - static_cast<float>(Now), 0.0f, 1.0f));
	Material.SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GSpellGasSteps.GetValueOnGameThread(), 12.0f, 100.0f));
}

FVector USpellGasSubsystem::ToSun() const
{
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const UDirectionalLightComponent* Sun = Sky ? Sky->GetSun() : nullptr;
	return Sun && Sun->IsVisible() ? -Sun->GetForwardVector() : FVector::UpVector;
}

void USpellGasSubsystem::SetDaylight(UMaterialInstanceDynamic& Material, const FQuat& Box) const
{
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const UDirectionalLightComponent* Sun = Sky ? Sky->GetSun() : nullptr;
	FLinearColor Direct(0.0f, 0.0f, 0.0f);
	const float White = 1.2f * FMath::Pow(2.0f, Sky ? Sky->GetExposure() : 9.0f);
	if (Sun && Sun->IsVisible())
	{
		// A white wall in that sun, as a share of what the screen shows as white.
		const float Share = FMath::Min(Sun->Intensity / UE_PI / FMath::Max(White, 0.0001f), 6.0f);
		Direct = Sun->GetLightColor() * Share;
	}
	const FLinearColor Around(0.030f + 0.17f * Direct.R, 0.034f + 0.20f * Direct.G, 0.042f + 0.27f * Direct.B);
	const FVector Local = Box.UnrotateVector(ToSun());
	Material.SetVectorParameterValue(TEXT("Sun"), FLinearColor(static_cast<float>(Local.X), static_cast<float>(Local.Y), static_cast<float>(Local.Z)));
	Material.SetVectorParameterValue(TEXT("SunLight"), Direct);
	Material.SetVectorParameterValue(TEXT("SkyLight"), Around);
}

void USpellGasSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = GetWorld()->GetSubsystem<USimSubsystem>();
	if (!Source || !Source->GetSim() || (Bursts.IsEmpty() && Flights.IsEmpty() && Cinders.empty() && !bCindersUp))
	{
		return;
	}
	const float Delta = Source->GetSpeed() == 0 ? 0.0f : DeltaTime;
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	// By day the eye is set higher and the light still shows close by.
	const float Day = FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
	Veils.clear();
	for (int32 I = Bursts.Num() - 1; I >= 0; --I)
	{
		FCloud& Cloud = Bursts[I];
		if (Cloud.Live)
		{
			if (!TickLive(Cloud, *Source, Rim3DSlowTime::EffectSeconds(GetWorld(), Cloud.Live->GetAge(), Delta), Day))
			{
				Drop(Cloud);
				Bursts.RemoveAt(I);
			}
			continue;
		}
		UStaticMeshComponent* Mesh = Cloud.Mesh.Get();
		UMaterialInstanceDynamic* Material = Cloud.Material.Get();
		// Twice as big rises only so much slower: a small one is over sooner.
		const float Pace = 1.0f / FMath::Sqrt(FMath::Max(Cloud.Size, 0.05f));
		const bool bFirst = Cloud.Age == 0.0f;
		const float Lasts = Cloud.bElectric ? GasClapSeconds : GasBurstSeconds;
		if (!Mesh || !Material || Cloud.Age * (Cloud.bElectric ? 1.0f : Pace) > Lasts)
		{
			Drop(Cloud);
			Bursts.RemoveAt(I);
			continue;
		}
		// Whatever the frame rate, its first moment is on the screen.
		const float BurstDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Cloud.Age, Delta);
		Cloud.Age += bFirst ? FMath::Max(FMath::Min(BurstDelta, 0.03f), 0.001f) : BurstDelta;
		Cloud.Clock += BurstDelta;
		const float T = Cloud.bElectric ? 0.42f + Cloud.Age * 0.9f : Cloud.Age * Pace;
		const float Half = spellgas::BurstHalf(T);
		const float Tall = spellgas::BurstTall(T);
		const FQuat Box(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(Cloud.Turn)));
		Mesh->SetWorldTransform(FTransform(Box, Cloud.At + FVector(0.0, 0.0, 50.0 * static_cast<double>(Tall * Cloud.Size)),
			FVector(2.0 * static_cast<double>(Half), 2.0 * static_cast<double>(Half), static_cast<double>(Tall)) * static_cast<double>(Cloud.Size)));
		SetFrame(*Material, spellgas::BurstFrame(T), spellgas::BurstFrames, FIntVector(spellgas::BurstTiles.X, spellgas::BurstTiles.Y, spellgas::BurstTiles.Z), false);
		SetDaylight(*Material, Box);
		Material->SetVectorParameterValue(TEXT("Box"), FLinearColor(Half, Half, Tall));
		Material->SetScalarParameterValue(TEXT("Clock"), FMath::Fmod(Cloud.Clock, 600.0f));
		Material->SetScalarParameterValue(TEXT("Ground"), 1.0f);
		Material->SetScalarParameterValue(TEXT("Sooty"), Cloud.bElectric ? 0.0f : spellgas::BurstSooty(T));
		if (!Cloud.bElectric && T < GasBurstFades)
		{
			// Its cinders are hidden by it as anything behind it is.
			const FVector Foot = (Cloud.At - Source->GetWorldOrigin()) * 0.01;
			Veils.push_back({static_cast<float>(Foot.X), static_cast<float>(Foot.Y), static_cast<float>(Foot.Z) + 0.45f * Tall * Cloud.Size,
				0.70f * Half * Cloud.Size, 0.42f * Tall * Cloud.Size});
		}
		if (Cloud.bElectric)
		{
			// Plasma is gone in a blink; what it leaves is steam and dust, pale.
			Material->SetScalarParameterValue(TEXT("Electric"), 1.0f);
			Material->SetScalarParameterValue(TEXT("Hot"), 1.9f * FMath::Exp(-Cloud.Age * 4.5f));
			Material->SetScalarParameterValue(TEXT("Bright"), 16.0f);
			Material->SetVectorParameterValue(TEXT("Smoke"), FLinearColor(0.40f, 0.39f, 0.37f));
			Material->SetScalarParameterValue(TEXT("Fade"), 0.75f * FMath::Square(FMath::Clamp(1.0f - Cloud.Age / GasClapSeconds, 0.0f, 1.0f)) + 0.25f * FMath::Clamp(1.0f - Cloud.Age * 5.0f, 0.0f, 1.0f));
		}
		else
		{
			Material->SetScalarParameterValue(TEXT("Fade"), 1.0f - FMath::SmoothStep(GasBurstFades, GasBurstSeconds, T));
		}
		Mesh->SetVisibility(true);
		++Stats.BurstFrames;
		if (UPointLightComponent* Light = Cloud.Light.Get())
		{
			// As bright as that much flame, gone with it; higher as the ball rises.
			const float Reach = Cloud.Size * spellgas::BurstReach * 100.0f;
			const float Flame = (1.0f - FMath::SmoothStep(0.5f, 2.9f, T)) * (0.65f + 1.5f * FMath::Exp(-T * 5.0f));
			const float Flicker = 1.0f + 0.13f * FMath::PerlinNoise1D(Cloud.Clock * 13.0f);
			Light->SetWorldLocation(Cloud.At + FVector(0.0, 0.0, static_cast<double>(Cloud.Size) * (90.0 + 260.0 * static_cast<double>(FMath::Min(T, 2.3f)))));
			Light->SetIntensity(0.34f * Reach * Reach * Flame * Flicker * Day);
			Light->SetVisibility(Flame > 0.001f);
		}
	}
	for (auto It = Flights.CreateIterator(); It; ++It)
	{
		FCloud& Cloud = It.Value();
		UStaticMeshComponent* Mesh = Cloud.Mesh.Get();
		UMaterialInstanceDynamic* Material = Cloud.Material.Get();
		const bool bFlies = Cloud.Seen + 1 >= GFrameCounter;
		// (its thrower's own time while all else stands still: Cloud.bOwnTime)
		const float FlightDelta = Cloud.bOwnTime && Rim3DSlowTime::IsStopped(GetWorld()) ? (bFlies ? Rim3DSlowTime::OwnSeconds(GetWorld(), Delta) : Rim3DSlowTime::EffectSeconds(GetWorld(), Cloud.Gone, Delta)) : Delta;
		Cloud.Gone = bFlies ? 0.0f : Cloud.Gone + FlightDelta * (Cloud.bBlown ? 5.0f : 1.0f);
		if (!Mesh || !Material || Cloud.Gone > GasTailSeconds)
		{
			Drop(Cloud);
			It.RemoveCurrent();
			continue;
		}
		Cloud.Clock += FlightDelta * (bFlies ? 1.0f : 0.35f);
		const float Speed = FMath::Max(static_cast<float>(Cloud.Going.Size()) * 0.01f, 4.0f);
		const FVector Ahead = Cloud.Going.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		// The tail lies along the way it came: straight behind, and lower by the square of how far behind, as it fell all the while.
		const FVector Down = FVector::DownVector - Ahead * FVector::DotProduct(FVector::DownVector, Ahead);
		const float Falls = static_cast<float>(Down.Size());
		const FQuat Box = Falls > 0.02f ? FRotationMatrix::MakeFromZX(Ahead, Down / static_cast<double>(Falls)).ToQuat() : FRotationMatrix::MakeFromZ(Ahead).ToQuat();
		const float Bend = Falls > 0.02f ? 0.5f * 9.81f * Falls * Cloud.Size / FMath::Square(Speed) : 0.0f;
		const float Tall = spellgas::FlightTall;
		const float Head = Tall - spellgas::FlightAhead;
		const float Reach = FMath::Min3(Head, 0.75f * Cloud.Flown * Speed / Cloud.Size + 0.8f, Bend > 0.0001f ? FMath::Sqrt(GasMostBend / Bend) : Head);
		const float Thins = Cloud.Gone / GasTailSeconds;
		const float Half = spellgas::FlightHalf * (1.0f + 0.45f * Thins);
		const float BoxHalf = Half + Bend * Reach * Reach;
		Mesh->SetWorldTransform(FTransform(Box, Cloud.At + Ahead * (static_cast<double>((0.5f * Tall - Head) * Cloud.Size) * 100.0),
			FVector(2.0 * static_cast<double>(BoxHalf), 2.0 * static_cast<double>(BoxHalf), static_cast<double>(Tall)) * static_cast<double>(Cloud.Size)));
		SetFrame(*Material, FMath::Fmod(Cloud.Clock * spellgas::FlightRate, static_cast<float>(spellgas::FlightFrames)), spellgas::FlightFrames,
			FIntVector(spellgas::FlightTiles.X, spellgas::FlightTiles.Y, spellgas::FlightTiles.Z), true);
		SetDaylight(*Material, Box);
		Material->SetVectorParameterValue(TEXT("Box"), FLinearColor(BoxHalf, Half, Tall));
		Material->SetVectorParameterValue(TEXT("Bend"), FLinearColor(Bend, 0.0f, Head));
		Material->SetScalarParameterValue(TEXT("Reach"), Reach);
		Material->SetScalarParameterValue(TEXT("Clock"), FMath::Fmod(Cloud.Clock, 600.0f));
		Material->SetScalarParameterValue(TEXT("Hot"), (1.12f + 0.16f * Cloud.Power) * FMath::Exp(-Cloud.Gone * 7.0f));
		Material->SetScalarParameterValue(TEXT("Bright"), 7.0f);
		Material->SetScalarParameterValue(TEXT("Fade"), FMath::Square(FMath::Max(0.0f, 1.0f - Thins)));
		Mesh->SetVisibility(true);
		Stats.FlightFrames += bFlies ? 1 : 0;
		if (bFlies && static_cast<int32>(Cinders.size()) < GasMostCinders)
		{
			// The wind tears crumbs off it all the way.
			ShedOwed = FMath::Min(ShedOwed + FlightDelta * (12.0f + 55.0f * Cloud.Power) * GSpellCinders.GetValueOnGameThread(), 12.0f);
			const FVector Middle = (Cloud.At - Source->GetWorldOrigin()) * 0.01;
			const FVector3f Pace(Cloud.Going * 0.01);
			for (; ShedOwed >= 1.0f; ShedOwed -= 1.0f)
			{
				Cinders.push_back(spellcinders::Shed(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), static_cast<float>(Middle.Z), Pace.X, Pace.Y, Pace.Z,
					Cloud.Size * spellgas::FlightBall * 0.7f, Luck));
				++Stats.Cinders;
			}
		}
	}
	DrawCinders(*Source, Delta);
}

void USpellGasSubsystem::DrawCinders(const USimSubsystem& Source, float Delta)
{
	const colony::Sim* Sim = Source.GetSim();
	if (Sim && Delta > 0.0f && !Cinders.empty())
	{
		// Bits of a fortieth of a second at most, or the fast ones hop through what they should bounce off.
		const int32 Bits = FMath::Clamp(FMath::CeilToInt32(Delta * 40.0f), 1, 8);
		const colony::Map& Map = Sim->map();
		const auto Ground = [&Map](float X, float Y) { return Map.heightAt(X, Y); };
		// Walls and shut doors, and the roof over a room: whatever is tall enough to stop a body stops a crumb.
		const auto Solid = [&Map](float X, float Y, float Z)
		{
			const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
			if (!Map.inBounds(Cell))
			{
				return false;
			}
			const float Over = Z - Map.groundHeight(Cell);
			return (Map.obstacleDm(Cell) == colony::kObstacleTallDm && Over < colony::Map::kLevelHeightM) ||
				(Map.roof(Cell) != colony::Roof::None && FMath::Abs(Over - colony::Map::kLevelHeightM) < 0.35f);
		};
		for (int32 I = 0; I < Bits; ++I)
		{
			spellcinders::Step(Cinders, FMath::Min(Delta, 0.2f) / static_cast<float>(Bits), Ground, Solid);
		}
	}
	if (Cinders.empty() || !CinderMaterial || !EnsureScene())
	{
		if (CinderMesh && bCindersUp)
		{
			CinderMesh->SetVisibility(false);
		}
		bCindersUp = false;
		return;
	}
	if (!CinderMesh)
	{
		CinderMesh = NewObject<UProceduralMeshComponent>(Holder);
		CinderMesh->bUseAsyncCooking = false;
		CinderMesh->SetMobility(EComponentMobility::Movable);
		CinderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CinderMesh->SetCanEverAffectNavigation(false);
		CinderMesh->SetCastShadow(false);
		CinderMesh->bReceivesDecals = false;
		CinderMesh->bVisibleInRayTracing = false;
		CinderMesh->bAffectDistanceFieldLighting = false;
		CinderMesh->TranslucencySortPriority = 4;
		CinderMesh->SetMaterial(0, CinderMaterial);
		CinderMesh->SetupAttachment(Holder->GetRootComponent());
		CinderMesh->SetUsingAbsoluteLocation(true);
		CinderMesh->RegisterComponent();
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Origin = Source.GetWorldOrigin();
	const FVector Middle = Origin + FVector(Cinders[0].X, Cinders[0].Y, Cinders[0].Z) * 100.0;
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Middle + FVector(-1000.0, 0.0, 300.0);
	// Always the same number of cards, the unused ones folded up: the mesh is made once and only its corners move after that.
	TArray<FVector> Corners;
	TArray<FVector2D> Places;
	TArray<FVector2D> Shares;
	Corners.Reserve(GasMostCinders * 4);
	Places.Reserve(GasMostCinders * 4);
	Shares.Reserve(GasMostCinders * 4);
	const FVector3f From((Eye - Origin) * 0.01);
	for (int32 I = 0; I < GasMostCinders; ++I)
	{
		FVector At = FVector::ZeroVector;
		FVector Long = FVector::ZeroVector;
		FVector Wide = FVector::ZeroVector;
		FVector2D Share(0.0, 0.0);
		if (I < static_cast<int32>(Cinders.size()))
		{
			const spellcinders::Cinder& C = Cinders[static_cast<size_t>(I)];
			At = Origin + FVector(C.X, C.Y, C.Z) * 100.0 - Middle;
			const FVector Look = At + Middle - Eye;
			const double Far = Look.Size();
			// Never thinner than about a pixel and a half; drawn wider than it is, it is that much fainter.
			const double Own = static_cast<double>(C.Size) * 100.0;
			const double Half = FMath::Max(Own, Far * 0.0011);
			const FVector Sight = Look / FMath::Max(Far, 1.0);
			const FVector Speed = C.bLies ? FVector::ZeroVector : FVector(C.VX, C.VY, C.VZ) * 100.0;
			const FVector Across = Speed - Sight * FVector::DotProduct(Speed, Sight);
			const FVector Way = Across.GetSafeNormal(1.0, FVector::CrossProduct(Sight, FVector::RightVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
			Long = Way * (Half * 2.2 + Across.Size() * static_cast<double>(GasShutter) * 0.5);
			Wide = FVector::CrossProduct(Sight, Way) * (Half * 2.2);
			float Shown = spellcinders::Shows(C);
			for (const spellcinders::Veil& Veil : Veils)
			{
				Shown *= spellcinders::Past(C, Veil, From.X, From.Y, From.Z);
			}
			Share = FVector2D(static_cast<double>(C.Heat), FMath::Clamp(Own / Half, 0.25, 1.0) * static_cast<double>(Shown));
		}
		Corners.Add(At - Long - Wide);
		Corners.Add(At - Long + Wide);
		Corners.Add(At + Long + Wide);
		Corners.Add(At + Long - Wide);
		Places.Append({FVector2D(-1.0, -1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, 1.0), FVector2D(1.0, -1.0)});
		Shares.Append({Share, Share, Share, Share});
	}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Corners.Num());
	const TArray<FVector2D> None;
	const TArray<FProcMeshTangent> NoTangents;
	CinderMesh->SetWorldLocation(Middle);
	if (CinderMesh->GetNumSections() > 0)
	{
		CinderMesh->UpdateMeshSection(0, Corners, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents);
	}
	else
	{
		TArray<int32> Triangles;
		Triangles.Reserve(GasMostCinders * 6);
		for (int32 I = 0; I < GasMostCinders; ++I)
		{
			const int32 K = I * 4;
			Triangles.Append({K, K + 1, K + 2, K, K + 2, K + 3});
		}
		CinderMesh->CreateMeshSection(0, Corners, Triangles, Normals, Places, Shares, None, None, TArray<FColor>(), NoTangents, false);
	}
	CinderMesh->SetVisibility(true);
	bCindersUp = true;
}
