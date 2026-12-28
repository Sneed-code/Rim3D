#include "StoryOpeningSubsystem.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "CrashIntroSubsystem.h"
#if __has_include("EntryFxSubsystem.h")
#include "EntryFxSubsystem.h"
#define STORY_OPENING_ENTRY_FX 1
#else
#define STORY_OPENING_ENTRY_FX 0
#endif
#include "FrameCost.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogStoryOpening, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GStoryOpening(
		TEXT("Story.Opening"), 1, TEXT("1: a new game with a story opens with the ship going down and its pieces falling. 0: not."), ECVF_Default);

	FAutoConsoleCommandWithWorld GStoryPlayOpening(
		TEXT("Story.PlayOpening"), TEXT("Plays the story's opening (the ship going down, pieces falling) over the running game."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UStoryOpeningSubsystem* Opening = World ? World->GetSubsystem<UStoryOpeningSubsystem>() : nullptr)
			{
				Opening->Play();
			}
		}));

	/** A new game: younger than this when it is first seen (game seconds). A loaded one that is older has had its opening. */
	constexpr int64 StoryOpeningNewWithin = 120;
	constexpr uint64 StoryOpeningLoopKey = 0x53544F5259000000ull;

	const colony::Def* StoryOpeningRules(const USimSubsystem& Bridge)
	{
		const std::shared_ptr<const colony::DefDatabase> Defs = Bridge.GetDefs();
		return Defs ? Defs->find("Rules", "StoryOpening") : nullptr;
	}

	float StoryOpeningNumber(const colony::Def& Rules, const char* Path, double Fallback)
	{
		return static_cast<float>(Rules.number(Path, Fallback));
	}
}

bool UStoryOpeningSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UStoryOpeningSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UStoryOpeningSubsystem, STATGROUP_Tickables);
}

void UStoryOpeningSubsystem::Deinitialize()
{
	Stop();
	Super::Deinitialize();
}

void UStoryOpeningSubsystem::Stop()
{
#if STORY_OPENING_ENTRY_FX
	if (UEntryFxSubsystem* Entry = GetWorld() ? GetWorld()->GetSubsystem<UEntryFxSubsystem>() : nullptr)
	{
		for (const FBody& Body : Bodies)
		{
			if (Body.EntryHandle > 0)
			{
				Entry->End(Body.EntryHandle);
			}
		}
	}
#endif
	Bodies.Reset();
	LateSounds.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	bPlaying = false;
	Seconds = 0.0f;
	Impacts = 0;
	Heard = 0;
}

// ---- What comes down ---------------------------------------------------------------------------

bool UStoryOpeningSubsystem::PickSpot(const USimSubsystem& Bridge, FVector& Out)
{
	const colony::Def* Rules = StoryOpeningRules(Bridge);
	const colony::Sim* Sim = Bridge.GetSim();
	if (!Rules || !Sim)
	{
		return false;
	}
	const float Width = static_cast<float>(Sim->map().width());
	const float Height = static_cast<float>(Sim->map().height());
	const float MinM = StoryOpeningNumber(*Rules, "chunks.minM", 70.0);
	const float MaxM = StoryOpeningNumber(*Rules, "chunks.maxM", 235.0);
	const float ClearM = StoryOpeningNumber(*Rules, "chunks.clearM", 22.0);
	const float Edge = 6.0f;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float Far = Random.FRandRange(MinM, MaxM);
		const float X = Width * 0.5f + FMath::Cos(Angle) * Far;
		const float Y = Height * 0.5f + FMath::Sin(Angle) * Far;
		if (X < Edge || Y < Edge || X > Width - Edge || Y > Height - Edge)
		{
			continue;
		}
		// Nothing of anybody's near: a piece of hull through a roof that shrugs it off would look silly.
		const std::vector<colony::ThingView>& Things = Bridge.GetCurrentSnapshot().things;
		const bool bTaken = std::any_of(Things.begin(), Things.end(), [&](const colony::ThingView& View)
		{
			return View.category != colony::ThingCategory::Item && FMath::Square(View.x - X) + FMath::Square(View.y - Y) < ClearM * ClearM;
		});
		if (!bTaken)
		{
			Out = Bridge.SimToWorld(X, Y, 0);
			return true;
		}
	}
	return false;
}

