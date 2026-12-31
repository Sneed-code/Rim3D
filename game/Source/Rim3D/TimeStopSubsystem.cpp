#include "TimeStopSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"

#include "InsectLairSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"

namespace
{
	TAutoConsoleVariable<int32> GTimeStopGrey(
		TEXT("Look.TimeStopGrey"), 1, TEXT("1: everything but its caster goes grey while time is stopped (Settings > Graphics). Only the look."), ECVF_Default);

	constexpr float TimeStopHalts = 0.14f;     // real seconds in which the world's clock comes to rest
	constexpr float TimeStopStarts = 0.22f;    // and gets going again,
	constexpr float TimeStopStartsAt = 0.35f;  // from this pace
	constexpr float TimeStopLast = 0.9f;       // Spell_StopLast: the ticking that comes back begins that long before time does
	constexpr uint64 TimeStopHush = 0x7157000000000000ull;
	constexpr float TimeStopFieldMost = 16.0f;  // metres: how far space is bent as time stops,
	constexpr float TimeStopTrembles = 0.55f;   // seconds in which that lets go,
	constexpr float TimeStopEases = 0.40f;      // and after time runs again; it gathers as long before that
	constexpr float TimeStopAgain = 0.6f;       // that hard then

	/** The bent space round them. */
	struct FTimeStopField
	{
		float Metres = 0.0f;
		float Strong = 0.0f;
	};

	/** While it is called, by how far that is. */
	FTimeStopField TimeStopGathers(float Power)
	{
		const float Grown = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp((Power - 0.08f) / 0.92f, 0.0f, 1.0f));
		return {1.2f + (TimeStopFieldMost - 1.2f) * FMath::Pow(Grown, 1.4f), FMath::SmoothStep(0.05f, 0.85f, Power)};
	}

	/** After it let go, by seconds. */
	FTimeStopField TimeStopLetsGo(float Seconds, float Lasts, float Strong)
	{
		return {TimeStopFieldMost + 34.0f * Seconds, Strong * FMath::Square(FMath::Max(1.0f - Seconds / Lasts, 0.0f))};
	}
}

bool UTimeStopSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTimeStopSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTimeStopSubsystem, STATGROUP_Tickables);
}

void UTimeStopSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UTimeStopSubsystem::Deinitialize()
{
	ClearMarks(true);
	Rim3DSlowTime::SetStop(GetWorld(), false, colony::kNoEntity, 1.0f);
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Picture = nullptr;
	Look = nullptr;
	Super::Deinitialize();
}

bool UTimeStopSubsystem::EnsureScene()
{
	if (Holder)
	{
		return Picture != nullptr;
	}
	if (bArtTried)
	{
		return false;
	}
	bArtTried = true;
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, SpellFxData::TimeStopMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Material)
	{
		UE_LOG(LogTemp, Warning, TEXT("No %s (art step time-stop-art): the world keeps its colours in stopped time"), SpellFxData::TimeStopMaterial);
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
	Look = UMaterialInstanceDynamic::Create(Material, Holder);
	UInsectLairSubsystem::KeepWithLair(Holder);
	Picture = NewObject<UPostProcessComponent>(Holder);
	Picture->bUnbound = true;
	Picture->bEnabled = false;
	Picture->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, Look.Get()));
	Holder->SetRootComponent(Picture);
	Picture->RegisterComponent();
	return true;
}

void UTimeStopSubsystem::ClearMarks(bool bAll)
{
	for (auto It = Marks.CreateIterator(); It; ++It)
	{
		if (bAll || It.Value().Seen != GFrameCounter)
		{
			if (UPrimitiveComponent* Part = It.Key().Get())
			{
				Part->SetRenderCustomDepth(It.Value().bDrawn);
				Part->SetCustomDepthStencilValue(It.Value().Stencil);
			}
			It.RemoveCurrent();
		}
	}
	if (bAll)
	{
		if (AActor* Actor = FreeActor.Get())
		{
			Actor->CustomTimeDilation = 1.0f;
		}
		FreeActor.Reset();
	}
}

