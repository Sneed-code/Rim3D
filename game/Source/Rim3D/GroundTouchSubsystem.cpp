#include "GroundTouchSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Footfall.h"
#include "ColonySim/GroundSurface.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "GroundSurfaceSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogGroundTouch, Log, All);

namespace
{
	const TCHAR* const GroundTouchCollectionPath = TEXT("/Game/Rim3D/Generated/Foliage/MPC_Wind.MPC_Wind");

	TAutoConsoleVariable<int32> GGroundTouchPlants(
		TEXT("GroundTouch.Plants"), 1, TEXT("1: plants part round what goes through them, whip in blasts and shudder under the axe."), ECVF_Default);
	TAutoConsoleVariable<int32> GGroundTouchFeet(
		TEXT("GroundTouch.Feet"), 1, TEXT("1: feet throw up dust, mud, snow and water."), ECVF_Default);
	TAutoConsoleVariable<float> GGroundTouchMetres(
		TEXT("GroundTouch.Metres"), 30.0f, TEXT("How near the camera plants and feet are looked at."), ECVF_Default);

	/** Its feet are off the ground, or nothing of it is there to push. */
	bool GroundTouchLifted(const colony::ThingView& View)
	{
		return View.riding != 0 || View.mount != colony::kNoEntity || View.carriedBy != colony::kNoEntity || View.inPod || View.level != 0;
	}

	EImpactDust GroundTouchDust(colony::FootSpray Spray)
	{
		switch (Spray)
		{
			case colony::FootSpray::Sand: return EImpactDust::Sand;
			case colony::FootSpray::Mud: return EImpactDust::Mud;
			case colony::FootSpray::Snow: return EImpactDust::Snow;
			case colony::FootSpray::Water: return EImpactDust::Water;
			default: return EImpactDust::Soil;
		}
	}
}

bool UGroundTouchSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGroundTouchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGroundTouchSubsystem, STATGROUP_Tickables);
}

void UGroundTouchSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Sim = InCollection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Sim;
		EventHandle = Sim->OnSimEvent.AddUObject(this, &UGroundTouchSubsystem::OnSimEvent);
	}
	if (USoundSubsystem* Sound = InCollection.InitializeDependency<USoundSubsystem>())
	{
		BeatHandle = Sound->OnWorkBeat.AddUObject(this, &UGroundTouchSubsystem::OnWorkBeat);
	}
	InCollection.InitializeDependency<UBlastFxSubsystem>();
	InCollection.InitializeDependency<UGroundSurfaceSubsystem>();
	InCollection.InitializeDependency<USimPawnSubsystem>();
}

void UGroundTouchSubsystem::Deinitialize()
{
	if (USimSubsystem* Sim = Bridge.Get())
	{
		Sim->OnSimEvent.Remove(EventHandle);
	}
	if (USoundSubsystem* Sound = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr)
	{
		Sound->OnWorkBeat.Remove(BeatHandle);
	}
	Super::Deinitialize();
}

void UGroundTouchSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type == colony::EventType::Explosion && Event.cell.level == 0)
	{
		Plants.blast(Event.x, Event.y, Event.z, Event.amount);
		return;
	}
	const bool bShot = Event.type == colony::EventType::ProjectileHit && Event.hit == colony::ProjectileHitKind::Plant;
	const bool bPick = Event.type == colony::EventType::PawnAction && Event.action == colony::PawnAction::Harvest;
	if (!bShot && !bPick)
	{
		return;
	}
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || Event.cell.level != 0 || !Sim->map().inBounds(Event.cell))
	{
		return;
	}
	const float X = static_cast<float>(Event.cell.x) + 0.5f;
	const float Y = static_cast<float>(Event.cell.y) + 0.5f;
	// Away from where the hand or the bullet came at it.
	FVector2f Way(X - Event.x, Y - Event.y);
	if (bPick)
	{
		const colony::ThingView* Who = Source->GetCurrentSnapshot().find(Event.thing);
		Way = Who ? FVector2f(X - Who->x, Y - Who->y) : FVector2f(1.0f, 0.0f);
	}
	Plants.chop(X, Y, Sim->map().heightAt(X, Y), Way.X, Way.Y, bPick ? 0.35f : FMath::Clamp(Event.amount / 40.0f, 0.2f, 0.8f));
}