void UStoryOpeningSubsystem::AddBody(const FVector& Ground, bool bShip, float Start)
{
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Def* Rules = Bridge ? StoryOpeningRules(*Bridge) : nullptr;
	if (!Rules)
	{
		return;
	}
	FBody Body;
	Body.Ground = Ground;
	Body.bShip = bShip;
	Body.Start = Start;
	const FVector Way = FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f).Vector();
	if (bShip)
	{
		// A long shallow streak across the sky, over the middle of the map and down on the far side.
		const colony::Map& Map = Bridge->GetSim()->map();
		const FVector Middle = Bridge->SimToWorld(static_cast<float>(Map.width()) * 0.5f, static_cast<float>(Map.height()) * 0.5f, 0);
		FVector Back = (Middle - Ground).GetSafeNormal2D();
		if (Back.IsNearlyZero())
		{
			Back = Way;
		}
		Back = Back.RotateAngleAxis(Random.FRandRange(-25.0f, 25.0f), FVector::UpVector);
		Body.From = Ground + Back * (StoryOpeningNumber(*Rules, "ship.fromM", 2600.0) * 100.0f) +
			FVector(0.0, 0.0, StoryOpeningNumber(*Rules, "ship.heightM", 1500.0) * 100.0f);
		Body.Fall = StoryOpeningNumber(*Rules, "ship.fallSeconds", 11.0);
		Body.SpeedMps = StoryOpeningNumber(*Rules, "ship.speedMps", 2200.0);
		Body.Scale = FVector(Rules->number("ship.scale.0", 16.0), Rules->number("ship.scale.1", 8.0), Rules->number("ship.scale.2", 7.0));
		Body.Spin = FRotator(4.0f, 0.0f, 11.0f);
	}
	else
	{
		const float High = StoryOpeningNumber(*Rules, "chunks.heightM", 900.0) * 100.0f;
		Body.From = Ground + Way * (High * StoryOpeningNumber(*Rules, "chunks.slant", 0.9)) + FVector(0.0, 0.0, High);
		Body.Fall = Random.FRandRange(StoryOpeningNumber(*Rules, "chunks.fallSeconds.0", 4.0), StoryOpeningNumber(*Rules, "chunks.fallSeconds.1", 6.0));
		Body.SpeedMps = StoryOpeningNumber(*Rules, "chunks.speedMps", 1600.0);
		Body.Scale = FVector(Random.FRandRange(StoryOpeningNumber(*Rules, "chunks.scale.0", 0.5), StoryOpeningNumber(*Rules, "chunks.scale.1", 1.5)));
		Body.Spin = FRotator(Random.FRandRange(60.0f, 160.0f), Random.FRandRange(-80.0f, 80.0f), Random.FRandRange(-120.0f, 120.0f));
	}
	Bodies.Add(Body);
}

bool UStoryOpeningSubsystem::Play()
{
	Stop();
	bSettled = true;
	USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Def* Rules = Bridge && Bridge->GetSim() ? StoryOpeningRules(*Bridge) : nullptr;
	if (!Rules)
	{
		return false;
	}
	// The same game always opens the same way.
	Random.Initialize(static_cast<int32>(Bridge->GetSim()->seed() & 0x7fffffff) ^ 0x4C4D);
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	const auto Wreck = std::find_if(Snapshot.storyPlaces.begin(), Snapshot.storyPlaces.end(), [](const colony::StoryPlaceView& Place) { return Place.home; });
	const colony::Map& Map = Bridge->GetSim()->map();
	FVector CrashAt;
	if (Wreck != Snapshot.storyPlaces.end())
	{
		CrashAt = Bridge->SimToWorld(Wreck->x, Wreck->y, 0);
	}
	else
	{
		// No wreck on this map: it goes down at the edge of it, out of the way.
		const float Half = static_cast<float>(FMath::Min(Map.width(), Map.height())) * 0.5f;
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		CrashAt = Bridge->SimToWorld(static_cast<float>(Map.width()) * 0.5f + FMath::Cos(Angle) * (Half - 6.0f),
			static_cast<float>(Map.height()) * 0.5f + FMath::Sin(Angle) * (Half - 6.0f), 0);
	}
	AddBody(CrashAt, true, StoryOpeningNumber(*Rules, "ship.startSeconds", 6.0));
	float When = StoryOpeningNumber(*Rules, "chunks.firstSeconds", 14.0);
	const int32 Count = FMath::Clamp(static_cast<int32>(Rules->integer("chunks.count", 9)), 0, 40);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FVector Spot;
		if (PickSpot(*Bridge, Spot))
		{
			AddBody(Spot, false, When);
		}
		When += Random.FRandRange(StoryOpeningNumber(*Rules, "chunks.gapSeconds.0", 7.0), StoryOpeningNumber(*Rules, "chunks.gapSeconds.1", 34.0));
	}
	bPlaying = true;
	UE_LOG(LogStoryOpening, Log, TEXT("Opening: the ship and %d pieces, the last at %.0f s; the wreck is %s"), Bodies.Num() - 1, When,
		Wreck != Snapshot.storyPlaces.end() ? TEXT("on this map") : TEXT("not on this map"));
	return true;
}