void UTimeStopSubsystem::MarkFree()
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Free) : nullptr;
	if (!Actor)
	{
		return;
	}
	if (FreeActor.Get() != Actor)
	{
		if (AActor* Old = FreeActor.Get())
		{
			Old->CustomTimeDilation = 1.0f;
		}
		FreeActor = Actor;
	}
	// Its own ticks (the body's animation, hair, cloth) run in real seconds: the engine multiplies a frame of the held world by this.
	const float Held = GetWorld()->GetDeltaSeconds();
	const float Own = Rim3DSlowTime::BodySeconds(GetWorld(), Free, Held);
	Actor->CustomTimeDilation = Held > 1.0e-7f ? FMath::Clamp(Own / Held, 1.0f, 20000.0f) : 1.0f;
	// The body, and all that hangs on it: clothes, hair, weapons, whichever actor they belong to.
	TArray<USceneComponent*> Parts;
	if (USceneComponent* Root = Actor->GetRootComponent())
	{
		Root->GetChildrenComponents(true, Parts);
		Parts.Add(Root);
	}
	int32 Marked = 0;
	for (USceneComponent* Part : Parts)
	{
		UMeshComponent* Mesh = Cast<UMeshComponent>(Part);
		if (!Mesh || !Mesh->IsVisible())
		{
			continue;
		}
		++Marked;
		FWas* Was = Marks.Find(Mesh);
		if (!Was)
		{
			Was = &Marks.Add(Mesh);
			Was->bDrawn = Mesh->bRenderCustomDepth;
			Was->Stencil = Mesh->CustomDepthStencilValue;
		}
		Was->Seen = GFrameCounter;
		if (AActor* Owner = Mesh->GetOwner(); Owner && Owner != Actor)
		{
			Owner->CustomTimeDilation = Actor->CustomTimeDilation;
		}
		if (!Mesh->bRenderCustomDepth)
		{
			Mesh->SetRenderCustomDepth(true);
		}
		if (Mesh->CustomDepthStencilValue != SpellFxData::StencilTimeStop)
		{
			Mesh->SetCustomDepthStencilValue(SpellFxData::StencilTimeStop);
		}
	}
	Stats.MarkedMost = FMath::Max(Stats.MarkedMost, Marked);
}

void UTimeStopSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		return;
	}
	const float Own = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	const bool bStands = Now.timeStop.on;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (bStands != bOn)
	{
		bOn = bStands;
		if (bOn)
		{
			++Stats.Stops;
			Free = Now.timeStop.caster;
			Middle = Source->SimToWorld(Now.timeStop.x, Now.timeStop.y, Now.timeStop.level) + FVector(0.0, 0.0, 120.0);
			StoppedFor = 0.0f;
			bLastTold = false;
			if (Sounds)
			{
				Sounds->PlayCue(TEXT("Spell_StopHit"), Middle);
			}
		}
		else
		{
			++Stats.Runs;
			RunsFor = 0.0f;
			if (FVector At; Source->GetBlendedLocation(Free, At))
			{
				Middle = At + FVector(0.0, 0.0, 120.0);  // it comes back from where they stand now
			}
			if (Sounds)
			{
				Sounds->PlayCue(TEXT("Spell_StopRuns"), Middle);
			}
		}
	}
	else if (Source->GetSpeed() > 0)
	{
		StoppedFor += bOn ? Own : 0.0f;
		RunsFor = bOn ? RunsFor : FMath::Min(RunsFor + Own, 100.0f);
	}
	if (bOn && Sounds)
	{
		FVector Ear = Middle;
		Source->GetBlendedLocation(Free, Ear);
		Sounds->HoldLoop(TEXT("Spell_StopHold"), TimeStopHush, Ear);
		if (!bLastTold && Now.timeStop.life - Now.timeStop.age <= FMath::RoundToInt(TimeStopLast * 30.0f))
		{
			bLastTold = true;
			Sounds->PlayCue(TEXT("Spell_StopLast"), Ear);
		}
	}
	// How space is bent round them now.
	FTimeStopField Bent;
	Clock = FMath::Fmod(Clock + Own, 600.0f);
	if (bOn)
	{
		Bent = TimeStopLetsGo(StoppedFor, TimeStopTrembles, 1.0f);
		const float Left = static_cast<float>(Now.timeStop.life - Now.timeStop.age) / 30.0f;
		if (Bent.Strong <= 0.0f && Left < TimeStopEases)
		{
			Bent = {TimeStopFieldMost, TimeStopAgain * FMath::SmoothStep(0.0f, 1.0f, 1.0f - Left / TimeStopEases)};
		}
	}
	else if (RunsFor < TimeStopEases)
	{
		Bent = TimeStopLetsGo(RunsFor, TimeStopEases, TimeStopAgain);
	}
	for (const colony::SpellCastView& Spell : Now.spellCasts)
	{
		if (!bOn && Spell.kind == static_cast<uint8>(colony::AbilityKind::TimeStop) && Spell.phase == static_cast<uint8>(colony::SpellPhase::Charge))
		{
			Free = Spell.caster;
			Bent = TimeStopGathers(Spell.power);
			if (FVector At; Source->GetBlendedLocation(Free, At))
			{
				Middle = At + FVector(0.0, 0.0, 130.0);
			}
		}
	}
	Field = Bent.Metres;
	Bend = Bent.Strong;
	float Pace = 1.0f;
	if (bOn)
	{
		Pace = FMath::Max(FMath::Square(FMath::Max(1.0f - StoppedFor / TimeStopHalts, 0.0f)), 0.001f);
		++Stats.StillFrames;
	}
	else if (RunsFor < TimeStopStarts)
	{
		Pace = FMath::Lerp(TimeStopStartsAt, 1.0f, FMath::SmoothStep(0.0f, 1.0f, RunsFor / TimeStopStarts));
	}
	Stats.SlowestPace = FMath::Min(Stats.SlowestPace, Pace);
	Rim3DSlowTime::SetStop(GetWorld(), bOn, Free, Pace);
	const bool bShown = bOn || Bend > 0.0f;
	if (bShown)
	{
		MarkFree();
		ClearMarks(false);
	}
	else if (!Marks.IsEmpty() || FreeActor.IsValid())
	{
		// Every actor that hung on them runs with the world again.
		for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, FWas>& Mark : Marks)
		{
			if (const UPrimitiveComponent* Part = Mark.Key.Get(); Part && Part->GetOwner())
			{
				Part->GetOwner()->CustomTimeDilation = 1.0f;
			}
		}
		ClearMarks(true);
	}
	Show();
}

void UTimeStopSubsystem::Show()
{
	const bool bShown = bOn || Bend > 0.0f;
	if (bShown && !EnsureScene())
	{
		return;
	}
	if (!Picture)
	{
		return;
	}
	Picture->bEnabled = bShown;
	if (!bShown || !Look)
	{
		return;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	FVector2D Spot(0.5, 0.5);
	int32 Wide = 0;
	int32 High = 0;
	if (PC)
	{
		PC->GetViewportSize(Wide, High);
		if (FVector2D Pixel; Wide > 0 && High > 0 && PC->ProjectWorldLocationToScreen(Middle, Pixel, true))
		{
			Spot = FVector2D(FMath::Clamp(Pixel.X / Wide, -0.5, 1.5), FMath::Clamp(Pixel.Y / High, -0.5, 1.5));
		}
	}
	FVector From = Middle - Eye;
	if (From.SizeSquared() < FMath::Square(150.0) && PC && PC->PlayerCameraManager)
	{
		From = PC->PlayerCameraManager->GetCameraRotation().Vector() * 260.0;  // seen out of their own eyes: it has its middle before them
		Spot = FVector2D(0.5, 0.5);
	}
	Look->SetVectorParameterValue(TEXT("Middle"), FLinearColor(static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z)));
	Look->SetVectorParameterValue(TEXT("Centre"), FLinearColor(static_cast<float>(Spot.X), static_cast<float>(Spot.Y), 0.0f));
	Look->SetScalarParameterValue(TEXT("Field"), FMath::Max(Field, 0.5f));
	Look->SetScalarParameterValue(TEXT("Strong"), Bend);
	Look->SetScalarParameterValue(TEXT("Clock"), Clock);
	// All of the world at once, and back at once (sneed 2026-12-28).
	Look->SetScalarParameterValue(TEXT("Grey"), bOn && GTimeStopGrey.GetValueOnGameThread() != 0 ? 1.0f : 0.0f);
}