void UGroundTouchSubsystem::OnWorkBeat(colony::Entity Who)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::ThingView* View = Source && Source->GetSim() ? Source->GetCurrentSnapshot().find(Who) : nullptr;
	if (!View || !View->felling || !View->atWork || View->level != 0)
	{
		return;
	}
	// The tree stands in the cell it faces.
	const float Length = FMath::Max(0.01f, FMath::Sqrt(View->facingX * View->facingX + View->facingY * View->facingY));
	const float X = FMath::FloorToFloat(View->x + View->facingX / Length * 1.1f) + 0.5f;
	const float Y = FMath::FloorToFloat(View->y + View->facingY / Length * 1.1f) + 0.5f;
	Plants.chop(X, Y, Source->GetSim()->map().heightAt(X, Y), View->facingX, View->facingY, 1.0f);
}

void UGroundTouchSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("ground touch");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (!Sim || !Camera)
	{
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Plants.clear();
		Walkers.Reset();
	}
	const float Seconds = FMath::Min(DeltaTime, 0.25f) * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	if (Seconds <= 0.0f)
	{
		return;  // paused: everything holds as it is
	}
	const FVector Eye = Camera->GetCameraLocation();
	UpdatePlants(*Sim, Source->GetCurrentSnapshot(), Eye, Seconds);
	UpdateFeet(*Sim, Source->GetCurrentSnapshot(), Eye, Seconds);
}

