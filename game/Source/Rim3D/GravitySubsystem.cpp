#include "GravitySubsystem.h"

#include <algorithm>

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	TAutoConsoleVariable<float> GGravitySteps(
		TEXT("Gravity.Steps"), 90.0f, TEXT("Steps the light takes round a singularity (40 rough, 90 as made, 160 at most)."), ECVF_Default);
	TAutoConsoleVariable<int32> GGravityFlex(
		TEXT("Gravity.Flex"), 3000, TEXT("Most boards, stones and posts that lean to a singularity at once (0: buildings stand stiff)."), ECVF_Default);

	constexpr float GravityBall = 6.0f;      // metres round it the light is bent in; the look eases off to nothing there
	constexpr float GravityWeight = 0.212f;  // so big the black is 2 x GravityWell::core wide
	constexpr float GravitySeed = 0.075f;    // the one in the hands, times the real one
	constexpr float GravityShutLead = 0.5f; // Spell_WellShut: seconds of drawing together before its crack
	constexpr uint64 GravityHum = 0x47520000ull;
	constexpr double GravityFar = 40000.0;   // cm: past it nothing bends that anybody could see

	/** Seconds since it opened, between the sim's steps. */
	float GravitySeconds(const colony::GravityWell& Well, float Alpha)
	{
		return FMath::Max(0.0f, static_cast<float>(Well.age) - 1.0f + Alpha) / colony::gravity::kStepsASecond;
	}
}

bool UGravitySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGravitySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGravitySubsystem, STATGROUP_Tickables);
}

void UGravitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UGravitySubsystem::OnSimEvent);
	}
}

void UGravitySubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Super::Deinitialize();
}

void UGravitySubsystem::Drop(FLook& Look)
{
	if (UStaticMeshComponent* Mesh = Look.Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	if (UPointLightComponent* Light = Look.Light.Get())
	{
		Light->DestroyComponent();
	}
}

void UGravitySubsystem::Forget()
{
	for (TPair<uint32, FLook>& Pair : Looks)
	{
		Drop(Pair.Value);
	}
	for (TPair<uint32, FLook>& Pair : Seeds)
	{
		Drop(Pair.Value);
	}
	Looks.Reset();
	Seeds.Reset();
	Sprung.Reset();
	Before.Reset();
	ShutHeard.Reset();
	Flex.PutBack();
}

bool UGravitySubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		WellMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::SingularityMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!WellMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step singularity-art): a singularity pulls but can't be seen"), SpellFxData::SingularityMaterial);
		}
	}
	return Cube && WellMaterial;
}

bool UGravitySubsystem::EnsureScene()
{
	IsReady();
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
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("GravityRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

FVector UGravitySubsystem::AirAt(const colony::Sim& Sim, double X, double Y, double Z)
{
	const colony::GravityPull Pull = Sim.gravity().pullAt(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z));
	const float Size = Pull.size();
	if (Size < 0.05f)
	{
		return FVector::ZeroVector;
	}
	// The wind that presses as hard on a wall (GravityRules::load), but never a hurricane: smoke still has to be seen going in.
	const float Speed = FMath::Min(FMath::Sqrt(2.0f * Sim.gravity().rules().load * Size / 1.2f), 34.0f) * FMath::Min(1.0f, Size / 2.0f);
	return FVector(Pull.x, Pull.y, Pull.z) * static_cast<double>(Speed / Size);
}

void UGravitySubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim() || !Event.def.valid() || Source->GetSim()->defs().get(Event.def).text("kind", "") != "Singularity")
	{
		return;
	}
	const bool bOpen = Event.message == "open";
	if (!bOpen && Event.message != "shut")
	{
		return;  // the hands: USpellSubsystem
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	const FVector Ground = Source->SimToWorld(Event.x, Event.y, Event.cell.level);
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	bOpen ? ++Stats.Opened : ++Stats.Shut;
	if (Blast)
	{
		if (bOpen)
		{
			// The air falls in on it: the ring runs inwards.
			Blast->AddHazeRing(At, 620.0f, 40.0f, 0.42f, 0.55f);
		}
		else
		{
			// All it held flies out, and the air with it.
			Blast->AddHazeRing(At, 30.0f, 900.0f, 0.36f, 0.85f);
			Blast->AddHazeRing(At, 20.0f, 520.0f, 0.26f, 0.60f);
			const EImpactDust Dust = UBlastFxSubsystem::DustOf(*Source, Event.x, Event.y, Event.cell.level);
			Blast->AddSlamImpact(Ground, FVector::DownVector, 1.1f, Dust);
		}
	}
	USoundSubsystem* Sounds = bOpen ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;  // the shutting: Tick, it begins earlier
	if (Sounds)
	{
		Sounds->PlayCue(TEXT("Spell_WellOpen"), At);
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (UShooterFeelSubsystem* Feel = PC && PC->PlayerCameraManager ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
	{
		const float Away = static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At)) * 0.01f;
		const float Near = FMath::Clamp(1.0f - Away / 45.0f, 0.0f, 1.0f);
		if (Near > 0.0f)
		{
			Feel->AddShake((bOpen ? 0.45f : 0.95f) * Near, bOpen ? 0.5f : 0.7f, bOpen ? 8.0f : 14.0f);
		}
	}
}

