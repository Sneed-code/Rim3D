#include "SkyFallSubsystem.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "EntryFxSubsystem.h"
#include "FieldBubbleShared.h"
#include "FieldBubbleSubsystem.h"
#include "FrameCost.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyFallPath.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	constexpr float kSkyFallBrakeSeconds = 0.9f;   // a machine's braking burst before it lands
	constexpr float kSkyFallUprightSeconds = 1.6f; // a building swings upright over its last moments
	constexpr float kSkyFallFxMetres = 700.0f;     // further off than this a cluster's plumes and arcs aren't worth drawing

	FVector SkyFallColour(const colony::Def& Def, const char* Path, const FVector& Fallback)
	{
		return Def.count(Path) >= 3 ? FVector(Def.numberAt(Path, 0), Def.numberAt(Path, 1), Def.numberAt(Path, 2)) : Fallback;
	}
}

bool USkyFallSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void USkyFallSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &USkyFallSubsystem::OnSimEvent);
	}
}

void USkyFallSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	Clear();
	Super::Deinitialize();
}

TStatId USkyFallSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkyFallSubsystem, STATGROUP_Tickables);
}

void USkyFallSubsystem::DropBody(FBody& Body)
{
	UEntryFxSubsystem* Entry = GetWorld() ? GetWorld()->GetSubsystem<UEntryFxSubsystem>() : nullptr;
	if (Entry && Body.EntryHandle > 0)
	{
		Entry->End(Body.EntryHandle);  // before its parts go with the actor
	}
	Body.EntryHandle = 0;
	if (AActor* Actor = Body.Actor.Get())
	{
		Actor->Destroy();
	}
}

void USkyFallSubsystem::Clear()
{
	for (FBody& Body : Bodies)
	{
		DropBody(Body);
	}
	Bodies.Reset();
	Glows.Reset();
}

bool USkyFallSubsystem::MakeBody(USimSubsystem& Bridge, FBody& Body, colony::DefId DefId, colony::DefId Stuff)
{
	UWorld* World = GetWorld();
	const std::shared_ptr<const colony::DefDatabase> Defs = Bridge.GetDefs();
	if (!World || !Defs || !DefId.valid())
	{
		return false;
	}
	const colony::Def& Def = Defs->get(DefId);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return false;
	}
	Body.Actor = Actor;
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	UMeshComponent* Mesh = nullptr;
	if (Body.bMachine)
	{
		USimAnimalSubsystem* Animals = World->GetSubsystem<USimAnimalSubsystem>();
		FSimAnimalArt Art;
		const FSimAnimalModel* Model = Animals ? Animals->GetModelFor(FName(UTF8_TO_TCHAR(Def.defName().c_str())), Art) : nullptr;
		if (Model && Model->Mesh)
		{
			USkeletalMeshComponent* Skin = NewObject<USkeletalMeshComponent>(Actor, TEXT("Machine"));
			Skin->SetSkeletalMesh(Model->Mesh);
			Skin->SetRelativeScale3D(FVector(Art.Scale * Model->FitScale));
			Skin->SetRelativeRotation(FRotator(0.0, ASimAnimalActor::kMeshYawOffset, 0.0));
			Skin->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			if (Model->Idle)
			{
				Skin->PlayAnimation(Model->Idle, true);
			}
			Mesh = Skin;
		}
		Body.SizeM = 2.0f * static_cast<float>(Def.number("race.bodyRadiusM", 0.5));
	}
	else
	{
		UBuildingSubsystem* Buildings = World->GetSubsystem<UBuildingSubsystem>();
		UStaticMesh* Shape = Buildings ? Buildings->GetDrawnMesh(DefId, Stuff) : nullptr;
		if (Shape)
		{
			UStaticMeshComponent* Solid = NewObject<UStaticMeshComponent>(Actor, TEXT("Piece"));
			Solid->SetStaticMesh(Shape);
			Mesh = Solid;
		}
		Body.SizeM = static_cast<float>(FMath::Max(Def.number("size.0", 1.0), Def.number("size.1", 1.0)));
	}
	if (!Mesh)
	{
		return true;  // no model: it falls unseen, and still strikes with its dust
	}
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetupAttachment(Root);
	Mesh->RegisterComponent();
	Body.Mesh = Mesh;
	return true;
}

