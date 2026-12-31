#include "BlastFxSubsystem.h"

#include "FrameCost.h"
#include "GameClock.h"
#include "SlowTime.h"
#include "WindSubsystem.h"

#include "GoreOrgans.h"
#include "SeveredPieceActor.h"
#include "EngineUtils.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"
#include "HAL/PlatformTime.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "LiveFireSubsystem.h"
#include "LooseSubsystem.h"

#include "BlastFxData.h"
#include "FxArtData.h"
#include "InsectLairSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SpellGasSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Floors.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sound.h"
#include "ColonySim/Weather.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogBlastFx, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GBlastEnable(TEXT("Blast.Enable"), 1,
		TEXT("1 draws blasts with the realistic look (needs -run=BlastArt), 0 falls back to the simple look."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastFireBrightness(TEXT("Blast.FireBrightness"), 2.0f,
		TEXT("How brightly a blast's fire glows, against the camera's exposure (1: white-hot reads as plain white; same at noon and night)."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastLightScale(TEXT("Blast.LightScale"), 1.0f,
		TEXT("Scales a blast's flash of light (400,000 cd peak and 60,000 cd glow for a frag grenade)."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastSmokeSeconds(TEXT("Blast.SmokeSeconds"), 14.0f,
		TEXT("How long a blast's smoke hangs in the air, seconds (each puff 70% to 120% of it)."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastScorchSeconds(TEXT("Blast.ScorchSeconds"), 300.0f,
		TEXT("How long a blast's scorch mark takes to fade away, seconds."), ECVF_Default);
	TAutoConsoleVariable<int32> GBlastMaxSprites(TEXT("Blast.MaxSprites"), 2600,
		TEXT("At most this many blast sprites (fire, smoke, sparks) at once; new ones are skipped past it."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastFuelSeconds(TEXT("Blast.FuelSeconds"), 11.0f,
		TEXT("How long a molotov's splash of fuel burns on the ground, seconds (the drops it threw burn for less)."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastPoolLight(TEXT("Blast.PoolLight"), 1.0f,
		TEXT("Scales the flickering light of burning fuel on the ground (and a rocket motor's light)."), ECVF_Default);
	TAutoConsoleVariable<int32> GFireFlipbook(TEXT("Fire.Flipbook"), 1,
		TEXT("1 draws every fire's flames (burning ground, bodies, campfires, torches) with the photographed fire flipbook, 0 with the simple cones."), ECVF_Default);
	TAutoConsoleVariable<int32> GBlastFlipV(TEXT("Blast.FlipV"), 0,
		TEXT("1 turns the fire and smoke pictures upside down (if the plane mesh's V runs the other way)."), ECVF_Default);

	TAutoConsoleVariable<int32> GBlastGas(TEXT("Blast.Gas"), 1,
		TEXT("1 draws the sim's smoke and tox gas clouds (docs/design/gas.md), 0 hides them."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastCraterSeconds(TEXT("Blast.CraterSeconds"), 1800.0f,
		TEXT("How long a blast's crater rim of churned clods stays, seconds."), ECVF_Default);
	TAutoConsoleVariable<float> GBlastPush(TEXT("Blast.Push"), 1.0f,
		TEXT("Scales how hard the blast wave throws loose physics bodies (wreck parts, dropped arrows, props); 0 turns it off."), ECVF_Default);
	constexpr int32 BlastMaxCraterClods = 2400;

	const TCHAR* const BlastPlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	constexpr int32 BlastMaxScorches = 40;
	/** A surface the scorch's trace meets counts as the ground only this near the ground's height (cm). */
	constexpr double BlastScorchSurfaceCm = 35.0;
	/** A blast this high over the ground leaves no scorch (cm). */
	constexpr double BlastScorchAirCm = 450.0;
	// Past this the sprites are not made (the light and the sound still are).
	constexpr double BlastDrawMetres = 600.0;

	// Smoke colours (linear): soot from the charge, dust and soil from the ground.
	const FLinearColor BlastSoot(0.085f, 0.08f, 0.075f);
	const FLinearColor BlastDust(0.26f, 0.23f, 0.19f);
	const FLinearColor BlastSoil(0.17f, 0.13f, 0.09f);

	FVector BlastSimToWorld(const USimSubsystem& Source, float X, float Y, float Z)
	{
		return Source.GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, Z * 100.0);
	}

	/** How many to make this frame from a rate per second, carrying the fraction over in `Debt`. */
	int32 BlastTake(float PerSecond, float DeltaTime, float& Debt)
	{
		Debt += FMath::Max(0.0f, PerSecond) * DeltaTime;
		const int32 Whole = FMath::Min(FMath::FloorToInt32(Debt), 40);
		Debt -= Whole;
		Debt = FMath::Min(Debt, 1.0f);
		return Whole;
	}

	/** A slow irregular flicker about 1 (0.6 to 1.25), as a fire's light does. */
	float BlastFlicker(float T, float Seed)
	{
		return 0.88f + 0.16f * FMath::Sin(T * 9.3f + Seed * 31.0f) + 0.11f * FMath::Sin(T * 17.1f + Seed * 7.0f) + 0.07f * FMath::Sin(T * 31.7f + Seed * 3.0f);
	}

	// Burning fuel and the soot it gives (linear).
	const FLinearColor BlastFuelSoot(0.024f, 0.022f, 0.02f);
}

bool UBlastFxSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBlastFxSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBlastFxSubsystem, STATGROUP_Tickables);
}

void UBlastFxSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UBlastFxSubsystem::OnSimEvent);
	}
}

void UBlastFxSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Teardown();
	Super::Deinitialize();
}

void UBlastFxSubsystem::Teardown()
{
	Scorches.Reset();
	ScorchInstances = nullptr;
	CraterClods.Reset();
	CraterInstances.Reset();
	GasDebt.Reset();
	bLoggedScorchDraw = false;
	Sprites.Reset();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Instances.Reset();
	FlashLight = nullptr;
	PoolLight = nullptr;
	MotorLight = nullptr;
	Pools.Reset();
	Drops.Reset();
	for (FFluidSim& One : FluidSims)
	{
		if (UNiagaraComponent* Sim = One.Component.Get())
		{
			Sim->DestroyComponent();
		}
	}
	FluidSims.Reset();
	FlameTongues = 0;
	FireSmoke = 0;
	MotorAge = 99.0f;
	FlashAge = 99.0f;
	FlashCandelas = 0.0f;
}

bool UBlastFxSubsystem::IsReady()
{
	if (GBlastEnable.GetValueOnGameThread() == 0)
	{
		return false;
	}
	if (!bTriedLoad)
	{
		bTriedLoad = true;
		bReady = LoadObject<UMaterialInterface>(nullptr, BlastFxData::FireMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr
			&& LoadObject<UMaterialInterface>(nullptr, BlastFxData::SmokeMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr
			&& LoadObject<UStaticMesh>(nullptr, BlastPlanePath) != nullptr;
		if (!bReady)
		{
			UE_LOG(LogBlastFx, Display, TEXT("No blast art in %s (run -run=BlastArt): blasts use the simple look"), BlastFxData::Folder);
		}
	}
	return bReady;
}

bool UBlastFxSubsystem::EnsureScene()
{
	if (Holder)
	{
		return true;
	}
	if (!IsReady() || !GetWorld())
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	UInsectLairSubsystem::KeepWithLair(Holder);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("BlastRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("BlastFx"));
#endif
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, BlastPlanePath);
	struct FKindArt
	{
		const TCHAR* Material;
		int32 Floats;
		int32 SortPriority;
	};
	const FKindArt Arts[] = {
		{BlastFxData::FireMaterial, BlastFxData::SpriteFloats, 2},
		{BlastFxData::SmokeMaterial, BlastFxData::SpriteFloats, 1},
		{BlastFxData::SparkMaterial, BlastFxData::SparkFloats, 3},
		{BlastFxData::HazeMaterial, BlastFxData::HazeFloats, 0},
		{BlastFxData::FlameMaterial, BlastFxData::SpriteFloats, 2},
		{BlastFxData::PlumeMaterial, BlastFxData::PlumeFloats, 3},
	};
	static_assert(UE_ARRAY_COUNT(Arts) == static_cast<int32>(EKind::FxSpark), "a material for each blast kind");
	Instances.Reset();
	for (const FKindArt& Art : Arts)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
		Component->SetStaticMesh(Plane);
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Art.Material, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Component->SetMaterial(0, Material);
		}
		else
		{
			// Sparks or the haze missing: that kind is simply not drawn.
			Component->SetVisibility(false);
		}
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(false);
		Component->bReceivesDecals = false;
		Component->bUseAsOccluder = false;
		Component->TranslucencySortPriority = Art.SortPriority;
		Component->NumCustomDataFloats = Art.Floats;
		Component->SetupAttachment(Root);
		Component->RegisterComponent();
		Instances.Add(Component);
	}
	// The Codex effects (art step codex-fx), each drawn only when its art is there.
	for (const TCHAR* FxName : FxArtData::Names)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
		Component->SetStaticMesh(Plane);
		const FString Path = FString(FxArtData::Folder) / TEXT("M_") + FxName + TEXT(".M_") + FxName;
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Component->SetMaterial(0, Material);
		}
		else
		{
			Component->SetVisibility(false);
		}
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(false);
		Component->bReceivesDecals = false;
		Component->bUseAsOccluder = false;
		Component->TranslucencySortPriority = 3;
		Component->NumCustomDataFloats = FxArtData::Floats;
		Component->SetupAttachment(Root);
		Component->RegisterComponent();
		Instances.Add(Component);
	}
	bFlameArt = Instances.Num() > static_cast<int32>(EKind::Flame) && Instances[static_cast<int32>(EKind::Flame)]->IsVisible();
	bPlumeArt = Instances.Num() > static_cast<int32>(EKind::Plume) && Instances[static_cast<int32>(EKind::Plume)]->IsVisible();
	if (UMaterialInterface* Scorch = LoadObject<UMaterialInterface>(nullptr, BlastFxData::ScorchMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		ScorchInstances = NewObject<UInstancedStaticMeshComponent>(Holder);
		ScorchInstances->SetStaticMesh(Plane);
		ScorchInstances->SetMaterial(0, Scorch);
		ScorchInstances->SetMobility(EComponentMobility::Movable);
		ScorchInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ScorchInstances->SetGenerateOverlapEvents(false);
		ScorchInstances->SetCanEverAffectNavigation(false);
		ScorchInstances->SetCastShadow(false);
		ScorchInstances->bReceivesDecals = false;
		ScorchInstances->bUseAsOccluder = false;
		// Under the smoke and everything else see-through.
		ScorchInstances->TranslucencySortPriority = -1;
		ScorchInstances->NumCustomDataFloats = 2;  // fade, age (for the embers)
		ScorchInstances->SetupAttachment(Root);
		ScorchInstances->RegisterComponent();
		// The scorch never showed on the PC (rounds 3 to 7): say what it is drawn with, to tell a stale or wrong material.
		const UMaterial* Base = Scorch->GetMaterial();
		UE_LOG(LogBlastFx, Display, TEXT("Scorch material %s: domain %d, blend %d, two-sided %d, ISM usage %d"), *Scorch->GetPathName(),
			Base ? static_cast<int32>(Base->MaterialDomain) : -1, static_cast<int32>(Scorch->GetBlendMode()), Scorch->IsTwoSided() ? 1 : 0,
			Base && Base->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes) ? 1 : 0);
	}
	else
	{
		UE_LOG(LogBlastFx, Warning, TEXT("No %s: blasts leave no scorch mark"), BlastFxData::ScorchMaterial);
	}

	FlashLight = NewObject<UPointLightComponent>(Holder);
	FlashLight->SetMobility(EComponentMobility::Movable);
	FlashLight->SetIntensityUnits(ELightUnits::Candelas);
	FlashLight->SetIntensity(0.0f);
	FlashLight->SetAttenuationRadius(3500.0f);
	FlashLight->SetSourceRadius(60.0f);
	FlashLight->SetCastShadows(true);
	FlashLight->SetupAttachment(Root);
	FlashLight->RegisterComponent();
	FlashLight->SetVisibility(false);

	PoolLight = NewObject<UPointLightComponent>(Holder);
	PoolLight->SetMobility(EComponentMobility::Movable);
	PoolLight->SetIntensityUnits(ELightUnits::Candelas);
	PoolLight->SetIntensity(0.0f);
	PoolLight->SetLightColor(FLinearColor(1.0f, 0.45f, 0.13f));
	PoolLight->SetAttenuationRadius(2200.0f);
	PoolLight->SetSourceRadius(80.0f);
	PoolLight->SetCastShadows(true);
	PoolLight->SetupAttachment(Root);
	PoolLight->RegisterComponent();
	PoolLight->SetVisibility(false);

	MotorLight = NewObject<UPointLightComponent>(Holder);
	MotorLight->SetMobility(EComponentMobility::Movable);
	MotorLight->SetIntensityUnits(ELightUnits::Candelas);
	MotorLight->SetIntensity(0.0f);
	MotorLight->SetLightColor(FLinearColor(1.0f, 0.62f, 0.3f));
	MotorLight->SetAttenuationRadius(1600.0f);
	MotorLight->SetSourceRadius(15.0f);
	MotorLight->SetCastShadows(false);
	MotorLight->SetupAttachment(Root);
	MotorLight->RegisterComponent();
	MotorLight->SetVisibility(false);
	return true;
}

// ---------------------------------------------------------------------------
// Blasts.

bool UBlastFxSubsystem::ThrowNewRagdoll(ASimPawnActor& Actor, double Seconds)
{
	if (!Actor.IsRagdoll())
	{
		return false;
	}
	const double WallNow = GameClock::Seconds();
	FVector Lying = Actor.GetActorLocation();
	Actor.GetRagdollPelvis(Lying);
	for (int32 I = RecentBlasts.Num() - 1; I >= 0; --I)
	{
		const FRecentBlast& B = RecentBlasts[I];
		if (WallNow - B.At <= Seconds && FVector::Dist(Lying, B.Centre) < B.Reach + 100.0)
		{
			Actor.PushRagdoll(B.Centre, static_cast<float>(B.Reach + 100.0), B.Speed);
			++RagdollsThrown;
			return true;
		}
	}
	return false;
}

void UBlastFxSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type == colony::EventType::DomeBroken || Event.type == colony::EventType::EmpBlast ||
		Event.type == colony::EventType::MechHacked)
	{
		MechWarfareFx(Event);
		return;
	}
	if (Event.type == colony::EventType::MechMoveStruck)
	{
		MechMoveFx(Event);
		return;
	}
	if (Event.type != colony::EventType::Explosion)
	{
		return;
	}
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	const float RadiusM = FMath::Max(Event.amount, 0.5f);
	const FVector Centre = BlastSimToWorld(*Source, Event.x, Event.y, Event.z);
	const colony::DefId Type = Event.def;
	const std::string Element = Type.valid() && Source->GetDefs() ? Source->GetDefs()->get(Type).text("mix.sub") : std::string();
	const bool bFire = Element == "Fire";
	// A smoke or tox shell: a pop and a cloud, nothing thrown, no fireball, no scorch (docs/design/gas.md). The cloud that
	// stays is the sim's gas, drawn each frame by UpdateGas.
	if (const int32 BurstGas = GasBurstKind(*Source, Event); BurstGas != 0)
	{
		if (EnsureScene())
		{
			APlayerCameraManager* GasCamera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
			if (!GasCamera || FVector::Dist(GasCamera->GetCameraLocation(), Centre) <= BlastDrawMetres * 100.0)
			{
				SpawnGasBurst(Source->SimToWorld(Event.x, Event.y, Event.cell.level), RadiusM, BurstGas == 2);
			}
		}
		return;
	}
	// Ragdolls (corpses, the knocked out) are thrown by it (sneed 2026-11-20: "punt and ragdoll corpses, not cartoonishly
	// but a decent amount"): a frag grenade throws a body at about 5 m/s, a rocket about 7, a doomsday rocket 9, nothing at
	// the edge. The sim moves the corpse's place the same way (CombatSystem::explode).
	// Its wind: hair, clothes, flags and curtains; the plants have it from UGroundTouchSubsystem.
	if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>())
	{
		Wind->Blow(Centre, RadiusM, bFire);
	}
	// A splash of burning fuel shoves nothing; a fireball has a shock of its own, a weak one.
	const bool bFireball = bFire && Source->GetDefs()->get(Type).text("visual.burst") == "gas";
	if (!bFire || bFireball)
	{
		const float Speed = FMath::Clamp(250.0f + 120.0f * RadiusM, 300.0f, 900.0f) * (bFireball ? 0.55f : 1.0f);
		const double Reach = RadiusM * 120.0;
		// Remembered a moment for the bodies it kills: they go limp only when the next snapshot says so.
		const double WallNow = GameClock::Seconds();
		RecentBlasts.RemoveAll([WallNow](const FRecentBlast& B) { return WallNow - B.At > 2.0; });
		RecentBlasts.Add(FRecentBlast{Centre, Reach, Speed, WallNow});
		if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>())
		{
			for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& Pair : Pawns->GetPawns())
			{
				ASimPawnActor* Actor = Pair.Value.Get();
				if (!Actor)
				{
					continue;
				}
				// Where the body lies (the ragdoll's pelvis), not where the actor stood when it fell.
				FVector Lying = Actor->GetActorLocation();
				Actor->GetRagdollPelvis(Lying);
				const double Away = FVector::Dist(Lying, Centre);
				if (Away < Reach + 300.0)
				{
					UE_LOG(LogTemp, Display, TEXT("Blast throw: pawn %u ragdoll %d, %.0f cm from the blast (reach %.0f)"), Pair.Key, Actor->IsRagdoll() ? 1 : 0, Away, Reach + 100.0);
				}
				if (Actor->IsRagdoll() && Away < Reach + 100.0)
				{
					Actor->PushRagdoll(Centre, static_cast<float>(Reach + 100.0), Speed);
					++RagdollsThrown;
				}
				else if (Actor->IsCrawling() && Away < Reach + 100.0)
				{
					// A downed crawler: punted limp along the ground, then eased back into its crawl (sneed 2026-12-09).
					Actor->PuntDowned(Centre, static_cast<float>(Reach + 100.0), Speed);
					++RagdollsThrown;
				}
			}
		}
		// Everything loose by the one rule, each by its weight and how much of the wave it catches (docs/design/loose-things.md).
		if (ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld()))
		{
			PiecesThrown += Loose->Blast(Centre, bFireball ? 0.55f * RadiusM : RadiusM);
		}
		// Severed limbs and heads that rule has not taken up yet fly too, lighter than a body: half again as fast, falling off to the edge, lifted.
		for (TActorIterator<ASeveredPieceActor> It(GetWorld()); It; ++It)
		{
			ASeveredPieceActor* Piece = *It;
			const FVector Offset = Piece->GetActorLocation() - (Centre - FVector(0.0, 0.0, 40.0));
			const double Away = Offset.Size();
			if (Away >= Reach + 100.0 || Piece->IsLoose())
			{
				continue;
			}
			const float Falloff = 1.0f - static_cast<float>(Away / (Reach + 100.0));
			const FVector Out = Offset.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			Piece->Push((Out + FVector(0.0, 0.0, 0.6)).GetSafeNormal() * Speed * 1.5f * Falloff, Piece->GetActorLocation() - Out * 5.0);
			++PiecesThrown;
		}
		// And the gibs, organs and guts lying about, lighter still.
		GorePushRadial(GetWorld(), Centre - FVector(0.0, 0.0, 40.0), static_cast<float>(Reach) + 150.0f, Speed * 1.6f);
		// And everything else loose that physics moves (wreck parts, dropped arrows and pila, props, debris).
		PushPhysicsBodies(Centre, Reach + 250.0, Speed);
	}

	// The rest is art: without it (-run=BlastArt not run) the bodies are still thrown, above. Lightning is no ball of fire: its
	// light, its sparks and its burn are ULightningBoltSubsystem's.
	if (Element == "Electric" || !EnsureScene())
	{
		return;
	}
	const FVector Ground = Source->SimToWorld(Event.x, Event.y, Event.cell.level);
	++BlastsDrawn;

	// The light first: even a blast too far to draw lights the sky.
	FlashAt = Centre + FVector(0.0, 0.0, 120.0);
	FlashAge = 0.0f;
	FlashScale = FMath::Clamp(RadiusM / (bFire ? 1.1f : 1.9f), 0.5f, 4.0f);
	bFlashFire = bFire;
	if (FlashLight)
	{
		FlashLight->SetWorldLocation(FlashAt);
	}

	APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (Camera && FVector::Dist(Camera->GetCameraLocation(), Centre) > BlastDrawMetres * 100.0)
	{
		return;
	}
	// The ground the dust and dirt come off: the terrain under it, or just below the blast if it went off up on something.
	const double Above = Centre.Z - Ground.Z;
	const FVector Floor(Centre.X, Centre.Y, Above >= -50.0 && Above < BlastScorchAirCm ? Ground.Z : Centre.Z - 30.0);
	TintForGround(Event.x, Event.y);
	// A blow whose def says so bursts as one fireball of simulated gas (docs/design/abilities.md "The gas") in place of the molotov's.
	USpellGasSubsystem* Gas = bFireball ? GetWorld()->GetSubsystem<USpellGasSubsystem>() : nullptr;
	if (Gas && Gas->IsReady())
	{
		Gas->Burst(Floor, RadiusM, Centre, Event.cell.level);
	}
	else
	{
		SpawnBlast(Centre, Floor, RadiusM, bFire);
	}
	{
		// The ground leans with the map there (as the debris floor). A molotov leaves a dark stain of burnt fuel, fainter.
		// The slope is the plane that best fits the drawn ground under the whole mark (a 5 x 5 grid of the ground's height
		// across it), so on a hillside it lies along the hill instead of tipping off a one-metre slope at its middle, and
		// it sits on that plane where the blast was (sneed 2026-12-03: scorch marks floated 2 m over the battle field).
		const float MX = Event.x;
		const float MY = Event.y;
		const float Span = FMath::Max(0.75f, (bFire ? RadiusM * 0.9f : RadiusM) * 0.8f);
		double SumXX = 0.0, SumYY = 0.0, SumXZ = 0.0, SumYZ = 0.0, SumZ = 0.0;
		int32 Count = 0;
		for (int32 I = -2; I <= 2; ++I)
		{
			for (int32 J = -2; J <= 2; ++J)
			{
				const double DX = Span * I * 0.5;
				const double DY = Span * J * 0.5;
				const double Z = Source->SimToWorld(MX + static_cast<float>(DX), MY + static_cast<float>(DY), 0).Z * 0.01;
				SumXX += DX * DX;
				SumYY += DY * DY;
				SumXZ += DX * Z;
				SumYZ += DY * Z;
				SumZ += Z;
				++Count;
			}
		}
		// The grid is symmetric, so the slopes come apart: dz/dx = sum(x z) / sum(x x), the same for y.
		const double SlopeX = SumXX > 0.0 ? SumXZ / SumXX : 0.0;
		const double SlopeY = SumYY > 0.0 ? SumYZ / SumYY : 0.0;
		const FVector Normal = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();
		// Always on the ground of the blast's own storey, however high it went off (a rocket bursting on a man's head or
		// a wall top put the mark 2 m up in the air): none for a burst high in the air.
		const double StoreyLift = Ground.Z - Source->SimToWorld(MX, MY, 0).Z;
		const FVector OnGround(Centre.X, Centre.Y, SumZ / FMath::Max(Count, 1) * 100.0 + StoreyLift);
		if (Centre.Z - OnGround.Z < BlastScorchAirCm)
		{
			SpawnScorch(OnGround, Normal, bFire ? RadiusM * 0.9f : RadiusM, bFire ? 0.7f : 1.0f);
			// A ground burst leaves a crater: its rim of churned earth stays long after the soot fades.
			if (!bFire && Centre.Z - OnGround.Z < 150.0)
			{
				SpawnCrater(OnGround, Normal, RadiusM);
			}
		}
	}
}

