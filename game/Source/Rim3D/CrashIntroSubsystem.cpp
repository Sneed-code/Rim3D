#include "CrashIntroSubsystem.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "EntryFxSubsystem.h"
#include "FrameCost.h"
#include "HorizonSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

DEFINE_LOG_CATEGORY_STATIC(LogCrashIntro, Log, All);

namespace
{
	constexpr float kIntroBlackIn = 0.12f;    // the quick fade to black when the film is skipped
	constexpr float kIntroSkipFade = 1.0f;    // and in again on the overseer view
	constexpr float kIntroHandOver = 0.12f;   // the stand-in stays this long after the real one shows (no gap, ever)
	const TCHAR* const IntroPlasmaPath = TEXT("/Game/Rim3D/Generated/Fights/M_ReentryPlasma.M_ReentryPlasma");

	TAutoConsoleVariable<int32> GIntroNiagara(TEXT("Intro.Niagara"), 1,
		TEXT("1: the re-entry plasma is the landing's live Niagara system (entry.plasmaSystem); 0: the old shaded shells."));
	TAutoConsoleVariable<float> GIntroPlasmaScale(TEXT("Intro.PlasmaScale"), 1.0f, TEXT("Size of the live re-entry plasma, times the landing's entry.plasmaBoxM."));

	FAutoConsoleCommandWithWorld GCrashIntroPlay(
		TEXT("Intro.Play"), TEXT("Plays the crash landing's opening shot over the pods (only before the first sim step)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UCrashIntroSubsystem* Intro = World ? World->GetSubsystem<UCrashIntroSubsystem>() : nullptr)
			{
				Intro->Begin();
			}
		}));

	uint64 IntroLoopKey(colony::Entity Thing, uint32 Slot)
	{
		return 0xC4A5000000000000ULL ^ (static_cast<uint64>(Slot) << 40) ^ static_cast<uint64>(entt::to_integral(Thing));
	}

	FString IntroText(const colony::Def& Def, const char* Path, const FString& Fallback)
	{
		const std::string Value = Def.text(Path);
		return Value.empty() ? Fallback : FString(UTF8_TO_TCHAR(Value.c_str()));
	}

	float IntroNumber(const colony::Def& Def, const char* Path, float Fallback)
	{
		return Def.has(Path) ? static_cast<float>(Def.number(Path, Fallback)) : Fallback;
	}

	/** Sets a live system's user parameter by its short name, whatever its type; true if it has one. */
	void IntroSetUser(UNiagaraComponent& Component, const UNiagaraSystem& System, const FString& Wanted, double Value, const FVector& Vector)
	{
		TArray<FNiagaraVariable> Params;
		System.GetExposedParameters().GetUserParameters(Params);
		for (const FNiagaraVariable& Param : Params)
		{
			FString Short = Param.GetName().ToString();
			Short.RemoveFromStart(TEXT("User."));
			if (Short != Wanted)
			{
				continue;
			}
			const FNiagaraTypeDefinition& Type = Param.GetType();
			const FName Key(*Short);
			if (Type == FNiagaraTypeDefinition::GetFloatDef())
			{
				Component.SetVariableFloat(Key, static_cast<float>(Vector.IsZero() ? Value : Vector.GetMax()));
			}
			else if (Type == FNiagaraTypeDefinition::GetIntDef())
			{
				Component.SetVariableInt(Key, static_cast<int32>(Value));
			}
			else if (Type == FNiagaraTypeDefinition::GetBoolDef())
			{
				Component.SetVariableBool(Key, Value != 0.0);
			}
			else if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
			{
				Component.SetVariableVec3(Key, Vector.IsZero() ? FVector(Value) : Vector);
			}
		}
	}
}

void FLandingFilm::Read(const colony::Def& Def)
{
	Name = UTF8_TO_TCHAR(Def.defName().c_str());
	HighSeconds = IntroNumber(Def, "film.highSeconds", HighSeconds);
	HighTopCm = IntroNumber(Def, "film.highTopKm", HighTopCm / 100000.0f) * 100000.0f;
	HighEndCm = IntroNumber(Def, "film.highEndKm", HighEndCm / 100000.0f) * 100000.0f;
	HighSlant = IntroNumber(Def, "film.highSlant", HighSlant);
	HighSpread = IntroNumber(Def, "film.highSpread", HighSpread);
	HighSpeedCm = IntroNumber(Def, "film.highSpeedMps", HighSpeedCm / 100.0f) * 100.0f;
	DipSeconds = IntroNumber(Def, "film.dipSeconds", DipSeconds);
	LowHeightCm = IntroNumber(Def, "film.lowHeightM", LowHeightCm / 100.0f) * 100.0f;
	FallSeconds = IntroNumber(Def, "film.fallSeconds", FallSeconds);
	DebrisHeightCm = IntroNumber(Def, "film.debrisHeightM", DebrisHeightCm / 100.0f) * 100.0f;
	if (Def.count("film.staggerSeconds") >= 2)
	{
		StaggerMin = static_cast<float>(Def.numberAt("film.staggerSeconds", 0, StaggerMin));
		StaggerMax = FMath::Max(StaggerMin, static_cast<float>(Def.numberAt("film.staggerSeconds", 1, StaggerMax)));
	}
	MineShare = FMath::Clamp(IntroNumber(Def, "film.mineShare", MineShare), 0.0f, 1.0f);
	WatchSeconds = IntroNumber(Def, "film.watchSeconds", WatchSeconds);
	BlendSeconds = IntroNumber(Def, "film.blendSeconds", BlendSeconds);
	PlasmaSystem = IntroText(Def, "entry.plasmaSystem", PlasmaSystem);
	PlasmaResolution = static_cast<int32>(IntroNumber(Def, "entry.plasmaResolution", static_cast<float>(PlasmaResolution)));
	if (Def.count("entry.plasmaBoxM") >= 3)
	{
		PlasmaBoxCm = FVector(Def.numberAt("entry.plasmaBoxM", 0, 9.0), Def.numberAt("entry.plasmaBoxM", 1, 9.0), Def.numberAt("entry.plasmaBoxM", 2, 30.0)) * 100.0;
	}
	bShieldGlow = Def.flag("entry.shieldGlow", bShieldGlow);
	SmokeTrail = IntroText(Def, "entry.smokeTrail", SmokeTrail);
	bSparks = Def.flag("entry.sparks", bSparks);
	bHaze = Def.flag("entry.haze", bHaze);
	bEntryRules = Def.flag("entry.rules", bEntryRules);
	if (Def.count("entry.speedMps") >= 2)
	{
		EntrySpeedTopMps = static_cast<float>(Def.numberAt("entry.speedMps", 0, EntrySpeedTopMps));
		EntrySpeedEndMps = static_cast<float>(Def.numberAt("entry.speedMps", 1, EntrySpeedEndMps));
	}
	DebrisSpeedMps = IntroNumber(Def, "entry.debrisSpeedMps", DebrisSpeedMps);
	DebrisHullK = IntroNumber(Def, "entry.debrisHullK", DebrisHullK);
	BurnFrom = IntroNumber(Def, "burn.from", BurnFrom);
	Jets = static_cast<int32>(IntroNumber(Def, "burn.jets", static_cast<float>(Jets)));
	BurnTrail = IntroText(Def, "burn.trail", BurnTrail);
	ImpactEarth = IntroNumber(Def, "impact.earth", ImpactEarth);
	ImpactDust = IntroNumber(Def, "impact.dust", ImpactDust);
	ImpactShake = IntroNumber(Def, "impact.shake", ImpactShake);
	SoundImpact = IntroText(Def, "impact.sound", SoundImpact);
	SoundEntry = IntroText(Def, "sounds.entry", SoundEntry);
	SoundBoom = IntroText(Def, "sounds.boom", SoundBoom);
	SoundFall = IntroText(Def, "sounds.fall", SoundFall);
	SoundBurn = IntroText(Def, "sounds.burn", SoundBurn);
	SoundDebris = IntroText(Def, "sounds.debris", SoundDebris);
	SoundDebrisImpact = IntroText(Def, "sounds.debrisImpact", SoundDebrisImpact);
}

