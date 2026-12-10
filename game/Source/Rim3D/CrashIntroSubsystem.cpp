#include "CrashIntroSubsystem.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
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
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

DEFINE_LOG_CATEGORY_STATIC(LogCrashIntro, Log, All);

namespace
{
	// Seconds of the film (real time; the sim waits). The high shot (re-entry), a dip to black, the low shot to the ground.
	constexpr float kIntroHigh = 5.0f;        // re-entry, 42 km down to 12 km
	constexpr float kIntroDip = 0.35f;        // to black and back between the shots (each way)
	constexpr float kIntroMyFall = 6.5f;      // the low shot: 1.2 km to the ground
	constexpr float kIntroBlackIn = 0.12f;    // the cut to black on impact
	constexpr float kIntroBlackHold = 1.0f;   // black, as sneed asked
	constexpr float kIntroFadeOut = 3.0f;     // black to the overseer view (sneed 2026-12-10: "the fade in should be a bit slower")
	constexpr float kIntroHighTopCm = 4200000.0f;     // 42 km up
	constexpr float kIntroHighEndCm = 1200000.0f;     // 12 km
	constexpr float kIntroHighSlant = 1.4f;           // across per down: a shallow plunge, ~55 degrees off straight down
	constexpr float kIntroHighSpread = 14.0f;         // the formation up high, this many times wider than the row they land in
	constexpr float kIntroPodHeightCm = 120000.0f;    // the low shot starts 1.2 km up
	constexpr float kIntroMeteorHeightCm = 160000.0f;
	// The share of the low fall left when the thrusters light (the pod drops like a stone, then brakes hard; it still hits
	// at about 18 m/s: a smash, not a touchdown).
	constexpr float kIntroBurnFrom = 0.55f;
	const TCHAR* const IntroPlasmaPath = TEXT("/Game/Rim3D/Generated/Fights/M_ReentryPlasma.M_ReentryPlasma");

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
}

bool UCrashIntroSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCrashIntroSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCrashIntroSubsystem, STATGROUP_Tickables);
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
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	const colony::Sim& Sim = *Bridge->GetSim();
	// The pods people sit in (yours known by its passenger), and the ship chunks.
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
	const colony::DefId Chunk = Bridge->GetDefs()->idOf("Things", "ShipChunk");
	Fallers.Reset();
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
			// The model where the building draws it (visual.meshAt: the pod in the back half of its footprint, the ramp in front).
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
			Faller.Start = kIntroHigh + Random.FRandRange(0.3f, 2.4f);
			Faller.Duration = Random.FRandRange(2.6f, 3.4f);
			Faller.From = Faller.Landed.GetLocation() + Drift * kIntroMeteorHeightCm * 1.1f + FVector(0.0, 0.0, kIntroMeteorHeightCm);
		}
		else
		{
			Faller.bMine = Pods[static_cast<uint32>(entt::to_integral(View.id))] && !bHaveMine;
			bHaveMine = bHaveMine || Faller.bMine;
			// Every pod together (sneed 2026-12-10: "the pods land at different times too... fix that"): the same fall, the
			// same moment on the ground.
			Faller.Start = kIntroHigh;
			Faller.Duration = kIntroMyFall;
			Faller.From = Faller.Landed.GetLocation() + Drift * (0.32f * kIntroPodHeightCm) + FVector(0.0, 0.0, kIntroPodHeightCm);
		}
		Fallers.Add(Faller);
	}
	if (!bHaveMine)
	{
		// Nobody is the protagonist (a debug start): ride with the first pod.
		if (FFaller* First = Fallers.FindByPredicate([](const FFaller& Faller) { return !Faller.bMeteor; }))
		{
			First->bMine = true;
		}
	}
	// The formation: each pod's place beside yours, and its plasma.
	const FFaller* MineFaller = Fallers.FindByPredicate([](const FFaller& Faller) { return Faller.bMine; });
	const FVector MineLanded = MineFaller ? MineFaller->Landed.GetLocation() : FVector::ZeroVector;
	for (FFaller& Faller : Fallers)
	{
		Faller.Spread = (Faller.Landed.GetLocation() - MineLanded) * FVector(1.0, 1.0, 0.0);
		MakePlasma(Faller);
	}
	TArray<colony::Entity> Hidden;
	for (const FFaller& Faller : Fallers)
	{
		Hidden.Add(Faller.Thing);
	}
	Buildings->SetHiddenThings(Hidden);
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
	Seconds = 0.0f;
	MineImpactAt = -1.0f;
	bCameraPlaced = false;
	UpdateCamera(0.0f);
	PC->SetViewTarget(Camera);
	if (PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 1.5f, FLinearColor::Black, false, false);
	}
	bPlaying = true;
	bFinished = false;
	Seconds = 0.0f;
	MineImpactAt = -1.0f;
	bCutDone = false;
	bCutFading = false;
	Impacts = 0;
	UE_LOG(LogCrashIntro, Log, TEXT("Crash intro: %d pods and %d meteors"), Pods.Num(), Fallers.Num() - Pods.Num());
	return true;
}