UBlastFxSubsystem::FSprite& UBlastFxSubsystem::Add(EKind Kind)
{
	FSprite& Sprite = Sprites.AddDefaulted_GetRef();
	Sprite.Kind = Kind;
	Sprite.Roll = Random.FRandRange(-180.0f, 180.0f);
	Sprite.Flip = Random.FRand() < 0.5f ? 0.0f : 1.0f;
	return Sprite;
}

bool UBlastFxSubsystem::SpawnSmallBurst(const FVector& At, float SizeM)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 40)
	{
		return false;
	}
	const float S = FMath::Clamp(SizeM, 0.2f, 2.0f);
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	{
		FSprite& Flash = Add(EKind::Fire);
		Flash.Position = At;
		Flash.StartCm = 90.0f * S;
		Flash.EndCm = 120.0f * S;
		Flash.Life = 0.09f;
		Flash.FrameFrom = 0.0f;
		Flash.FrameTo = 2.0f;
		Flash.FireGain = FireGain * 3.0f;
		Flash.Tint = BlastSoot;
	}
	for (int32 I = 0; I < 2; ++I)
	{
		FSprite& Fire = Add(EKind::Fire);
		const FVector Out = Random.VRand();
		Fire.Position = At + Out * 10.0f * S;
		Fire.Velocity = Out * 120.0f * S + FVector(0.0, 0.0, 90.0f);
		Fire.Drag = 3.0f;
		Fire.Gravity = -60.0f;
		Fire.StartCm = Random.FRandRange(90.0f, 130.0f) * S;
		Fire.EndCm = Random.FRandRange(160.0f, 220.0f) * S;
		Fire.Life = Random.FRandRange(0.7f, 1.0f);
		Fire.FadeIn = 0.02f;
		Fire.FrameFrom = 2.0f;
		Fire.FrameTo = 44.0f;
		Fire.FireGain = FireGain;
		Fire.Tint = BlastSoot;
	}
	for (int32 I = 0; I < 2; ++I)
	{
		FSprite& Smoke = AddFireSmoke(At + FVector(0.0, 0.0, 30.0f * S), 60.0f * S, 0.6f);
		Smoke.Life *= 0.6f;
	}
	for (int32 I = 0; I < 10; ++I)
	{
		FSprite& Spark = Add(EKind::Spark);
		Spark.Position = At;
		FVector Dir = Random.VRand();
		Dir.Z = FMath::Abs(Dir.Z) + 0.2f;
		Spark.Velocity = Dir.GetSafeNormal() * Random.FRandRange(400.0f, 900.0f) * S;
		Spark.Gravity = 980.0f;
		Spark.Drag = 0.6f;
		Spark.Life = Random.FRandRange(0.4f, 0.9f);
		Spark.StartCm = Spark.EndCm = 2.0f;
		Spark.FireGain = 3.0f;
	}
	return true;
}

bool UBlastFxSubsystem::SpawnFlameStream(const FVector& Muzzle, const FVector& Target, float Seconds)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 60)
	{
		return false;
	}
	++FlameStreamShots;
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	// Burning gel thrown at about 14 m/s: it arcs a little on the way (gravity) and widens as it goes.
	const double Distance = FVector::Dist(Muzzle, Target);
	const float Flight = FMath::Clamp(static_cast<float>(Distance) / 1400.0f, 0.08f, 0.6f);
	const float Gravity = 600.0f;
	const FVector Throw = (Target - Muzzle) / Flight + FVector(0.0, 0.0, 0.5f * Gravity * Flight);
	const int32 Blobs = 7;
	for (int32 I = 0; I < Blobs; ++I)
	{
		FSprite& Blob = Add(EKind::Fire);
		Blob.Age = -Seconds * static_cast<float>(I) / Blobs;  // laid over the shot, so the stream never gaps
		Blob.Position = Muzzle;
		Blob.Velocity = Throw + Random.VRand() * 40.0f;
		Blob.Gravity = Gravity;
		Blob.Drag = 0.0f;
		Blob.StartCm = Random.FRandRange(18.0f, 26.0f);
		Blob.EndCm = Random.FRandRange(90.0f, 130.0f);
		Blob.Life = Flight * Random.FRandRange(1.0f, 1.25f);
		Blob.FadeIn = 0.02f;
		Blob.FrameFrom = Random.FRandRange(2.0f, 6.0f);
		Blob.FrameTo = Blob.FrameFrom + 22.0f;
		Blob.FireGain = FireGain * 1.4f;
		Blob.Tint = BlastFuelSoot;
	}
	// The nozzle's own flame, licking out a little way.
	{
		FSprite& Tongue = Add(EKind::Fire);
		Tongue.Position = Muzzle + (Target - Muzzle).GetSafeNormal() * 25.0f;
		Tongue.Axis = (Target - Muzzle).GetSafeNormal();
		Tongue.Stretch = 2.4f;
		Tongue.StartCm = 30.0f;
		Tongue.EndCm = 38.0f;
		Tongue.Life = FMath::Max(Seconds, 0.05f) * 1.3f;
		Tongue.FrameFrom = 0.0f;
		Tongue.FrameTo = 6.0f;
		Tongue.FireGain = FireGain * 2.0f;
		Tongue.Roll = 0.0f;
		Tongue.Tint = BlastFuelSoot;
	}
	// Where it lands it splashes and burns: a pool every few shots (the sim lights what it lights).
	if (FlameStreamShots % 3 == 0)
	{
		const FVector Ground(Target.X, Target.Y, GroundZAt(Target) + 3.0);
		AddPool(Ground + FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-40.0f, 40.0f), 0.0f), Random.FRandRange(30.0f, 50.0f), Random.FRandRange(2.5f, 4.0f), 0.9f, false);
	}
	if (FlameStreamShots % 2 == 0)
	{
		FSprite& Smoke = AddFireSmoke(Target + FVector(0.0, 0.0, 60.0), 50.0f, 0.5f);
		Smoke.Life *= 0.7f;
	}
	return true;
}

bool UBlastFxSubsystem::SpawnNapalmStream(const FVector& Muzzle, const FVector& Target, float Seconds)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 80)
	{
		return false;
	}
	++FlameStreamShots;
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	// Gel thrown at about 24 m/s (the sim's shot speed): it sags in a long arc under gravity, a rope rather than a cone.
	const double Distance = FVector::Dist(Muzzle, Target);
	const float Flight = FMath::Clamp(static_cast<float>(Distance) / 2400.0f, 0.06f, 0.75f);
	const float Gravity = 980.0f;
	const FVector Throw = (Target - Muzzle) / Flight + FVector(0.0, 0.0, 0.5f * Gravity * Flight);
	const FVector Along = (Target - Muzzle).GetSafeNormal();
	// The liquid itself: bright orange-yellow gel drops, small and close together along the rope, stretched along their
	// flight so they read as a pouring stream; each trails a thin tongue of flame and a little black smoke.
	const int32 NumDrops = 14;
	for (int32 I = 0; I < NumDrops; ++I)
	{
		const float Lead = Seconds * static_cast<float>(I) / NumDrops;
		FSprite& Gel = Add(EKind::Fire);
		Gel.Age = -Lead;
		Gel.Position = Muzzle;
		Gel.Velocity = Throw + Random.VRand() * 18.0f;
		Gel.Gravity = Gravity;
		Gel.Drag = 0.0f;
		Gel.Axis = Along;
		Gel.Stretch = 2.6f;
		Gel.StartCm = Random.FRandRange(7.0f, 10.0f);
		Gel.EndCm = Random.FRandRange(14.0f, 20.0f);
		Gel.Life = Flight * Random.FRandRange(1.0f, 1.08f);
		Gel.FadeIn = 0.0f;
		Gel.FrameFrom = 0.0f;
		Gel.FrameTo = 3.0f;  // the flipbook's white-hot first frames: the gel glows
		Gel.FireGain = FireGain * 2.2f;
		Gel.Tint = BlastFuelSoot;
		if (I % 2 == 0)
		{
			FSprite& Lick = Add(EKind::Fire);
			Lick.Age = -Lead - 0.02f;
			Lick.Position = Muzzle;
			Lick.Velocity = Throw * 0.98f + Random.VRand() * 50.0f;
			Lick.Gravity = Gravity * 0.9f;
			Lick.StartCm = Random.FRandRange(16.0f, 24.0f);
			Lick.EndCm = Random.FRandRange(70.0f, 110.0f);
			Lick.Life = Flight * Random.FRandRange(1.0f, 1.3f);
			Lick.FadeIn = 0.03f;
			Lick.FrameFrom = Random.FRandRange(3.0f, 8.0f);
			Lick.FrameTo = Lick.FrameFrom + 24.0f;
			Lick.FireGain = FireGain * 1.3f;
			Lick.Roll = Random.FRandRange(-30.0f, 30.0f);
			Lick.Tint = BlastFuelSoot;
		}
	}
	// The nozzle's pilot flame and the burst of gel catching as it leaves.
	{
		FSprite& Tongue = Add(EKind::Fire);
		Tongue.Position = Muzzle + Along * 20.0f;
		Tongue.Axis = Along;
		Tongue.Stretch = 2.0f;
		Tongue.StartCm = 22.0f;
		Tongue.EndCm = 30.0f;
		Tongue.Life = FMath::Max(Seconds, 0.05f) * 1.3f;
		Tongue.FrameFrom = 0.0f;
		Tongue.FrameTo = 6.0f;
		Tongue.FireGain = FireGain * 2.0f;
		Tongue.Tint = BlastFuelSoot;
	}
	// Where it lands: it splashes in burning drops and lies there as a sticky burning pool, every other shot.
	const FVector Ground(Target.X, Target.Y, GroundZAt(Target) + 3.0);
	if (FlameStreamShots % 2 == 0)
	{
		AddPool(Ground + FVector(Random.FRandRange(-50.0f, 50.0f), Random.FRandRange(-50.0f, 50.0f), 0.0f), Random.FRandRange(35.0f, 60.0f),
			Random.FRandRange(5.0f, 9.0f), 1.0f, false);
		for (int32 I = 0; I < 3; ++I)
		{
			const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
			AddDrop(Ground + FVector(0.0, 0.0, 15.0), Out * Random.FRandRange(150.0f, 380.0f) + FVector(0.0, 0.0, Random.FRandRange(120.0f, 300.0f)),
				Random.FRandRange(12.0f, 24.0f), Random.FRandRange(2.0f, 5.0f), false);
		}
	}
	if (FlameStreamShots % 3 == 0)
	{
		FSprite& Smoke = AddFireSmoke(Ground + FVector(0.0, 0.0, 80.0), 60.0f, 0.6f);
		Smoke.Life *= 0.8f;
	}
	return true;
}

void UBlastFxSubsystem::SpawnBurrowBurst(const FVector& Ground, float Strength)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 60)
	{
		return;
	}
	const float S = FMath::Clamp(Strength, 0.5f, 2.0f);
	// Clods and earth thrown up round the hole, falling back as a brown haze; a ring of dust rolling out low.
	for (int32 I = 0; I < 14; ++I)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float Lean = Random.FRandRange(0.2f, 0.7f);
		const FVector Dir = FVector(FMath::Cos(Angle) * Lean, FMath::Sin(Angle) * Lean, 1.0f).GetSafeNormal();
		FSprite& Jet = Add(EKind::Smoke);
		Jet.Position = Ground + Dir * 30.0f + FVector(0.0, 0.0, 10.0);
		Jet.Velocity = Dir * Random.FRandRange(450.0f, 800.0f) * S;
		Jet.Gravity = 980.0f;
		Jet.Drag = 1.2f;
		Jet.Wind = 0.3f;
		Jet.StartCm = 25.0f * S;
		Jet.EndCm = Random.FRandRange(110.0f, 160.0f) * S;
		Jet.Life = Random.FRandRange(1.2f, 2.0f);
		Jet.FadeIn = 0.02f;
		Jet.Opacity = 0.9f;
		Jet.FrameFrom = 2.0f;
		Jet.FrameTo = 63.0f;
		Jet.Spin = Random.FRandRange(-40.0f, 40.0f);
		Jet.Tint = FLinearColor::LerpUsingHSV(BlastSoil, FLinearColor(0.06f, 0.045f, 0.03f), Random.FRand());
	}
	for (int32 I = 0; I < 12; ++I)
	{
		const float Angle = (I + Random.FRandRange(-0.3f, 0.3f)) / 12.0f * 2.0f * PI;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		FSprite& Dust = Add(EKind::Smoke);
		Dust.Position = Ground + Out * 50.0f + FVector(0.0, 0.0, 20.0);
		Dust.Velocity = Out * Random.FRandRange(350.0f, 600.0f) * S;
		Dust.Drag = 3.0f;
		Dust.Gravity = -10.0f;
		Dust.Wind = 0.6f;
		Dust.StartCm = 60.0f * S;
		Dust.EndCm = Random.FRandRange(200.0f, 280.0f) * S;
		Dust.Life = Random.FRandRange(2.0f, 3.2f);
		Dust.FadeIn = 0.05f;
		Dust.Opacity = 0.6f;
		Dust.Tint = BlastDust;
	}
	for (int32 I = 0; I < 10; ++I)
	{
		FSprite& Stone = Add(EKind::Spark);
		FVector Dir = Random.VRand();
		Dir.Z = FMath::Abs(Dir.Z) + 0.4f;
		Stone.Position = Ground + FVector(0.0, 0.0, 15.0);
		Stone.Velocity = Dir.GetSafeNormal() * Random.FRandRange(300.0f, 650.0f) * S;
		Stone.Gravity = 980.0f;
		Stone.Drag = 0.4f;
		Stone.Life = Random.FRandRange(0.6f, 1.1f);
		Stone.StartCm = Stone.EndCm = Random.FRandRange(3.0f, 6.0f);
		Stone.FireGain = 0.0f;
		Stone.Tint = BlastSoil;
	}
}

void UBlastFxSubsystem::SpawnGripDust(const FVector& At, const FVector& Way)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 14)
	{
		return;
	}
	for (int32 I = 0; I < 5; ++I)
	{
		FSprite& Dust = Add(EKind::Smoke);
		const FVector Out = (Way * Random.FRandRange(0.3f, 1.0f) + FVector(Random.FRandRange(-0.8f, 0.8f), Random.FRandRange(-0.8f, 0.8f), 0.25)).GetSafeNormal();
		Dust.Position = At + Out * 10.0f + FVector(0.0, 0.0, 4.0);
		Dust.Velocity = Out * Random.FRandRange(90.0f, 240.0f);
		Dust.Drag = 3.5f;
		Dust.Gravity = -6.0f;
		Dust.Wind = 0.6f;
		Dust.StartCm = 14.0f;
		Dust.EndCm = Random.FRandRange(55.0f, 95.0f);
		Dust.Life = Random.FRandRange(0.8f, 1.5f);
		Dust.FadeIn = 0.03f;
		Dust.Opacity = 0.5f;
		Dust.Tint = FLinearColor::LerpUsingHSV(BlastDust, BlastSoil, Random.FRandRange(0.2f, 0.7f));
	}
	for (int32 I = 0; I < 7; ++I)
	{
		FSprite& Clod = Add(EKind::Spark);
		Clod.Position = At + FVector(0.0, 0.0, 5.0);
		Clod.Velocity = (Way * Random.FRandRange(-0.6f, 1.0f) + FVector(Random.FRandRange(-0.7f, 0.7f), Random.FRandRange(-0.7f, 0.7f), Random.FRandRange(0.5f, 1.3f))) * Random.FRandRange(120.0f, 260.0f);
		Clod.Gravity = 980.0f;
		Clod.Drag = 0.4f;
		Clod.Life = Random.FRandRange(0.4f, 0.8f);
		Clod.StartCm = Clod.EndCm = Random.FRandRange(1.5f, 4.0f);
		Clod.FireGain = 0.0f;
		Clod.Tint = BlastSoil;
	}
}

void UBlastFxSubsystem::AddBurrowTrail(const FVector& Ground, const FVector& Way, float DeltaTime)
{
	if (!EnsureScene() || DeltaTime <= 0.0f || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 120)
	{
		return;
	}
	// A low hump of earth heaving along over it: brown puffs kicked up just behind and to both sides, settling fast.
	const int32 Count = FMath::Clamp(FMath::FloorToInt32(DeltaTime * 24.0f + Random.FRand()), 0, 4);
	const FVector Side = FVector::CrossProduct(Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector), FVector::UpVector);
	for (int32 I = 0; I < Count; ++I)
	{
		const float Lateral = Random.FRandRange(-1.0f, 1.0f);
		FSprite& Dirt = Add(EKind::Smoke);
		Dirt.Position = Ground + Side * Lateral * 35.0f - Way.GetSafeNormal() * Random.FRandRange(0.0f, 60.0f) + FVector(0.0, 0.0, 15.0);
		Dirt.Velocity = Side * Lateral * Random.FRandRange(60.0f, 140.0f) + FVector(0.0, 0.0, Random.FRandRange(80.0f, 200.0f));
		Dirt.Gravity = 700.0f;
		Dirt.Drag = 2.0f;
		Dirt.Wind = 0.4f;
		Dirt.StartCm = Random.FRandRange(30.0f, 45.0f);
		Dirt.EndCm = Random.FRandRange(110.0f, 150.0f);
		Dirt.Life = Random.FRandRange(0.9f, 1.5f);
		Dirt.FadeIn = 0.03f;
		Dirt.Opacity = 0.8f;
		Dirt.FrameFrom = 4.0f;
		Dirt.FrameTo = 63.0f;
		Dirt.Spin = Random.FRandRange(-30.0f, 30.0f);
		Dirt.Tint = FLinearColor::LerpUsingHSV(BlastSoil, BlastDust, Random.FRand() * 0.5f);
	}
}

void UBlastFxSubsystem::SpawnMissileLaunch(const FVector& Pad, const FVector& TrenchOut)
{
	if (!EnsureScene())
	{
		return;
	}
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	const float SmokeSeconds = FMath::Clamp(GBlastSmokeSeconds.GetValueOnGameThread(), 1.0f, 120.0f);
	const FVector Out = TrenchOut.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	// The booster lights: a blinding ball of flame on the pad and fire jetting out of the flame trench.
	for (int32 I = 0; I < 10; ++I)
	{
		FSprite& Fire = Add(EKind::Fire);
		Fire.Age = -I * 0.05f;
		Fire.Position = Pad + Out * (100.0f + I * 60.0f) + FVector(0.0, 0.0, 60.0);
		Fire.Velocity = Out * Random.FRandRange(900.0f, 1400.0f) + FVector(0.0, 0.0, Random.FRandRange(50.0f, 200.0f));
		Fire.Drag = 2.5f;
		Fire.Gravity = -100.0f;
		Fire.StartCm = Random.FRandRange(220.0f, 300.0f);
		Fire.EndCm = Random.FRandRange(450.0f, 600.0f);
		Fire.Life = Random.FRandRange(0.8f, 1.3f);
		Fire.FadeIn = 0.02f;
		Fire.FireGain = FireGain * 1.4f;
		Fire.Roll = Random.FRandRange(-30.0f, 30.0f);
		Fire.Tint = BlastFuelSoot;
	}
	// A wall of pale exhaust rolling out along the ground and up round the pad, hanging for half a minute.
	for (int32 I = 0; I < 36; ++I)
	{
		FSprite& Smoke = Add(EKind::Smoke);
		const float Angle = Random.FRandRange(-0.9f, 0.9f);
		const FVector Dir = Out.RotateAngleAxis(FMath::RadiansToDegrees(Angle), FVector::UpVector);
		const bool bUp = I % 4 == 0;
		Smoke.Age = -Random.FRandRange(0.0f, 1.5f);
		Smoke.Position = Pad + (bUp ? FVector(Random.FRandRange(-150.0f, 150.0f), Random.FRandRange(-150.0f, 150.0f), 100.0f) : Dir * 200.0f + FVector(0.0, 0.0, 80.0));
		Smoke.Velocity = bUp ? FVector(0.0, 0.0, Random.FRandRange(150.0f, 400.0f)) : Dir * Random.FRandRange(900.0f, 1700.0f) + FVector(0.0, 0.0, Random.FRandRange(30.0f, 120.0f));
		Smoke.Drag = 1.2f;
		Smoke.Gravity = -18.0f;
		Smoke.Wind = 1.0f;
		Smoke.StartCm = Random.FRandRange(250.0f, 350.0f);
		Smoke.EndCm = Random.FRandRange(900.0f, 1400.0f);
		Smoke.Life = SmokeSeconds * Random.FRandRange(1.5f, 2.4f);
		Smoke.FadeIn = 0.15f;
		Smoke.Opacity = 0.75f;
		Smoke.Glow = 0.4f;
		Smoke.Spin = Random.FRandRange(-6.0f, 6.0f);
		Smoke.Tint = FLinearColor(0.62f, 0.6f, 0.57f);
	}
	FlashAt = Pad + FVector(0.0, 0.0, 300.0);
	FlashAge = 0.0f;
	FlashScale = 3.0f;
	bFlashFire = true;
	if (FlashLight)
	{
		FlashLight->SetWorldLocation(FlashAt);
	}
}

