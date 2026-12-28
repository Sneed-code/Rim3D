#include "MissileSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<int32> GMissileEnable(
		TEXT("Missile.Enable"), 1, TEXT("1 draws loaded cruise missiles, launch blasts and burrow ridges, 0 none."), ECVF_Default);

	float MslYawOf(colony::Rot4 Rot)
	{
		switch (Rot)
		{
			case colony::Rot4::East: return 90.0f;
			case colony::Rot4::South: return 180.0f;
			case colony::Rot4::West: return 270.0f;
			default: return 0.0f;
		}
	}
}

void UMissileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<UBlastFxSubsystem>();
	if (Bridge)
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UMissileSubsystem::OnSimEvent);
	}
}

void UMissileSubsystem::Deinitialize()
{
	if (Bridge)
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	for (auto& Pair : Shown)
	{
		if (Pair.Value)
		{
			Pair.Value->DestroyComponent();
		}
	}
	Shown.Reset();
	if (Holder)
	{
		Holder->Destroy();
	}
	Super::Deinitialize();
}

TStatId UMissileSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMissileSubsystem, STATGROUP_Tickables);
}

UStaticMesh* UMissileSubsystem::FindMesh(const FString& Path)
{
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Path))
	{
		return *Found;
	}
	UStaticMesh* Mesh = Path.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Meshes.Add(Path, Mesh);
	return Mesh;
}

void UMissileSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (!Bridge || GMissileEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (!Fx)
	{
		return;
	}
	switch (Event.type)
	{
		case colony::EventType::MissileLaunched:
		{
			if (Event.thing == colony::kNoEntity)
			{
				return;  // fired at the map from far away: only its flight and landing show
			}
			const colony::ThingView* Launcher = Bridge->GetCurrentSnapshot().find(Event.thing);
			if (!Launcher)
			{
				return;
			}
			const FVector Pad = Bridge->GetViewLocation(*Launcher);
			const float Yaw = FMath::DegreesToRadians(MslYawOf(Launcher->rotation));
			// The trench vents to the launcher's back.
			const FVector Out(-FMath::Sin(Yaw), -FMath::Cos(Yaw), 0.0f);
			Fx->SpawnMissileLaunch(Pad, Out);
			Fired.Add(static_cast<uint32>(Event.thing), 6.0f);
			if (TObjectPtr<UStaticMeshComponent>* Comp = Shown.Find(static_cast<uint32>(Event.thing)); Comp && *Comp)
			{
				(*Comp)->SetVisibility(false);
			}
			return;
		}
		case colony::EventType::BurrowDived:
		case colony::EventType::BurrowEmerged:
		{
			const FVector Ground = Bridge->SimToWorld(Event.x, Event.y, 0);
			Fx->SpawnBurrowBurst(Ground, Event.type == colony::EventType::BurrowEmerged ? 1.0f + 0.3f * Event.count : 0.6f);
			return;
		}
		default:
			return;
	}
}

void UMissileSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("missile");
	TrailsDrawn = 0;
	if (!Bridge || !Bridge->GetDefs() || GMissileEnable.GetValueOnGameThread() == 0)
	{
		for (auto& Pair : Shown)
		{
			if (Pair.Value)
			{
				Pair.Value->SetVisibility(false);
			}
		}
		return;
	}
	if (Generation != Bridge->GetSimGeneration())
	{
		Generation = Bridge->GetSimGeneration();
		for (auto& Pair : Shown)
		{
			if (Pair.Value)
			{
				Pair.Value->DestroyComponent();
			}
		}
		Shown.Reset();
		Fired.Reset();
	}
	for (auto It = Fired.CreateIterator(); It; ++It)
	{
		It.Value() -= DeltaTime;
		if (It.Value() <= 0.0f)
		{
			It.RemoveCurrent();
		}
	}

	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	const colony::DefDatabase& Defs = *Bridge->GetDefs();
	TSet<uint32> Seen;
	for (const colony::ThingView& View : Snap.things)
	{
		if (View.category != colony::ThingCategory::Building || !View.def.valid())
		{
			continue;
		}
		const colony::Def& Def = Defs.get(View.def);
		if (!Def.has("visual.missile.mesh"))
		{
			continue;
		}
		const uint32 Id = static_cast<uint32>(View.id);
		Seen.Add(Id);
		const bool bLoaded = View.fuel >= 1.0f && !Fired.Contains(Id);
		TObjectPtr<UStaticMeshComponent>* Existing = Shown.Find(Id);
		if (!bLoaded)
		{
			if (Existing && *Existing)
			{
				(*Existing)->SetVisibility(false);
			}
			continue;
		}
		UStaticMeshComponent* Comp = Existing ? Existing->Get() : nullptr;
		if (!Comp)
		{
			UStaticMesh* Mesh = FindMesh(UTF8_TO_TCHAR(Def.text("visual.missile.mesh").c_str()));
			if (!Mesh)
			{
				continue;
			}
			if (!Holder)
			{
				FActorSpawnParameters Params;
				Params.ObjectFlags |= RF_Transient;
				Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
				USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
				Holder->SetRootComponent(Root);
				Root->RegisterComponent();
			}
			Comp = NewObject<UStaticMeshComponent>(Holder);
			Comp->SetStaticMesh(Mesh);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetupAttachment(Holder->GetRootComponent());
			Comp->RegisterComponent();
			Shown.Add(Id, Comp);
		}
		const float YawDeg = MslYawOf(View.rotation);
		const FVector Socket(Def.numberAt("visual.missile.socket", 0, 0.0) * 100.0, Def.numberAt("visual.missile.socket", 1, 0.0) * 100.0,
							 Def.numberAt("visual.missile.socket", 2, 0.0) * 100.0);
		const FRotator Rot(0.0f, YawDeg, 0.0f);
		Comp->SetWorldLocationAndRotation(Bridge->GetViewLocation(View) + Rot.RotateVector(Socket), Rot);
		Comp->SetVisibility(true);
	}
	for (auto It = Shown.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			if (It.Value())
			{
				It.Value()->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}

	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	if (Fx)
	{
		for (const colony::BurrowView& Burrow : Snap.burrows)
		{
			Fx->AddBurrowTrail(Bridge->SimToWorld(Burrow.x, Burrow.y, 0), FVector(Burrow.vx, Burrow.vy, 0.0f), DeltaTime);
			++TrailsDrawn;
		}
	}
}