bool UCrashIntroSubsystem::InHighShot() const
{
	return Seconds < kIntroHigh && MineImpactAt < 0.0f;
}

FVector UCrashIntroSubsystem::HighLocation(const FFaller& Faller, float U) const
{
	// Slowing a little as the air thickens; the formation wide up here.
	const float Eased = 1.0f - FMath::Pow(1.0f - FMath::Clamp(U, 0.0f, 1.0f), 1.25f);
	const float Height = FMath::Lerp(kIntroHighTopCm, kIntroHighEndCm, Eased);
	const FVector Way = (Faller.From - Faller.Landed.GetLocation()).GetSafeNormal2D();
	return Faller.Landed.GetLocation() + Faller.Spread * (kIntroHighSpread - 1.0f) + Way * (Height * kIntroHighSlant) + FVector(0.0, 0.0, Height);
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
	// the slant into straight down as the thrusters take over, and the pods close in on their row.
	const float Left = 1.0f - U;
	const float Height = Left * Left * Left * 0.82f + Left * 0.18f;
	const float Across = Left * Left;
	const FVector Off = Faller.From - Ground;
	return Ground + Faller.Spread * (3.0f * Across) + FVector(Off.X * Across, Off.Y * Across, Off.Z * Height);
}

void UCrashIntroSubsystem::UpdateCamera(float DeltaTime)
{
	const FFaller* Mine = Fallers.FindByPredicate([](const FFaller& Faller) { return Faller.bMine; });
	if (!Camera || !Mine)
	{
		return;
	}
	if (InHighShot())
	{
		// Beside your pod, a little ahead of it, looking back past the glowing heat shield along the wake; drifting slowly
		// round it. Locked to the pod (at 6 km/s any lag would lose it).
		const float U = Seconds / kIntroHigh;
		const FVector Pod = HighLocation(*Mine, U);
		const FVector Way = (HighLocation(*Mine, U + 0.01f) - Pod).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal().RotateAngleAxis(-15.0f + 40.0f * U, Way);
		CameraAt = Pod + Side * 1700.0 + Way * 450.0 + FVector(0.0, 0.0, 250.0);
		bCameraPlaced = false;
		Camera->SetActorLocationAndRotation(CameraAt, (Pod - Way * 900.0 - CameraAt).Rotation());
		return;
	}
	const float T = FMath::Clamp((Seconds - Mine->Start) / Mine->Duration, 0.0f, 1.0f);
	const FVector Pod = FallerLocation(*Mine, T);
	const FVector Ground = Mine->Landed.GetLocation();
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
			UE_LOG(LogCrashIntro, Warning, TEXT("Crash intro: no %s (art step fight-materials): re-entry drawn with the fire flipbook"), IntroPlasmaPath);
		}
	}
	if (!PlasmaMaterial || !Holder)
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
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(Sphere);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(PlasmaMaterial, Mesh);
		Mid->SetScalarParameterValue(TEXT("Mode"), Mode);
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("Core"), Core);
		Mid->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		Mid->SetScalarParameterValue(TEXT("Glow"), 0.0f);
		Mesh->SetMaterial(0, Mid);
		return Mesh;
	};
	// Real re-entry footage: a white-yellow shock layer hugging the shield, orange to pink-violet in the wake as it cools.
	Faller.Cap = Shell(0.0f, FLinearColor(1.0f, 0.38f, 0.10f), FLinearColor(1.0f, 0.86f, 0.62f), 7.0f);
	Faller.Wake = Shell(1.0f, FLinearColor(1.0f, 0.30f, 0.12f), FLinearColor(1.0f, 0.78f, 0.45f), 5.0f);
	Faller.WakeOuter = Shell(1.0f, FLinearColor(0.75f, 0.22f, 0.38f), FLinearColor(1.0f, 0.45f, 0.18f), 1.6f);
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