bool UCrashIntroSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCrashIntroSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCrashIntroSubsystem, STATGROUP_Tickables);
}

void UCrashIntroSubsystem::ReadFilm()
{
	Film = FLandingFilm();
	Film.PlasmaSystem = TEXT("/NiagaraFluids/Templates/Gas/3D/Systems/Grid3D_MovingGridFire.Grid3D_MovingGridFire");
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetDefs())
	{
		return;
	}
	const colony::DefDatabase& Defs = *Bridge->GetDefs();
	const colony::Def* Scenario = Defs.find("Scenarios", Bridge->GetSim()->settings().scenario);
	const std::string LandingName = Scenario ? Scenario->text("landing") : std::string();
	if (const colony::Def* Landing = LandingName.empty() ? nullptr : Defs.find("Landings", LandingName))
	{
		Film.Read(*Landing);
	}
}

bool UCrashIntroSubsystem::Begin()
{
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (bPlaying || !Bridge || !Bridge->GetSim() || !Bridge->GetDefs() || !Buildings || !PC || Bridge->GetCurrentSnapshot().steps > 1)
	{
		return false;  // steps, not gameSeconds: the calendar starts at the scenario's hour (07:00), not at 0
	}
	BridgeSource = Bridge;
	ReadFilm();
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	const colony::Sim& Sim = *Bridge->GetSim();
	// The pods people sit in (yours known by its passenger), and the debris (the ship chunks).
	TMap<uint32, bool> Pods;  // pod id -> holds the protagonist
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.inPod && View.pod != colony::kNoEntity)
		{
			const colony::Colonist* Colonist = Sim.colonistOf(View.id);
			bool& bMine = Pods.FindOrAdd(static_cast<uint32>(entt::to_integral(View.pod)));
			bMine = bMine || (Colonist && Colonist->protagonist);
		}
	}
	if (Pods.IsEmpty())
	{
		return false;
	}
	std::string DebrisName = "ShipChunk";
	if (const colony::Def* Scenario = Bridge->GetDefs()->find("Scenarios", Sim.settings().scenario))
	{
		if (const colony::Def* Landing = Bridge->GetDefs()->find("Landings", Scenario->text("landing")))
		{
			DebrisName = Landing->text("debris");
		}
	}
	const colony::DefId Chunk = DebrisName.empty() ? colony::DefId{} : Bridge->GetDefs()->idOf("Things", DebrisName);
	Fallers.Reset();
	Touchdowns.Reset();
	PlasmaSims = 0;
	FRandomStream Random(static_cast<int32>(Bridge->GetSimGeneration() * 7919 + 17));
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	// One sky direction they all come in from (the ship broke up on the way in).
	const FVector Drift = FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f).Vector();
	bool bHaveMine = false;
	for (const colony::ThingView& View : Snapshot.things)
	{
		const bool bPod = Pods.Contains(static_cast<uint32>(entt::to_integral(View.id)));
		const bool bMeteor = !bPod && Chunk.valid() && View.def == Chunk;
		if (!bPod && !bMeteor)
		{
			continue;
		}
		const colony::CellPos Cell{FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f),
			FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f), View.level};
		FFaller Faller;
		Faller.Thing = View.id;
		Faller.bMeteor = bMeteor;
		if (Buildings->GetPlacedTransform(View.def, Cell, View.rotation, Faller.Landed))
		{
			// The model where the building draws it (visual.meshAt: the pod in the back half of its footprint, the ramp in
			// front), turned as it stands: the stand-in lands exactly where the real one is drawn.
			Faller.Landed = Buildings->GetArtOffset(View.def) * Faller.Landed;
		}
		else
		{
			Faller.Landed = FTransform(Bridge->SimToWorld(View.x, View.y, View.level));
		}
		UStaticMesh* Model = Buildings->GetDrawnMesh(View.def, View.stuff);
		if (!Model)
		{
			Model = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		}
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(Model);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		Faller.Mesh = Mesh;
		Faller.RadiusCm = FMath::Max(60.0f, static_cast<float>(Model->GetBoundingBox().GetExtent().Size2D()) * 0.75f);
		Faller.SwayPhase = Random.FRandRange(0.0f, 6.28f);
		// A Neon model's moving parts (the pod's hatch and legs, visual.moving.parts) ride along at rest: all are in the
		// body's frame.
		const colony::Def& FallerDef = Bridge->GetDefs()->get(View.def);
		for (size_t P = 0; P < FallerDef.count("visual.moving.parts"); ++P)
		{
			const std::string PartPath = FallerDef.text(("visual.moving.parts." + std::to_string(P) + ".mesh").c_str());
			UStaticMesh* PartModel = PartPath.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(PartPath.c_str()));
			if (!PartModel)
			{
				continue;
			}
			UStaticMeshComponent* PartMesh = NewObject<UStaticMeshComponent>(Holder);
			PartMesh->SetStaticMesh(PartModel);
			PartMesh->SetMobility(EComponentMobility::Movable);
			PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PartMesh->SetCanEverAffectNavigation(false);
			PartMesh->SetupAttachment(Mesh);
			PartMesh->SetVisibility(false);
			PartMesh->RegisterComponent();
		}
		if (bMeteor)
		{
			// In the low shot, ahead of the pods: long burning streaks at a shallow slant.
			Faller.Start = Film.HighSeconds + Random.FRandRange(0.3f, 2.4f);
			Faller.Duration = Random.FRandRange(2.6f, 3.4f);
			Faller.From = Faller.Landed.GetLocation() + Drift * Film.DebrisHeightCm * 1.1f + FVector(0.0, 0.0, Film.DebrisHeightCm);
		}
		else
		{
			Faller.bMine = Pods[static_cast<uint32>(entt::to_integral(View.id))] && !bHaveMine;
			bHaveMine = bHaveMine || Faller.bMine;
			Faller.Duration = Film.FallSeconds;
			// Each pod drifts in from the same sky but a little off it, so the trails do not run in parallel.
			const FVector OwnDrift = Drift.RotateAngleAxis(Random.FRandRange(-14.0f, 14.0f), FVector::UpVector);
			Faller.From = Faller.Landed.GetLocation() + OwnDrift * (Random.FRandRange(0.26f, 0.38f) * Film.LowHeightCm) + FVector(0.0, 0.0, Film.LowHeightCm);
		}
		Fallers.Add(Faller);
	}
	if (!bHaveMine)
	{
		// Nobody is the protagonist (a debug start): ride with the first pod.
		if (FFaller* First = Fallers.FindByPredicate([](const FFaller& One) { return !One.bMeteor; }))
		{
			First->bMine = true;
		}
	}
	// Staggered (sneed 2026-12-10: "the shuttles landed at the same time ... stagger the landings"): the pods come down one
	// after another in a random order, yours part way through it; each one's place in the order sets when its low fall
	// starts and how far behind yours it flies up high.
	TArray<int32> Order;
	int32 MineIndex = INDEX_NONE;
	for (int32 I = 0; I < Fallers.Num(); ++I)
	{
		if (!Fallers[I].bMeteor && !Fallers[I].bMine)
		{
			Order.Insert(I, Order.IsEmpty() ? 0 : Random.RandRange(0, Order.Num()));
		}
		else if (Fallers[I].bMine)
		{
			MineIndex = I;
		}
	}
	if (MineIndex != INDEX_NONE)
	{
		Order.Insert(MineIndex, FMath::Clamp(FMath::RoundToInt32(Film.MineShare * static_cast<float>(Order.Num())), 0, Order.Num()));
	}
	TArray<float> Offsets;
	float Running = 0.0f;
	float MineOffset = 0.0f;
	for (int32 K = 0; K < Order.Num(); ++K)
	{
		Running += K == 0 ? 0.0f : Random.FRandRange(Film.StaggerMin, Film.StaggerMax);
		Offsets.Add(Running);
		if (Order[K] == MineIndex)
		{
			MineOffset = Running;
		}
	}
	for (int32 K = 0; K < Order.Num(); ++K)
	{
		FFaller& Pod = Fallers[Order[K]];
		Pod.Lag = Offsets[K] - MineOffset;
		Pod.Start = Film.HighSeconds + Pod.Lag;
	}
	// The formation: each pod's place beside yours, and its plasma.
	const FFaller* MineFaller = Fallers.FindByPredicate([](const FFaller& One) { return One.bMine; });
	const FVector MineLanded = MineFaller ? MineFaller->Landed.GetLocation() : FVector::ZeroVector;
	FVector Middle = FVector::ZeroVector;
	int32 PodCount = 0;
	for (FFaller& Faller : Fallers)
	{
		Faller.Spread = (Faller.Landed.GetLocation() - MineLanded) * FVector(1.0, 1.0, 0.0);
		MakePlasma(Faller);
		if (!Faller.bMeteor)
		{
			Middle += Faller.Landed.GetLocation();
			++PodCount;
		}
	}
	WatchAt = PodCount > 0 ? Middle / static_cast<double>(PodCount) + FVector(0.0, 0.0, 120.0) : MineLanded;
	StillHidden.Reset();
	for (const FFaller& Faller : Fallers)
	{
		StillHidden.Add(Faller.Thing);
	}
	Buildings->SetHiddenThings(StillHidden);
	if (!Camera)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
		if (Camera && Camera->GetCameraComponent())
		{
			Camera->GetCameraComponent()->SetFieldOfView(70.0f);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}
	Bridge->SetSpeed(0);
	bPlaying = true;
	bFinished = false;
	Seconds = 0.0f;
	MineImpactAt = -1.0f;
	LastImpactAt = -1.0f;
	SkippedAt = -1.0f;
	bCutDone = false;
	bCutFading = false;
	bLowGroundReady = false;
	bCameraPlaced = false;
	Impacts = 0;
	UpdateCamera(0.0f);
	PC->SetViewTarget(Camera);
	if (PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 1.5f, FLinearColor::Black, false, false);
	}
	// The ground under the low shot is made now, while the film starts high above it (sneed 2026-12-10: "make sure the
	// world below is pre-loaded so it isn't blank then cuts in").
	PrepareGround(true);
	UE_LOG(LogCrashIntro, Log, TEXT("Landing film %s: %d pods and %d debris, touchdowns over %.1f s"), *Film.Name, Pods.Num(), Fallers.Num() - Pods.Num(), Running);
	return true;
}