void UBlastFxSubsystem::SpawnMegaBlast(const FVector& Centre, const FVector& Ground, float RadiusM)
{
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	const float SmokeSeconds = FMath::Clamp(GBlastSmokeSeconds.GetValueOnGameThread(), 1.0f, 120.0f);
	const float M = FMath::Clamp(RadiusM / 16.0f, 0.6f, 2.0f);
	// The fireball: a dome of fire 30 m across that churns up and out over three seconds.
	for (int32 I = 0; I < 40; ++I)
	{
		FSprite& Fire = Add(EKind::Fire);
		const FVector Dir = FVector(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(0.0f, 1.0f)).GetSafeNormal();
		Fire.Age = -Random.FRandRange(0.0f, 0.35f);
		Fire.Position = Ground + Dir * Random.FRandRange(0.0f, 600.0f * M) + FVector(0.0, 0.0, 150.0);
		Fire.Velocity = Dir * Random.FRandRange(500.0f, 1100.0f) * M + FVector(0.0, 0.0, 250.0f);
		Fire.Drag = 1.8f;
		Fire.Gravity = -200.0f;
		Fire.Wind = 0.2f;
		Fire.StartCm = Random.FRandRange(700.0f, 1000.0f) * M;
		Fire.EndCm = Random.FRandRange(1300.0f, 1800.0f) * M;
		Fire.Life = Random.FRandRange(2.2f, 3.4f);
		Fire.FadeIn = 0.02f;
		Fire.FireGain = FireGain * 0.8f;
		Fire.Roll = Random.FRandRange(-30.0f, 30.0f);
		Fire.Spin = Random.FRandRange(-8.0f, 8.0f);
		Fire.Tint = BlastSoot;
	}
	// The stem and the cap of the mushroom: fire and then soot rising fast up a column, rolling out wide at the top.
	for (int32 I = 0; I < 30; ++I)
	{
		const float Up = static_cast<float>(I) / 30.0f;
		FSprite& Stem = Add(EKind::Fire);
		Stem.Age = -Up * 0.8f;
		Stem.Position = Ground + FVector(Random.FRandRange(-200.0f, 200.0f) * M, Random.FRandRange(-200.0f, 200.0f) * M, 200.0f);
		Stem.Velocity = FVector(0.0, 0.0, Random.FRandRange(1600.0f, 2600.0f) * M);
		Stem.Drag = 0.7f;
		Stem.Gravity = -50.0f;
		Stem.Wind = 0.4f;
		Stem.StartCm = Random.FRandRange(500.0f, 700.0f) * M;
		Stem.EndCm = Random.FRandRange(1500.0f, 2200.0f) * M;
		Stem.Life = Random.FRandRange(3.0f, 4.5f);
		Stem.FadeIn = 0.05f;
		Stem.FireGain = FireGain * 0.7f;
		Stem.Roll = Random.FRandRange(-30.0f, 30.0f);
		Stem.Tint = BlastSoot;
	}
	for (int32 I = 0; I < 36; ++I)
	{
		FSprite& Cap = Add(EKind::Smoke);
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		Cap.Age = -Random.FRandRange(1.0f, 2.2f);
		Cap.Position = Ground + Out * Random.FRandRange(0.0f, 300.0f) * M + FVector(0.0, 0.0, Random.FRandRange(2500.0f, 4000.0f) * M);
		Cap.Velocity = Out * Random.FRandRange(300.0f, 700.0f) * M + FVector(0.0, 0.0, Random.FRandRange(150.0f, 400.0f));
		Cap.Drag = 0.5f;
		Cap.Gravity = -20.0f;
		Cap.Wind = 1.2f;
		Cap.StartCm = Random.FRandRange(1200.0f, 1800.0f) * M;
		Cap.EndCm = Random.FRandRange(3500.0f, 5000.0f) * M;
		Cap.Life = SmokeSeconds * Random.FRandRange(3.0f, 4.5f);
		Cap.FadeIn = 0.6f;
		Cap.Opacity = 0.8f;
		Cap.Glow = 0.5f;
		Cap.Spin = Random.FRandRange(-4.0f, 4.0f);
		Cap.Tint = FLinearColor::LerpUsingHSV(BlastSoot, BlastDust, Random.FRand() * 0.5f);
	}
	// The smoke column that hangs over the crater for a minute or more.
	for (int32 I = 0; I < 24; ++I)
	{
		FSprite& Column = Add(EKind::Smoke);
		Column.Age = -Random.FRandRange(1.5f, 4.0f);
		Column.Position = Ground + FVector(Random.FRandRange(-400.0f, 400.0f) * M, Random.FRandRange(-400.0f, 400.0f) * M, Random.FRandRange(200.0f, 2500.0f) * M);
		Column.Velocity = FVector(0.0, 0.0, Random.FRandRange(80.0f, 220.0f));
		Column.Drag = 0.4f;
		Column.Gravity = -15.0f;
		Column.Wind = 1.0f;
		Column.StartCm = Random.FRandRange(900.0f, 1300.0f) * M;
		Column.EndCm = Random.FRandRange(2500.0f, 3500.0f) * M;
		Column.Life = SmokeSeconds * Random.FRandRange(4.0f, 6.0f);
		Column.FadeIn = 1.0f;
		Column.Opacity = 0.7f;
		Column.Glow = 0.25f;
		Column.Spin = Random.FRandRange(-4.0f, 4.0f);
		Column.Tint = FLinearColor::LerpUsingHSV(BlastSoot, FLinearColor(0.08f, 0.075f, 0.07f), Random.FRand());
	}
	// The shock ring: a wall of dust racing out along the ground for 40 m and more.
	for (int32 I = 0; I < 64; ++I)
	{
		FSprite& Dust = Add(EKind::Smoke);
		const float Angle = (I + Random.FRandRange(-0.3f, 0.3f)) / 64.0f * 2.0f * PI;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		Dust.Position = Ground + Out * 500.0f * M + FVector(0.0, 0.0, 60.0);
		Dust.Velocity = Out * Random.FRandRange(4500.0f, 6000.0f) * M + FVector(0.0, 0.0, Random.FRandRange(0.0f, 200.0f));
		Dust.Drag = 1.6f;
		Dust.Gravity = -15.0f;
		Dust.Wind = 0.7f;
		Dust.StartCm = 400.0f * M;
		Dust.EndCm = Random.FRandRange(1200.0f, 1700.0f) * M;
		Dust.Life = Random.FRandRange(4.0f, 6.5f);
		Dust.FadeIn = 0.05f;
		Dust.Opacity = 0.6f;
		Dust.Tint = BlastDust;
	}
	// Burning debris flung far out in long arcs, and the crater burning.
	for (int32 I = 0; I < 40; ++I)
	{
		FSprite& Spark = Add(EKind::Spark);
		FVector Dir = Random.VRand();
		Dir.Z = FMath::Abs(Dir.Z) + 0.3f;
		Spark.Position = Ground + FVector(0.0, 0.0, 100.0);
		Spark.Velocity = Dir.GetSafeNormal() * Random.FRandRange(1500.0f, 3500.0f) * M;
		Spark.Gravity = 980.0f;
		Spark.Drag = 0.3f;
		Spark.Life = Random.FRandRange(1.5f, 3.5f);
		Spark.StartCm = Spark.EndCm = Random.FRandRange(6.0f, 14.0f);
		Spark.FireGain = 3.0f;
		Spark.FadeIn = 0.0f;
	}
	for (int32 I = 0; I < 10; ++I)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		const FVector At = Ground + Out * Random.FRandRange(0.0f, RadiusM * 60.0f);
		AddPool(FVector(At.X, At.Y, GroundZAt(At) + 3.0), Random.FRandRange(80.0f, 160.0f) * M, Random.FRandRange(10.0f, 25.0f), 1.0f, true);
	}
	// A heat shimmer as wide as the blast, and a sky-wide flash.
	{
		FSprite& Haze = Add(EKind::Haze);
		Haze.Position = Centre + FVector(0.0, 0.0, 300.0);
		Haze.StartCm = 1000.0f * M;
		Haze.EndCm = 9000.0f * M;
		Haze.Life = 0.7f;
		Haze.FadeIn = 0.0f;
		Haze.Opacity = 0.7f;
	}
	FlashScale = 12.0f;
}

bool UBlastFxSubsystem::SpawnGunFlash(const FVector& Muzzle, const FVector& Direction, const colony::draw::GunFlashLook& Look, bool bHeld)
{
	if (Look.kind == colony::draw::FlashKind::None || !EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 10)
	{
		return false;
	}
	const FVector Dir = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const float Cm = Look.sizeCm;
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	const int32 Frames = bHeld ? MAX_int32 : colony::draw::kFlashFrames;
	const auto Start = [this, Frames](EKind Kind, float Seconds) -> FSprite&
	{
		FSprite& Sprite = Add(Kind);
		Sprite.Life = Seconds;
		Sprite.FadeIn = 0.0f;
		Sprite.Drag = 0.0f;
		Sprite.Hold = Frames;
		return Sprite;
	};
	if (Look.kind == colony::draw::FlashKind::Energy)
	{
		// The plasma burst's own middle frames (it opens dark), one round the muzzle and one drawn out along the shot.
		if (HasFx(EFx::PlasmaImpact))
		{
			for (int32 I = 0; I < 2; ++I)
			{
				FSprite& Burst = Start(EKind::FxPlasma, 0.07f);
				Burst.Position = Muzzle + Dir * Cm * (I == 0 ? 0.1f : 0.6f);
				Burst.StartCm = Burst.EndCm = Cm * (I == 0 ? 1.3f : 0.7f);
				Burst.FrameFrom = 10.0f;
				Burst.FrameTo = 34.0f;
				Burst.Tint = FLinearColor(Look.r, Look.g, Look.b);
				Burst.FireGain = 3.0f;
				if (I == 1)
				{
					Burst.Axis = Dir;
					Burst.Stretch = 2.0f;
					Burst.Roll = 0.0f;
				}
			}
			return true;
		}
	}
	if (bPlumeArt)
	{
		// Burning gas out of the barrel (the rocket motor's flame, M_BlastPlume, whose hot end sits at the muzzle): one long
		// tongue, and shorter ones thrown out to the sides, more of them the bigger the gun.
		const auto Tongue = [this, &Start, &Muzzle, FireGain](const FVector& Way, float Length, float Width, float Gain)
		{
			FSprite& Flame = Start(EKind::Plume, 0.055f);
			Flame.Position = Muzzle + Way * Length * 0.5f;
			Flame.Axis = Way;
			Flame.Stretch = Length / Width;
			Flame.StartCm = Width * 0.9f;
			Flame.EndCm = Width * 1.1f;
			Flame.FireGain = FireGain * Gain;
			Flame.Flip = Random.FRand() * 100.0f;
			Flame.Roll = Random.FRandRange(-4.0f, 4.0f);
		};
		Tongue(Dir, Cm * Random.FRandRange(1.2f, 1.6f), Cm * 0.55f, 2.2f);
		const FVector Side = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::UpVector : FVector::RightVector).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Side, Dir);
		const int32 Jets = Cm < 24.0f ? 2 : Cm < 45.0f ? 3 : 5;
		const float Turn = Random.FRandRange(0.0f, 360.0f);
		for (int32 I = 0; I < Jets; ++I)
		{
			const float Round = FMath::DegreesToRadians(Turn + 360.0f * I / Jets + Random.FRandRange(-20.0f, 20.0f));
			const FVector Out = Side * FMath::Cos(Round) + Up * FMath::Sin(Round);
			Tongue((Dir + Out * Random.FRandRange(0.5f, 1.1f)).GetSafeNormal(), Cm * Random.FRandRange(0.4f, 0.75f), Cm * 0.3f, 1.8f);
		}
	}
	else
	{
		FSprite& Long = Start(EKind::Fire, 0.055f);
		Long.Position = Muzzle + Dir * Cm * 0.4f;
		Long.Axis = Dir;
		Long.Stretch = 2.2f;
		Long.StartCm = Cm * 0.5f;
		Long.EndCm = Cm * 0.6f;
		Long.FrameFrom = 3.0f;
		Long.FrameTo = 7.0f;
		Long.FireGain = FireGain * 3.5f;
		Long.Roll = Random.FRandRange(-15.0f, 15.0f);
		Long.Tint = BlastSoot;
	}
	// The hot ball of gas at the muzzle.
	FSprite& Ball = Start(EKind::Fire, 0.05f);
	Ball.Position = Muzzle + Dir * Cm * 0.15f;
	Ball.StartCm = Cm * 0.45f;
	Ball.EndCm = Cm * 0.6f;
	Ball.FrameFrom = 3.0f;
	Ball.FrameTo = 6.0f;
	Ball.FireGain = FireGain * 3.5f;
	Ball.Tint = BlastSoot;
	// A thin wisp of its smoke hangs a moment, for the next flash to light. Only near: nobody sees it from afar.
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (Camera && FVector::DistSquared(Camera->GetCameraLocation(), Muzzle) < FMath::Square(3000.0) && Sprites.Num() < GBlastMaxSprites.GetValueOnGameThread() / 2)
	{
		FSprite& Wisp = Add(EKind::Smoke);
		Wisp.Position = Muzzle + Dir * Cm * 0.8f;
		Wisp.Velocity = Dir * 90.0f;
		Wisp.Drag = 3.0f;
		Wisp.Gravity = -25.0f;
		Wisp.Wind = 1.0f;
		Wisp.StartCm = Cm * 0.5f;
		Wisp.EndCm = Cm * 2.0f;
		Wisp.Life = Random.FRandRange(0.6f, 0.9f);
		Wisp.FadeIn = 0.04f;
		Wisp.Opacity = 0.12f;
		Wisp.FrameFrom = 6.0f;
		Wisp.FrameTo = 40.0f;
		Wisp.Tint = FLinearColor(0.4f, 0.39f, 0.37f);
	}
	return true;
}

void UBlastFxSubsystem::ReleaseGunFlashes()
{
	for (FSprite& Sprite : Sprites)
	{
		Sprite.Hold = FMath::Min(Sprite.Hold, colony::draw::kFlashFrames);
	}
}