void UCrashIntroSubsystem::UpdatePlasma(FFaller& Faller, float Heat, const FVector& Front, const FVector& Way, float Scale)
{
	const bool bOn = Heat > 0.01f;
	for (UStaticMeshComponent* Mesh : {Faller.Cap, Faller.Wake, Faller.WakeOuter})
	{
		if (Mesh)
		{
			Mesh->SetVisibility(bOn);
		}
	}
	if (Faller.Glow)
	{
		Faller.Glow->SetVisibility(bOn);
	}
	if (!bOn || !Faller.Cap)
	{
		return;
	}
	// The engine sphere is 100 cm across, its z the way the shell's length runs: z -50 at the front.
	const float R = Faller.RadiusCm * Scale;
	const FQuat Along = FRotationMatrix::MakeFromZ(-Way).ToQuat();  // local +z points back along the wake
	const auto Place = [&](UStaticMeshComponent* Mesh, float Width, float Length, float FrontAt)
	{
		const FVector Centre = Front - Way * (FrontAt + Length * 0.5f);
		Mesh->SetWorldTransform(FTransform(Along, Centre, FVector(Width / 100.0f, Width / 100.0f, Length / 100.0f)));
		if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
		{
			Mid->SetScalarParameterValue(TEXT("Glow"), Heat);
		}
	};
	// The shock layer: a flattened dome just ahead of the shield, a little wider than the pod; the wake many pod lengths
	// long, the outer one wider and fainter.
	Place(Faller.Cap, R * 2.5f, R * 1.4f, -R * 0.55f);
	Place(Faller.Wake, R * 2.2f, R * (16.0f + 10.0f * Heat), -R * 0.2f);
	Place(Faller.WakeOuter, R * 3.6f, R * (30.0f + 20.0f * Heat), -R * 0.1f);
	Faller.Glow->SetWorldLocation(Front - Way * (R * 0.8f));
	Faller.Glow->SetIntensity(400000.0f * Heat * Scale);
}