void UCrashIntroSubsystem::PrepareGround(bool bBlocking)
{
	UWorld* World = GetWorld();
	const FVector Low = LowShotCamera();
	if (UHorizonSubsystem* Horizon = World ? World->GetSubsystem<UHorizonSubsystem>() : nullptr)
	{
		Horizon->SetFocus(&Low, bBlocking);
	}
	// Textures and Nanite pages for where the low shot looks: streamed in while the high shot plays.
	IStreamingManager::Get().AddViewLocation(Low, 1.0f, false, 3.0f);
	IStreamingManager::Get().AddViewLocation(WatchAt + FVector(0.0, 0.0, 2000.0), 1.0f, false, 3.0f);
}

bool UCrashIntroSubsystem::InHighShot() const
{
	return Seconds < Film.HighSeconds && SkippedAt < 0.0f;
}

FVector UCrashIntroSubsystem::HighLocation(const FFaller& Faller, float U) const
{
	// Slowing a little as the air thickens; the formation wide up here, the ones landing later further back along the way.
	const FVector Way = (Faller.From - Faller.Landed.GetLocation()).GetSafeNormal2D();
	FVector Across;
	if (Film.HighSpeedCm > 0.0f)
	{
		// The live plasma sim (a fluid grid riding the shield) only works at a speed its gas can stream through the grid,
		// not the real 6 km/s: the shot plays midway up at HighSpeedCm along the plunge. The camera looks back up along the
		// wake into the sky, so the true speed is never missed.
		const float Height = FMath::Lerp(Film.HighTopCm, Film.HighEndCm, 0.5f);
		const FVector Plunge = (Way * Film.HighSlant + FVector(0.0, 0.0, 1.0)).GetSafeNormal();
		Across = Way * (Height * Film.HighSlant) + FVector(0.0, 0.0, Height) - Plunge * (Film.HighSpeedCm * Film.HighSeconds * (FMath::Clamp(U, 0.0f, 1.0f) - 0.5f));
	}
	else
	{
		const float Eased = 1.0f - FMath::Pow(1.0f - FMath::Clamp(U, 0.0f, 1.0f), 1.25f);
		const float Height = FMath::Lerp(Film.HighTopCm, Film.HighEndCm, Eased);
		Across = Way * (Height * Film.HighSlant) + FVector(0.0, 0.0, Height);
	}
	const FVector Behind = Across.GetSafeNormal() * (Faller.Lag * 45000.0f);  // 450 m a second of lag
	return Faller.Landed.GetLocation() + Faller.Spread * (Film.HighSpread - 1.0f) + Across + Behind;
}