UStaticMeshComponent* UStoryOpeningSubsystem::MakeMesh(const FBody& Body)
{
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World->GetSubsystem<USimSubsystem>();
	UBuildingSubsystem* Buildings = World->GetSubsystem<UBuildingSubsystem>();
	const colony::Def* Rules = Bridge ? StoryOpeningRules(*Bridge) : nullptr;
	if (!Model && Rules && Buildings)
	{
		const colony::DefId Piece = Bridge->GetDefs()->idOf("Things", Rules->text("model", "ShipChunk"));
		Model = Piece.valid() ? Buildings->GetDrawnMesh(Piece, colony::DefId()) : nullptr;
	}
	if (!Model)
	{
		return nullptr;  // no art: the fire and the smoke fall alone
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
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Model);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->RegisterComponent();
	Mesh->SetWorldTransform(FTransform(FQuat::Identity, Body.From, Body.Scale));
	return Mesh;
}

// ---- Falling, and the crash --------------------------------------------------------------------

void UStoryOpeningSubsystem::Drop(FBody& Body, float DeltaTime, UBlastFxSubsystem* Fx, USoundSubsystem* Sound, const FVector& Ear)
{
	if (!Body.bFalling)
	{
		Body.bFalling = true;
		Body.Mesh = MakeMesh(Body);
#if STORY_OPENING_ENTRY_FX
		if (UEntryFxSubsystem* Entry = GetWorld()->GetSubsystem<UEntryFxSubsystem>(); Entry && Body.Mesh.IsValid())
		{
			Body.EntryHandle = Entry->Begin(Body.Mesh.Get(), 0.8f);
		}
#endif
	}
	// Still speeding up as it comes in.
	const float U = FMath::Clamp((Seconds - Body.Start) / FMath::Max(Body.Fall, 0.1f), 0.0f, 1.0f);
	const FVector At = FMath::Lerp(Body.From, Body.Ground, U * U * 0.25f + U * 0.75f);
	const FVector Way = (Body.Ground - Body.From).GetSafeNormal();
	const float Across = 100.0f * static_cast<float>(Body.Scale.X);
	if (UStaticMeshComponent* Mesh = Body.Mesh.Get())
	{
		const float Age = Seconds - Body.Start;
		const FQuat Nose = Body.bShip ? Way.Rotation().Quaternion() : FQuat::Identity;
		const FQuat Turn(FRotator(Body.Spin.Pitch * Age, Body.Spin.Yaw * Age, Body.Spin.Roll * Age));
		Mesh->SetWorldTransform(FTransform(Nose * Turn, At, Body.Scale));
	}
#if STORY_OPENING_ENTRY_FX
	if (UEntryFxSubsystem* Entry = GetWorld()->GetSubsystem<UEntryFxSubsystem>(); Entry && Body.EntryHandle > 0)
	{
		Entry->SetFlight(Body.EntryHandle, Way, Body.SpeedMps, FMath::Max(0.0f, static_cast<float>(At.Z - Body.Ground.Z) / 100.0f));
		Entry->SetHullAtLeast(Body.EntryHandle, 1500.0f);
	}
#endif
	if (Fx && Fx->IsReady())
	{
		// The entry heating brings its own fire and smoke; without it, the photographed ones.
		if (Body.EntryHandle == 0)
		{
			Fx->AddTrail(At, -Way, TEXT("missile"), DeltaTime);
			Fx->AddFlames(At, Across * 0.5f, Across * 0.4f, 1.75f, Body.bShip ? 9.0f : 2.5f, true, DeltaTime);
		}
	}
	if (Sound && FVector::Dist(At, Ear) < 90000.0)
	{
		const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
		const colony::Def* Rules = Bridge ? StoryOpeningRules(*Bridge) : nullptr;
		Sound->HoldLoop(Rules ? FString(UTF8_TO_TCHAR(Rules->text("sounds.fall", "Meteor_Roar").c_str())) : FString(TEXT("Meteor_Roar")),
			StoryOpeningLoopKey + static_cast<uint64>(&Body - Bodies.GetData()), At, Body.bShip ? 1.0f : 0.6f);
	}
}