void UBlastFxSubsystem::SpawnBlast(const FVector& Centre, const FVector& Ground, float RadiusM, bool bFire)
{
	const int32 Budget = FMath::Max(0, GBlastMaxSprites.GetValueOnGameThread() - Sprites.Num());
	if (Budget < 20)
	{
		return;
	}
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	const float SmokeSeconds = FMath::Clamp(GBlastSmokeSeconds.GetValueOnGameThread(), 1.0f, 120.0f);

	if (bFire)
	{
		// A molotov is liquid fire (sneed 2026-11-23: "photorealistic proper liquid fire with molotovs"): the bottle bursts,
		// the fuel's vapour goes up in one soft orange whoomp, the fuel itself splashes out as burning drops trailing flame,
		// and the splash lies burning as a carpet of flames, spreading in a moment and dying down over ten seconds or so,
		// under a column of black smoke (the sim lights the ground under it, drawn by AddFlames too).
		const float S = FMath::Clamp(RadiusM / 1.1f, 0.6f, 3.0f);
		const float FuelSeconds = FMath::Clamp(GBlastFuelSeconds.GetValueOnGameThread(), 1.0f, 60.0f);
		// Near enough, the whoomp is a live gas fireball rolling up off the splash, its smoke the simulation's own (sneed
		// 2026-12-14: the incendiary launcher's burst was a flat, painted white blob); then no flipbook flames or smoke here.
		const bool bLiveBurst = SpawnFluidBlast(Ground + FVector(0.0, 0.0, 10.0), RadiusM, true);
		// The whoomp: wide, low and quick, the flipbook's fiery first half.
		for (int32 I = 0; !bLiveBurst && I < 10; ++I)
		{
			FSprite& Fire = Add(EKind::Fire);
			const FVector Out = FVector(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
			Fire.Position = Ground + Out * Random.FRandRange(0.0f, 90.0f * S) + FVector(0.0, 0.0, 40.0);
			Fire.Velocity = Out * Random.FRandRange(150.0f, 320.0f) * S + FVector(0.0, 0.0, Random.FRandRange(120.0f, 260.0f));
			Fire.Drag = 3.0f;
			Fire.Gravity = -180.0f;
			Fire.StartCm = 120.0f * S;
			Fire.EndCm = 240.0f * S;
			Fire.Life = Random.FRandRange(0.7f, 1.1f);
			Fire.FadeIn = 0.03f;
			// Burning fuel stays hot: only the flipbook's fiery first half (PC round 6: the whole flipbook read as a smoky blob).
			Fire.FrameTo = 32.0f;
			Fire.FireGain = FireGain * 1.3f;
			Fire.Roll = Random.FRandRange(-25.0f, 25.0f);
			Fire.Tint = BlastSoot;
			Fire.Wind = 0.3f;
		}
		// The splash on the ground: one pool where it burst and a few lobes splashed out round it, so the burning patch is
		// ragged rather than a disc.
		const float MainCm = RadiusM * 100.0f * 0.8f;
		AddPool(Ground, MainCm, FuelSeconds * Random.FRandRange(0.9f, 1.1f), 1.0f, false);
		const int32 Lobes = 3 + Random.RandHelper(3);
		for (int32 I = 0; I < Lobes; ++I)
		{
			const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
			const FVector At = Ground + Out * MainCm * Random.FRandRange(0.6f, 1.1f);
			AddPool(FVector(At.X, At.Y, GroundZAt(At) + 3.0), MainCm * Random.FRandRange(0.3f, 0.5f), FuelSeconds * Random.FRandRange(0.5f, 0.8f), 0.8f, false);
		}
		// The drops: flung out low and fast, falling in arcs of flame.
		const int32 DropCount = FMath::RoundToInt32(16.0f * S);
		for (int32 I = 0; I < DropCount; ++I)
		{
			const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
			const FVector Velocity = Out * Random.FRandRange(220.0f, 620.0f) * FMath::Sqrt(S) + FVector(0.0, 0.0, Random.FRandRange(150.0f, 480.0f));
			AddDrop(Ground + Out * Random.FRandRange(10.0f, 40.0f) + FVector(0.0, 0.0, 25.0), Velocity, Random.FRandRange(16.0f, 38.0f), FuelSeconds * Random.FRandRange(0.25f, 0.6f), false);
		}
		// The first billow of black smoke off the whoomp (the pools keep the column going).
		for (int32 I = 0; !bLiveBurst && I < 6; ++I)
		{
			FSprite& Smoke = Add(EKind::Smoke);
			Smoke.Age = -Random.FRandRange(0.2f, 0.8f);
			Smoke.Position = Ground + FVector(Random.FRandRange(-60.0f, 60.0f) * S, Random.FRandRange(-60.0f, 60.0f) * S, Random.FRandRange(80.0f, 160.0f));
			Smoke.Velocity = FVector(0.0, 0.0, Random.FRandRange(60.0f, 110.0f));
			Smoke.Drag = 0.4f;
			Smoke.Gravity = -10.0f;
			Smoke.Wind = 1.0f;
			Smoke.StartCm = 120.0f * S;
			Smoke.EndCm = Random.FRandRange(380.0f, 520.0f) * S;
			Smoke.Life = SmokeSeconds * Random.FRandRange(0.45f, 0.65f);
			Smoke.FadeIn = 0.5f;
			Smoke.Opacity = 0.8f;
			Smoke.Glow = 0.3f;
			Smoke.Spin = Random.FRandRange(-8.0f, 8.0f);
			Smoke.Tint = FLinearColor(0.03f, 0.028f, 0.026f);
		}
		// Glass and burning fuel spattering out.
		for (int32 I = 0; I < 18; ++I)
		{
			FSprite& Spark = Add(EKind::Spark);
			FVector Dir = Random.VRand();
			Dir.Z = FMath::Abs(Dir.Z) * 0.8f + 0.2f;
			Spark.Position = Ground + FVector(0.0, 0.0, 20.0);
			Spark.Velocity = Dir.GetSafeNormal() * Random.FRandRange(300.0f, 900.0f);
			Spark.Gravity = 980.0f;
			Spark.Drag = 0.8f;
			Spark.Life = Random.FRandRange(0.5f, 1.2f);
			Spark.StartCm = Spark.EndCm = 2.5f;
			Spark.FireGain = 3.0f;
			Spark.FadeIn = 0.0f;
		}
		return;
	}

	const float S = FMath::Clamp(RadiusM / 1.9f, 0.4f, 4.0f);
	const float Root = FMath::Sqrt(S);
	// A near blast is a live gas simulation as well (BlastFluid.cpp): then only two flipbook lumps under it.
	const bool bFluid = SpawnFluidBlast(Centre, RadiusM);
	if (RadiusM >= 10.0f)
	{
		SpawnMegaBlast(Centre, Ground, RadiusM);
	}

	// The flash: a white-hot ball for a tenth of a second (the live fireball's own first moment instead, near).
	if (!bFluid)
	{
		FSprite& Flash = Add(EKind::Fire);
		Flash.Position = Centre + FVector(0.0, 0.0, 50.0);
		Flash.StartCm = 380.0f * S;
		Flash.EndCm = 500.0f * S;
		Flash.Life = 0.14f;
		Flash.FadeIn = 0.0f;
		Flash.FrameFrom = 0.0f;
		Flash.FrameTo = 2.0f;
		Flash.FireGain = FireGain * 3.0f;
		Flash.Roll = Random.FRandRange(-20.0f, 20.0f);
		Flash.Tint = BlastSoot;
	}
	// The fireball: a few lumps thrown out and up, each a flipbook from white-hot to dark smoke (seven, so the ball reads
	// as many billows rather than a few big squares).
	for (int32 I = 0; I < (bFluid ? 0 : 7); ++I)
	{
		FSprite& Fire = Add(EKind::Fire);
		const FVector Out = Random.VRand();
		Fire.Position = Centre + Out * Random.FRandRange(0.0f, 50.0f * S) + FVector(0.0, 0.0, 50.0);
		Fire.Velocity = FVector(Out.X, Out.Y, FMath::Abs(Out.Z)) * 160.0f * S + FVector(0.0, 0.0, 120.0f);
		Fire.Drag = 3.0f;
		Fire.Gravity = -60.0f;
		Fire.Wind = 0.3f;
		// The flipbook's ball fills about 40% of its square at first, so this makes a fireball about 2.5 m across that
		// swells to 4 m (PC round 3: 2 m squares read as a head-sized glow).
		Fire.StartCm = Random.FRandRange(300.0f, 370.0f) * S;
		Fire.EndCm = Random.FRandRange(450.0f, 570.0f) * S;
		Fire.Life = Random.FRandRange(1.3f, 1.8f);
		Fire.FadeIn = 0.02f;
		// Under full brightness the 512 px billows burned out to flat white with dark holes (PC round 12): a little less, so
		// the ball reads yellow and orange with its lumps showing (the flash above stays white-hot).
		Fire.FireGain = FireGain * 0.6f;
		Fire.Roll = Random.FRandRange(-20.0f, 20.0f);
		Fire.Spin = Random.FRandRange(-10.0f, 10.0f);
		Fire.Tint = BlastSoot;
	}
	// The smoke: a cloud of soot and dust that lifts, swells and drifts with the wind for 10 to 20 seconds.
	for (int32 I = 0; I < 8; ++I)
	{
		FSprite& Smoke = Add(EKind::Smoke);
		const FVector Out = FVector(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
		Smoke.Age = -Random.FRandRange(0.1f, 0.6f);
		Smoke.Position = Centre + Out * Random.FRandRange(0.0f, 80.0f * S) + FVector(0.0, 0.0, Random.FRandRange(30.0f, 150.0f) * S);
		Smoke.Velocity = Out * Random.FRandRange(30.0f, 90.0f) * S + FVector(0.0, 0.0, Random.FRandRange(40.0f, 90.0f));
		Smoke.Drag = 0.6f;
		Smoke.Gravity = -15.0f;
		Smoke.Wind = 1.0f;
		// A bigger blast makes more of a cloud, but not one as many times wider (PC round 2: a 5 m blast hid the sky).
		Smoke.StartCm = 180.0f * Root;
		Smoke.EndCm = Random.FRandRange(420.0f, 600.0f) * Root;
		Smoke.Life = SmokeSeconds * Random.FRandRange(0.7f, 1.2f);
		Smoke.FadeIn = 0.4f;
		Smoke.Opacity = 0.65f;
		Smoke.Glow = 0.35f;
		Smoke.Spin = Random.FRandRange(-8.0f, 8.0f);
		const float Mix = Random.FRand();
		Smoke.Tint = FLinearColor::LerpUsingHSV(BlastSoot, GroundDust, Mix * 0.8f);
	}
	// Dirt thrown up from the ground under the blast, falling back as a brown haze.
	for (int32 I = 0; I < 7; ++I)
	{
		FSprite& Dirt = Add(EKind::Smoke);
		Dirt.Position = Ground + FVector(Random.FRandRange(-30.0f, 30.0f), Random.FRandRange(-30.0f, 30.0f), 20.0f);
		Dirt.Velocity = FVector(Random.FRandRange(-150.0f, 150.0f), Random.FRandRange(-150.0f, 150.0f), Random.FRandRange(500.0f, 900.0f) * Root);
		Dirt.Gravity = 600.0f;
		Dirt.Drag = 1.5f;
		Dirt.Wind = 0.4f;
		Dirt.StartCm = 60.0f * S;
		Dirt.EndCm = 240.0f * S;
		Dirt.Life = Random.FRandRange(2.0f, 3.5f);
		Dirt.FadeIn = 0.05f;
		Dirt.Opacity = 0.9f;
		Dirt.FrameFrom = 0.0f;
		Dirt.FrameTo = 63.0f;
		Dirt.Tint = GroundSoil;
	}
	// Jets of soil: a cone of dark earth flung up from the crater in streaks, the first thing a ground blast shows past its
	// flash, which then rains back down (sneed 2026-11-22: make blasts look high quality).
	const int32 Jets = FMath::Clamp(FMath::RoundToInt(12.0f * Root), 8, 30);
	for (int32 I = 0; I < Jets; ++I)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float Lean = Random.FRandRange(0.15f, 0.6f);
		const FVector Dir = FVector(FMath::Cos(Angle) * Lean, FMath::Sin(Angle) * Lean, 1.0f).GetSafeNormal();
		for (int32 Along = 0; Along < 5; ++Along)
		{
			// Five blobs down each jet, the tip fastest, so a jet stretches out into a spray as it flies (PC round 12: three big
			// blobs flew apart and read as separate puffs in the sky).
			FSprite& Jet = Add(EKind::Smoke);
			Jet.Position = Ground + Dir * (15.0f + 10.0f * Along) + FVector(0.0, 0.0, 10.0);
			Jet.Velocity = Dir * Random.FRandRange(700.0f, 1150.0f) * Root * (1.0f - 0.15f * Along);
			Jet.Gravity = 980.0f;
			Jet.Drag = 1.3f;
			Jet.Wind = 0.3f;
			Jet.StartCm = (22.0f - 2.5f * Along) * S;
			Jet.EndCm = Random.FRandRange(90.0f, 140.0f) * S;
			Jet.Life = Random.FRandRange(1.2f, 2.0f);
			Jet.FadeIn = 0.02f;
			Jet.Opacity = 0.85f;
			Jet.FrameFrom = 2.0f;
			Jet.FrameTo = 63.0f;
			Jet.Spin = Random.FRandRange(-40.0f, 40.0f);
			Jet.Tint = FLinearColor::LerpUsingHSV(GroundSoil, FLinearColor(0.06f, 0.045f, 0.03f), Random.FRand());
		}
	}
	// The shock wave: a ring of dust racing out along the ground and stopping a few metres out.
	const int32 Ring = FMath::Clamp(FMath::RoundToInt(20.0f * Root), 12, 40);
	for (int32 I = 0; I < Ring; ++I)
	{
		FSprite& Dust = Add(EKind::Smoke);
		const float Angle = (I + Random.FRandRange(-0.3f, 0.3f)) / Ring * 2.0f * PI;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		Dust.Position = Ground + Out * 40.0f * S + FVector(0.0, 0.0, 25.0);
		Dust.Velocity = Out * Random.FRandRange(1100.0f, 1600.0f) * Root + FVector(0.0, 0.0, Random.FRandRange(0.0f, 60.0f));
		Dust.Drag = 3.5f;
		Dust.Gravity = -20.0f;
		Dust.Wind = 0.6f;
		Dust.StartCm = 70.0f * S;
		Dust.EndCm = Random.FRandRange(250.0f, 350.0f) * S;
		Dust.Life = Random.FRandRange(2.5f, 4.0f);
		Dust.FadeIn = 0.05f;
		Dust.Opacity = 0.55f;
		Dust.Tint = GroundDust;
	}
	// The dust wall (sneed 2026-12-09: "photo realism and physics"): what the shock wave lifts off the ground doesn't stop at
	// the ring, it rolls on outward as a low wall of churning dust in the ground's colour, billowing taller as it slows, then
	// hangs and drifts away on the wind. Two waves: the fast front and a slower, denser body behind it.
	for (int32 Wave = 0; Wave < 2; ++Wave)
	{
		const int32 Count = FMath::Clamp(FMath::RoundToInt((Wave == 0 ? 22.0f : 16.0f) * Root), 12, 48);
		for (int32 I = 0; I < Count; ++I)
		{
			FSprite& Wall = Add(EKind::Smoke);
			const float Angle = (I + Random.FRandRange(-0.4f, 0.4f)) / Count * 2.0f * PI;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
			Wall.Age = Wave == 0 ? -Random.FRandRange(0.02f, 0.08f) : -Random.FRandRange(0.15f, 0.35f);
			Wall.Position = Ground + Out * (60.0f + 30.0f * Wave) * S + FVector(0.0, 0.0, 35.0 + 20.0 * Wave);
			Wall.Velocity = Out * (Wave == 0 ? Random.FRandRange(900.0f, 1300.0f) : Random.FRandRange(450.0f, 700.0f)) * Root +
							FVector(0.0, 0.0, Random.FRandRange(20.0f, 90.0f));
			Wall.Drag = Wave == 0 ? 1.6f : 1.2f;
			Wall.Gravity = -12.0f;
			Wall.Wind = 0.8f;
			Wall.StartCm = (Wave == 0 ? 110.0f : 160.0f) * S;
			Wall.EndCm = Random.FRandRange(420.0f, 620.0f) * Root * (Wave == 0 ? 1.0f : 1.2f);
			Wall.Life = Random.FRandRange(6.0f, 10.0f) * (Wave == 0 ? 1.0f : 1.3f);
			Wall.FadeIn = 0.08f;
			Wall.Opacity = Wave == 0 ? 0.5f : 0.62f;
			Wall.Spin = Random.FRandRange(-10.0f, 10.0f);
			Wall.FrameFrom = Random.FRandRange(0.0f, 8.0f);
			Wall.Tint = FLinearColor::LerpUsingHSV(GroundDust, GroundSoil, Random.FRand() * 0.4f);
			++SurgePuffs;
		}
	}
	// Heat shimmer: a ring of bent light swelling out in a third of a second.
	{
		FSprite& Haze = Add(EKind::Haze);
		Haze.Position = Centre + FVector(0.0, 0.0, 60.0);
		Haze.StartCm = 120.0f * S;
		Haze.EndCm = 1100.0f * S;
		Haze.Life = 0.35f;
		Haze.FadeIn = 0.0f;
		Haze.Opacity = 0.6f;
	}
	// More detail in the ball (sneed 2026-11-23: "far more realistic detailed explosions"): small white-hot pockets burning
	// out inside it in half a second, so it reads as a churning ball rather than a few big billows.
	for (int32 I = 0; I < (bFluid ? 0 : 6); ++I)
	{
		FSprite& Core = Add(EKind::Fire);
		const FVector Out = Random.VRand();
		Core.Age = -Random.FRandRange(0.0f, 0.12f);
		Core.Position = Centre + Out * Random.FRandRange(20.0f, 90.0f * S) + FVector(0.0, 0.0, 60.0 * S);
		Core.Velocity = Out * 220.0f * S + FVector(0.0, 0.0, 150.0f);
		Core.Drag = 4.0f;
		Core.Gravity = -100.0f;
		Core.StartCm = Random.FRandRange(140.0f, 210.0f) * S;
		Core.EndCm = Random.FRandRange(220.0f, 300.0f) * S;
		Core.Life = Random.FRandRange(0.45f, 0.75f);
		Core.FadeIn = 0.02f;
		Core.FrameFrom = 0.0f;
		Core.FrameTo = 18.0f;
		Core.FireGain = FireGain * 1.1f;
		Core.Roll = Random.FRandRange(-180.0f, 180.0f);
		Core.Spin = Random.FRandRange(-40.0f, 40.0f);
		Core.Tint = BlastSoot;
	}
	// The hot cloud lifts: a column of soot rising off the ball over the next seconds, lit orange from below at first, so the
	// smoke climbs into a stem and cap instead of only spreading.
	for (int32 I = 0; I < 6; ++I)
	{
		FSprite& Stem = Add(EKind::Smoke);
		Stem.Age = -Random.FRandRange(0.25f, 1.1f);
		Stem.Position = Centre + FVector(Random.FRandRange(-40.0f, 40.0f) * S, Random.FRandRange(-40.0f, 40.0f) * S, (120.0f + 70.0f * I) * Root);
		Stem.Velocity = FVector(0.0, 0.0, Random.FRandRange(150.0f, 240.0f) * Root);
		Stem.Drag = 0.5f;
		Stem.Gravity = -25.0f;
		Stem.Wind = 1.0f;
		Stem.StartCm = 170.0f * Root;
		Stem.EndCm = Random.FRandRange(480.0f, 640.0f) * Root;
		Stem.Life = SmokeSeconds * Random.FRandRange(0.8f, 1.1f);
		Stem.FadeIn = 0.35f;
		Stem.Opacity = 0.7f;
		Stem.Glow = 0.8f;
		Stem.Spin = Random.FRandRange(-6.0f, 6.0f);
		Stem.Tint = FLinearColor::LerpUsingHSV(BlastSoot, FLinearColor(0.05f, 0.047f, 0.044f), Random.FRand());
	}
	// Burning bits flung out of the ball, trailing smoke and flame, that smoulder a moment where they land; and little fires
	// left in the crater.
	const int32 Burning = FMath::Clamp(FMath::RoundToInt32(7.0f * Root), 4, 16);
	for (int32 I = 0; I < Burning; ++I)
	{
		FVector Dir = Random.VRand();
		Dir.Z = FMath::Abs(Dir.Z) * 0.9f + 0.35f;
		AddDrop(Centre + FVector(0.0, 0.0, 40.0), Dir.GetSafeNormal() * Random.FRandRange(600.0f, 1300.0f) * Root, Random.FRandRange(10.0f, 20.0f), Random.FRandRange(1.5f, 4.0f), true);
	}
	for (int32 I = 0; I < 3; ++I)
	{
		const FVector At = Ground + FVector(Random.FRandRange(-60.0f, 60.0f) * S, Random.FRandRange(-60.0f, 60.0f) * S, 3.0f);
		AddPool(At, Random.FRandRange(20.0f, 35.0f) * Root, Random.FRandRange(1.5f, 3.5f), 0.7f, true);
	}
	// Hot fragments: fast glowing streaks, and slower embers that fall.
	const int32 Fragments = FMath::Clamp(FMath::RoundToInt(40.0f * S), 15, 120);
	for (int32 I = 0; I < Fragments + 10; ++I)
	{
		const bool bEmber = I >= Fragments;
		FSprite& Spark = Add(EKind::Spark);
		FVector Dir = Random.VRand();
		Dir.Z = FMath::Abs(Dir.Z) * 0.8f + 0.1f;
		Spark.Position = Centre + FVector(0.0, 0.0, 30.0);
		Spark.Velocity = Dir.GetSafeNormal() * (bEmber ? Random.FRandRange(300.0f, 800.0f) : Random.FRandRange(1500.0f, 3500.0f));
		Spark.Gravity = 980.0f;
		Spark.Drag = bEmber ? 1.2f : 0.6f;
		Spark.Life = bEmber ? Random.FRandRange(1.2f, 2.2f) : Random.FRandRange(0.25f, 0.7f);
		Spark.StartCm = Spark.EndCm = bEmber ? 2.0f : 3.0f;
		Spark.FireGain = bEmber ? 2.0f : 5.0f;
		Spark.FadeIn = 0.0f;
	}
}

void UBlastFxSubsystem::SpawnScorch(const FVector& Ground, const FVector& GroundNormal, float RadiusM, float Strength)
{
	if (!ScorchInstances)
	{
		return;
	}
	if (Scorches.Num() >= BlastMaxScorches)
	{
		Scorches.RemoveAt(0);
	}
	// The drawn ground can stand above the sim's height there; find the surface that is really drawn (visible static or
	// dynamic geometry, not a pawn and not the debris' hidden floor), as the blood's stains do. PC rounds 3 to 6: the
	// mark was never seen.
	FVector At = Ground;
	FVector Normal = GroundNormal;
	if (UWorld* World = GetWorld())
	{
		TArray<FHitResult> Hits;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BlastScorchGround), true);
		World->LineTraceMultiByObjectType(Hits, Ground + FVector(0.0, 0.0, 60.0), Ground - FVector(0.0, 0.0, 60.0), Objects, Params);
		for (const FHitResult& Hit : Hits)
		{
			const UPrimitiveComponent* Component = Hit.GetComponent();
			// Only a surface at the ground's own height (a floor, a paved path): never the top of a plant, a sandbag, a
			// barricade or a roof the trace met first, which left the mark floating (the open ground has no collision).
			if (Component && Component->IsVisible() && !Component->bHiddenInGame && !Cast<APawn>(Hit.GetActor()) &&
				FMath::Abs(Hit.ImpactPoint.Z - Ground.Z) <= BlastScorchSurfaceCm)
			{
				At = Hit.ImpactPoint;
				Normal = Hit.ImpactNormal.Z > 0.5 ? FVector(Hit.ImpactNormal) : GroundNormal;
				break;
			}
		}
		UE_LOG(LogBlastFx, Display, TEXT("Scorch at %s (sim ground %.0f cm, %d hits below)"), *At.ToString(), Ground.Z, Hits.Num());
	}
	const float SizeCm = RadiusM * 200.0f * Random.FRandRange(0.7f, 0.9f);
	// Flat on the ground (the plane's +Z along the ground's normal), turned at random, a few centimetres up so it never
	// sinks into the terrain between its corners.
	const float Turn = Random.FRand() * 2.0f * PI;
	const FVector Along = FVector::VectorPlaneProject(FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0f), Normal).GetSafeNormal();
	const FQuat Facing = FRotationMatrix::MakeFromZX(Normal, Along).ToQuat();
	FScorch& Mark = Scorches.AddDefaulted_GetRef();
	Mark.Where = FTransform(Facing, At + Normal * 4.0, FVector(SizeCm / 100.0f, SizeCm / 100.0f, 1.0f));
	Mark.Strength = Random.FRandRange(0.85f, 1.0f) * FMath::Clamp(Strength, 0.0f, 1.0f);
	DimScorch(Mark);
}

namespace
{
	/** A scorch over a body that burst is drawn at most this strong, and a burst counts for this long (s). */
	constexpr float BlastScorchOverGore = 0.3f;
	constexpr float BlastGoreBurstSeconds = 4.0f;
}

void UBlastFxSubsystem::DimScorch(FScorch& Mark) const
{
	const FVector Centre = Mark.Where.GetLocation();
	const double Half = Mark.Where.GetScale3D().X * 50.0;
	for (const FGoreBurstMark& Burst : GoreBursts)
	{
		if (BurstClock - Burst.Seconds <= BlastGoreBurstSeconds && FVector::Dist2D(Centre, Burst.At) <= Half + Burst.RadiusCm)
		{
			Mark.Strength = FMath::Min(Mark.Strength, BlastScorchOverGore);
		}
	}
}

void UBlastFxSubsystem::NoteGoreBurst(const FVector& At, float RadiusCm)
{
	GoreBursts.RemoveAll([this](const FGoreBurstMark& Old) { return BurstClock - Old.Seconds > BlastGoreBurstSeconds; });
	GoreBursts.Add(FGoreBurstMark{At, RadiusCm, BurstClock});
	for (FScorch& Mark : Scorches)
	{
		DimScorch(Mark);
	}
}

void UBlastFxSubsystem::ClearForTest()
{
	Teardown();
}

void UBlastFxSubsystem::AddScorchForTest(float MapX, float MapY, float RadiusM)
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || !EnsureScene())
	{
		return;
	}
	SpawnScorch(Source->SimToWorld(MapX, MapY, 0), FVector::UpVector, RadiusM);
}

void UBlastFxSubsystem::AddTrail(const FVector& At, const FVector& Back, const FString& Kind, float DeltaTime)
{
	if (!EnsureScene() || DeltaTime <= 0.0f || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 100)
	{
		return;
	}
	// A cruise missile (visual.trail "missile", sneed 2026-12-06) trails as a rocket does, four times as big, its smoke
	// hanging three times as long: a contrail across the sky.
	const bool bMissile = Kind == TEXT("missile");
	const bool bRocket = Kind == TEXT("rocket") || bMissile;
	const float Big = bMissile ? 4.0f : 1.0f;
	const bool bFlame = Kind == TEXT("flame");
	// Puffs a second, whatever the frame rate; spread back along the way it came so they don't bunch at the frame's end.
	// A rocket's smoke is a thin trail behind it (sneed 2026-11-24: a third of the old radius): more, smaller puffs, so it
	// stays one unbroken line.
	const float Rate = bRocket ? 90.0f : (bFlame ? 30.0f : 20.0f);
	const int32 Count = FMath::Clamp(FMath::FloorToInt32(DeltaTime * Rate + Random.FRand()), 0, bRocket ? 10 : 6);
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	// A burning shell with live fire on trails glowing sparks of burning fuel, not flipbook flame cards (sneed 2026-12-14).
	const ULiveFireSubsystem* LiveTrail = bFlame && GetWorld() ? GetWorld()->GetSubsystem<ULiveFireSubsystem>() : nullptr;
	const bool bSparkTrail = LiveTrail && LiveTrail->IsOn();
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector Where = At + Back * Random.FRandRange(30.0f, 70.0f) * Big + Random.VRand() * (bRocket ? 1.5f : 4.0f) * Big;
		if (bFlame && bSparkTrail)
		{
			FSprite& Glow = Add(EKind::Spark);
			Glow.Position = At + Random.VRand() * 2.0f;
			Glow.Velocity = Random.VRand() * 30.0f + FVector(0.0, 0.0, 40.0);
			Glow.Gravity = 150.0f;
			Glow.Drag = 2.0f;
			Glow.Life = Random.FRandRange(0.15f, 0.3f);
			Glow.StartCm = Random.FRandRange(3.0f, 5.0f);
			Glow.EndCm = 0.8f;
			Glow.FireGain = 2.6f;
			Glow.FadeIn = 0.0f;
			continue;
		}
		if (bFlame)
		{
			FSprite& Fire = Add(EKind::Fire);
			Fire.Position = At + Random.VRand() * 3.0f;
			Fire.Velocity = FVector(0.0, 0.0, 60.0);
			Fire.StartCm = 18.0f;
			Fire.EndCm = 10.0f;
			Fire.Life = Random.FRandRange(0.15f, 0.25f);
			Fire.FadeIn = 0.02f;
			Fire.FrameFrom = 4.0f;
			Fire.FrameTo = 24.0f;
			Fire.FireGain = FireGain * 1.3f;
			Fire.Tint = BlastSoot;
			continue;
		}
		FSprite& Smoke = Add(EKind::Smoke);
		Smoke.Position = Where;
		Smoke.Velocity = Random.VRand() * (bRocket ? 13.0f : 15.0f) + FVector(0.0, 0.0, bRocket ? 5.0 : 15.0);
		Smoke.Drag = 1.5f;
		Smoke.Gravity = -12.0f;
		Smoke.Wind = 0.7f;
		// A flipbook's early cloud fills only about a third of its square: these sizes make a trail about half a metre wide
		// at once, swelling to a couple of metres (PC round 13: 22 cm puffs were dots at 13 m).
		Smoke.StartCm = (bRocket ? 24.0f : 25.0f) * Big;
		Smoke.EndCm = (bRocket ? Random.FRandRange(95.0f, 125.0f) : Random.FRandRange(90.0f, 140.0f)) * Big;
		Smoke.Life = (bRocket ? Random.FRandRange(3.0f, 4.2f) : Random.FRandRange(1.0f, 1.6f)) * (bMissile ? 3.0f : 1.0f);
		Smoke.FadeIn = 0.03f;
		Smoke.Opacity = bRocket ? 0.7f : 0.45f;
		Smoke.FrameFrom = 6.0f;
		Smoke.FrameTo = 63.0f;
		Smoke.Spin = Random.FRandRange(-20.0f, 20.0f);
		// Rocket exhaust is pale grey; the first moments glow from the motor.
		Smoke.Tint = bRocket ? FLinearColor(0.42f, 0.41f, 0.39f) : FLinearColor(0.3f, 0.29f, 0.28f);
		Smoke.Glow = bRocket ? 0.6f : 0.0f;
	}
	if (bRocket && bPlumeArt)
	{
		// The motor's exhaust (sneed 2026-12-10: "the rocket missile fire plume is low painted"): one drawn flame per frame,
		// M_BlastPlume's white-hot core at the nozzle and a turbulent tongue streaming back, its length flickering frame to
		// frame, plus a short soft glow round the nozzle. (The rocket's model is about 55 cm long round `At`: its nozzle is
		// 27 cm back.)
		const float Flicker = Random.FRandRange(0.85f, 1.15f);
		const float Length = 95.0f * Flicker * Big;
		const float Width = 26.0f * Big;
		FSprite& Plume = Add(EKind::Plume);
		Plume.Position = At + Back * (27.0f * Big + Length * 0.5f);
		Plume.Axis = Back;
		Plume.Stretch = Length / Width;
		Plume.StartCm = Plume.EndCm = Width;
		Plume.Life = FMath::Max(DeltaTime * 1.5f, 0.04f);
		Plume.FadeIn = 0.0f;
		Plume.Opacity = 1.0f;
		Plume.FireGain = FireGain * 1.6f;
		Plume.Flip = Random.FRand() * 100.0f;
		Plume.Roll = Random.FRandRange(-3.0f, 3.0f);
		FSprite& Glow = Add(EKind::Plume);
		Glow.Position = At + Back * 30.0f * Big;
		Glow.Axis = Back;
		Glow.Stretch = 1.4f;
		Glow.StartCm = Glow.EndCm = 30.0f * Big;
		Glow.Life = Plume.Life;
		Glow.FadeIn = 0.0f;
		Glow.Opacity = 0.6f;
		Glow.FireGain = FireGain * 0.8f;
		Glow.Flip = Plume.Flip + 37.0f;
	}
	else if (bRocket)
	{
		// The motor's flame: one bright short-lived blob right behind it each frame.
		FSprite& Fire = Add(EKind::Fire);
		// (The rocket's model is about 55 cm long round `At`: its nozzle is 27 cm back.)
		Fire.Position = At + Back * 32.0f * Big;
		Fire.StartCm = Random.FRandRange(48.0f, 64.0f) * Big;
		Fire.EndCm = 26.0f * Big;
		Fire.Life = FMath::Max(DeltaTime * 1.5f, 0.03f);
		Fire.FadeIn = 0.0f;
		Fire.FrameFrom = 0.0f;
		Fire.FrameTo = 4.0f;
		Fire.FireGain = FireGain * 2.5f;
		Fire.Roll = Random.FRandRange(-180.0f, 180.0f);
		Fire.Tint = BlastSoot;
		// A strong thrust plume (sneed 2026-11-23): a white-hot core right at the nozzle and a long tongue of flame streaming
		// back, each piece drawn long along the line of flight, flickering in length frame to frame.
		const float Flicker = Random.FRandRange(0.8f, 1.2f);
		for (int32 Tongue = 0; Tongue < 4; ++Tongue)
		{
			FSprite& Plume = Add(EKind::Fire);
			Plume.Position = At + Back * (36.0f + 30.0f * Tongue * Flicker) * Big + Random.VRand() * 2.0f;
			Plume.Velocity = Back * 400.0f;
			Plume.Axis = Back;
			Plume.Stretch = Tongue == 0 ? 2.2f : 2.8f;
			Plume.StartCm = (Tongue == 0 ? 30.0f : 34.0f - 6.0f * Tongue) * Flicker * Big;
			Plume.EndCm = Plume.StartCm * 0.6f;
			Plume.Life = FMath::Max(DeltaTime * 1.5f, 0.04f);
			Plume.FadeIn = 0.0f;
			Plume.FrameFrom = 0.0f;
			Plume.FrameTo = Tongue == 0 ? 2.0f : 8.0f;
			Plume.FireGain = FireGain * (Tongue == 0 ? 3.5f : 2.4f - 0.45f * Tongue);
			Plume.Roll = Random.FRandRange(-6.0f, 6.0f);
			Plume.Tint = BlastSoot;
		}
	}
	if (bRocket)
	{
		// The motor lights what it flies past (the nearest rocket to the camera gets the light).
		if (MotorLight)
		{
			APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
			const double Away = Camera ? FVector::DistSquared(Camera->GetCameraLocation(), At) : 0.0;
			if (MotorAge > 0.05f || MotorNearest <= 0.0 || Away <= MotorNearest)
			{
				MotorNearest = Away;
				MotorAge = 0.0f;
				MotorLight->SetWorldLocation(At + Back * 40.0f);
			}
		}
	}
}