void UGravitySubsystem::DrawLook(FLook& Look, const FVector& At, float Unit, float Strong, float Seconds, float Spin, float Seed, float Dusty, float Candela, float Heat)
{
	UStaticMeshComponent* Mesh = Look.Mesh.Get();
	if (!Mesh)
	{
		Mesh = NewObject<UStaticMeshComponent>(Holder);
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
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(WellMaterial, Mesh);
		Mesh->SetMaterial(0, Own);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		Look.Mesh = Mesh;
		Look.Material = Own;
	}
	UPointLightComponent* Light = Look.Light.Get();
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(1.0f, 0.62f, 0.32f));
		Light->SetAttenuationRadius(1600.0f * FMath::Max(Unit, 0.2f));
		Light->SetSourceRadius(70.0f * Unit);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Look.Light = Light;
	}
	const double Side = 2.0 * static_cast<double>(GravityBall * Unit);
	Mesh->SetWorldTransform(FTransform(FQuat::Identity, At, FVector(Side)));
	Mesh->SetVisibility(Strong > 0.001f);
	UMaterialInstanceDynamic* Material = Look.Material.Get();
	if (!Material)
	{
		return;
	}
	if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Gas->SetDaylight(*Material, FQuat::Identity);
	}
	// What goes round it leans, and the lean goes round slowly.
	Material->SetVectorParameterValue(TEXT("Axis"), FLinearColor(0.30f * FMath::Cos(Seconds * 0.35f + 0.8f), 0.30f * FMath::Sin(Seconds * 0.35f + 0.8f), 1.0f));
	Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(static_cast<float>(Side), static_cast<float>(Side), static_cast<float>(Side)));
	Material->SetScalarParameterValue(TEXT("Unit"), Unit);
	Material->SetScalarParameterValue(TEXT("Weight"), GravityWeight);
	Material->SetScalarParameterValue(TEXT("Reach"), GravityBall);
	Material->SetScalarParameterValue(TEXT("Spin"), Spin);
	// It draws together as it shuts: brighter and a little bigger, not half as big again.
	Material->SetScalarParameterValue(TEXT("Strong"), Strong < 1.0f ? Strong : 1.0f + 0.25f * (Strong - 1.0f));
	Material->SetScalarParameterValue(TEXT("Clock"), Seconds);
	Material->SetScalarParameterValue(TEXT("Seed"), Seed);
	Material->SetScalarParameterValue(TEXT("Heat"), Heat);
	Material->SetScalarParameterValue(TEXT("Dusty"), Dusty);
	Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GGravitySteps.GetValueOnGameThread(), 24.0f, 160.0f));
	// The glow of what falls in on all that is near; by day the eye is set higher and it still shows close by.
	const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const float Day = FMath::Pow(2.0f, 0.55f * FMath::Max(0.0f, (Sky ? Sky->GetExposure() : 9.0f) - 7.0f));
	const float Flicker = 1.0f + 0.12f * FMath::PerlinNoise1D(Seconds * 7.0f) + 0.07f * FMath::PerlinNoise1D(Seconds * 19.0f + 40.0f);
	Light->SetWorldLocation(At);
	Light->SetIntensity(Candela * Strong * Flicker * Day);
}