void UStoryOpeningSubsystem::Hit(FBody& Body, UBlastFxSubsystem* Fx, const FVector& Ear)
{
	Body.bDown = true;
	++Impacts;
#if STORY_OPENING_ENTRY_FX
	if (UEntryFxSubsystem* Entry = GetWorld()->GetSubsystem<UEntryFxSubsystem>(); Entry && Body.EntryHandle > 0)
	{
		Entry->End(Body.EntryHandle);
		Body.EntryHandle = 0;
	}
#endif
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Def* Rules = Bridge ? StoryOpeningRules(*Bridge) : nullptr;
	if (!Rules)
	{
		return;
	}
	if (Fx)
	{
		const FVector Way = (Body.Ground - Body.From).GetSafeNormal2D();
		Fx->SpawnBurrowBurst(Body.Ground, Body.bShip ? 4.0f : 1.8f);
		Fx->AddSlamImpact(Body.Ground, Way, Body.bShip ? 6.0f : 2.2f, EImpactDust::Soil);
		Fx->SpawnSmallBurst(Body.Ground + FVector(0.0, 0.0, 80.0), Body.bShip ? 2.0f : 1.2f);
	}
	if (UStaticMeshComponent* Mesh = Body.Mesh.Get())
	{
		if (Body.bShip)
		{
			Mesh->DestroyComponent();  // the wreck lies there from now on, behind the fire
		}
		else
		{
			// Half dug in, as it struck.
			Mesh->SetWorldLocation(Body.Ground - FVector(0.0, 0.0, 30.0 * Body.Scale.Z));
		}
	}
	// Heard once the sound has come that far; the ground shakes a little sooner.
	const float Far = static_cast<float>(FVector::Dist(Ear, Body.Ground)) / 100.0f;
	const float Mps = FMath::Max(50.0f, StoryOpeningNumber(*Rules, "soundMps", 343.0));
	const FString Cue = UTF8_TO_TCHAR((Body.bShip ? Rules->text("ship.impactCue", "Explosion_Massive") : Rules->text("sounds.impact", "Meteor_Impact")).c_str());
	LateSounds.Add(FLateSound{Cue, Body.Ground, Seconds + Far / Mps});
	if (Body.bShip)
	{
		// What was still in its tanks goes up a little later.
		for (size_t Index = 0; Index < Rules->count("ship.secondBlasts"); ++Index)
		{
			const std::string Path = "ship.secondBlasts." + std::to_string(Index);
			LateSounds.Add(FLateSound{TEXT("Explosion_Large"), Body.Ground, Seconds + Far / Mps + static_cast<float>(Rules->number(Path.c_str(), 3.0))});
		}
	}
	if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
	{
		const float Near = FMath::Clamp(1.0f - Far / (Body.bShip ? 700.0f : 160.0f), 0.0f, 1.0f);
		if (Near > 0.0f)
		{
			Feel->AddShake((Body.bShip ? 1.4f : 0.8f) * Near, Body.bShip ? 1.6f : 0.5f);
		}
	}
}