void USkyFallSubsystem::DrawFalls(USimSubsystem& Bridge, const colony::Snapshot& Now, float DeltaTime)
{
	UWorld* World = GetWorld();
	UEntryFxSubsystem* Entry = World ? World->GetSubsystem<UEntryFxSubsystem>() : nullptr;
	UBlastFxSubsystem* Fx = World ? World->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	USoundSubsystem* Sounds = World ? World->GetSubsystem<USoundSubsystem>() : nullptr;
	const double StepsNow = static_cast<double>(Now.steps) - 1.0 + static_cast<double>(Bridge.GetBlendAlpha());
	for (FBody& Body : Bodies)
	{
		Body.bSeen = false;
	}
	uint32 LeadId = 0;
	for (const colony::SkyFallView& Fall : Now.skyFalls)
	{
		if (!Fall.rides)
		{
			LeadId = Fall.id;
		}
		if (StepsNow < static_cast<double>(Fall.startsAt))
		{
			continue;
		}
		FBody* Body = Bodies.FindByPredicate([&Fall](const FBody& B) { return B.Id == Fall.id; });
		if (!Body)
		{
			FBody Made;
			Made.Id = Fall.id;
			Made.bMachine = Fall.machine;
			if (!MakeBody(Bridge, Made, Fall.def, Fall.stuff))
			{
				continue;
			}
			if (Sounds && Bodies.IsEmpty())
			{
				Sounds->PlayCue(TEXT("Pod_Reentry"), Bridge.SimToWorld(Fall.x, Fall.y, 0));  // the first of a volley: the sky begins to roar
			}
			Body = &Bodies.Add_GetRef(MoveTemp(Made));
		}
		Body->bSeen = true;
		AActor* Actor = Body->Actor.Get();
		if (!Actor)
		{
			continue;
		}
		const float Left = static_cast<float>(FMath::Max(0.0, static_cast<double>(Fall.landsAt) - StepsNow)) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
		// A cluster comes from one quarter of the sky; a raid's machines each on their own slant round one bearing.
		const uint32 Group = Fall.cluster != 0 ? Fall.cluster : static_cast<uint32>(Fall.landsAt / 3000);
		const colony::SkyFallPoint At = colony::skyFallAt(Left, Group, LeadId);
		const colony::SkyFallPoint Next = colony::skyFallAt(FMath::Max(0.0f, Left - 0.05f), Group, LeadId);
		const FVector Ground = Bridge.SimToWorld(Fall.x, Fall.y, 0);
		const FVector Out = (Bridge.SimToWorld(Fall.x + At.dirX, Fall.y + At.dirY, 0) - Ground).GetSafeNormal2D();
		FallWay = -Out;
		const FVector Place = Ground + Out * static_cast<double>(At.backM * 100.0f) + FVector(0.0, 0.0, At.upM * 100.0f);
		const FVector Ahead = Ground + Out * static_cast<double>(Next.backM * 100.0f) + FVector(0.0, 0.0, Next.upM * 100.0f);
		const FVector Way = Left > 0.05f ? (Ahead - Place).GetSafeNormal() : FVector::DownVector;
		// It flies base first and swings upright at the end; a machine keeps its feet towards the ground.
		const double Stands = static_cast<double>(static_cast<int32>(Fall.rot)) * 90.0;
		const float Lean = FMath::Clamp(Left / kSkyFallUprightSeconds, 0.0f, 1.0f) * (Fall.machine ? 0.45f : 0.85f);
		const FQuat Tilt = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(FVector::DownVector, Way), Lean);
		Actor->SetActorLocationAndRotation(Place, Tilt * FQuat(FRotator(0.0, Stands, 0.0)));
		if (Fall.rides)
		{
			continue;
		}
		if (UMeshComponent* Mesh = Body->Mesh.Get(); Mesh && Entry && Body->EntryHandle == 0 && Left > 1.0f)
		{
			Body->EntryHandle = Entry->Begin(Mesh, Fall.machine ? 0.7f : 1.0f);
			Heated += Body->EntryHandle > 0 ? 1 : 0;
			Body->EntryHandle = Body->EntryHandle > 0 ? Body->EntryHandle : -1;  // full or no art: don't ask every frame
		}
		if (Entry && Body->EntryHandle > 0)
		{
			Entry->SetFlight(Body->EntryHandle, Way, At.speedMps, At.altitudeM);
		}
		// The last of it: a machine brakes, a building only screams down.
		if (Fall.machine && Left < kSkyFallBrakeSeconds && Fx)
		{
			Fx->AddTrail(Place - FVector(0.0, 0.0, 30.0), FVector::DownVector, TEXT("rocket"), DeltaTime);
		}
		if (!Body->bBoomed && At.speedMps < 700.0f)
		{
			Body->bBoomed = true;
			if (Sounds && Body->SizeM >= 1.5f)
			{
				Sounds->PlayCue(TEXT("Pod_SonicBoom"), Place);
			}
		}
	}
	for (int32 Index = Bodies.Num() - 1; Index >= 0; --Index)
	{
		if (!Bodies[Index].bSeen)
		{
			DropBody(Bodies[Index]);
			Bodies.RemoveAt(Index);
		}
	}
}