void UGravitySubsystem::HoldSeed(uint32 Caster, const FVector& Palm, float Grown)
{
	if (Grown <= 0.02f || !EnsureScene() || !IsReady())
	{
		return;
	}
	FLook& Look = Seeds.FindOrAdd(Caster);
	Look.bSeen = true;
	Look.Clock += GetWorld()->GetDeltaSeconds();
	DrawLook(Look, Palm, GravitySeed * (0.35f + 0.65f * Grown), FMath::Min(1.0f, Grown * 1.6f), Look.Clock * 1.7f, 1.0f, static_cast<float>(Caster % 89u) / 89.0f, 0.35f, 5.0f * Grown);
	++Stats.SeedFrames;
}

void UGravitySubsystem::Creak(const USimSubsystem& Source, float Delta)
{
	CreakIn -= Delta;
	if (CreakIn > 0.0f)
	{
		return;
	}
	CreakIn = Random.FRandRange(0.22f, 0.60f);
	FVector At;
	float Strain = 0.0f;
	colony::Entity Thing = colony::kNoEntity;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sounds || !Flex.PickStrained(0.35f, Random, At, Strain, Thing) || !Source.GetSim()->things().exists(Thing))
	{
		return;
	}
	const colony::FlungStuff Stuff = Source.GetSim()->flung().stuffOf(Thing);
	Sounds->PlayCue(Stuff == colony::FlungStuff::Stone ? TEXT("Spell_WellGrind") : Stuff == colony::FlungStuff::Metal ? TEXT("Spell_WellBuckle") : TEXT("Spell_WellCreak"), At);
	++Stats.Creaks;
	// What is about to go sheds dust from its joints.
	if (UBlastFxSubsystem* Blast = Strain > 0.6f ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr)
	{
		const FVector Metres = (At - Source.GetWorldOrigin()) * 0.01;
		const FVector Air = AirAt(*Source.GetSim(), Metres.X, Metres.Y, Metres.Z) * 100.0;
		for (int32 I = 0; I < 3; ++I)
		{
			Blast->AddEntrySmoke(At + Random.VRand() * 35.0, Air * 0.12 + Random.VRand() * 25.0, 6.0f, 38.0f, 0.9f, 0.32f, FLinearColor(0.42f, 0.38f, 0.32f), 0.0f);
		}
	}
}

void UGravitySubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("gravity");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		if (!Looks.IsEmpty() || !Seeds.IsEmpty() || Flex.IsBusy())
		{
			Forget();
		}
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();  // another game, or a load
	}
	const std::vector<colony::GravityWell>& Now = Source->GetCurrentSnapshot().wells;
	if (Now.empty() && Looks.IsEmpty() && Seeds.IsEmpty() && Sprung.IsEmpty() && Before.IsEmpty() && !Flex.IsBusy())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const float Delta = FMath::Min(DeltaTime, 0.25f) * Pace;
	const float Alpha = Source->GetBlendAlpha();
	const FVector Origin = Source->GetWorldOrigin();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	// Those that were there and are gone: what leant to them springs back.
	for (const colony::GravityWell& Old : Before)
	{
		const bool bStill = std::any_of(Now.begin(), Now.end(), [&Old](const colony::GravityWell& Well) { return Well.id == Old.id; });
		if (!bStill)
		{
			Sprung.Add({Old, 0.0f});
			if (ShutHeard.Remove(Old.id) == 0 && Sounds)
			{
				Sounds->PlayCue(TEXT("Spell_WellShut"), Origin + FVector(Old.x, Old.y, Old.z) * 100.0);  // cut short
			}
		}
	}
	Before.Reset();
	TArray<FGravityPuller> Pullers;
	float AtEye = 0.0f;
	for (const colony::GravityWell& Well : Now)
	{
		Before.Add(Well);
		const float Seconds = GravitySeconds(Well, Alpha);
		const float Strong = colony::gravity::strength(Seconds, static_cast<float>(Well.life) / colony::gravity::kStepsASecond);
		const FVector At = Origin + FVector(Well.x, Well.y, Well.z) * 100.0;
		const FVector EyeAt = (Eye - Origin) * 0.01;
		AtEye += Strong * colony::gravity::fall(Well, static_cast<float>(FVector::Dist(EyeAt, FVector(Well.x, Well.y, Well.z))));
		if (EnsureScene() && IsReady())
		{
			FLook& Look = Looks.FindOrAdd(Well.id);
			Look.bSeen = true;
			DrawLook(Look, At, Well.core / 0.55f, Strong, Seconds, Well.spin, static_cast<float>(Well.seed % 97u) / 97.0f, 1.0f, 260.0f);
			++Stats.WellFrames;
		}
		// The sound draws together for half a second before its crack, and that must fall on the moment it shuts.
		const float Left = static_cast<float>(Well.life) / colony::gravity::kStepsASecond - Seconds;
		if (Sounds && Pace > 0.0f && Left <= GravityShutLead * Pace && !ShutHeard.Contains(Well.id))
		{
			ShutHeard.Add(Well.id);
			Sounds->PlayCue(TEXT("Spell_WellShut"), At);
		}
		if (Sounds && Pace > 0.0f && Strong > 0.02f)
		{
			Sounds->HoldLoop(TEXT("Spell_WellHold"), GravityHum + (Well.id & 0xffffu), At, FMath::Min(1.35f, Strong));
		}
		if (FVector::DistSquared(Eye, At) < FMath::Square(GravityFar))
		{
			Pullers.Add({Well, Strong, Seconds});
		}
	}
	for (int32 I = Sprung.Num() - 1; I >= 0; --I)
	{
		FSprung& Old = Sprung[I];
		Old.Seconds += Delta;
		if (Old.Seconds > 1.6f)
		{
			Sprung.RemoveAtSwap(I);
			continue;
		}
		const FVector At = Origin + FVector(Old.Well.x, Old.Well.y, Old.Well.z) * 100.0;
		const float Life = static_cast<float>(Old.Well.life) / colony::gravity::kStepsASecond;
		const colony::gravity::Going Going = colony::gravity::going(Old.Seconds);
		if (Going.dust > 0.0f && EnsureScene() && IsReady())
		{
			// It falls in on itself; the dust, which the look ties to the pull, stays a little longer.
			FLook& Look = Looks.FindOrAdd(Old.Well.id);
			Look.bSeen = true;
			const float Strong = FMath::Max(Going.strong, 0.004f);
			DrawLook(Look, At, Old.Well.core / 0.55f, Strong, Life + Old.Seconds, Old.Well.spin, static_cast<float>(Old.Well.seed % 97u) / 97.0f, Going.dust / FMath::Min(1.0f, Strong), 260.0f, Going.heat);
		}
		if (FVector::DistSquared(Eye, At) < FMath::Square(GravityFar))
		{
			Pullers.Add({Old.Well, colony::gravity::recoil(Old.Seconds), Life + Old.Seconds});
		}
	}
	const int32 Budget = GGravityFlex.GetValueOnGameThread();
	if (Budget <= 0)
	{
		Pullers.Reset();
	}
	Flex.Step(*GetWorld(), *Source, Pullers, DeltaTime, Budget);
	if (!Now.empty() && Pace > 0.0f)
	{
		Creak(*Source, Delta);
	}
	for (TMap<uint32, FLook>* Some : {&Looks, &Seeds})
	{
		for (auto It = Some->CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				Drop(It.Value());
				It.RemoveCurrent();
				continue;
			}
			It.Value().bSeen = false;
		}
	}
	// Near it the ground trembles.
	if (Pace > 0.0f && AtEye > 1.0f)
	{
		ShakeIn -= DeltaTime;
		if (UShooterFeelSubsystem* Feel = ShakeIn <= 0.0f ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			ShakeIn = 0.35f;
			Feel->AddShake(FMath::Clamp(AtEye / 60.0f, 0.02f, 0.30f), 0.6f, 11.0f);
		}
	}
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