void UCrashIntroSubsystem::Tick(float DeltaTime)
{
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
		Finish();
		return;
	}
	Bridge->SetSpeed(0);  // nothing else starts it while the shot runs
	Seconds += DeltaTime;
	if (MineImpactAt < 0.0f && (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::SpaceBar) ||
		PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)))
	{
		// Skipped: straight to the black and in.
		MineImpactAt = Seconds;
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, kIntroBlackIn, FLinearColor::Black, false, true);
		}
	}
	UBlastFxSubsystem* Fx = World->GetSubsystem<UBlastFxSubsystem>();
	USoundSubsystem* Sound = World->GetSubsystem<USoundSubsystem>();
	UShooterFeelSubsystem* Feel = World->GetSubsystem<UShooterFeelSubsystem>();
	const bool bFx = Fx && Fx->IsReady();
	// The dip to black between the high shot and the low one.
	if (MineImpactAt < 0.0f && !bCutFading && Seconds >= kIntroHigh - kIntroDip && PC->PlayerCameraManager)
	{
		bCutFading = true;
		PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, kIntroDip, FLinearColor::Black, false, true);
	}
	if (MineImpactAt < 0.0f && !bCutDone && Seconds >= kIntroHigh)
	{
		bCutDone = true;
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, kIntroDip, FLinearColor::Black, false, false);
		}
		if (Sound)
		{
			Sound->StopHeldLoops();  // the re-entry roar ends with its shot
			Sound->PlayCue(TEXT("Pod_SonicBoom"), FVector::ZeroVector, true);
		}
	}
	const bool bHigh = InHighShot();
	const FVector Ear = Camera ? Camera->GetActorLocation() : FVector::ZeroVector;
	for (FFaller& Faller : Fallers)
	{
		if (bHigh)
		{
			// Re-entry: heat shield first into the air, wrapped in plasma (the chunks are not in this shot).
			if (Faller.bMeteor)
			{
				continue;
			}
			const float U = Seconds / kIntroHigh;
			const FVector At = HighLocation(Faller, U);
			const FVector Way = (HighLocation(Faller, U + 0.01f) - At).GetSafeNormal();
			const FQuat Shield = FQuat::FindBetweenNormals(-FVector::UpVector, Way);
			const float Buffet = 2.5f;
			const FQuat Shake(FRotator(Buffet * FMath::Sin(Seconds * 17.0f + Faller.SwayPhase), 0.0f, Buffet * FMath::Cos(Seconds * 13.0f + Faller.SwayPhase)));
			Faller.Mesh->SetVisibility(true, true);
			Faller.Mesh->SetWorldTransform(FTransform(Shield * Faller.Landed.GetRotation() * Shake, At, Faller.Landed.GetScale3D()));
			// The fire peaks through the middle of the shot and dies down as it slows toward the cut.
			const float Heat = FMath::Clamp(U / 0.12f, 0.0f, 1.0f) * FMath::Lerp(1.0f, 0.45f, FMath::Clamp((U - 0.7f) / 0.3f, 0.0f, 1.0f));
			if (Faller.Cap)
			{
				UpdatePlasma(Faller, Heat * (0.9f + 0.1f * FMath::Sin(Seconds * 31.0f + Faller.SwayPhase)), At, Way, 1.0f);
			}
			else if (bFx)
			{
				Fx->AddFlames(At, Faller.RadiusCm * 1.2f, 120.0f, 1.75f, 1.4f, false, DeltaTime);
			}
			if (Sound && Faller.bMine)
			{
				Sound->HoldLoop(TEXT("Pod_Reentry"), IntroLoopKey(Faller.Thing, 3), Ear);
			}
			if (Feel && Faller.bMine)
			{
				Feel->AddShake(0.35f * Heat, 0.15f);
			}
			continue;
		}
		UpdatePlasma(Faller, 0.0f, FVector::ZeroVector, FVector::UpVector, 1.0f);
		const float T = (Seconds - Faller.Start) / Faller.Duration;
		if (T < 0.0f || Faller.bDown)
		{
			continue;
		}
		if (T >= 1.0f)
		{
			// Down: the stand-in goes, the real one shows where it stands, dust and dirt everywhere.
			Faller.bDown = true;
			++Impacts;
			Faller.Mesh->SetVisibility(false, true);
			const FVector Ground = Faller.Landed.GetLocation();
			if (Fx)
			{
				Fx->SpawnBurrowBurst(Ground, Faller.bMeteor ? 2.2f : 1.4f);
				Fx->AddSlamImpact(Ground, (Faller.From - Ground).GetSafeNormal2D() * -1.0, Faller.bMeteor ? 3.0f : 2.0f, EImpactDust::Soil);
				if (Faller.bMeteor)
				{
					Fx->SpawnSmallBurst(Ground + FVector(0.0, 0.0, 80.0), 1.5f);
				}
			}
			if (Sound)
			{
				// Once per impact; the falling and braking loops stop with it (not held any more).
				Sound->PlayCue(Faller.bMeteor ? TEXT("Meteor_Impact") : TEXT("Pod_Impact"), Ground);
			}
			if (Feel)
			{
				const float Near = Camera ? FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Camera->GetActorLocation(), Ground)) / 6000.0f, 0.15f, 1.0f) : 0.5f;
				Feel->AddShake((Faller.bMine ? 2.6f : 1.6f) * Near, 0.7f);
			}
			if (Faller.bMine && MineImpactAt < 0.0f)
			{
				MineImpactAt = Seconds;
				if (PC->PlayerCameraManager)
				{
					PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, kIntroBlackIn, FLinearColor::Black, false, true);
				}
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
			// A burning chunk: its own plasma, smaller and redder, and a smoke trail.
			if (bFx)
			{
				Fx->AddTrail(At, -Way, TEXT("missile"), DeltaTime);
			}
			if (Faller.Cap)
			{
				UpdatePlasma(Faller, 0.8f, At, Way, 0.7f);
			}
			else if (bFx)
			{
				Fx->AddFlames(At, static_cast<float>(Box.GetSize().Size2D()) * 0.6f, 120.0f, 1.75f, 2.5f, true, DeltaTime);
			}
			if (Sound)
			{
				Sound->HoldLoop(TEXT("Meteor_Roar"), IntroLoopKey(Faller.Thing, 1), At);
			}
			continue;
		}
		// Below the fire now: the shield still smokes a little at first, the air roars past.
		if (bFx && T < 0.3f)
		{
			Fx->AddTrail(At, -Way, TEXT("puff"), DeltaTime);
		}
		if (Sound && T < kIntroBurnFrom)
		{
			Sound->HoldLoop(TEXT("Pod_Fall"), IntroLoopKey(Faller.Thing, 1), At);
		}
		if (T >= kIntroBurnFrom * 0.85f)
		{
			// The braking burn: four jets out of the bottom corners, straight down.
			if (bFx)
			{
				const float Half = static_cast<float>(FMath::Min(Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y)) * 0.38f;
				for (int32 Corner = 0; Corner < 4; ++Corner)
				{
					const FVector Local((Corner & 1) ? Half : -Half, (Corner & 2) ? Half : -Half, Box.Min.Z + 10.0f);
					Fx->AddTrail(Faller.Mesh->GetComponentTransform().TransformPosition(Local), FVector::UpVector, TEXT("rocket"), DeltaTime);
				}
			}
			if (Sound)
			{
				Sound->HoldLoop(TEXT("Pod_Thrusters"), IntroLoopKey(Faller.Thing, 2), At);
			}
		}
	}
	UpdateCamera(DeltaTime);
	if (MineImpactAt >= 0.0f && Seconds >= MineImpactAt + kIntroBlackIn + kIntroBlackHold)
	{
		Finish();
	}
}