void USkyFallSubsystem::OnSimEvent(const colony::Event& Event)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	UWorld* World = GetWorld();
	if (Event.type != colony::EventType::SkyFallLanded || !Bridge || !World || Bridge->IsTitleBackdrop())
	{
		return;
	}
	++Landings;
	if (Event.count != 0)
	{
		return;  // it rode down on another piece: one blow for both
	}
	const FVector Ground = Bridge->SimToWorld(Event.x, Event.y, 0);
	const float Size = FMath::Clamp(Event.amount, 0.3f, 3.5f);  // metres from its middle to its edge
	if (UBlastFxSubsystem* Fx = World->GetSubsystem<UBlastFxSubsystem>())
	{
		// Dust of the ground it strikes, thrown on along the way it came, lit by the heat still in it.
		const colony::Sim* Sim = Bridge->GetSim();
		const colony::CellPos Cell{FMath::FloorToInt32(Event.x), FMath::FloorToInt32(Event.y), 0};
		EImpactDust Dust = EImpactDust::Soil;
		if (Sim && Sim->map().inBounds(Cell))
		{
			switch (Sim->map().terrain(Cell))
			{
				case colony::Terrain::Sand: Dust = EImpactDust::Sand; break;
				case colony::Terrain::Rock:
				case colony::Terrain::RoughStone: Dust = EImpactDust::Stone; break;
				case colony::Terrain::Marsh:
				case colony::Terrain::Mud: Dust = EImpactDust::Mud; break;
				default: break;
			}
		}
		Fx->SpawnLanding(Ground, Size, FallWay, Dust, 0.8f);
		Fx->AddSlamScorch(Ground, FVector::UpVector, 0.8f + 1.4f * Size, 0.8f);
	}
	if (USoundSubsystem* Sounds = World->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(TEXT("Pod_Impact"), Ground);
	}
	UShooterFeelSubsystem* Feel = World->GetSubsystem<UShooterFeelSubsystem>();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
	if (Feel && Camera)
	{
		const float Metres = static_cast<float>(FVector::Dist(Camera->GetCameraLocation(), Ground)) / 100.0f;
		const float Near = FMath::Clamp(1.0f - Metres / (30.0f + 40.0f * Size), 0.0f, 1.0f);
		if (Near > 0.0f)
		{
			Feel->AddShake(0.5f * Size * Near, 0.35f, 16.0f);
		}
	}
}