FVector UCrashIntroSubsystem::FallerLocation(const FFaller& Faller, float T) const
{
	const FVector Ground = Faller.Landed.GetLocation();
	const float U = FMath::Clamp(T, 0.0f, 1.0f);
	if (Faller.bMeteor)
	{
		// Straight in, still speeding up.
		return FMath::Lerp(Faller.From, Ground, U * U * 0.25f + U * 0.75f);
	}
	// Height: most of the way at terminal speed, then a hard braking burn, still fast at the ground. The drift bends from
	// the slant into straight down as the thrusters take over, and the pods close in on where they land.
	const float Left = 1.0f - U;
	const float Height = Left * Left * Left * 0.82f + Left * 0.18f;
	const float Across = Left * Left;
	const FVector Off = Faller.From - Ground;
	return Ground + Faller.Spread * (3.0f * Across) + FVector(Off.X * Across, Off.Y * Across, Off.Z * Height);
}

FVector UCrashIntroSubsystem::LowShotCamera() const
{
	const FFaller* Mine = Fallers.FindByPredicate([](const FFaller& One) { return One.bMine; });
	if (!Mine)
	{
		return WatchAt + FVector(0.0, 0.0, Film.LowHeightCm);
	}
	const FVector Pod = Mine->From;
	const FVector Ground = Mine->Landed.GetLocation();
	const FVector Way = (Mine->From - Ground).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal();
	return Pod + Side * 900.0 + Way * 500.0 + FVector(0.0, 0.0, 380.0);
}

void UCrashIntroSubsystem::UpdateCamera(float DeltaTime)
{
	const FFaller* Mine = Fallers.FindByPredicate([](const FFaller& One) { return One.bMine; });
	if (!Camera || !Mine)
	{
		return;
	}
	if (InHighShot())
	{
		// Beside your pod, a little ahead of it, looking back past the glowing heat shield along the wake; drifting slowly
		// round it. Locked to the pod (at 6 km/s any lag would lose it).
		const float U = Seconds / Film.HighSeconds;
		const FVector Pod = HighLocation(*Mine, U);
		const FVector Way = (HighLocation(*Mine, U + 0.01f) - Pod).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal().RotateAngleAxis(-15.0f + 40.0f * U, Way);
		CameraAt = Pod + Side * 1700.0 + Way * 450.0 + FVector(0.0, 0.0, 250.0);
		bCameraPlaced = false;
		Camera->SetActorLocationAndRotation(CameraAt, (Pod - Way * 900.0 - CameraAt).Rotation());
		return;
	}
	const FVector Ground = Mine->Landed.GetLocation();
	if (MineImpactAt >= 0.0f)
	{
		// Yours is down: the camera rises and backs off to watch the rest come down round it, then holds.
		const float A = FMath::Clamp((Seconds - MineImpactAt) / 1.8f, 0.0f, 1.0f);
		const float Smooth = A * A * (3.0f - 2.0f * A);
		CameraAt = FMath::VInterpTo(CameraAt, WatchFrom, DeltaTime, 1.4f);
		const FVector LookAt = FMath::Lerp(Ground + FVector(0.0, 0.0, 100.0), WatchAt, Smooth);
		Camera->SetActorLocationAndRotation(CameraAt, (LookAt - CameraAt).Rotation());
		return;
	}
	const float T = FMath::Clamp((Seconds - Mine->Start) / Mine->Duration, 0.0f, 1.0f);
	const FVector Pod = FallerLocation(*Mine, T);
	// Beside and a little above the pod, looking past it to the ground rushing up; near the end the camera stops short of
	// the ground so the pod drops past it into the impact.
	const FVector Way = (Mine->From - Ground).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal();
	FVector Wanted = Pod + Side * 900.0 + Way * 500.0 + FVector(0.0, 0.0, 380.0);
	Wanted.Z = FMath::Max(Wanted.Z, Ground.Z + 650.0);
	CameraAt = bCameraPlaced ? FMath::VInterpTo(CameraAt, Wanted, DeltaTime, 6.0f) : Wanted;
	bCameraPlaced = true;
	const FVector LookAt = FMath::Lerp(Pod, Ground, 0.15f);
	Camera->SetActorLocationAndRotation(CameraAt, (LookAt - CameraAt).Rotation());
}