void UBlastFxSubsystem::AddTrailForTest(const FVector& From, const FVector& To, float Seconds)
{
	if (!EnsureScene() || Seconds <= 0.0f)
	{
		return;
	}
	const FVector Back = (From - To).GetSafeNormal();
	const int32 Frames = FMath::Max(1, FMath::RoundToInt32(Seconds * 60.0f));
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		const int32 Before = Sprites.Num();
		const float Born = Seconds * Frame / Frames;
		AddTrail(FMath::Lerp(From, To, static_cast<float>(Frame) / Frames), Back, TEXT("rocket"), 1.0f / 60.0f);
		// Aged as if laid down when the rocket passed (the nozzle flames of earlier frames are gone by now).
		for (int32 I = Before; I < Sprites.Num(); ++I)
		{
			Sprites[I].Age = Seconds - Born;
			if ((Sprites[I].Kind == EKind::Fire || Sprites[I].Kind == EKind::Plume) && Frame < Frames - 1)
			{
				Sprites[I].Age = Sprites[I].Life;
			}
		}
	}
}

void UBlastFxSubsystem::AddEntrySmoke(const FVector& At, const FVector& Velocity, float StartCm, float EndCm, float Life, float Opacity, const FLinearColor& Tint, float Glow)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 200)
	{
		return;
	}
	FSprite& Smoke = Add(EKind::Smoke);
	Smoke.Position = At;
	Smoke.Velocity = Velocity;
	Smoke.Drag = 0.6f;
	Smoke.Gravity = -4.0f;
	Smoke.Wind = 1.0f;
	Smoke.StartCm = StartCm;
	Smoke.EndCm = EndCm;
	Smoke.Life = FMath::Max(0.5f, Life);
	Smoke.FadeIn = 0.05f;
	Smoke.Opacity = FMath::Clamp(Opacity, 0.0f, 1.0f);
	Smoke.FrameFrom = 4.0f;
	Smoke.FrameTo = 63.0f;
	Smoke.Spin = Random.FRandRange(-12.0f, 12.0f);
	Smoke.Roll = Random.FRandRange(0.0f, 360.0f);
	Smoke.Tint = Tint;
	Smoke.Glow = FMath::Clamp(Glow, 0.0f, 1.0f);
}

void UBlastFxSubsystem::AddDebrisTrail(const FVector& At, float SizeCm)
{
	if (!Holder || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread())
	{
		return;
	}
	FSprite& Dust = Add(EKind::Smoke);
	Dust.Position = At;
	Dust.Velocity = FVector(0.0, 0.0, 20.0);
	Dust.Drag = 1.0f;
	Dust.Wind = 0.5f;
	Dust.StartCm = SizeCm;
	Dust.EndCm = SizeCm * 3.5f;
	Dust.Life = Random.FRandRange(0.9f, 1.5f);
	Dust.FadeIn = 0.05f;
	Dust.Opacity = 0.45f;
	Dust.FrameFrom = 10.0f;
	Dust.FrameTo = 63.0f;
	Dust.Tint = BlastSoil;
}

void UBlastFxSubsystem::AddDirtImpact(const FVector& At, const FVector& Up, float Strength)
{
	if (AddSurfaceImpact(At, Up, Up, Strength, EImpactDust::Soil))
	{
		++DirtImpacts;
	}
}

namespace
{
	/** How an impact's dust looks on one surface (AddSurfaceImpact). Colours are linear albedo, lit by the scene. */
	struct FImpactDustLook
	{
		FLinearColor Dust;    // the jet and the haze
		FLinearColor Grit;    // the clumps and splinters
		float Jets = 1.0f;    // times the soil's count
		float GritCount = 1.0f;
		float Haze = 1.0f;
		float Opacity = 0.85f;
		float Speed = 1.0f;
	};

	FImpactDustLook BlastImpactLook(EImpactDust Dust)
	{
		switch (Dust)
		{
			case EImpactDust::Sand: return {FLinearColor(0.46f, 0.37f, 0.24f), FLinearColor(0.36f, 0.28f, 0.17f), 1.2f, 1.3f, 1.3f, 0.8f, 1.0f};
			case EImpactDust::Mud: return {FLinearColor(0.13f, 0.1f, 0.07f), FLinearColor(0.07f, 0.055f, 0.04f), 0.7f, 1.6f, 0.4f, 0.95f, 0.8f};
			case EImpactDust::Stone: return {FLinearColor(0.42f, 0.41f, 0.39f), FLinearColor(0.3f, 0.3f, 0.29f), 0.9f, 1.0f, 1.1f, 0.75f, 1.1f};
			case EImpactDust::Wood: return {FLinearColor(0.45f, 0.34f, 0.2f), FLinearColor(0.5f, 0.38f, 0.22f), 0.5f, 1.4f, 0.5f, 0.7f, 1.0f};
			case EImpactDust::Metal: return {FLinearColor(0.3f, 0.3f, 0.31f), FLinearColor(0.2f, 0.2f, 0.21f), 0.35f, 0.3f, 0.6f, 0.5f, 0.9f};
			case EImpactDust::Water: return {FLinearColor(0.7f, 0.74f, 0.78f), FLinearColor(0.62f, 0.68f, 0.74f), 1.2f, 2.0f, 0.3f, 0.6f, 1.3f};
			case EImpactDust::Slime: return {FLinearColor(0.34f, 0.4f, 0.16f), FLinearColor(0.2f, 0.17f, 0.07f), 0.6f, 2.2f, 0.25f, 0.85f, 0.9f};
			case EImpactDust::Snow: return {FLinearColor(0.85f, 0.87f, 0.9f), FLinearColor(0.8f, 0.83f, 0.88f), 1.2f, 1.2f, 1.2f, 0.85f, 1.0f};
			default: return {FLinearColor(0.38f, 0.27f, 0.17f), FLinearColor(0.18f, 0.13f, 0.085f), 1.0f, 1.0f, 1.0f, 0.85f, 1.0f};
		}
	}
}

bool UBlastFxSubsystem::AddSurfaceImpact(const FVector& At, const FVector& Normal, const FVector& Back, float Strength, EImpactDust Dust, const FLinearColor* Tint)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 60)
	{
		return false;
	}
	if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0); Camera && FVector::Dist(Camera->GetCameraLocation(), At) > BlastDrawMetres * 100.0)
	{
		return true;  // too far to see
	}
	++SurfaceImpacts;
	FImpactDustLook Look = BlastImpactLook(Dust);
	if (Tint)
	{
		Look.Dust = *Tint;
		Look.Grit = *Tint * 0.7f;
	}
	const float S = FMath::Clamp(Strength, 0.3f, 3.0f);
	const FVector Up = Normal.GetSafeNormal().IsNearlyZero() ? FVector::UpVector : Normal.GetSafeNormal();
	// Dust leaves the surface back toward where the shot came from, and up off it.
	FVector Out = Back.GetSafeNormal();
	Out = (Up * 1.2f + (Out.IsNearlyZero() ? Up : Out) * 0.6f).GetSafeNormal();
	// The jet: a few dense puffs thrown fast in a narrow cone, slowed by the air and pulled back down.
	const int32 Jets = FMath::Max(1, FMath::RoundToInt32((3.0f + 2.0f * S) * Look.Jets));
	for (int32 I = 0; I < Jets; ++I)
	{
		FSprite& Jet = Add(EKind::Smoke);
		const FVector Dir = (Out + Random.VRand() * 0.3f).GetSafeNormal();
		Jet.Position = At + Up * 3.0f;
		Jet.Velocity = Dir * Random.FRandRange(240.0f, 440.0f) * FMath::Sqrt(S) * Look.Speed;
		Jet.Drag = 3.5f;
		Jet.Gravity = 420.0f;
		Jet.Wind = 0.3f;
		Jet.StartCm = 6.0f * S;
		Jet.EndCm = Random.FRandRange(38.0f, 60.0f) * S;
		Jet.Life = Random.FRandRange(0.5f, 0.85f);
		Jet.FadeIn = 0.0f;
		Jet.Opacity = Look.Opacity;
		Jet.FrameFrom = 2.0f;
		Jet.FrameTo = 40.0f;
		Jet.Roll = Random.FRandRange(0.0f, 360.0f);
		Jet.Spin = Random.FRandRange(-60.0f, 60.0f);
		Jet.Flip = static_cast<float>(Random.RandRange(0, 3));
		Jet.Tint = Look.Dust * Random.FRandRange(0.85f, 1.1f);
	}
	// Grit: small dense clumps (soil, stone powder, splinters, droplets) flung wide and fast, arcing down; drawn with
	// the flipbook's first, tight frames so each reads as a clump with soft edges, never a polygon.
	const int32 Grits = FMath::RoundToInt32((6.0f + 4.0f * S) * Look.GritCount);
	for (int32 I = 0; I < Grits; ++I)
	{
		FSprite& Grit = Add(EKind::Smoke);
		const FVector Dir = (Out + Random.VRand() * 0.7f).GetSafeNormal();
		Grit.Position = At + Up * 2.0f;
		Grit.Velocity = Dir * Random.FRandRange(300.0f, 750.0f) * FMath::Sqrt(S) * Look.Speed;
		Grit.Drag = 1.2f;
		Grit.Gravity = 980.0f;
		Grit.Wind = 0.0f;
		Grit.StartCm = Random.FRandRange(2.0f, 4.0f) * FMath::Sqrt(S);
		Grit.EndCm = Grit.StartCm * Random.FRandRange(1.6f, 2.6f);
		Grit.Life = Random.FRandRange(0.3f, 0.55f);
		Grit.FadeIn = 0.0f;
		Grit.Opacity = 1.0f;
		Grit.FrameFrom = 3.0f;
		Grit.FrameTo = 18.0f;
		Grit.Roll = Random.FRandRange(0.0f, 360.0f);
		Grit.Spin = Random.FRandRange(-200.0f, 200.0f);
		Grit.Flip = static_cast<float>(Random.RandRange(0, 3));
		Grit.Tint = Look.Grit * Random.FRandRange(0.8f, 1.15f);
	}
	// The haze it leaves: low, wide and slow, drifting off on the wind.
	const int32 Hazes = FMath::RoundToInt32(2.0f * Look.Haze * FMath::Sqrt(S));
	for (int32 I = 0; I < Hazes; ++I)
	{
		FSprite& Haze = Add(EKind::Smoke);
		Haze.Position = At + Up * 10.0f + Random.VRand() * 6.0f;
		Haze.Velocity = Random.VRand() * 25.0f + Out * 25.0f;
		Haze.Drag = 1.5f;
		Haze.Gravity = -6.0f;
		Haze.Wind = 0.8f;
		Haze.StartCm = 20.0f * S;
		Haze.EndCm = Random.FRandRange(90.0f, 130.0f) * S;
		Haze.Life = Random.FRandRange(1.4f, 2.4f);
		Haze.FadeIn = 0.08f;
		Haze.Opacity = 0.3f;
		Haze.FrameFrom = 12.0f;
		Haze.FrameTo = 63.0f;
		Haze.Roll = Random.FRandRange(0.0f, 360.0f);
		Haze.Spin = Random.FRandRange(-15.0f, 15.0f);
		Haze.Flip = static_cast<float>(Random.RandRange(0, 3));
		Haze.Tint = Look.Dust;
	}
	return true;
}

void UBlastFxSubsystem::AddFootSpray(const FVector& Ground, const FVector& Going, float Strength, EImpactDust Dust)
{
	// Leaves plenty of room for blasts and fire: a crowd's feet never crowd them out.
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() / 2)
	{
		return;
	}
	const FImpactDustLook Look = BlastImpactLook(Dust);
	const float S = FMath::Clamp(Strength, 0.1f, 3.0f);
	const FVector Behind = -Going.GetSafeNormal2D();
	// Heavy stuff (mud, drops, snow) flies as clumps; dry stuff hangs as a puff.
	const bool bClumps = Dust == EImpactDust::Mud || Dust == EImpactDust::Water || Dust == EImpactDust::Snow;
	const int32 Clumps = bClumps ? FMath::Clamp(FMath::RoundToInt32(2.0f + 3.0f * S), 2, 9) : FMath::RoundToInt32(1.5f * S);
	for (int32 I = 0; I < Clumps; ++I)
	{
		FSprite& Grit = Add(EKind::Smoke);
		const FVector Dir = (FVector::UpVector * 0.9f + Behind * 0.6f + Random.VRand() * 0.6f).GetSafeNormal();
		Grit.Position = Ground + FVector(Random.FRandRange(-6.0f, 6.0f), Random.FRandRange(-6.0f, 6.0f), 2.0f);
		Grit.Velocity = Dir * Random.FRandRange(90.0f, 210.0f) * FMath::Sqrt(S) * Look.Speed;
		Grit.Drag = 0.8f;
		Grit.Gravity = 980.0f;
		Grit.Wind = 0.0f;
		Grit.StartCm = Random.FRandRange(1.5f, 3.0f) * FMath::Sqrt(S);
		Grit.EndCm = Grit.StartCm * 1.8f;
		Grit.Life = Random.FRandRange(0.2f, 0.4f);
		Grit.FadeIn = 0.0f;
		Grit.Opacity = 0.9f;
		Grit.FrameFrom = 3.0f;
		Grit.FrameTo = 18.0f;
		Grit.Roll = Random.FRandRange(0.0f, 360.0f);
		Grit.Tint = Look.Grit * Random.FRandRange(0.85f, 1.1f);
	}
	if (Dust == EImpactDust::Mud || (Dust == EImpactDust::Water && S < 0.6f))
	{
		return;
	}
	FSprite& Puff = Add(EKind::Smoke);
	Puff.Position = Ground + FVector(0.0, 0.0, 5.0);
	Puff.Velocity = Behind * 35.0f * S + FVector(0.0, 0.0, 22.0) + Random.VRand() * 10.0f;
	Puff.Drag = 2.2f;
	Puff.Gravity = 6.0f;
	Puff.Wind = 0.6f;
	Puff.StartCm = 8.0f + 6.0f * S;
	Puff.EndCm = 26.0f + 34.0f * S;
	Puff.Life = Random.FRandRange(0.6f, 0.9f) + 0.35f * S;
	Puff.FadeIn = 0.08f;
	Puff.Opacity = FMath::Clamp(0.16f + 0.22f * S, 0.0f, 0.6f) * Look.Opacity;
	Puff.FrameFrom = 6.0f;
	Puff.FrameTo = 50.0f;
	Puff.Roll = Random.FRandRange(0.0f, 360.0f);
	Puff.Spin = Random.FRandRange(-25.0f, 25.0f);
	Puff.Tint = Look.Dust * Random.FRandRange(0.9f, 1.05f);
}

bool UBlastFxSubsystem::AddSlamImpact(const FVector& Ground, const FVector& Direction, float Strength, EImpactDust Dust)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 120)
	{
		return false;
	}
	const FImpactDustLook Look = BlastImpactLook(Dust);
	const float S = FMath::Clamp(Strength, 0.5f, 3.0f);
	// A ring of dust racing out low along the ground from under the head.
	constexpr int32 Ring = 14;
	for (int32 I = 0; I < Ring; ++I)
	{
		const float Angle = 2.0f * PI * (static_cast<float>(I) + Random.FRand() * 0.5f) / Ring;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		FSprite& Puff = Add(EKind::Smoke);
		Puff.Position = Ground + Out * 15.0f + FVector(0.0, 0.0, 8.0);
		Puff.Velocity = Out * Random.FRandRange(320.0f, 480.0f) * S + FVector(0.0, 0.0, Random.FRandRange(20.0f, 60.0f));
		Puff.Drag = 3.0f;
		Puff.Gravity = 30.0f;
		Puff.Wind = 0.6f;
		Puff.StartCm = 18.0f * S;
		Puff.EndCm = Random.FRandRange(80.0f, 120.0f) * S;
		Puff.Life = Random.FRandRange(1.0f, 1.6f);
		Puff.FadeIn = 0.02f;
		Puff.Opacity = 0.7f * Look.Opacity;
		Puff.FrameFrom = 4.0f;
		Puff.FrameTo = 55.0f;
		Puff.Roll = Random.FRandRange(0.0f, 360.0f);
		Puff.Spin = Random.FRandRange(-25.0f, 25.0f);
		Puff.Flip = static_cast<float>(Random.RandRange(0, 3));
		Puff.Tint = Look.Dust * Random.FRandRange(0.85f, 1.1f);
	}
	// The column thrown up where it struck, leaning the way the blow went, with grit and haze.
	AddSurfaceImpact(Ground, FVector::UpVector, (FVector::UpVector + Direction.GetSafeNormal2D() * 0.3f), 2.2f * S, Dust);
	AddSurfaceImpact(Ground + Direction.GetSafeNormal2D() * 10.0f, FVector::UpVector, Direction.GetSafeNormal2D(), 1.4f * S, Dust);
	return true;
}