void UCrashIntroSubsystem::Finish()
{
	bPlaying = false;
	bFinished = true;
	UWorld* World = GetWorld();
	if (UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr)
	{
		Buildings->SetHiddenThings({});
	}
	if (USoundSubsystem* Sound = World ? World->GetSubsystem<USoundSubsystem>() : nullptr)
	{
		Sound->StopHeldLoops();  // nothing from the film plays on after it (sneed 2026-12-10: the landing sound kept looping)
	}
	for (FFaller& Faller : Fallers)
	{
		for (USceneComponent* Plasma : {static_cast<USceneComponent*>(Faller.Cap), static_cast<USceneComponent*>(Faller.Wake),
				 static_cast<USceneComponent*>(Faller.WakeOuter), static_cast<USceneComponent*>(Faller.Glow)})
		{
			if (Plasma)
			{
				Plasma->DestroyComponent();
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
	// In on the overseer view over the pods, and the clock starts: the hatches open and everyone steps out.
	if (UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr)
	{
		Overseer->EnterOverseerMode();
		Overseer->FocusOnColonists(false);
	}
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->SetSpeed(1);
	}
	if (APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr; PC && PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, kIntroFadeOut, FLinearColor::Black, false, false);
	}
	UE_LOG(LogCrashIntro, Log, TEXT("Crash intro done after %.1f s (%d impacts)"), Seconds, Impacts);
}