void USkyFallSubsystem::DrawClusters(USimSubsystem& Bridge, const colony::Snapshot& Now, float DeltaTime)
{
	UWorld* World = GetWorld();
	UBlastFxSubsystem* Fx = World ? World->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	const APlayerCameraManager* Camera = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
	const std::shared_ptr<const colony::DefDatabase> Defs = Bridge.GetDefs();
	if (Now.clusters.empty() || !Fx || !Camera || !Defs)
	{
		if (Now.clusters.empty())
		{
			Glows.Reset();
		}
		return;
	}
	const FVector Eye = Camera->GetCameraLocation();
	const bool bRuns = DeltaTime > 0.0f && Bridge.GetSpeed() > 0;
	for (const colony::ThingView& View : Now.things)
	{
		if (!View.clusterPart || View.category != colony::ThingCategory::Building)
		{
			continue;
		}
		const FVector Base = Bridge.SimToWorld(View.x, View.y, 0);
		if (FVector::DistSquared(Base, Eye) > FMath::Square(kSkyFallFxMetres * 100.0))
		{
			continue;
		}
		if (UFieldBubbleSubsystem* Bubbles = GetWorld()->GetSubsystem<UFieldBubbleSubsystem>(); Bubbles && View.domeRadius > 0.0f)
		{
			Bubbles->Hold(View.id, Base, View.domeRadius, View.domeUp, View.domeFill, FieldBubbleShared::Blue);
			DomesDrawn += View.domeUp ? 1 : 0;
		}
		if (!bRuns)
		{
			continue;  // the game is paused
		}
		FGlow& Glow = Glows.FindOrAdd(static_cast<uint32>(View.id));
		const colony::Def& Def = Defs->get(View.def);
		if (!Def.has("warCluster.fx") || (!View.clusterWorking && !Def.flag("warCluster.fx.always")))
		{
			continue;
		}
		const float Up = static_cast<float>(Def.number("warCluster.fx.height", 3.0)) * 100.0f;
		if (const float Puffs = static_cast<float>(Def.number("warCluster.fx.puffsPerSecond", 0.0)); Puffs > 0.0f)
		{
			// A plume by the photographed smoke: it leaves fast and hot, swells and drifts off on the wind.
			const FVector Tint = SkyFallColour(Def, "warCluster.fx.tint", FVector(0.12, 0.11, 0.1));
			const float Wide = static_cast<float>(Def.number("warCluster.fx.width", 1.2)) * 100.0f;
			Glow.PlumeDebt += Puffs * DeltaTime;
			while (Glow.PlumeDebt >= 1.0f)
			{
				Glow.PlumeDebt -= 1.0f;
				const FVector Off(Random.FRandRange(-0.25f, 0.25f) * Wide, Random.FRandRange(-0.25f, 0.25f) * Wide, 0.0);
				Fx->AddEntrySmoke(Base + FVector(0.0, 0.0, Up) + Off, FVector(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(420.0f, 620.0f)),
					Wide, Wide * Random.FRandRange(7.0f, 10.0f), Random.FRandRange(10.0f, 14.0f), 0.7f, FLinearColor(Tint), 0.0f);
			}
		}
		if (const float Arcs = static_cast<float>(Def.number("warCluster.fx.arcsPerSecond", 0.0)); Arcs > 0.0f)
		{
			Glow.ArcDebt += Arcs * DeltaTime * Random.FRandRange(0.4f, 1.6f);
			while (Glow.ArcDebt >= 1.0f)
			{
				Glow.ArcDebt -= 1.0f;
				const FVector Off(Random.FRandRange(-120.0f, 120.0f), Random.FRandRange(-120.0f, 120.0f), Random.FRandRange(-60.0f, 60.0f));
				Fx->SpawnFx(UBlastFxSubsystem::EFx::ElectricArc, Base + FVector(0.0, 0.0, Up) + Off, Random.FRandRange(120.0f, 260.0f), 0.3f, FLinearColor(0.6f, 0.82f, 1.0f), 1.8f);
			}
		}
	}
}

void USkyFallSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("sky fall");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		Clear();
		return;
	}
	if (LastSim != Bridge->GetSim())
	{
		LastSim = Bridge->GetSim();  // another game, or another map
		Clear();
	}
	const colony::Snapshot& Now = Bridge->GetCurrentSnapshot();
	DrawFalls(*Bridge, Now, DeltaTime);
	DrawClusters(*Bridge, Now, DeltaTime);
}