void UGroundTouchSubsystem::UpdatePlants(const colony::Sim& Sim, const colony::Snapshot& Snapshot, const FVector& Eye, float Seconds)
{
	if (!bLookedForCollection)
	{
		bLookedForCollection = true;
		Collection = LoadObject<UMaterialParameterCollection>(nullptr, GroundTouchCollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Collection && !Collection->GetVectorParameterByName(TEXT("TouchN")))
		{
			Collection = nullptr;  // made before plants could give way
		}
		if (!Collection)
		{
			UE_LOG(LogGroundTouch, Warning, TEXT("Plants don't give way: %s has no touches. Run the FoliageMaterials commandlet (art step foliage-materials)."), GroundTouchCollectionPath);
		}
	}
	UMaterialParameterCollectionInstance* Instance = Collection ? GetWorld()->GetParameterCollectionInstance(Collection) : nullptr;
	if (!Instance)
	{
		return;
	}
	const USimSubsystem& Source = *Bridge.Get();
	const FVector Origin = Source.GetWorldOrigin();
	const float Metres = FMath::Max(1.0f, GGroundTouchMetres.GetValueOnGameThread());
	const FVector2f EyeM(static_cast<float>((Eye.X - Origin.X) / 100.0), static_cast<float>((Eye.Y - Origin.Y) / 100.0));
	const auto Near = [&EyeM, Metres](float X, float Y) { return FVector2f::DistSquared(FVector2f(X, Y), EyeM) < Metres * Metres; };

	Touchers.clear();
	if (GGroundTouchPlants.GetValueOnGameThread() != 0)
	{
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category != colony::ThingCategory::Pawn || !Near(View.x, View.y) || GroundTouchLifted(View))
			{
				continue;
			}
			FVector At;
			if (!Source.GetBlendedLocation(View.id, At))
			{
				continue;
			}
			const FVector M = (At - Origin) / 100.0;
			if (M.Z - Sim.map().heightAt(static_cast<float>(M.X), static_cast<float>(M.Y)) > 1.0f)
			{
				continue;  // in the air, or up on something
			}
			const float Size = View.lifeStage >= 0 ? FMath::Clamp(View.bodySize, 0.1f, 8.0f) : 1.0f;
			const bool bFlat = View.dead || View.downed || View.asleep || View.posture == colony::PawnPosture::Lie || View.stance == colony::Stance::Prone;
			colony::PlantToucher Body;
			Body.id = static_cast<uint32>(View.id);
			Body.x = static_cast<float>(M.X);
			Body.y = static_cast<float>(M.Y);
			Body.z = static_cast<float>(M.Z);
			Body.radius = (bFlat ? 0.9f : 0.55f) * FMath::Sqrt(Size);
			Body.height = (bFlat ? 0.45f : (View.stance == colony::Stance::Crouching ? 1.2f : 1.8f)) * FMath::Sqrt(Size);
			Touchers.push_back(Body);
		}
		for (const colony::AircraftView& Craft : Snapshot.aircraft)
		{
			if (!Near(Craft.x, Craft.y) || Craft.z - Sim.map().heightAt(Craft.x, Craft.y) > 1.5f)
			{
				continue;
			}
			const colony::AircraftSpec* Spec = Sim.aircraft().spec(Craft.def);
			colony::PlantToucher Body;
			Body.id = Craft.id | 0x80000000u;  // never a pawn's number
			Body.x = Craft.x;
			Body.y = Craft.y;
			Body.z = Craft.z;
			Body.radius = FMath::Clamp(Spec ? Spec->hitBound * 0.8f : 1.3f, 0.8f, 3.5f);
			Body.height = 1.6f;
			Touchers.push_back(Body);
		}
	}
	Plants.update(Touchers, EyeM.X, EyeM.Y, Seconds);

	const int32 Used = FMath::Min(Plants.used(), static_cast<int32>(colony::PlantTouch::kSlots));
	if (Used == 0 && Written == 0)
	{
		return;
	}
	static TArray<FName> NamesA;
	static TArray<FName> NamesB;
	for (int32 I = NamesA.Num(); I < static_cast<int32>(colony::PlantTouch::kSlots); ++I)
	{
		NamesA.Add(FName(*FString::Printf(TEXT("TouchA%d"), I)));
		NamesB.Add(FName(*FString::Printf(TEXT("TouchB%d"), I)));
	}
	for (int32 I = 0; I < Used; ++I)
	{
		const colony::PlantTouchOut& Touch = Plants.touches()[static_cast<size_t>(I)];
		const FVector At = Origin + FVector(Touch.x, Touch.y, Touch.z) * 100.0;
		const bool bBody = Touch.push > 0.0f && Touch.height > 0.0f;
		Instance->SetVectorParameterValue(NamesA[I],
			FLinearColor(static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z), Touch.radius * 100.0f));
		Instance->SetVectorParameterValue(NamesB[I],
			bBody ? FLinearColor(Touch.push, Touch.height * 100.0f, 0.0f, 0.0f) : FLinearColor(Touch.whip, 0.0f, Touch.shakeX, Touch.shakeY));
	}
	Instance->SetVectorParameterValue(TEXT("TouchN"), FLinearColor(static_cast<float>(Used), 0.0f, 0.0f, 0.0f));
	Written = Used;
}