void UBlastFxSubsystem::SpawnLanding(const FVector& Ground, float SizeM, const FVector& Way, EImpactDust Dust, float Heat)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 220)
	{
		return;
	}
	const FImpactDustLook Look = BlastImpactLook(Dust);
	const float Size = FMath::Clamp(SizeM, 0.3f, 4.0f);
	const float Root = FMath::Sqrt(Size);
	const FVector Along = Way.GetSafeNormal2D();
	// The ground never gives evenly: a handful of tongues, stronger ahead of the way it came, with thin places between.
	constexpr int32 Tongues = 7;
	float TongueAt[Tongues];
	float TongueGain[Tongues];
	for (int32 I = 0; I < Tongues; ++I)
	{
		TongueAt[I] = 2.0f * PI * (static_cast<float>(I) + Random.FRandRange(-0.4f, 0.4f)) / Tongues;
		const FVector Out(FMath::Cos(TongueAt[I]), FMath::Sin(TongueAt[I]), 0.0f);
		TongueGain[I] = Random.FRandRange(0.45f, 1.0f) * (1.0f + 0.45f * static_cast<float>(FVector::DotProduct(Out, Along)));
	}
	// 1. Clods and dark earth in short streaks along each tongue, up and out and down again.
	for (int32 I = 0; I < Tongues; ++I)
	{
		for (int32 K = 0; K < 3; ++K)
		{
			const float Angle = TongueAt[I] + Random.FRandRange(-0.16f, 0.16f);
			const float Steep = Random.FRandRange(0.45f, 1.1f);
			const FVector Dir = FVector(FMath::Cos(Angle), FMath::Sin(Angle), Steep).GetSafeNormal();
			FSprite& Streak = Add(EKind::Smoke);
			Streak.Position = Ground + FVector(Dir.X, Dir.Y, 0.0) * (Size * 70.0f) + FVector(0.0, 0.0, 10.0);
			Streak.Velocity = Dir * Random.FRandRange(520.0f, 900.0f) * Root * TongueGain[I];
			Streak.Gravity = 980.0f;
			Streak.Drag = 0.7f;
			Streak.StartCm = 22.0f * Root;
			Streak.EndCm = Random.FRandRange(60.0f, 110.0f) * Root;
			Streak.Stretch = Random.FRandRange(1.8f, 2.8f);
			Streak.Axis = Dir;
			Streak.Life = Random.FRandRange(0.7f, 1.3f);
			Streak.FadeIn = 0.02f;
			Streak.Opacity = 0.9f * Look.Opacity;
			Streak.FrameFrom = Random.FRandRange(4.0f, 20.0f);
			Streak.FrameTo = 60.0f;
			Streak.Flip = static_cast<float>(Random.RandRange(0, 3));
			Streak.Tint = Look.Grit * Random.FRandRange(0.7f, 1.05f);
			Streak.Glow = Heat * 0.5f;
		}
	}
	const int32 Clods = FMath::RoundToInt32(10.0f + 8.0f * Size);
	for (int32 I = 0; I < Clods; ++I)
	{
		const int32 T = Random.RandRange(0, Tongues - 1);
		const float Angle = TongueAt[T] + Random.FRandRange(-0.35f, 0.35f);
		FSprite& Clod = Add(EKind::Spark);
		Clod.Position = Ground + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * (Size * 70.0f) + FVector(0.0, 0.0, 12.0);
		Clod.Velocity = FVector(FMath::Cos(Angle), FMath::Sin(Angle), Random.FRandRange(0.5f, 1.8f)).GetSafeNormal() * Random.FRandRange(300.0f, 950.0f) * Root * TongueGain[T];
		Clod.Gravity = 980.0f;
		Clod.Drag = 0.25f;
		Clod.Life = Random.FRandRange(0.7f, 1.5f);
		Clod.StartCm = Clod.EndCm = Random.FRandRange(2.0f, 8.0f);
		Clod.FireGain = 0.0f;
		Clod.Tint = Look.Grit * 0.8f;
	}
	// 2. The skirt: thrown out hard, stopped by the air within a second, then only spreading and thinning. Born over the
	// first third of a second, small lumps in front and larger ones behind, so its edge breaks up instead of making a ring.
	const int32 Skirt = FMath::RoundToInt32(34.0f + 12.0f * Size);
	for (int32 I = 0; I < Skirt; ++I)
	{
		const int32 T = Random.RandRange(0, Tongues - 1);
		const float Angle = TongueAt[T] + Random.FRandRange(-0.55f, 0.55f);
		const float Front = Random.FRand();  // 1: the thin leading edge
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		FSprite& Puff = Add(EKind::Smoke);
		Puff.Age = -0.3f * (1.0f - Front) * Random.FRand();
		Puff.Position = Ground + Out * (Size * Random.FRandRange(50.0f, 100.0f)) + FVector(0.0, 0.0, Random.FRandRange(5.0f, 25.0f));
		Puff.Velocity = Out * FMath::Lerp(260.0f, 900.0f, Front) * Root * TongueGain[T] + FVector(0.0, 0.0, Random.FRandRange(10.0f, 70.0f) * (1.2f - Front));
		Puff.Drag = Random.FRandRange(2.2f, 3.4f);
		Puff.Gravity = -3.0f;
		Puff.Wind = 0.8f;
		Puff.StartCm = FMath::Lerp(55.0f, 22.0f, Front) * Root;
		Puff.EndCm = FMath::Lerp(330.0f, 150.0f, Front) * Root * Random.FRandRange(0.7f, 1.3f);
		Puff.Life = FMath::Lerp(6.5f, 2.6f, Front) * Random.FRandRange(0.75f, 1.25f);
		Puff.FadeIn = 0.04f;
		Puff.Opacity = FMath::Lerp(0.50f, 0.26f, Front) * Look.Opacity * Look.Haze;
		Puff.FrameFrom = Random.FRandRange(2.0f, 14.0f);
		Puff.FrameTo = 63.0f;
		Puff.Roll = Random.FRandRange(0.0f, 360.0f);
		Puff.Spin = Random.FRandRange(-14.0f, 14.0f);
		Puff.Flip = static_cast<float>(Random.RandRange(0, 3));
		Puff.Tint = FMath::Lerp(Look.Dust, Look.Grit, Random.FRand() * 0.55f) * Random.FRandRange(0.8f, 1.12f);
		Puff.Glow = Heat * (1.0f - Front) * 0.7f;
	}
	// 3. What stays: a few big thin billows over the place, slow, leaving with the wind.
	const int32 Billows = FMath::RoundToInt32(6.0f + 3.0f * Size);
	for (int32 I = 0; I < Billows; ++I)
	{
		const FVector Off(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-1.0f, 1.0f), 0.0f);
		FSprite& Cloud = Add(EKind::Smoke);
		Cloud.Age = -Random.FRandRange(0.1f, 0.7f);
		Cloud.Position = Ground + Off * (Size * 90.0f) + FVector(0.0, 0.0, Random.FRandRange(20.0f, 60.0f) * Root);
		Cloud.Velocity = Off * 60.0f + FVector(0.0, 0.0, Random.FRandRange(50.0f, 150.0f) * Root);
		Cloud.Drag = 0.9f;
		Cloud.Gravity = 2.0f;
		Cloud.Wind = 1.0f;
		Cloud.StartCm = 90.0f * Root;
		Cloud.EndCm = Random.FRandRange(380.0f, 560.0f) * Root;
		Cloud.Life = Random.FRandRange(6.0f, 10.0f);
		Cloud.FadeIn = 0.35f;
		Cloud.Opacity = Random.FRandRange(0.16f, 0.30f) * Look.Haze;
		Cloud.FrameFrom = Random.FRandRange(6.0f, 20.0f);
		Cloud.FrameTo = 63.0f;
		Cloud.Roll = Random.FRandRange(0.0f, 360.0f);
		Cloud.Spin = Random.FRandRange(-6.0f, 6.0f);
		Cloud.Flip = static_cast<float>(Random.RandRange(0, 3));
		Cloud.Tint = Look.Dust * Random.FRandRange(0.95f, 1.2f);
		Cloud.Glow = Heat * 0.35f;
	}
	if (Heat > 0.3f)
	{
		SpawnFx(EFx::SparkShower, Ground + FVector(0.0, 0.0, 40.0), 180.0f * Root, 0.7f, FLinearColor::White, 1.2f);
	}
}

void UBlastFxSubsystem::MechMoveFx(const colony::Event& Event)
{
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	const FVector At = BlastSimToWorld(*Source, Event.x, Event.y, Event.z);
	FVector Body = At;
	Source->GetBlendedLocation(Event.thing, Body);
	const FVector Way = (At - Body).GetSafeNormal2D();
	const float Reach = FMath::Clamp(Event.amount, 0.5f, 8.0f);
	switch (static_cast<colony::MechMoveKind>(Event.count))
	{
		case colony::MechMoveKind::Area:
		{
			if (Event.message == "Fire_Burst")
			{
				// Its vents all open at once: a low ring of fire out to its reach.
				SpawnBlast(Body + FVector(0.0, 0.0, 60.0), Body, Reach * 0.6f, true);
			}
			else if (Event.message == "Arc_Zap")
			{
				SpawnFx(EFx::ElectricArc, Body + FVector(0.0, 0.0, 120.0), Reach * 160.0f, 0.45f, FLinearColor(0.6f, 0.85f, 1.0f), 2.5f);
				SpawnFx(EFx::SparkShower, At + FVector(0.0, 0.0, 60.0), 200.0f, 0.6f);
			}
			else
			{
				AddSlamImpact(At, Way, 0.7f + 0.35f * Reach, EImpactDust::Soil);
			}
			break;
		}
		case colony::MechMoveKind::Ram:
		case colony::MechMoveKind::Leap:
		case colony::MechMoveKind::Away:
		{
			AddSlamImpact(At, Way, 1.0f, EImpactDust::Soil);
			break;
		}
		case colony::MechMoveKind::Parry:
		{
			SpawnFx(EFx::SparkShower, At + FVector(0.0, 0.0, 130.0), 110.0f, 0.4f, FLinearColor::White, 1.6f);
			break;
		}
		case colony::MechMoveKind::Shell:
		{
			// The shot itself is drawn as it flies; this is the flash and the dust it kicks up under the machine.
			SpawnFx(EFx::PlasmaImpact, Body + (Way * 190.0) + FVector(0.0, 0.0, 185.0), 420.0f, 0.5f, FLinearColor(1.0f, 0.55f, 0.2f), 4.0f);
			SpawnLanding(Body, 1.6f, -Way, EImpactDust::Soil, 0.6f);
			break;
		}
		case colony::MechMoveKind::Brood:
		{
			for (int32 I = 0; I < 5; ++I)  // the hatch lets its warm air out
			{
				AddEntrySmoke(At + FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-40.0f, 40.0f), 90.0), FVector(Random.FRandRange(-60.0f, 60.0f), Random.FRandRange(-60.0f, 60.0f), 40.0),
					50.0f, 260.0f, 2.4f, 0.45f, FLinearColor(0.5f, 0.46f, 0.42f), 0.6f);
			}
			break;
		}
		case colony::MechMoveKind::Raise:
		{
			SpawnFx(EFx::MagneticField, At + FVector(0.0, 0.0, 80.0), 340.0f, 0.9f, FLinearColor(1.0f, 0.25f, 0.2f), 1.8f);
			SpawnFx(EFx::ElectricArc, At + FVector(0.0, 0.0, 70.0), 220.0f, 0.7f, FLinearColor(1.0f, 0.35f, 0.3f), 2.2f);
			break;
		}
		default: break;  // a kick, a throw or a step aside shows in the body itself
	}
}

// ---------------------------------------------------------------------------
// The Codex effects (batch 19): sparks, arcs, plasma, the magnetic field, the psychic wave.

bool UBlastFxSubsystem::HasFx(EFx Kind)
{
	const int32 Index = static_cast<int32>(EKind::FxSpark) + static_cast<int32>(Kind);
	return EnsureScene() && Instances.IsValidIndex(Index) && Instances[Index] && Instances[Index]->IsVisible();
}

bool UBlastFxSubsystem::SpawnFx(EFx Kind, const FVector& At, float SizeCm, float Seconds, const FLinearColor& Tint, float Bright, const FVector& Axis, float Stretch)
{
	if (!HasFx(Kind) || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 4)
	{
		return false;
	}
	++FxPlayed;
	FSprite& Fx = Add(static_cast<EKind>(static_cast<int32>(EKind::FxSpark) + static_cast<int32>(Kind)));
	Fx.Position = At;
	Fx.Velocity = FVector::ZeroVector;
	Fx.Drag = 0.0f;
	Fx.Gravity = 0.0f;
	Fx.Wind = 0.0f;
	Fx.StartCm = SizeCm;
	Fx.EndCm = SizeCm;
	Fx.Life = FMath::Max(Seconds, 0.05f);
	Fx.FadeIn = 0.0f;
	Fx.Opacity = 1.0f;
	Fx.FrameFrom = 0.0f;
	Fx.FrameTo = 63.0f;
	Fx.Roll = Stretch != 1.0f ? 0.0f : Random.FRandRange(0.0f, 360.0f);
	Fx.Spin = 0.0f;
	Fx.Stretch = Stretch;
	Fx.Axis = Axis;
	Fx.Tint = Tint;
	Fx.FireGain = Bright;
	return true;
}

EImpactDust UBlastFxSubsystem::DustOf(const USimSubsystem& Source, float X, float Y, int32 Level)
{
	const colony::Sim* Sim = Source.GetSim();
	if (!Sim)
	{
		return EImpactDust::Soil;
	}
	const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), Level};
	if (!Sim->map().inBounds(Cell))
	{
		return EImpactDust::Soil;
	}
	if (const colony::DefId Floor = Sim->floors().at(Cell); Floor.valid())
	{
		const std::string Step = colony::soundStepCue(Sim->defs(), Floor);
		if (Step == "Step_Wood")
		{
			return EImpactDust::Wood;
		}
		if (Step == "Step_Metal")
		{
			return EImpactDust::Metal;
		}
		return EImpactDust::Stone;
	}
	switch (Sim->map().terrain(Cell))
	{
		case colony::Terrain::Sand: return EImpactDust::Sand;
		case colony::Terrain::Rock:
		case colony::Terrain::RoughStone: return EImpactDust::Stone;
		case colony::Terrain::Water:
		case colony::Terrain::ShallowWater: return EImpactDust::Water;
		case colony::Terrain::Marsh:
		case colony::Terrain::Mud: return EImpactDust::Mud;
		case colony::Terrain::UpperFloor: return EImpactDust::Wood;
		default: return EImpactDust::Soil;
	}
}

void UBlastFxSubsystem::AddHazeRing(const FVector& At, float FromCm, float ToCm, float Seconds, float Strong)
{
	if (!EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 60)
	{
		return;
	}
	FSprite& Ring = Add(EKind::Haze);
	Ring.Position = At;
	Ring.StartCm = FromCm * 2.0f;
	Ring.EndCm = ToCm * 2.0f;
	Ring.Life = Seconds;
	Ring.FadeIn = 0.0f;
	Ring.Opacity = Strong;
}

void UBlastFxSubsystem::AddLiftDust(const FVector& Ground, float RadiusCm, float Strength, float DeltaTime, float& Debt)
{
	if (Strength <= 0.01f || DeltaTime <= 0.0f || !EnsureScene() || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() / 2)
	{
		return;
	}
	const USimSubsystem* Source = Bridge.Get();
	const FVector Metres = Source ? (Ground - Source->GetWorldOrigin()) / 100.0 : FVector::ZeroVector;
	const FImpactDustLook Look = BlastImpactLook(Source ? DustOf(*Source, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), 0) : EImpactDust::Soil);
	Debt = FMath::Min(Debt + DeltaTime * 26.0f * Strength, 8.0f);
	while (Debt >= 1.0f)
	{
		Debt -= 1.0f;
		const float Angle = Random.FRand() * 2.0f * PI;
		const float Out = RadiusCm * FMath::Sqrt(Random.FRand());
		const FVector Flat(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		const bool bPuff = Random.FRand() < 0.35f;
		FSprite& Bit = Add(EKind::Smoke);
		Bit.Position = Ground + Flat * Out + FVector(0.0, 0.0, 3.0);
		// Up, and drawn in toward the middle as it goes.
		Bit.Velocity = FVector(0.0, 0.0, Random.FRandRange(18.0f, 60.0f)) - Flat * (Out * Random.FRandRange(0.15f, 0.45f)) + Random.VRand() * 6.0f;
		Bit.Drag = 0.5f;
		Bit.Gravity = bPuff ? -4.0f : -22.0f;
		Bit.Wind = bPuff ? 0.5f : 0.1f;
		Bit.StartCm = bPuff ? Random.FRandRange(10.0f, 20.0f) : Random.FRandRange(0.8f, 2.4f);
		Bit.EndCm = bPuff ? Random.FRandRange(45.0f, 80.0f) : Bit.StartCm * 1.2f;
		Bit.Life = Random.FRandRange(0.9f, 1.7f);
		Bit.FadeIn = 0.15f;
		Bit.Opacity = bPuff ? 0.16f * Look.Opacity * FMath::Min(1.0f, Strength) : 0.85f;
		Bit.FrameFrom = bPuff ? 10.0f : 3.0f;
		Bit.FrameTo = bPuff ? 55.0f : 12.0f;
		Bit.Roll = Random.FRandRange(0.0f, 360.0f);
		Bit.Spin = Random.FRandRange(-20.0f, 20.0f);
		Bit.Flip = static_cast<float>(Random.RandRange(0, 3));
		Bit.Tint = (bPuff ? Look.Dust : Look.Grit) * Random.FRandRange(0.85f, 1.1f);
	}
}

// ---------------------------------------------------------------------------
// Flames: every fire in the game, and burning fuel.

UBlastFxSubsystem::FSprite& UBlastFxSubsystem::AddTongue(const FVector& Base, float WidthCm, float FireGain)
{
	if (bFlameArt)
	{
		// The simulated flame (sneed 2026-12-03: "wheres the realistic liquid fire?"): a square frame whose flame stands
		// on the bottom edge, about a third of the frame wide at its base and licking up half way, playing the
		// simulation's own motion (24 frames a second) from a random moment, so neighbours never flicker in step. It
		// lives three times as long as a tongue did, so only some calls make one (the same fullness of fire).
		FSprite& Flame = Add(EKind::Flame);
		Flame.Source = 1;
		const float FrameCm = WidthCm * Random.FRandRange(2.4f, 3.0f);
		Flame.Position = Base + FVector(0.0, 0.0, FrameCm * 0.46f);
		Flame.Velocity = FVector(Random.FRandRange(-6.0f, 6.0f), Random.FRandRange(-6.0f, 6.0f), Random.FRandRange(4.0f, 14.0f));
		Flame.Drag = 0.5f;
		Flame.Wind = 0.15f;
		Flame.StartCm = FrameCm;
		Flame.EndCm = FrameCm * Random.FRandRange(0.85f, 1.0f);
		Flame.Life = Random.FRandRange(1.1f, 1.7f);
		Flame.FadeIn = 0.22f;
		const float Span = Flame.Life * 24.0f;
		Flame.FrameFrom = Random.FRandRange(0.0f, FMath::Max(0.0f, 62.9f - Span));
		Flame.FrameTo = FMath::Min(62.9f, Flame.FrameFrom + Span);
		Flame.FireGain = FireGain;
		Flame.Roll = Random.FRandRange(-4.0f, 4.0f);
		Flame.Tint = BlastSoot;
		if (Random.FRand() > 0.4f)
		{
			Flame.Age = Flame.Life;  // skipped (gone at the next update)
		}
		return Flame;
	}
	FSprite& Fire = Add(EKind::Fire);
	Fire.Source = 1;
	Fire.Stretch = Random.FRandRange(1.5f, 2.2f);
	// The sprite stands on its base: its middle half its height up (the flipbook's flame fills about 40% of the square).
	Fire.Position = Base + FVector(0.0, 0.0, WidthCm * Fire.Stretch * 0.22f);
	Fire.Velocity = FVector(Random.FRandRange(-15.0f, 15.0f), Random.FRandRange(-15.0f, 15.0f), Random.FRandRange(70.0f, 130.0f) * FMath::Clamp(WidthCm / 70.0f, 0.5f, 1.4f));
	Fire.Gravity = -60.0f;
	Fire.Drag = 1.2f;
	Fire.Wind = 0.5f;
	Fire.StartCm = WidthCm;
	Fire.EndCm = WidthCm * Random.FRandRange(0.45f, 0.65f);
	Fire.Life = Random.FRandRange(0.45f, 0.8f);
	Fire.FadeIn = 0.06f;
	// The flipbook's bright first part only, starting at a random frame so no two tongues look alike.
	Fire.FrameFrom = Random.FRandRange(0.0f, 6.0f);
	Fire.FrameTo = Fire.FrameFrom + Random.FRandRange(12.0f, 20.0f);
	Fire.FireGain = FireGain;
	Fire.Roll = Random.FRandRange(-10.0f, 10.0f);
	Fire.Spin = Random.FRandRange(-12.0f, 12.0f);
	Fire.Tint = BlastSoot;
	return Fire;
}

UBlastFxSubsystem::FSprite& UBlastFxSubsystem::AddFireSmoke(const FVector& At, float SizeCm, float Opacity)
{
	FSprite& Smoke = Add(EKind::Smoke);
	Smoke.Source = 2;
	Smoke.Position = At;
	Smoke.Velocity = FVector(Random.FRandRange(-12.0f, 12.0f), Random.FRandRange(-12.0f, 12.0f), Random.FRandRange(70.0f, 120.0f));
	Smoke.Drag = 0.5f;
	Smoke.Gravity = -14.0f;
	Smoke.Wind = 1.0f;
	Smoke.StartCm = SizeCm;
	Smoke.EndCm = SizeCm * Random.FRandRange(3.5f, 5.0f);
	Smoke.Life = Random.FRandRange(4.0f, 6.5f);
	Smoke.FadeIn = 0.4f;
	Smoke.Opacity = Opacity;
	Smoke.Glow = 0.5f;
	Smoke.FrameFrom = 6.0f;
	Smoke.FrameTo = 63.0f;
	Smoke.Spin = Random.FRandRange(-10.0f, 10.0f);
	Smoke.Tint = BlastFuelSoot;
	return Smoke;
}

bool UBlastFxSubsystem::AddFlames(const FVector& At, float SpreadCm, float HeightSpreadCm, float Size, float Scale, bool bSmoke, float DeltaTime)
{
	// With live fire on, every fire is a live simulation (a burning pod of the crash, too), never flipbook flames.
	if (ULiveFireSubsystem* Live = GetWorld() ? GetWorld()->GetSubsystem<ULiveFireSubsystem>() : nullptr; Live && Live->IsOn())
	{
		if (Live->AddGroundFire(At, SpreadCm, FMath::Clamp(Size * Scale, 0.1f, 1.75f)))
		{
			return true;
		}
	}
	if (GFireFlipbook.GetValueOnGameThread() == 0 || !EnsureScene())
	{
		return false;
	}
	// Full up: this frame's flames are skipped (the fire still shows; it never falls back to the cones half way).
	if (DeltaTime <= 0.0f || Sprites.Num() >= GBlastMaxSprites.GetValueOnGameThread() - 200)
	{
		return true;
	}
	const float S = FMath::Clamp(Size, 0.0f, 1.75f);
	const float Big = 0.55f + 0.5f * FMath::Sqrt(S);
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread()) * 1.15f;
	const auto Start = [&]()
	{
		const float Angle = Random.FRand() * 2.0f * PI;
		const float Radius = FMath::Sqrt(Random.FRand()) * SpreadCm;
		return At + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, Random.FRand() * HeightSpreadCm);
	};
	// At least ten a second, so even a torch's flame never gaps.
	const float Rate = FMath::Max(10.0f, 10.0f * FMath::Pow(FMath::Max(S, 0.01f), 0.7f) * FMath::Clamp(Scale, 0.5f, 1.5f));
	const float Wanted = Rate * DeltaTime;
	int32 Count = FMath::FloorToInt32(Wanted);
	Count += Random.FRand() < Wanted - Count ? 1 : 0;
	for (int32 I = 0; I < Count; ++I)
	{
		AddTongue(Start(), 72.0f * Scale * Big * Random.FRandRange(0.8f, 1.2f), FireGain);
	}
	if (bSmoke)
	{
		const float SmokeWanted = 0.6f * S * DeltaTime;
		if (Random.FRand() < SmokeWanted)
		{
			AddFireSmoke(Start() + FVector(0.0, 0.0, 70.0f * Scale * Big), 55.0f * Scale * Big, 0.55f);
		}
	}
	return true;
}

double UBlastFxSubsystem::GroundZAt(const FVector& At) const
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return At.Z;
	}
	const FVector Origin = Source->GetWorldOrigin();
	return Source->SimToWorld(static_cast<float>((At.X - Origin.X) / 100.0), static_cast<float>((At.Y - Origin.Y) / 100.0), 0).Z;
}

void UBlastFxSubsystem::AddPool(const FVector& Centre, float RadiusCm, float Life, float Strength, bool bSmoulder)
{
	if (Pools.Num() >= 48)
	{
		Pools.RemoveAt(0);
	}
	FFuelPool& Pool = Pools.AddDefaulted_GetRef();
	Pool.Centre = Centre;
	Pool.RadiusCm = FMath::Max(RadiusCm, 8.0f);
	Pool.Life = FMath::Max(Life, 0.5f);
	Pool.Strength = Strength;
	Pool.Seed = Random.FRand();
	Pool.bSmoulder = bSmoulder;
}

void UBlastFxSubsystem::AddDrop(const FVector& At, const FVector& Velocity, float PoolCm, float PoolLife, bool bDebris)
{
	if (Drops.Num() >= 64)
	{
		return;
	}
	FFuelDrop& Drop = Drops.AddDefaulted_GetRef();
	Drop.Position = At;
	Drop.Velocity = Velocity;
	Drop.PoolCm = PoolCm;
	Drop.PoolLife = PoolLife;
	Drop.bDebris = bDebris;
}