void UCrashIntroSubsystem::MakePlasma(FFaller& Faller)
{
	if (!bPlasmaTried)
	{
		bPlasmaTried = true;
		PlasmaMaterial = LoadObject<UMaterialInterface>(nullptr, IntroPlasmaPath);
		if (!PlasmaMaterial)
		{
			UE_LOG(LogCrashIntro, Warning, TEXT("Landing film: no %s (art step fight-materials): re-entry drawn with the fire flipbook"), IntroPlasmaPath);
		}
	}
	if (!Holder)
	{
		return;
	}
	// Entry heating by the rules, shaped to the vehicle's own hull (UEntryFxSubsystem; sneed 2026-12-21: "the atmosphere
	// entry is just a basic low poly fire thing ... this has to be a rule"). The shells and the Niagara box below are only
	// drawn without its art.
	UEntryFxSubsystem* EntryFx = GetWorld() ? GetWorld()->GetSubsystem<UEntryFxSubsystem>() : nullptr;
	if (Film.bEntryRules && EntryFx && Faller.Mesh)
	{
		Faller.EntryHandle = EntryFx->Begin(Faller.Mesh, Faller.bMeteor ? 0.8f : 1.0f);
		if (Faller.EntryHandle > 0)
		{
			if (Faller.bMeteor)
			{
				EntryFx->SetHullAtLeast(Faller.EntryHandle, Film.DebrisHullK);
			}
			return;
		}
	}
	// The live plasma sheath (sneed 2026-12-10: "this needs to be realistic. use whatever niagara etc."): the landing's
	// Niagara system on each pod's heat shield, ridden along with it.
	const bool bNiagara = !Faller.bMeteor && Faller.Mesh && GIntroNiagara.GetValueOnGameThread() != 0 && !Film.PlasmaSystem.IsEmpty();
	if (bNiagara && !bPlasmaSystemTried)
	{
		bPlasmaSystemTried = true;
		PlasmaSystemAsset = LoadObject<UNiagaraSystem>(nullptr, *Film.PlasmaSystem, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!PlasmaSystemAsset)
		{
			UE_LOG(LogCrashIntro, Warning, TEXT("Landing film: no Niagara system %s: the plasma is drawn with the shaded shells"), *Film.PlasmaSystem);
		}
		else
		{
			TArray<FNiagaraVariable> Params;
			PlasmaSystemAsset->GetExposedParameters().GetUserParameters(Params);
			for (const FNiagaraVariable& Param : Params)
			{
				UE_LOG(LogCrashIntro, Display, TEXT("Landing plasma user parameter: %s (%s)"), *Param.GetName().ToString(), *Param.GetType().GetName());
			}
		}
	}
	if (bNiagara && PlasmaSystemAsset)
	{
		const FBox Box = Faller.Mesh->GetStaticMesh() ? Faller.Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-100.0), FVector(100.0));
		const float Scale = FMath::Max(0.05f, GIntroPlasmaScale.GetValueOnGameThread());
		// At the heat shield (the model's bottom), its box running back along the pod (the pod's +z is back along the wake).
		Faller.Plasma = UNiagaraFunctionLibrary::SpawnSystemAttached(PlasmaSystemAsset, Faller.Mesh, NAME_None, FVector(0.0, 0.0, Box.Min.Z), FRotator::ZeroRotator,
			FVector(Scale), EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::None, false, false);
		if (Faller.Plasma)
		{
			IntroSetUser(*Faller.Plasma, *PlasmaSystemAsset, TEXT("DrawBounds"), 0.0, FVector::ZeroVector);
			IntroSetUser(*Faller.Plasma, *PlasmaSystemAsset, TEXT("ResolutionMaxAxis"), Film.PlasmaResolution, FVector::ZeroVector);
			IntroSetUser(*Faller.Plasma, *PlasmaSystemAsset, TEXT("WorldSpaceSize"), 0.0, Film.PlasmaBoxCm);
			Faller.Plasma->SetVisibility(false);
		}
	}
	if (!PlasmaMaterial)
	{
		return;
	}
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Sphere)
	{
		return;
	}
	const auto Shell = [this, Sphere](float Mode, const FLinearColor& Color, const FLinearColor& Core, float Intensity)
	{
		UStaticMeshComponent* ShellMesh = NewObject<UStaticMeshComponent>(Holder);
		ShellMesh->SetStaticMesh(Sphere);
		ShellMesh->SetMobility(EComponentMobility::Movable);
		ShellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ShellMesh->SetCanEverAffectNavigation(false);
		ShellMesh->SetCastShadow(false);
		ShellMesh->SetupAttachment(Holder->GetRootComponent());
		ShellMesh->SetVisibility(false);
		ShellMesh->RegisterComponent();
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(PlasmaMaterial, ShellMesh);
		Mid->SetScalarParameterValue(TEXT("Mode"), Mode);
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("Core"), Core);
		Mid->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		Mid->SetScalarParameterValue(TEXT("Glow"), 0.0f);
		ShellMesh->SetMaterial(0, Mid);
		return ShellMesh;
	};
	// The heat shield's own white-orange glow (the shock layer pressed against it); the long painted wake only where the
	// live sheath is missing (sneed 2026-12-10 called that pink cone painted).
	if (Film.bShieldGlow || !Faller.Plasma)
	{
		Faller.Cap = Shell(0.0f, FLinearColor(1.0f, 0.38f, 0.10f), FLinearColor(1.0f, 0.86f, 0.62f), Faller.Plasma ? 4.0f : 7.0f);
	}
	if (!Faller.Plasma)
	{
		Faller.Wake = Shell(1.0f, FLinearColor(1.0f, 0.30f, 0.12f), FLinearColor(1.0f, 0.78f, 0.45f), 5.0f);
		Faller.WakeOuter = Shell(1.0f, FLinearColor(0.75f, 0.22f, 0.38f), FLinearColor(1.0f, 0.45f, 0.18f), 1.6f);
	}
	Faller.Glow = NewObject<UPointLightComponent>(Holder);
	Faller.Glow->SetupAttachment(Holder->GetRootComponent());
	Faller.Glow->SetMobility(EComponentMobility::Movable);
	Faller.Glow->SetIntensityUnits(ELightUnits::Candelas);
	Faller.Glow->SetIntensity(0.0f);
	Faller.Glow->SetAttenuationRadius(6000.0f);
	Faller.Glow->SetLightColor(FLinearColor(1.0f, 0.55f, 0.25f));
	Faller.Glow->SetCastShadows(false);
	Faller.Glow->SetVisibility(false);
	Faller.Glow->RegisterComponent();
}