void UGroundTouchSubsystem::UpdateFeet(const colony::Sim& Sim, const colony::Snapshot& Snapshot, const FVector& Eye, float Seconds)
{
	++Frame;
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	const UGroundSurfaceSubsystem* Surface = GetWorld()->GetSubsystem<UGroundSurfaceSubsystem>();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Fx || !Fx->IsReady() || GGroundTouchFeet.GetValueOnGameThread() == 0)
	{
		Walkers.Reset();
		return;
	}
	const USimSubsystem& Source = *Bridge.Get();
	const FVector Origin = Source.GetWorldOrigin();
	const double Reach = FMath::Square(static_cast<double>(FMath::Max(1.0f, GGroundTouchMetres.GetValueOnGameThread())) * 100.0);
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed || View.swimming || View.riding != 0 || View.mount != colony::kNoEntity ||
			View.carriedBy != colony::kNoEntity || View.inPod)
		{
			continue;
		}
		const FVector Rough = Origin + FVector(View.x, View.y, View.z) * 100.0;
		if (FVector::DistSquared(Rough, Eye) > Reach)
		{
			continue;
		}
		const uint32 Id = static_cast<uint32>(View.id);
		const bool bAnimal = View.lifeStage >= 0;
		const ASimPawnActor* Actor = nullptr;
		if (!bAnimal && Pawns)
		{
			if (const TObjectPtr<ASimPawnActor>* Found = Pawns->GetPawns().Find(Id))
			{
				Actor = *Found;
			}
		}
		FVector At;
		if (!Source.GetBlendedLocation(View.id, At))
		{
			continue;
		}
		// A jump is drawn over the sim's own place.
		const double Up = Actor ? static_cast<double>(Actor->GetJumpHeight()) : 0.0;
		const FVector Drawn = At + FVector(0.0, 0.0, Up);
		FWalker& Walker = Walkers.FindOrAdd(Id);
		const bool bNew = Walker.SeenFrame + 1 != Frame;
		Walker.SeenFrame = Frame;
		const FVector Moved = bNew ? FVector::ZeroVector : Drawn - Walker.Last;
		Walker.Last = Drawn;
		const float Across = static_cast<float>(Moved.Size2D()) / 100.0f;
		if (bNew || Across > 3.0f)
		{
			Walker.Walked = 0.0f;
			Walker.Falling = 0.0f;
			continue;
		}
		const bool bInAir = Up > 4.0 || (Actor && Actor->IsJumping() && !Actor->IsJumpLanding());
		if (bInAir)
		{
			Walker.Falling = FMath::Max(Walker.Falling, static_cast<float>(-Moved.Z) / 100.0f / Seconds);
			Walker.Walked = 0.0f;
			continue;
		}
		const float Drop = Walker.Falling;
		Walker.Falling = 0.0f;
		Walker.Walked += Across;
		const float Size = bAnimal ? FMath::Clamp(View.bodySize, 0.05f, 10.0f) : 1.0f;
		const float Stride = bAnimal ? FMath::Clamp(0.5f + 0.5f * Size, 0.35f, 2.0f) : 0.7f;  // as the steps are heard (USoundSubsystem)
		if (Drop < 1.0f && Walker.Walked < Stride)
		{
			continue;
		}
		Walker.Walked = Drop >= 1.0f ? 0.0f : FMath::Fmod(Walker.Walked, Stride);
		Walker.bLeft = !Walker.bLeft;
		++Steps;
		colony::FootGround Ground = colony::footGround(Sim, View.x, View.y, View.level);
		if (Surface && View.level == 0)
		{
			Ground.puddle = Surface->GetSurface().puddle(FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y));
		}
		const float Mass = Actor ? Actor->GetBodyMassKg() : 70.0f * Size;
		const float Speed = FMath::Min(Across / Seconds, 12.0f);
		const colony::Footfall Fall = colony::footfall(Ground, Speed, Mass, FMath::Min(Drop, 12.0f));
		if (Fall.spray == colony::FootSpray::None)
		{
			continue;
		}
		const FVector Going(Moved.X, Moved.Y, 0.0);
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Going.GetSafeNormal()) * (Walker.bLeft ? -10.0 : 10.0) * FMath::Sqrt(Size);
		// Water is splashed at its top, not on its bed.
		const FVector Foot = At + Side + FVector(0.0, 0.0, Ground.water * 100.0);
		Fx->AddFootSpray(Foot, Going, Fall.strength, GroundTouchDust(Fall.spray));
		if (Drop >= 1.0f)
		{
			Fx->AddFootSpray(Foot - Side * 2.0, -Going, Fall.strength, GroundTouchDust(Fall.spray));
		}
		++Sprays;
	}
	if (Frame % 240 == 0)
	{
		for (auto It = Walkers.CreateIterator(); It; ++It)
		{
			if (It.Value().SeenFrame + 240 < Frame)
			{
				It.RemoveCurrent();
			}
		}
	}
}