void UBlastFxSubsystem::UpdateFuel(float DeltaTime)
{
	if (DeltaTime <= 0.0f)
	{
		return;
	}
	FuelClock += DeltaTime;
	const float FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread());
	const bool bRoom = Sprites.Num() < GBlastMaxSprites.GetValueOnGameThread() - 120;

	// Drops in flight: falling in an arc, trailing flame (a burning bit of a blast trails more smoke than flame). With live
	// fire on, a drop is a glowing blob of burning fuel trailing sparks, no flipbook flame cards (sneed 2026-12-14).
	const ULiveFireSubsystem* LiveDrops = GetWorld() ? GetWorld()->GetSubsystem<ULiveFireSubsystem>() : nullptr;
	const bool bDropSparks = LiveDrops && LiveDrops->IsOn();
	for (int32 Index = Drops.Num() - 1; Index >= 0; --Index)
	{
		FFuelDrop& Drop = Drops[Index];
		const float DropDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Drop.Age, DeltaTime);
		Drop.Age += DropDelta;
		Drop.Velocity.Z -= 980.0f * DropDelta;
		Drop.Velocity *= FMath::Max(0.0f, 1.0f - (Drop.bDebris ? 0.6f : 0.35f) * DropDelta);
		Drop.Position += Drop.Velocity * DropDelta;
		const double Floor = GroundZAt(Drop.Position);
		const int32 Puffs = BlastTake(Drop.bDebris ? 30.0f : 45.0f, DropDelta, Drop.Debt);
		for (int32 I = 0; bRoom && I < Puffs; ++I)
		{
			const FVector Back = Drop.Position - Drop.Velocity * DropDelta * Random.FRand();
			if (Drop.bDebris && Random.FRand() < 0.6f)
			{
				FSprite& Smoke = Add(EKind::Smoke);
				Smoke.Position = Back;
				Smoke.Velocity = Random.VRand() * 15.0f + FVector(0.0, 0.0, 20.0);
				Smoke.Drag = 1.5f;
				Smoke.Gravity = -10.0f;
				Smoke.Wind = 0.8f;
				Smoke.StartCm = 18.0f;
				Smoke.EndCm = Random.FRandRange(90.0f, 140.0f);
				Smoke.Life = Random.FRandRange(1.6f, 2.6f);
				Smoke.FadeIn = 0.03f;
				Smoke.Opacity = 0.6f;
				Smoke.FrameFrom = 6.0f;
				Smoke.FrameTo = 63.0f;
				Smoke.Glow = 0.5f;
				Smoke.Tint = BlastSoot;
				continue;
			}
			if (bDropSparks)
			{
				FSprite& Glow = Add(EKind::Spark);
				Glow.Position = Back + Random.VRand() * 1.5f;
				Glow.Velocity = Drop.Velocity * 0.2f + Random.VRand() * 25.0f + FVector(0.0, 0.0, 30.0);
				Glow.Gravity = 200.0f;
				Glow.Drag = 2.0f;
				Glow.Life = Random.FRandRange(0.15f, 0.35f);
				Glow.StartCm = Random.FRandRange(2.5f, 4.5f) * (Drop.bDebris ? 0.7f : 1.0f);
				Glow.EndCm = 0.8f;
				Glow.FireGain = 2.6f;
				Glow.FadeIn = 0.0f;
				continue;
			}
			FSprite& Fire = Add(EKind::Fire);
			Fire.Position = Back + Random.VRand() * 2.0f;
			Fire.Velocity = Drop.Velocity * 0.15f + FVector(0.0, 0.0, 40.0);
			Fire.Drag = 3.0f;
			Fire.Gravity = -80.0f;
			Fire.StartCm = Random.FRandRange(20.0f, 30.0f) * (Drop.bDebris ? 0.7f : 1.0f);
			Fire.EndCm = 10.0f;
			Fire.Life = Random.FRandRange(0.18f, 0.32f);
			Fire.FadeIn = 0.0f;
			Fire.FrameFrom = 2.0f;
			Fire.FrameTo = 16.0f;
			Fire.FireGain = FireGain * 1.3f;
			Fire.Tint = BlastSoot;
		}
		if (Drop.Position.Z <= Floor + 2.0 || Drop.Age > 4.0f)
		{
			// Landed: it splashes into a small burning patch (a spatter of sparks as it hits).
			const FVector At(Drop.Position.X, Drop.Position.Y, Floor + 3.0);
			AddPool(At, Drop.PoolCm, Drop.PoolLife, Drop.bDebris ? 0.5f : 0.75f, Drop.bDebris);
			for (int32 I = 0; bRoom && I < 3; ++I)
			{
				FSprite& Spark = Add(EKind::Spark);
				FVector Dir = Random.VRand();
				Dir.Z = FMath::Abs(Dir.Z);
				Spark.Position = At + FVector(0.0, 0.0, 4.0);
				Spark.Velocity = Dir * Random.FRandRange(150.0f, 350.0f);
				Spark.Gravity = 980.0f;
				Spark.Drag = 1.0f;
				Spark.Life = Random.FRandRange(0.25f, 0.5f);
				Spark.StartCm = Spark.EndCm = 1.8f;
				Spark.FireGain = 2.5f;
				Spark.FadeIn = 0.0f;
			}
			Drops.RemoveAtSwap(Index);
		}
	}

	ULiveFireSubsystem* LiveFire = GetWorld() ? GetWorld()->GetSubsystem<ULiveFireSubsystem>() : nullptr;
	if (LiveFire && !LiveFire->IsOn())
	{
		LiveFire = nullptr;
	}
	// Pools: spreading out in the first third of a second, burning hard, then dying down over the last 40% of their life.
	int32 Brightest = INDEX_NONE;
	float BrightestPower = 0.0f;
	for (int32 Index = Pools.Num() - 1; Index >= 0; --Index)
	{
		FFuelPool& Pool = Pools[Index];
		const float PoolDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Pool.Age, DeltaTime);
		Pool.Age += PoolDelta;
		if (Pool.Age >= Pool.Life)
		{
			Pools.RemoveAt(Index);
			continue;
		}
		const float Spread = FMath::Min(1.0f, 0.35f + 0.65f * Pool.Age / 0.35f);
		const float Radius = Pool.RadiusCm * Spread;
		const float Left = Pool.Age > Pool.Life * 0.6f ? (Pool.Life - Pool.Age) / (Pool.Life * 0.4f) : 1.0f;
		const float Burn = Pool.Strength * Left * FMath::Clamp(BlastFlicker(FuelClock, Pool.Seed), 0.6f, 1.25f);
		const float AreaM2 = PI * FMath::Square(Radius / 100.0f);
		// A live 3D simulation burns the patch (docs/design/live-fire.md): its flames and smoke are the simulation's.
		const bool bLivePool = LiveFire && LiveFire->AddGroundFire(Pool.Centre, Radius, FMath::Clamp(Burn * 1.4f, 0.2f, 1.75f));
		// Flames over the patch: more on a bigger one, packed so the whole patch burns as one sheet of fire.
		const float FlameRate = FMath::Clamp(AreaM2 * 30.0f, 6.0f, 80.0f) * FMath::Max(Left, 0.15f) * (Pool.bSmoulder ? 0.6f : 1.0f);
		const int32 Flames = BlastTake(FlameRate, PoolDelta, Pool.FlameDebt);
		for (int32 I = 0; bRoom && !bLivePool && I < Flames; ++I)
		{
			const float Angle = Random.FRand() * 2.0f * PI;
			const float R = FMath::Sqrt(Random.FRand()) * Radius;
			// The flames stand tallest in the middle where the fuel is deepest, lower at the thin edge.
			const float Depth = 1.0f - 0.45f * (R / FMath::Max(Radius, 1.0f));
			const float Width = (Pool.bSmoulder ? Random.FRandRange(25.0f, 40.0f) : Random.FRandRange(50.0f, 85.0f)) * Depth * FMath::Sqrt(FMath::Max(Burn, 0.05f)) *
				FMath::Clamp(Pool.RadiusCm / 60.0f, 0.55f, 1.3f);
			const FVector Base = Pool.Centre + FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 0.0);
			FSprite& Tongue = AddTongue(Base, Width, FireGain * (Pool.bSmoulder ? 0.9f : 1.25f));
			Tongue.Life *= Pool.bSmoulder ? 0.8f : 1.0f;
		}
		// The column of black smoke burning fuel gives (a smoulder's is greyer and thinner).
		const float SmokeRate = FMath::Clamp(AreaM2 * 2.5f, 0.6f, 5.0f) * Left;
		const int32 Puffs = BlastTake(SmokeRate, PoolDelta, Pool.SmokeDebt);
		for (int32 I = 0; bRoom && !bLivePool && I < Puffs; ++I)
		{
			const FVector At = Pool.Centre + FVector(Random.FRandRange(-0.6f, 0.6f) * Radius, Random.FRandRange(-0.6f, 0.6f) * Radius, Random.FRandRange(90.0f, 150.0f));
			FSprite& Smoke = AddFireSmoke(At, FMath::Clamp(Radius * 1.1f, 40.0f, 160.0f), Pool.bSmoulder ? 0.45f : 0.75f);
			if (Pool.bSmoulder)
			{
				Smoke.Tint = BlastSoot;
			}
		}
		// Embers lifting off now and then.
		if (bRoom && Random.FRand() < 3.0f * PoolDelta * Left)
		{
			FSprite& Ember = Add(EKind::Spark);
			Ember.Position = Pool.Centre + FVector(Random.FRandRange(-1.0f, 1.0f) * Radius, Random.FRandRange(-1.0f, 1.0f) * Radius, 30.0);
			Ember.Velocity = FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(150.0f, 300.0f));
			Ember.Gravity = -20.0f;
			Ember.Drag = 0.8f;
			Ember.Wind = 0.6f;
			Ember.Life = Random.FRandRange(1.0f, 2.0f);
			Ember.StartCm = Ember.EndCm = 1.6f;
			Ember.FireGain = 2.0f;
			Ember.FadeIn = 0.0f;
		}
		const float Power = Burn * AreaM2;
		if (Power > BrightestPower)
		{
			BrightestPower = Power;
			Brightest = Index;
		}
	}

	// The glow of the fire on everything round it, flickering, from the biggest pool (the others' sim fire has its own lights).
	if (PoolLight)
	{
		float Candelas = 0.0f;
		if (Pools.IsValidIndex(Brightest))
		{
			const FFuelPool& Pool = Pools[Brightest];
			Candelas = 9000.0f * FMath::Sqrt(BrightestPower) * FMath::Max(GBlastPoolLight.GetValueOnGameThread(), 0.0f) * (Pool.bSmoulder ? 0.5f : 1.0f);
			PoolLight->SetWorldLocation(Pool.Centre + FVector(Random.FRandRange(-8.0f, 8.0f), Random.FRandRange(-8.0f, 8.0f), 70.0f + 15.0f * FMath::Sin(FuelClock * 7.0f)));
		}
		const bool bOn = Candelas > 5.0f;
		if (PoolLight->IsVisible() != bOn)
		{
			PoolLight->SetVisibility(bOn);
		}
		if (bOn)
		{
			PoolLight->SetIntensity(Candelas);
		}
	}
}

// ---------------------------------------------------------------------------
// Gas, the blast wave on loose bodies, the ground's colours and craters (sneed 2026-12-09).

int32 UBlastFxSubsystem::GasBurstKind(const USimSubsystem& Source, const colony::Event& Event)
{
	if (Event.type != colony::EventType::Explosion || !Event.struckDef.valid() || !Source.GetDefs())
	{
		return 0;
	}
	const std::string Gas = Source.GetDefs()->get(Event.struckDef).text("explosion.gas");
	return Gas == "ToxGas" ? 2 : Gas == "Smoke" ? 1 : 0;
}

void UBlastFxSubsystem::SpawnGasBurst(const FVector& Ground, float RadiusM, bool bTox)
{
	++GasBursts;
	const float S = FMath::Clamp(RadiusM / 1.9f, 0.5f, 3.0f);
	const FLinearColor Light = bTox ? FLinearColor(0.42f, 0.45f, 0.15f) : FLinearColor(0.66f, 0.66f, 0.64f);
	const FLinearColor Dark = bTox ? FLinearColor(0.26f, 0.3f, 0.08f) : FLinearColor(0.5f, 0.5f, 0.49f);
	// The canister's pop: a small hot puff and a few bits of casing.
	{
		FSprite& Pop = Add(EKind::Fire);
		Pop.Position = Ground + FVector(0.0, 0.0, 35.0);
		Pop.StartCm = 50.0f;
		Pop.EndCm = 110.0f;
		Pop.Life = 0.22f;
		Pop.FadeIn = 0.0f;
		Pop.FrameTo = 10.0f;
		Pop.FireGain = FMath::Max(0.0f, GBlastFireBrightness.GetValueOnGameThread()) * 0.5f;
		Pop.Tint = BlastSoot;
	}
	for (int32 I = 0; I < 8; ++I)
	{
		FSprite& Bit = Add(EKind::Spark);
		FVector Dir = Random.VRand();
		Dir.Z = FMath::Abs(Dir.Z) * 0.7f + 0.2f;
		Bit.Position = Ground + FVector(0.0, 0.0, 25.0);
		Bit.Velocity = Dir.GetSafeNormal() * Random.FRandRange(300.0f, 700.0f);
		Bit.Gravity = 980.0f;
		Bit.Drag = 1.0f;
		Bit.Life = Random.FRandRange(0.5f, 0.9f);
		Bit.StartCm = Bit.EndCm = 2.0f;
		Bit.FireGain = 1.0f;
		Bit.FadeIn = 0.0f;
	}
	// The gas jetting out of the burst canister, low along the ground, and stopping round the blast's edge.
	const int32 Jets = FMath::RoundToInt(14.0f * FMath::Sqrt(S));
	for (int32 I = 0; I < Jets; ++I)
	{
		FSprite& Jet = Add(EKind::Smoke);
		// Smoke billows out unevenly and up, a cloud rather than a ring (sneed 2026-12-10: "smoke makes a ring"); tox gas
		// jets out low along the ground.
		const float Angle = bTox ? (I + Random.FRandRange(-0.4f, 0.4f)) / Jets * 2.0f * PI : Random.FRand() * 2.0f * PI;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		Jet.Position = Ground + Out * 20.0f + FVector(0.0, 0.0, 30.0);
		Jet.Velocity = bTox ? Out * Random.FRandRange(500.0f, 850.0f) * S + FVector(0.0, 0.0, Random.FRandRange(30.0f, 120.0f))
							: Out * Random.FRandRange(120.0f, 520.0f) * S + FVector(0.0, 0.0, Random.FRandRange(60.0f, 260.0f));
		Jet.Drag = 2.6f;
		Jet.Gravity = bTox ? 8.0f : -10.0f;
		Jet.Wind = 0.5f;
		Jet.StartCm = 60.0f;
		Jet.EndCm = Random.FRandRange(240.0f, 320.0f) * FMath::Sqrt(S);
		Jet.Life = Random.FRandRange(3.5f, 5.5f);
		Jet.FadeIn = 0.04f;
		Jet.Opacity = 0.75f;
		Jet.Spin = Random.FRandRange(-15.0f, 15.0f);
		Jet.Tint = FLinearColor::LerpUsingHSV(Light, Dark, Random.FRand());
	}
	// And billowing up over the canister, thick at first.
	for (int32 I = 0; I < (bTox ? 8 : 14); ++I)
	{
		FSprite& Billow = Add(EKind::Smoke);
		Billow.Age = -Random.FRandRange(0.0f, 0.5f);
		Billow.Position = Ground + FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-40.0f, 40.0f), 40.0f);
		Billow.Velocity = FVector(Random.FRandRange(-60.0f, 60.0f), Random.FRandRange(-60.0f, 60.0f), Random.FRandRange(60.0f, 140.0f));
		Billow.Drag = 1.0f;
		Billow.Gravity = bTox ? 10.0f : -15.0f;
		Billow.Wind = 0.6f;
		Billow.StartCm = 90.0f;
		Billow.EndCm = Random.FRandRange(260.0f, 360.0f) * FMath::Sqrt(S);
		Billow.Life = Random.FRandRange(4.0f, 6.0f);
		Billow.FadeIn = 0.1f;
		Billow.Opacity = 0.8f;
		Billow.Spin = Random.FRandRange(-8.0f, 8.0f);
		Billow.Tint = FLinearColor::LerpUsingHSV(Light, Dark, Random.FRand());
	}
}

void UBlastFxSubsystem::UpdateGas(float DeltaTime)
{
	GasCellsDrawn = 0;
	USimSubsystem* Source = Bridge.Get();
	if (!Source || DeltaTime <= 0.0f || GBlastGas.GetValueOnGameThread() == 0)
	{
		return;
	}
	const colony::Snapshot& Snap = Source->GetCurrentSnapshot();
	if (Snap.gas.empty())
	{
		GasDebt.Reset();
		return;
	}
	APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector CameraAt = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	// Leave room for blasts: the clouds take at most 60% of the sprite budget.
	const int32 Cap = GBlastMaxSprites.GetValueOnGameThread() * 6 / 10;
	TMap<int32, float> Next;
	Next.Reserve(static_cast<int32>(Snap.gas.size()) * 2);
	for (const colony::GasView& Cell : Snap.gas)
	{
		const FVector Ground = Source->SimToWorld(static_cast<float>(Cell.cell.x) + 0.5f, static_cast<float>(Cell.cell.y) + 0.5f, 0);
		if (Camera && FVector::DistSquared(CameraAt, Ground) > FMath::Square(250.0 * 100.0))
		{
			continue;
		}
		++GasCellsDrawn;
		for (int32 Kind = 0; Kind < 2; ++Kind)
		{
			const bool bTox = Kind == 1;
			const float Density = static_cast<float>(bTox ? Cell.tox : Cell.smoke) / 255.0f;
			if (Density < 0.02f)
			{
				continue;
			}
			const int32 Key = (Cell.cell.y * 4096 + Cell.cell.x) * 2 + Kind;
			const bool bNewCell = !GasDebt.Contains(Key);
			float Debt = GasDebt.FindRef(Key);
			// About three puffs alive over a full cell, fewer as it thins; each lives 4 to 6 s. A cell the gas has just
			// reached gets its share at once, so the cloud is full from the first frame instead of building up for
			// seconds (PC round 1: 39 cells but only 5 puffs 3 s in).
			// Smoke is a screen (sneed 2026-12-10: "smoke is like tox but lasts 40 sec, it's a smoke screen and pawns cannot
			// see through it"): more, bigger, thicker puffs standing up to head height and over, so nothing shows through
			// a full cell; it thins as the sim's smoke does.
			const float Life = bTox ? 5.0f : 6.0f;
			const float Alive = (bTox ? 3.0f : 4.5f) * FMath::Sqrt(Density);
			int32 Make = Sprites.Num() < Cap ? BlastTake(Alive / Life, DeltaTime, Debt) : 0;
			if (bNewCell && Sprites.Num() < Cap)
			{
				Make += FMath::Max(1, FMath::RoundToInt32(Alive));
			}
			Next.Add(Key, Debt);
			for (int32 I = 0; I < Make; ++I)
			{
				FSprite& Puff = Add(EKind::Smoke);
				Puff.Position = Ground + FVector(Random.FRandRange(-70.0f, 70.0f), Random.FRandRange(-70.0f, 70.0f),
										   bTox ? Random.FRandRange(25.0f, 90.0f) : Random.FRandRange(60.0f, 260.0f));
				Puff.Velocity = FVector(Random.FRandRange(-25.0f, 25.0f), Random.FRandRange(-25.0f, 25.0f), Random.FRandRange(0.0f, bTox ? 10.0f : 14.0f));
				Puff.Drag = 0.8f;
				// Tox gas is heavy and hugs the ground; smoke lifts a little.
				Puff.Gravity = bTox ? 4.0f : -4.0f;
				Puff.Wind = 0.35f;
				Puff.StartCm = bTox ? Random.FRandRange(190.0f, 250.0f) : Random.FRandRange(260.0f, 340.0f);
				Puff.EndCm = bTox ? Random.FRandRange(320.0f, 420.0f) : Random.FRandRange(420.0f, 560.0f);
				Puff.Life = Life * Random.FRandRange(0.85f, 1.2f);
				Puff.FadeIn = Puff.Life * 0.3f;
				Puff.Opacity = (bTox ? 0.18f + 0.45f * FMath::Sqrt(Density) : 0.3f + 0.65f * FMath::Sqrt(Density));
				Puff.Spin = Random.FRandRange(-6.0f, 6.0f);
				// A slow stretch of the flipbook from its middle: a puff already formed, churning gently.
				Puff.FrameFrom = Random.FRandRange(14.0f, 30.0f);
				Puff.FrameTo = Puff.FrameFrom + Random.FRandRange(14.0f, 24.0f);
				Puff.Tint = bTox ? FLinearColor::LerpUsingHSV(FLinearColor(0.42f, 0.45f, 0.15f), FLinearColor(0.27f, 0.31f, 0.09f), Random.FRand())
								 : FLinearColor::LerpUsingHSV(FLinearColor(0.72f, 0.72f, 0.7f), FLinearColor(0.55f, 0.55f, 0.54f), Random.FRand());
				++GasPuffs;
			}
		}
	}
	GasDebt = MoveTemp(Next);
}

void UBlastFxSubsystem::PushPhysicsBodies(const FVector& Centre, double Reach, float Speed)
{
	const float Scale = FMath::Max(0.0f, GBlastPush.GetValueOnGameThread());
	UWorld* World = GetWorld();
	if (!World || Scale <= 0.0f || Reach <= 0.0)
	{
		return;
	}
	TArray<FOverlapResult> Hits;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Destructible);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	World->OverlapMultiByObjectType(Hits, Centre, FQuat::Identity, Objects, FCollisionShape::MakeSphere(static_cast<float>(Reach)),
		FCollisionQueryParams(SCENE_QUERY_STAT(BlastPush), false));
	TSet<UPrimitiveComponent*> Done;
	const FVector Origin = Centre - FVector(0.0, 0.0, 40.0);
	for (const FOverlapResult& Hit : Hits)
	{
		UPrimitiveComponent* Body = Hit.GetComponent();
		if (!Body || Done.Contains(Body) || !Body->IsSimulatingPhysics())
		{
			continue;
		}
		const AActor* Owner = Body->GetOwner();
		// Bodies and severed pieces were thrown above, by their own rules.
		if (Cast<ASimPawnActor>(Owner) || Cast<ASeveredPieceActor>(Owner))
		{
			continue;
		}
		Done.Add(Body);
		const FVector Offset = Body->GetComponentLocation() - Origin;
		const float Falloff = FMath::Clamp(1.0f - static_cast<float>(Offset.Size() / Reach), 0.0f, 1.0f);
		if (Falloff <= 0.0f)
		{
			continue;
		}
		// The same push of air moves a light thing fast and a heavy one hardly at all: a person-sized 70 kg is thrown as a
		// body is, an arrow up to half again as fast, a vehicle barely rocks.
		const float Mass = FMath::Max(Body->GetMass(), 0.05f);
		const float Share = FMath::Clamp(70.0f / Mass, 0.02f, 1.5f);
		const FVector Out = (Offset.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) + FVector(0.0, 0.0, 0.5)).GetSafeNormal();
		Body->AddImpulse(Out * Speed * Share * Falloff * Scale, NAME_None, true);
		Body->AddAngularImpulseInDegrees(Random.VRand() * 540.0f * Share * Falloff * Scale, NAME_None, true);
		++BodiesPushed;
	}
}