void UCrashIntroSubsystem::UpdatePlasma(FFaller& Faller, float Heat, const FVector& Front, const FVector& Way, float Scale, float DeltaTime)
{
	const bool bOn = Heat > 0.01f;
	for (UStaticMeshComponent* Shell : {Faller.Cap, Faller.Wake, Faller.WakeOuter})
	{
		if (Shell)
		{
			Shell->SetVisibility(bOn);
		}
	}
	if (Faller.Glow)
	{
		Faller.Glow->SetVisibility(bOn);
	}
	if (Faller.Plasma)
	{
		if (bOn && !Faller.Plasma->IsActive())
		{
			Faller.Plasma->SetVisibility(true);
			Faller.Plasma->Activate(true);
			++PlasmaSims;
		}
		else if (!bOn && Faller.Plasma->IsActive())
		{
			Faller.Plasma->Deactivate();
			Faller.Plasma->SetVisibility(false);
		}
	}
	if (!bOn)
	{
		return;
	}
	// The engine sphere is 100 cm across, its z the way the shell's length runs: z -50 at the front.
	const float R = Faller.RadiusCm * Scale;
	const FQuat Along = FRotationMatrix::MakeFromZ(-Way).ToQuat();  // local +z points back along the wake
	const auto Place = [&](UStaticMeshComponent* Shell, float Width, float Length, float FrontAt)
	{
		if (!Shell)
		{
			return;
		}
		const FVector Centre = Front - Way * (FrontAt + Length * 0.5f);
		Shell->SetWorldTransform(FTransform(Along, Centre, FVector(Width / 100.0f, Width / 100.0f, Length / 100.0f)));
		if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Shell->GetMaterial(0)))
		{
			Mid->SetScalarParameterValue(TEXT("Glow"), Heat);
		}
	};
	// The shield's glow: a flattened dome hugging it. Without the live sheath, the old wake shells behind.
	Place(Faller.Cap, R * (Faller.Plasma ? 2.15f : 2.5f), R * (Faller.Plasma ? 0.7f : 1.4f), -R * (Faller.Plasma ? 0.3f : 0.55f));
	Place(Faller.Wake, R * 2.2f, R * (16.0f + 10.0f * Heat), -R * 0.2f);
	Place(Faller.WakeOuter, R * 3.6f, R * (30.0f + 20.0f * Heat), -R * 0.1f);
	if (Faller.Glow)
	{
		Faller.Glow->SetWorldLocation(Front - Way * (R * 0.8f));
		Faller.Glow->SetIntensity(400000.0f * Heat * Scale);
	}
	// Burning flakes of the shield shed off its rim: short bright streaks streaming back (at this speed a spark is a line).
	if (Film.bSparks)
	{
		UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
		if (Fx && Fx->HasFx(UBlastFxSubsystem::EFx::SparkShower))
		{
			Faller.SparkDebt += DeltaTime * 14.0f * Heat;
			const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Side, Way).GetSafeNormal();
			while (Faller.SparkDebt >= 1.0f)
			{
				Faller.SparkDebt -= 1.0f;
				const float Angle = FMath::FRandRange(0.0f, 6.2832f);
				const FVector Rim = Front + (Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * (R * 1.05f) - Way * (R * FMath::FRandRange(0.5f, 6.0f));
				Fx->SpawnFx(UBlastFxSubsystem::EFx::SparkShower, Rim, R * FMath::FRandRange(0.5f, 1.1f), 0.18f, FLinearColor(1.0f, 0.62f, 0.28f), 2.5f * Heat, -Way, 5.0f);
			}
		}
	}
}

void UCrashIntroSubsystem::HandOver(FFaller& Faller)
{
	// The real pod shows exactly where its stand-in came down; the stand-in goes a moment later (sneed 2026-12-10: "and
	// disapear as the cinematic does. dont have it cut out").
	Faller.HandedAt = Seconds;
	Faller.Mesh->SetWorldTransform(Faller.Landed);
	StillHidden.Remove(Faller.Thing);
	if (UBuildingSubsystem* Buildings = GetWorld() ? GetWorld()->GetSubsystem<UBuildingSubsystem>() : nullptr)
	{
		Buildings->SetHiddenThings(StillHidden);
	}
}

void UCrashIntroSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("crash intro");
	Super::Tick(DeltaTime);
	if (!bPlaying)
	{
		return;
	}
	USimSubsystem* Bridge = BridgeSource.Get();
	UWorld* World = GetWorld();
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!Bridge || !Bridge->GetSim() || !PC)
	{
		Finish(true);
		return;
	}
	Bridge->SetSpeed(0);  // nothing else starts it while the film runs
	Seconds += DeltaTime;
	if (SkippedAt < 0.0f && (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::SpaceBar) ||
		PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)))
	{
		// Skipped: a quick fade to black and in on the overseer view.
		SkippedAt = Seconds;
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, kIntroBlackIn, FLinearColor::Black, false, true);
		}
	}
	if (SkippedAt >= 0.0f)
	{
		if (Seconds >= SkippedAt + kIntroBlackIn + 0.05f)
		{
			Finish(true);
		}
		return;
	}
	UBlastFxSubsystem* Fx = World->GetSubsystem<UBlastFxSubsystem>();
	UEntryFxSubsystem* EntryFx = World->GetSubsystem<UEntryFxSubsystem>();
	USoundSubsystem* Sound = World->GetSubsystem<USoundSubsystem>();
	UShooterFeelSubsystem* Feel = World->GetSubsystem<UShooterFeelSubsystem>();
	const bool bFx = Fx && Fx->IsReady();
	// While the high shot plays, the ground under the low one streams in.
	if (Seconds < Film.HighSeconds)
	{
		IStreamingManager::Get().AddViewLocation(LowShotCamera(), 1.0f, false, 0.5f);
	}
	// The dip to black between the high shot and the low one.
	if (!bCutFading && Seconds >= Film.HighSeconds - Film.DipSeconds && PC->PlayerCameraManager)
	{
		bCutFading = true;
		PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, Film.DipSeconds, FLinearColor::Black, false, true);
	}
	if (!bCutDone && Seconds >= Film.HighSeconds)
	{
		bCutDone = true;
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, Film.DipSeconds, FLinearColor::Black, false, false);
		}
		if (Sound)
		{
			Sound->StopHeldLoops();  // the re-entry roar ends with its shot
			Sound->PlayCue(Film.SoundBoom, FVector::ZeroVector, true);
		}
	}
	if (!bLowGroundReady && Seconds >= Film.HighSeconds)
	{
		// The camera is where the ground was made ready for: the horizon follows it again from here.
		bLowGroundReady = true;
		if (UHorizonSubsystem* Horizon = World->GetSubsystem<UHorizonSubsystem>())
		{
			Horizon->SetFocus(nullptr, false);
		}
	}
	const bool bHigh = InHighShot();
	const FVector Ear = Camera ? Camera->GetActorLocation() : FVector::ZeroVector;
	bool bAllDown = true;
	for (FFaller& Faller : Fallers)
	{
		if (Faller.bDown)
		{
			if (Faller.HandedAt >= 0.0f && Seconds >= Faller.HandedAt + kIntroHandOver && Faller.Mesh->IsVisible())
			{
				Faller.Mesh->SetVisibility(false, true);
			}
			continue;
		}
		bAllDown = false;
		if (bHigh)
		{
			// Re-entry: heat shield first into the air, wrapped in plasma (the chunks are not in this shot).
			if (Faller.bMeteor)
			{
				continue;
			}
			const float U = Seconds / Film.HighSeconds;
			const FVector At = HighLocation(Faller, U);
			const FVector Way = (HighLocation(Faller, U + 0.01f) - At).GetSafeNormal();
			const FQuat Shield = FQuat::FindBetweenNormals(-FVector::UpVector, Way);
			const float Buffet = 2.5f;
			const FQuat Shake(FRotator(Buffet * FMath::Sin(Seconds * 17.0f + Faller.SwayPhase), 0.0f, Buffet * FMath::Cos(Seconds * 13.0f + Faller.SwayPhase)));
			Faller.Mesh->SetVisibility(true, true);
			Faller.Mesh->SetWorldTransform(FTransform(Shield * Faller.Landed.GetRotation() * Shake, At, Faller.Landed.GetScale3D()));
			// The fire peaks through the middle of the shot and dies down as it slows toward the cut.
			float Heat = FMath::Clamp(U / 0.12f, 0.0f, 1.0f) * FMath::Lerp(1.0f, 0.45f, FMath::Clamp((U - 0.7f) / 0.3f, 0.0f, 1.0f));
			if (Faller.EntryHandle > 0 && EntryFx)
			{
				// By the rules: its true speed and height through the plunge (the shot itself moves slowly).
				const float Speed = FMath::Lerp(Film.EntrySpeedTopMps, Film.EntrySpeedEndMps, FMath::Clamp(U, 0.0f, 1.0f));
				const float Height = FMath::Lerp(Film.HighTopCm, Film.HighEndCm, FMath::Clamp(U, 0.0f, 1.0f)) / 100.0f;
				EntryFx->SetFlight(Faller.EntryHandle, Way, Speed, Height);
				Heat = EntryFx->GetPlasma(Faller.EntryHandle);
			}
			else if (Faller.Cap || Faller.Plasma)
			{
				UpdatePlasma(Faller, Heat * (0.9f + 0.1f * FMath::Sin(Seconds * 31.0f + Faller.SwayPhase)), At, Way, 1.0f, DeltaTime);
			}
			else if (bFx)
			{
				Fx->AddFlames(At, Faller.RadiusCm * 1.2f, 120.0f, 1.75f, 1.4f, false, DeltaTime);
			}
			if (Sound && Faller.bMine)
			{
				Sound->HoldLoop(Film.SoundEntry, IntroLoopKey(Faller.Thing, 3), Ear);
			}
			if (Feel && Faller.bMine)
			{
				Feel->AddShake(0.35f * Heat, 0.15f);
			}
			continue;
		}
		UpdatePlasma(Faller, 0.0f, FVector::ZeroVector, FVector::UpVector, 1.0f, DeltaTime);
		const float T = (Seconds - Faller.Start) / Faller.Duration;
		if (T < 0.0f)
		{
			continue;
		}
		if (T >= 1.0f)
		{
			// Down: the real one takes over where it stands, dust and dirt everywhere.
			Faller.bDown = true;
			++Impacts;
			if (EntryFx && Faller.EntryHandle > 0)
			{
				EntryFx->End(Faller.EntryHandle);
				Faller.EntryHandle = 0;
			}
			HandOver(Faller);
			const FVector Ground = Faller.Landed.GetLocation();
			if (Fx)
			{
				Fx->SpawnBurrowBurst(Ground, Faller.bMeteor ? 2.2f : Film.ImpactEarth);
				Fx->AddSlamImpact(Ground, (Faller.From - Ground).GetSafeNormal2D() * -1.0, Faller.bMeteor ? 3.0f : Film.ImpactDust, EImpactDust::Soil);
				if (Faller.bMeteor)
				{
					Fx->SpawnSmallBurst(Ground + FVector(0.0, 0.0, 80.0), 1.5f);
				}
			}
			if (Sound)
			{
				Sound->PlayCue(Faller.bMeteor ? Film.SoundDebrisImpact : Film.SoundImpact, Ground);
			}
			if (Feel)
			{
				const float Near = Camera ? FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Camera->GetActorLocation(), Ground)) / 6000.0f, 0.15f, 1.0f) : 0.5f;
				Feel->AddShake((Faller.bMine ? 1.6f * Film.ImpactShake : Film.ImpactShake) * Near, 0.7f);
			}
			if (!Faller.bMeteor)
			{
				// Its planned touch-down, not the frame it was seen on: a slow PC frame showed two pods 0.5 s apart as
				// landing together (the newgame smoke's stagger check measured the frames, not the film).
				Touchdowns.Add(Faller.Start + Faller.Duration);
			}
			LastImpactAt = Seconds;
			if (Faller.bMine && MineImpactAt < 0.0f)
			{
				MineImpactAt = Seconds;
				// Where the camera backs off to: up and away from the middle of the pods, on the side it already is.
				float Reach = 0.0f;
				for (const FFaller& Other : Fallers)
				{
					if (!Other.bMeteor)
					{
						Reach = FMath::Max(Reach, static_cast<float>(FVector::Dist2D(Other.Landed.GetLocation(), WatchAt)));
					}
				}
				FVector Away = (CameraAt - WatchAt).GetSafeNormal2D();
				if (Away.IsNearlyZero())
				{
					Away = FVector(1.0, 0.0, 0.0);
				}
				WatchFrom = WatchAt + Away * (Reach * 1.5f + 2200.0f) + FVector(0.0, 0.0, Reach * 0.8f + 1400.0f);
			}
			continue;
		}
		const FVector At = FallerLocation(Faller, T);
		const FVector Next = FallerLocation(Faller, T + 0.01f);
		const FVector Way = (Next - At).GetSafeNormal();
		Faller.Mesh->SetVisibility(true, true);
		FQuat Turn = Faller.Landed.GetRotation();
		if (Faller.bMeteor)
		{
			// A tumbling chunk.
			Turn = Turn * FQuat(FRotator(Seconds * 140.0f, Seconds * 60.0f, Seconds * 95.0f));
		}
		else
		{
			// A slight sway as the thrusters fight the fall, settling level for the hit; each pod its own.
			const float Sway = (1.0f - T) * 6.0f;
			Turn = Turn * FQuat(FRotator(Sway * FMath::Sin(Seconds * 3.1f + Faller.SwayPhase), 0.0f, Sway * FMath::Cos(Seconds * 2.3f + Faller.SwayPhase)));
		}
		Faller.Mesh->SetWorldTransform(FTransform(Turn, At, Faller.Landed.GetScale3D()));
		const FBox Box = Faller.Mesh->GetStaticMesh() ? Faller.Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-100.0), FVector(100.0));
		if (Faller.bMeteor)
		{
			// A burning chunk: its own glow, smaller and redder, and a smoke trail.
			if (Faller.EntryHandle > 0 && EntryFx)
			{
				// A chunk still burning as it streaks in: its glow, trail and smoke by the rules, at a meteor's speed.
				EntryFx->SetFlight(Faller.EntryHandle, Way, Film.DebrisSpeedMps, static_cast<float>(At.Z) / 100.0f);
			}
			else if (bFx)
			{
				Fx->AddTrail(At, -Way, TEXT("missile"), DeltaTime);
			}
			if (Faller.EntryHandle == 0 && Faller.Cap)
			{
				UpdatePlasma(Faller, 0.8f, At, Way, 0.7f, DeltaTime);
			}
			else if (Faller.EntryHandle == 0 && bFx)
			{
				Fx->AddFlames(At, static_cast<float>(Box.GetSize().Size2D()) * 0.6f, 120.0f, 1.75f, 2.5f, true, DeltaTime);
			}
			if (Sound)
			{
				Sound->HoldLoop(Film.SoundDebris, IntroLoopKey(Faller.Thing, 1), At);
			}
			continue;
		}
		// Below the fire now: the hot shield still trails smoke for the first part of the fall, the air roars past.
		// With the rules the pod's own cooling hull smokes (UEntryFxSubsystem, from its world motion); else the old trail.
		if (bFx && Faller.EntryHandle == 0 && T < 0.45f && !Film.SmokeTrail.IsEmpty())
		{
			Fx->AddTrail(At + FVector(0.0, 0.0, Box.Min.Z), -Way, Film.SmokeTrail, DeltaTime);
		}
		if (Sound && T < Film.BurnFrom)
		{
			Sound->HoldLoop(Film.SoundFall, IntroLoopKey(Faller.Thing, 1), At);
		}
		if (T >= Film.BurnFrom * 0.85f)
		{
			// The braking burn: jets out of the bottom corners, straight down.
			if (bFx)
			{
				const float Half = static_cast<float>(FMath::Min(Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y)) * 0.38f;
				for (int32 Jet = 0; Jet < FMath::Clamp(Film.Jets, 0, 8); ++Jet)
				{
					const float Angle = 6.2832f * (static_cast<float>(Jet) + 0.5f) / static_cast<float>(FMath::Max(Film.Jets, 1));
					const FVector Local(Half * 1.414f * FMath::Cos(Angle), Half * 1.414f * FMath::Sin(Angle), Box.Min.Z + 10.0f);
					Fx->AddTrail(Faller.Mesh->GetComponentTransform().TransformPosition(Local), FVector::UpVector, Film.BurnTrail, DeltaTime);
				}
			}
			if (Sound)
			{
				Sound->HoldLoop(Film.SoundBurn, IntroLoopKey(Faller.Thing, 2), At);
			}
		}
	}
	UpdateCamera(DeltaTime);
	if (bAllDown && LastImpactAt >= 0.0f && Seconds >= LastImpactAt + Film.WatchSeconds)
	{
		Finish(false);
	}
}

