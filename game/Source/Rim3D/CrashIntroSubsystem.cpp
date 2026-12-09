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
#include "Components/StaticMeshComponent.h"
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
	// Seconds of the shot (real time; the sim waits).
	constexpr float kIntroMyFall = 6.5f;      // your pod, from high up to the ground
	constexpr float kIntroBlackIn = 0.12f;    // the cut to black on impact
	constexpr float kIntroBlackHold = 1.0f;   // black, as sneed asked
	constexpr float kIntroFadeOut = 1.4f;     // black to the overseer view
	constexpr float kIntroPodHeightCm = 90000.0f;    // 900 m up
	constexpr float kIntroMeteorHeightCm = 160000.0f;
	// The share of the fall left when the thrusters light (the pod drops like a stone, then brakes hard; it still hits at
	// about 18 m/s: a smash, not a touchdown).
	constexpr float kIntroBurnFrom = 0.55f;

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
	int32 OtherPods = 0;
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
		if (!Buildings->GetPlacedTransform(View.def, Cell, View.rotation, Faller.Landed))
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
			// Ahead of the pods, long burning streaks at a shallow slant.
			Faller.Start = Random.FRandRange(0.2f, 1.6f);
			Faller.Duration = Random.FRandRange(2.6f, 3.4f);
			Faller.From = Faller.Landed.GetLocation() + Drift * kIntroMeteorHeightCm * 1.1f + FVector(0.0, 0.0, kIntroMeteorHeightCm);
		}
		else
		{
			Faller.bMine = Pods[static_cast<uint32>(entt::to_integral(View.id))] && !bHaveMine;
			bHaveMine = bHaveMine || Faller.bMine;
			// Yours lands last, so the others are already down when the screen goes black.
			Faller.Start = 0.0f;
			Faller.Duration = Faller.bMine ? kIntroMyFall : kIntroMyFall - 0.6f - 0.45f * static_cast<float>(OtherPods % 4) - Random.FRandRange(0.0f, 0.3f);
			OtherPods += Faller.bMine ? 0 : 1;
			const FVector Side = FVector::CrossProduct(Drift, FVector::UpVector) * Random.FRandRange(-0.08f, 0.08f);
			Faller.From = Faller.Landed.GetLocation() + (Drift * 0.32f + Side) * kIntroPodHeightCm + FVector(0.0, 0.0, kIntroPodHeightCm);
		}
		Fallers.Add(Faller);
	}
	if (!bHaveMine)
	{
		// Nobody is the protagonist (a debug start): ride with the last pod to land.
		FFaller* Last = nullptr;
		for (FFaller& Faller : Fallers)
		{
			if (!Faller.bMeteor && (!Last || Faller.Duration > Last->Duration))
			{
				Last = &Faller;
			}
		}
		if (Last)
		{
			Last->bMine = true;
			Last->Duration = kIntroMyFall;
		}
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
	bCameraPlaced = false;
	UpdateCamera(0.0f);
	PC->SetViewTarget(Camera);
	if (PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 0.8f, FLinearColor::Black, false, false);
	}
	bPlaying = true;
	bFinished = false;
	Seconds = 0.0f;
	MineImpactAt = -1.0f;
	Impacts = 0;
	UE_LOG(LogCrashIntro, Log, TEXT("Crash intro: %d pods and %d meteors"), Pods.Num(), Fallers.Num() - Pods.Num());
	return true;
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
	// Height: most of the way at re-entry speed, then a hard braking burn, still fast at the ground. The drift bends from
	// the slant into straight down as the thrusters take over.
	const float Left = 1.0f - U;
	const float Height = Left * Left * Left * 0.82f + Left * 0.18f;
	const float Across = Left * Left;
	const FVector Off = Faller.From - Ground;
	return Ground + FVector(Off.X * Across, Off.Y * Across, Off.Z * Height);
}

void UCrashIntroSubsystem::UpdateCamera(float DeltaTime)
{
	const FFaller* Mine = Fallers.FindByPredicate([](const FFaller& Faller) { return Faller.bMine; });
	if (!Camera || !Mine)
	{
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
	for (FFaller& Faller : Fallers)
	{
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
			// A slight sway as the thrusters fight the fall, settling level for the hit.
			const float Sway = (1.0f - T) * 6.0f;
			Turn = Turn * FQuat(FRotator(Sway * FMath::Sin(Seconds * 3.1f), 0.0f, Sway * FMath::Cos(Seconds * 2.3f)));
		}
		Faller.Mesh->SetWorldTransform(FTransform(Turn, At, Faller.Landed.GetScale3D()));
		const FBox Box = Faller.Mesh->GetStaticMesh() ? Faller.Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-100.0), FVector(100.0));
		if (Faller.bMeteor || T < kIntroBurnFrom)
		{
			// Re-entry: a fireball wrapped round it and a long smoke trail.
			if (bFx)
			{
				Fx->AddTrail(At, -Way, TEXT("missile"), DeltaTime);
				Fx->AddFlames(At, static_cast<float>(Box.GetSize().Size2D()) * 0.6f, 120.0f, 1.75f, Faller.bMeteor ? 2.5f : 1.4f, true, DeltaTime);
			}
			if (Sound)
			{
				Sound->HoldLoop(Faller.bMeteor ? TEXT("Meteor_Roar") : TEXT("Pod_Fall"), IntroLoopKey(Faller.Thing, 1), At);
			}
		}
		if (!Faller.bMeteor && T >= kIntroBurnFrom * 0.85f)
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
	for (FFaller& Faller : Fallers)
	{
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