void UBlastFxSubsystem::TintForGround(float MapX, float MapY)
{
	GroundDust = BlastDust;
	GroundSoil = BlastSoil;
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	const colony::CellPos Cell{FMath::FloorToInt32(MapX), FMath::FloorToInt32(MapY), 0};
	if (!Sim->map().inBounds(Cell))
	{
		return;
	}
	EImpactDust Dust = EImpactDust::Soil;
	if (Sim->floors().at(Cell).valid())
	{
		Dust = EImpactDust::Stone;
	}
	else
	{
		switch (Sim->map().terrain(Cell))
		{
			case colony::Terrain::Sand: Dust = EImpactDust::Sand; break;
			case colony::Terrain::Rock:
			case colony::Terrain::RoughStone: Dust = EImpactDust::Stone; break;
			case colony::Terrain::Water:
			case colony::Terrain::ShallowWater: Dust = EImpactDust::Water; break;
			case colony::Terrain::Marsh:
			case colony::Terrain::Mud: Dust = EImpactDust::Mud; break;
			default: break;
		}
	}
	if (Dust == EImpactDust::Soil)
	{
		return;
	}
	const FImpactDustLook Look = BlastImpactLook(Dust);
	// The blast's dust is darker than a bullet's puff (soot and churned earth in it).
	GroundDust = FLinearColor::LerpUsingHSV(Look.Dust, BlastDust, 0.25f);
	GroundSoil = FLinearColor::LerpUsingHSV(Look.Grit, BlastSoil, 0.25f);
}

int32 UBlastFxSubsystem::GetCraterClods() const
{
	return CraterClods.Num();
}

void UBlastFxSubsystem::SpawnCrater(const FVector& Ground, const FVector& Normal, float RadiusM)
{
	UShooterFeelSubsystem* Feel = GetWorld() ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr;
	if (!Feel || !Holder)
	{
		return;
	}
	const TArray<TObjectPtr<UStaticMesh>>& Meshes = Feel->GetClodMeshes();
	if (Meshes.IsEmpty())
	{
		return;
	}
	while (CraterInstances.Num() < Meshes.Num())
	{
		UInstancedStaticMeshComponent* Clods = NewObject<UInstancedStaticMeshComponent>(Holder);
		Clods->SetStaticMesh(Meshes[CraterInstances.Num()]);
		Clods->SetMobility(EComponentMobility::Movable);
		Clods->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Clods->SetCanEverAffectNavigation(false);
		Clods->SetCastShadow(true);
		Clods->RegisterComponent();
		Clods->AttachToComponent(Holder->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
		CraterInstances.Add(Clods);
	}
	const float S = FMath::Clamp(RadiusM / 1.9f, 0.4f, 4.0f);
	const float Root = FMath::Sqrt(S);
	const FQuat Lean = FRotationMatrix::MakeFromZ(Normal).ToQuat();
	const float RimCm = 45.0f * Root + 25.0f;
	// The rim: churned earth thrown up round the pit, lumps bigger toward the middle of the ring, a few flung out past it.
	const int32 Count = FMath::Clamp(FMath::RoundToInt(28.0f * Root), 16, 70);
	for (int32 I = 0; I < Count; ++I)
	{
		const bool bThrown = I >= Count - Count / 5;
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float Dist = bThrown ? RimCm * Random.FRandRange(1.3f, 2.6f) : RimCm * Random.FRandRange(0.8f, 1.2f);
		const FVector Local(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.0f);
		const float Size = (bThrown ? Random.FRandRange(0.8f, 1.8f) : Random.FRandRange(1.8f, 4.0f)) * Root;
		FCraterClod Clod;
		Clod.Mesh = Random.RandRange(0, Meshes.Num() - 1);
		// Mostly the soil shapes (the last meshes are stones).
		if (Clod.Mesh >= Meshes.Num() - 2 && Random.FRand() < 0.6f)
		{
			Clod.Mesh = Random.RandRange(0, FMath::Max(0, Meshes.Num() - 3));
		}
		const FVector At = Ground + Lean.RotateVector(Local) - Normal * (2.0f * Size);
		Clod.Where = FTransform(Lean * FQuat(FVector::UpVector, Random.FRandRange(0.0f, 2.0f * PI)), At,
			FVector(Size * Random.FRandRange(1.0f, 1.6f), Size * Random.FRandRange(0.8f, 1.3f), Size * Random.FRandRange(0.45f, 0.75f)));
		CraterClods.Add(Clod);
	}
	while (CraterClods.Num() > BlastMaxCraterClods)
	{
		CraterClods.RemoveAt(0);
	}
	bCratersDirty = true;
}

void UBlastFxSubsystem::UpdateCraters(float DeltaTime)
{
	if (CraterInstances.IsEmpty())
	{
		return;
	}
	const float Seconds = FMath::Max(GBlastCraterSeconds.GetValueOnGameThread(), 1.0f);
	const int32 Before = CraterClods.Num();
	for (FCraterClod& Clod : CraterClods)
	{
		Clod.Age += DeltaTime;
	}
	CraterClods.RemoveAll([Seconds](const FCraterClod& Clod) { return Clod.Age >= Seconds; });
	if (!bCratersDirty && Before == CraterClods.Num())
	{
		return;
	}
	bCratersDirty = false;
	TArray<TArray<FTransform>> ByMesh;
	ByMesh.SetNum(CraterInstances.Num());
	for (const FCraterClod& Clod : CraterClods)
	{
		if (ByMesh.IsValidIndex(Clod.Mesh))
		{
			ByMesh[Clod.Mesh].Add(Clod.Where);
		}
	}
	for (int32 I = 0; I < CraterInstances.Num(); ++I)
	{
		if (UInstancedStaticMeshComponent* Clods = CraterInstances[I])
		{
			Clods->ClearInstances();
			if (!ByMesh[I].IsEmpty())
			{
				Clods->AddInstances(ByMesh[I], false, true);
			}
		}
	}
}

int32 UBlastFxSubsystem::GetSmokeAlive() const
{
	int32 Count = 0;
	for (const FSprite& Sprite : Sprites)
	{
		Count += Sprite.Kind == EKind::Smoke && Sprite.Age >= 0.0f ? 1 : 0;
	}
	return Count;
}

// ---------------------------------------------------------------------------
// Each frame.

void UBlastFxSubsystem::UpdateSprites(float DeltaTime, float Wind)
{
	const UWindSubsystem* WindSource = GetWorld() ? GetWorld()->GetSubsystem<UWindSubsystem>() : nullptr;
	const FVector WindDir = WindSource ? WindSource->GetDirection() : FVector(0.0, 1.0, 0.0);
	APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector CameraAt = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	const FVector CameraRight = Camera ? FRotationMatrix(Camera->GetCameraRotation()).GetUnitAxis(EAxis::Y) : FVector::RightVector;
	const float FlipV = GBlastFlipV.GetValueOnGameThread() != 0 ? 2.0f : 0.0f;

	struct FDrawn
	{
		int32 Index = 0;
		double Distance = 0.0;
	};
	TArray<FDrawn> ByKind[static_cast<int32>(EKind::Count)];
	for (int32 Index = Sprites.Num() - 1; Index >= 0; --Index)
	{
		FSprite& Sprite = Sprites[Index];
		const float SpriteDelta = Rim3DSlowTime::EffectSeconds(GetWorld(), Sprite.Age, DeltaTime);
		if (Sprite.Hold > 0 && SpriteDelta > 0.0f)
		{
			// A flash shorter than a slow frame would never be seen.
			--Sprite.Hold;
			Sprite.Age = FMath::Min(Sprite.Age + SpriteDelta, Sprite.Life * 0.4f);
		}
		else
		{
			Sprite.Age += SpriteDelta;
		}
		if (Sprite.Age >= Sprite.Life)
		{
			Sprites.RemoveAtSwap(Index);
			continue;
		}
		if (Sprite.Age < 0.0f)
		{
			continue;
		}
		Sprite.Velocity.Z -= Sprite.Gravity * SpriteDelta;
		Sprite.Velocity *= FMath::Max(0.0f, 1.0f - Sprite.Drag * SpriteDelta);
		// The wind carries it downwind (as the fire's smoke), easing in.
		{
			const float Ease = FMath::Min(1.0f, Sprite.Wind * 0.4f * SpriteDelta);
			Sprite.Velocity.X += (WindDir.X * Wind * 60.0f - Sprite.Velocity.X) * Ease;
			Sprite.Velocity.Y += (WindDir.Y * Wind * 60.0f - Sprite.Velocity.Y) * Ease;
		}
		Sprite.Position += Sprite.Velocity * SpriteDelta;
		Sprite.Roll += Sprite.Spin * SpriteDelta;
	}
	FlameTongues = 0;
	FireSmoke = 0;
	for (int32 Index = 0; Index < Sprites.Num(); ++Index)
	{
		FlameTongues += Sprites[Index].Source == 1 ? 1 : 0;
		FireSmoke += Sprites[Index].Source == 2 ? 1 : 0;
		if (Sprites[Index].Age >= 0.0f)
		{
			ByKind[static_cast<int32>(Sprites[Index].Kind)].Add(FDrawn{Index, FVector::DistSquared(Sprites[Index].Position, CameraAt)});
		}
	}

	for (int32 Kind = 0; Kind < static_cast<int32>(EKind::Count); ++Kind)
	{
		UInstancedStaticMeshComponent* Component = Instances.IsValidIndex(Kind) ? Instances[Kind].Get() : nullptr;
		if (!Component)
		{
			continue;
		}
		TArray<FDrawn>& Drawn = ByKind[Kind];
		if (Drawn.IsEmpty() && Component->GetInstanceCount() == 0)
		{
			continue;
		}
		// Far to near, so see-through layers blend right.
		Drawn.Sort([](const FDrawn& A, const FDrawn& B) { return A.Distance > B.Distance; });
		TArray<FTransform> Transforms;
		Transforms.Reserve(Drawn.Num());
		const int32 Floats = Component->NumCustomDataFloats;
		TArray<float> Data;
		Data.SetNumZeroed(Drawn.Num() * Floats);
		for (int32 I = 0; I < Drawn.Num(); ++I)
		{
			const FSprite& Sprite = Sprites[Drawn[I].Index];
			const float T = FMath::Clamp(Sprite.Age / Sprite.Life, 0.0f, 1.0f);
			const FVector ToCamera = (CameraAt - Sprite.Position).GetSafeNormal();
			const float FadeIn = Sprite.FadeIn > 0.0f ? FMath::Min(1.0f, Sprite.Age / Sprite.FadeIn) : 1.0f;
			float* Out = Data.GetData() + I * Floats;
			if (Sprite.Kind == EKind::Spark)
			{
				// A streak along the way it flies, as long as it travels in about 1/25 s.
				FVector Along = FVector::VectorPlaneProject(Sprite.Velocity, ToCamera);
				const float Length = FMath::Max(6.0f, static_cast<float>(Along.Size()) * 0.04f);
				Along = Along.GetSafeNormal();
				if (Along.IsNearlyZero())
				{
					Along = CameraRight;
				}
				const FQuat Facing = FRotationMatrix::MakeFromZX(ToCamera, Along).ToQuat();
				Transforms.Add(FTransform(Facing, Sprite.Position, FVector(Length / 100.0f, Sprite.StartCm / 100.0f, 1.0f)));
				Out[0] = Sprite.FireGain * (1.0f - T * T);
				Out[1] = 1.0f;
				continue;
			}
			const bool bFx = Sprite.Kind >= EKind::FxSpark;
			// The flipbooks' clouds fill less of their square than they used to (they no longer touch its edges): drawn bigger.
			const float Scale = Sprite.Kind == EKind::Haze || Sprite.Kind == EKind::Flame || Sprite.Kind == EKind::Plume || bFx ? 1.0f : BlastFxData::SpriteScale;
			const float SizeCm = FMath::Lerp(Sprite.StartCm, Sprite.EndCm, 1.0f - FMath::Square(1.0f - T)) * Scale;
			FQuat Facing;
			float Tall = 1.0f;
			if (Sprite.Stretch != 1.0f)
			{
				// A tongue of flame (or a rocket's plume): its long side kept along its axis as seen (world up for a fire),
				// turned the same way round as an unrolled square sprite, with only a little sway.
				const FVector Axis = Sprite.Axis.IsNearlyZero() ? FVector::UpVector : Sprite.Axis;
				const FVector Long = FVector::VectorPlaneProject(Axis, ToCamera).GetSafeNormal();
				const FVector Side = Long.IsNearlyZero() ? CameraRight : FVector::CrossProduct(ToCamera, Long);
				Facing = FQuat(ToCamera, FMath::DegreesToRadians(Sprite.Roll)) * FRotationMatrix::MakeFromZX(ToCamera, Side).ToQuat();
				// Seen end on (looking straight down on a fire) the tongue foreshortens to a square.
				Tall = FMath::Lerp(1.0f, Sprite.Stretch, Long.IsNearlyZero() ? 0.0f : static_cast<float>(FVector::VectorPlaneProject(Axis, ToCamera).Size() / FMath::Max(Axis.Size(), 1e-4)));
			}
			else
			{
				Facing = FQuat(ToCamera, FMath::DegreesToRadians(Sprite.Roll)) * FRotationMatrix::MakeFromZX(ToCamera, CameraRight).ToQuat();
			}
			Transforms.Add(FTransform(Facing, Sprite.Position, FVector(SizeCm / 100.0f, SizeCm * Tall / 100.0f, 1.0f)));
			if (Sprite.Kind == EKind::Haze)
			{
				Out[0] = Sprite.Opacity * (1.0f - T);
				continue;
			}
			if (Sprite.Kind == EKind::Plume)
			{
				Out[0] = Sprite.FireGain;
				Out[1] = Sprite.Flip;  // its seed
				Out[2] = Sprite.Opacity * FadeIn * (T > 0.7f ? (1.0f - T) / 0.3f : 1.0f);
				continue;
			}
			if (bFx)
			{
				// A Codex effect plays its own fade in and out; only a last soft tail here.
				Out[FxArtData::DataFrame] = FMath::Lerp(Sprite.FrameFrom, Sprite.FrameTo, T);
				Out[FxArtData::DataOpacity] = Sprite.Opacity * FadeIn * (T > 0.85f ? (1.0f - T) / 0.15f : 1.0f);
				Out[FxArtData::DataTintR] = Sprite.Tint.R;
				Out[FxArtData::DataTintG] = Sprite.Tint.G;
				Out[FxArtData::DataTintB] = Sprite.Tint.B;
				Out[FxArtData::DataBright] = Sprite.FireGain;
				continue;
			}
			// Smoke fades out over the last 40% of its life; the fireball's own flipbook thins out, so only its last 15%.
			const float FadeFrom = Sprite.Kind == EKind::Fire ? 0.85f : (Sprite.Kind == EKind::Flame ? 0.55f : 0.6f);
			const float FadeOut = T > FadeFrom ? (1.0f - T) / (1.0f - FadeFrom) : 1.0f;
			Out[BlastFxData::DataFrame] = FMath::Lerp(Sprite.FrameFrom, Sprite.FrameTo, T);
			Out[BlastFxData::DataOpacity] = Sprite.Opacity * FadeIn * FadeOut;
			Out[BlastFxData::DataTintR] = Sprite.Tint.R;
			Out[BlastFxData::DataTintG] = Sprite.Tint.G;
			Out[BlastFxData::DataTintB] = Sprite.Tint.B;
			Out[BlastFxData::DataFireGain] = Sprite.FireGain;
			Out[BlastFxData::DataFlip] = Sprite.Flip + FlipV;
			Out[BlastFxData::DataGlow] = Sprite.Glow * FMath::Max(0.0f, 1.0f - Sprite.Age / 1.2f);
		}
		Component->ClearInstances();
		if (!Transforms.IsEmpty())
		{
			Component->AddInstances(Transforms, false, true);
			for (int32 I = 0; I < Transforms.Num(); ++I)
			{
				Component->SetCustomData(I, TArrayView<const float>(Data.GetData() + I * Floats, Floats), false);
			}
			Component->MarkRenderStateDirty();
		}
	}
}

void UBlastFxSubsystem::UpdateLight(float DeltaTime)
{
	FlashAge += Rim3DSlowTime::EffectSeconds(GetWorld(), FlashAge, DeltaTime);
	MotorAge += DeltaTime;
	if (MotorLight)
	{
		// The motor's light goes out a moment after its rocket stops calling (it hit, or flew out of sight).
		const bool bMotor = MotorAge < 0.12f;
		if (MotorLight->IsVisible() != bMotor)
		{
			MotorLight->SetVisibility(bMotor);
		}
		if (bMotor)
		{
			MotorLight->SetIntensity(14000.0f * FMath::Max(GBlastPoolLight.GetValueOnGameThread(), 0.0f) * FMath::Clamp(BlastFlicker(FlashAge * 3.0f, 0.3f), 0.7f, 1.25f));
		}
		if (MotorAge > 0.5f)
		{
			MotorNearest = 0.0;
		}
	}
	if (!FlashLight)
	{
		return;
	}
	// A white-hot peak gone in a twentieth of a second, under it an orange glow fading over a second (a molotov has only
	// the glow).
	// A grenade's fireball is a couple of square metres at a few hundred thousand nits: about a million candelas. Less here so
	// a night blast doesn't white out the screen; at noon it still lights the ground a few percent of the sun (PC round 2:
	// 14,000 cd did nothing visible in daylight).
	const float Scale = FlashScale * FMath::Max(GBlastLightScale.GetValueOnGameThread(), 0.0f);
	const float Peak = bFlashFire ? 0.0f : 400000.0f * Scale * FMath::Exp(-FlashAge / 0.05f);
	const float Glow = (bFlashFire ? 50000.0f : 60000.0f) * Scale * FMath::Exp(-FlashAge / 0.45f);
	FlashCandelas = FlashAge < 3.0f ? Peak + Glow : 0.0f;
	const bool bOn = FlashCandelas > 5.0f;
	if (FlashLight->IsVisible() != bOn)
	{
		FlashLight->SetVisibility(bOn);
	}
	if (bOn)
	{
		const float White = Peak / FMath::Max(Peak + Glow, 1.0f);
		FlashLight->SetIntensity(FlashCandelas);
		FlashLight->SetLightColor(FMath::Lerp(FLinearColor(1.0f, 0.48f, 0.16f), FLinearColor(1.0f, 0.9f, 0.75f), White));
		// Smoke rising over the fire carries the glow up a little.
		FlashLight->SetWorldLocation(FlashAt + FVector(0.0, 0.0, FMath::Min(FlashAge, 1.0f) * 80.0f));
	}
}

void UBlastFxSubsystem::UpdateScorches(float DeltaTime)
{
	if (!ScorchInstances)
	{
		return;
	}
	const float Seconds = FMath::Max(GBlastScorchSeconds.GetValueOnGameThread(), 1.0f);
	for (int32 Index = Scorches.Num() - 1; Index >= 0; --Index)
	{
		Scorches[Index].Age += DeltaTime;
		if (Scorches[Index].Age >= Seconds)
		{
			Scorches.RemoveAt(Index);
		}
	}
	if (Scorches.IsEmpty() && ScorchInstances->GetInstanceCount() == 0)
	{
		return;
	}
	TArray<FTransform> Transforms;
	Transforms.Reserve(Scorches.Num());
	for (const FScorch& Mark : Scorches)
	{
		Transforms.Add(Mark.Where);
	}
	ScorchInstances->ClearInstances();
	if (!Transforms.IsEmpty())
	{
		ScorchInstances->AddInstances(Transforms, false, true);
		for (int32 I = 0; I < Scorches.Num(); ++I)
		{
			// Fades slowly at first, quicker at the end (as soot is scuffed and rained off).
			const float Left = 1.0f - Scorches[I].Age / Seconds;
			ScorchInstances->SetCustomDataValue(I, 0, Scorches[I].Strength * FMath::Sqrt(Left), false);
			ScorchInstances->SetCustomDataValue(I, 1, Scorches[I].Age, false);
		}
		ScorchInstances->MarkRenderStateDirty();
		if (!bLoggedScorchDraw)
		{
			bLoggedScorchDraw = true;
			const FBoxSphereBounds Bounds = ScorchInstances->CalcBounds(ScorchInstances->GetComponentTransform());
			UE_LOG(LogBlastFx, Display, TEXT("Scorch drawn: %d instance(s), visible %d, bounds centre %s extent %s, fade %.2f"), ScorchInstances->GetInstanceCount(),
				ScorchInstances->IsVisible() ? 1 : 0, *Bounds.Origin.ToString(), *Bounds.BoxExtent.ToString(), Scorches[0].Strength);
		}
	}
}

void UBlastFxSubsystem::MechWarfareFx(const colony::Event& Event)
{
	// War machines' domes, EMP and hacks (docs/design/mech-warfare.md). The dome itself and the hack beam are drawn by
	// the machine's actor while they last; these are the moments.
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	const FVector At = BlastSimToWorld(*Source, Event.x, Event.y, Event.z);
	switch (Event.type)
	{
		case colony::EventType::DomeBroken:
		{
			// The dome collapses (UFieldBubbleSubsystem draws that): arcs and a shower of sparks off the projector.
			SpawnFx(EFx::ElectricArc, At + FVector(0.0, 0.0, 150.0), 420.0f, 0.6f, FLinearColor(0.5f, 0.8f, 1.0f), 2.0f);
			SpawnFx(EFx::SparkShower, At + FVector(0.0, 0.0, 200.0), 260.0f, 0.8f);
			break;
		}
		case colony::EventType::EmpBlast:
		{
			// An EMP: a blue-white ring of arcs as wide as it reaches, sparks at the heart.
			const float RadiusCm = Event.amount * 100.0f;
			SpawnFx(EFx::MagneticField, At, RadiusCm * 2.0f, 0.7f, FLinearColor(0.55f, 0.75f, 1.0f), 3.0f);
			SpawnFx(EFx::ElectricArc, At, RadiusCm * 1.2f, 0.5f, FLinearColor(0.6f, 0.85f, 1.0f), 2.5f);
			SpawnFx(EFx::SparkShower, At, 220.0f, 0.6f);
			break;
		}
		case colony::EventType::MechHacked:
		{
			// The lock-on: arcs crawl over what it shut down.
			SpawnFx(EFx::ElectricArc, At + FVector(0.0, 0.0, 100.0), 240.0f, 0.8f, FLinearColor(0.4f, 1.0f, 0.6f), 2.0f);
			break;
		}
		default: break;
	}
}

void UBlastFxSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("blast fx");
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	if (Source->GetSimGeneration() != LastGeneration)
	{
		LastGeneration = Source->GetSimGeneration();
		Teardown();
	}
	if (!Holder)
	{
		return;
	}
	// Frozen while the game is paused, real time otherwise (as the fire).
	const float Step = Source->GetSpeed() > 0 ? DeltaTime : 0.0f;
	BurstClock += Step;
	const UWindSubsystem* WindSource = GetWorld() ? GetWorld()->GetSubsystem<UWindSubsystem>() : nullptr;
	const float Wind = WindSource ? WindSource->GetStrength() : static_cast<float>(Source->GetSim()->weather().wind());
	UpdateFuel(Step);
	UpdateSprites(Step, Wind);
	UpdateLight(Step);
	UpdateScorches(Step);
	UpdateCraters(Step);
	UpdateGas(Step);
	UpdateFluid(Step);
}