void UCrashIntroSubsystem::Finish(bool bSkipped)
{
	bPlaying = false;
	bFinished = true;
	UWorld* World = GetWorld();
	StillHidden.Reset();
	if (UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr)
	{
		Buildings->SetHiddenThings({});
	}
	if (UHorizonSubsystem* Horizon = World ? World->GetSubsystem<UHorizonSubsystem>() : nullptr; Horizon && Horizon->HasFocus())
	{
		Horizon->SetFocus(nullptr, false);
	}
	if (USoundSubsystem* Sound = World ? World->GetSubsystem<USoundSubsystem>() : nullptr)
	{
		Sound->StopHeldLoops();  // nothing from the film plays on after it (sneed 2026-12-10: the landing sound kept looping)
	}
	UEntryFxSubsystem* EntryFx = World ? World->GetSubsystem<UEntryFxSubsystem>() : nullptr;
	for (FFaller& Faller : Fallers)
	{
		if (EntryFx && Faller.EntryHandle > 0)
		{
			EntryFx->End(Faller.EntryHandle);  // before its parts attached to the stand-in go with it
			Faller.EntryHandle = 0;
		}
		if (Faller.Plasma)
		{
			Faller.Plasma->DestroyComponent();
		}
		for (USceneComponent* Part : {static_cast<USceneComponent*>(Faller.Cap), static_cast<USceneComponent*>(Faller.Wake),
				 static_cast<USceneComponent*>(Faller.WakeOuter), static_cast<USceneComponent*>(Faller.Glow)})
		{
			if (Part)
			{
				Part->DestroyComponent();
			}
		}
		if (Faller.Mesh)
		{
			TArray<USceneComponent*> Parts;
			Faller.Mesh->GetChildrenComponents(false, Parts);
			for (USceneComponent* Part : Parts)
			{
				Part->DestroyComponent();
			}
			Faller.Mesh->DestroyComponent();
		}
	}
	Fallers.Reset();
	// Into the overseer view over the pods as the clock starts: the hatches open and everyone steps out. Not a cut: the
	// film's camera glides into the overseer's (sneed 2026-12-10: "it should look seamless").
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	AActor* OverseerView = nullptr;
	if (UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr)
	{
		OverseerView = Overseer->EnterOverseerMode();
		Overseer->FocusOnColonists(false);
	}
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->SetSpeed(1);
	}
	if (PC && PC->PlayerCameraManager)
	{
		if (bSkipped || !OverseerView || !Camera)
		{
			PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, kIntroSkipFade, FLinearColor::Black, false, false);
		}
		else
		{
			PC->SetViewTarget(Camera);
			PC->SetViewTargetWithBlend(OverseerView, FMath::Max(0.1f, Film.BlendSeconds), VTBlend_EaseInOut, 2.0f, false);
		}
	}
	UE_LOG(LogCrashIntro, Log, TEXT("Landing film done after %.1f s (%d impacts, %d live plasma sims)%s"), Seconds, Impacts, PlasmaSims,
		bSkipped ? TEXT(", skipped") : TEXT(""));
}