void UStoryOpeningSubsystem::SmokeOverWreck(const USimSubsystem& Bridge, UBlastFxSubsystem& Fx, float DeltaTime)
{
	const colony::Def* Rules = StoryOpeningRules(Bridge);
	const FBody* Ship = Bodies.FindByPredicate([](const FBody& Body) { return Body.bShip; });
	if (!Rules || (bPlaying && Ship && !Ship->bDown))
	{
		return;  // still in the air
	}
	for (const colony::StoryPlaceView& Place : Bridge.GetCurrentSnapshot().storyPlaces)
	{
		if (Place.home && !Place.entered)
		{
			const float SmokeCm = StoryOpeningNumber(*Rules, "ship.smokeM", 5.0) * 100.0f;
			Fx.AddFlames(Bridge.SimToWorld(Place.x, Place.y, 0) + FVector(0.0, 0.0, 150.0), SmokeCm, 100.0f, 1.75f, 3.0f, true, DeltaTime);
		}
	}
}

void UStoryOpeningSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("story opening");
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim() || Bridge->IsTitleBackdrop() || Bridge->GetViewedTile() >= 0)
	{
		return;  // it belongs to the home map
	}
	if (SeenGeneration != Bridge->GetLandGeneration())
	{
		SeenGeneration = Bridge->GetLandGeneration();
		Stop();
		bSettled = Bridge->GetGameSeconds() > StoryOpeningNewWithin;
	}
	const UCrashIntroSubsystem* Film = World->GetSubsystem<UCrashIntroSubsystem>();
	if (GStoryOpening.GetValueOnGameThread() == 0 || Bridge->GetSpeed() == 0 || (Film && Film->IsPlaying()))
	{
		return;  // it waits with the game
	}
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	if (!bSettled && std::any_of(Snapshot.quests.begin(), Snapshot.quests.end(), [](const colony::QuestView& Quest) { return Quest.story; }))
	{
		Play();
	}
	UBlastFxSubsystem* Fx = World->GetSubsystem<UBlastFxSubsystem>();
	if (Fx && Fx->IsReady())
	{
		SmokeOverWreck(*Bridge, *Fx, DeltaTime);
	}
	const colony::Def* Rules = StoryOpeningRules(*Bridge);
	if (!bPlaying || !Rules)
	{
		return;
	}
	Seconds += DeltaTime;
	USoundSubsystem* Sound = World->GetSubsystem<USoundSubsystem>();
	const APlayerController* PC = World->GetFirstPlayerController();
	const FVector Ear = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const float Burn = StoryOpeningNumber(*Rules, "chunks.burnSeconds", 45.0);
	bool bBusy = false;
	for (FBody& Body : Bodies)
	{
		const float Landed = Body.Start + Body.Fall;
		if (Seconds < Body.Start)
		{
			bBusy = true;
		}
		else if (Seconds < Landed)
		{
			bBusy = true;
			Drop(Body, DeltaTime, Fx, Sound, Ear);
		}
		else if (!Body.bDown)
		{
			bBusy = true;
			Hit(Body, Fx, Ear);
		}
		else if (Seconds < Landed + Burn && Fx && Fx->IsReady())
		{
			// Burning out where it lies.
			bBusy = true;
			const float Left = 1.0f - (Seconds - Landed) / FMath::Max(Burn, 1.0f);
			Fx->AddFlames(Body.Ground, 60.0f * static_cast<float>(Body.Scale.X), 60.0f, 1.75f * Left, Body.bShip ? 3.0f : 1.6f, true, DeltaTime);
		}
	}
	for (int32 Index = LateSounds.Num() - 1; Index >= 0; --Index)
	{
		if (Seconds >= LateSounds[Index].When)
		{
			if (Sound)
			{
				Sound->PlayCue(LateSounds[Index].Cue, LateSounds[Index].At);
			}
			++Heard;
			LateSounds.RemoveAt(Index);
		}
	}
	// Then the pieces lie where they fell for half a day, and are gone (nobody can carry off what isn't in the sim).
	const float Stay = StoryOpeningNumber(*Rules, "chunks.stayDays", 0.5) * static_cast<float>(colony::kSecondsPerDay);
	if (!bBusy && LateSounds.Num() == 0 && static_cast<float>(Bridge->GetGameSeconds()) > Stay)
	{
		Stop();
	}
}
