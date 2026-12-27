#include "WorldSoundsSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include <type_traits>
#include <variant>

#include "ProtagonistSubsystem.h"
#include "ShuttleSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "UiSounds.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Power.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sound.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Trains.h"

namespace
{
	TAutoConsoleVariable<int32> GWorldSoundsOn(
		TEXT("Sound.World"), 1, TEXT("1: engines, trains, wagons, landing craft, turrets, climbing, water and games are heard, 0: not."), ECVF_Default);

	constexpr double WorldSoundsLook = 0.1;         // vehicles are measured this often, seconds
	constexpr double WorldSoundsBuildings = 0.2;    // buildings are looked through this often
	constexpr float WorldSoundsBodies = 45.0f;      // people and animals this near, metres
	constexpr float WorldSoundsCraftFar = 900.0f;
	constexpr float WorldSoundsTrainFar = 4000.0f;
	constexpr float WorldSoundsTurn = 0.55f;        // a gun mount swinging round, seconds

	enum EWorldLoop : uint32
	{
		LoopIdle = 1,
		LoopRun,
		LoopTyres,
		LoopTrainIdle,   // two cars each
		LoopTrainRun = LoopTrainIdle + 2,
		LoopTrainWheels = LoopTrainRun + 2,
		LoopTrainBrake,
		LoopWagon,
		LoopLanding,
		LoopTurret,
		LoopBurn,
	};

	template <typename... Types>
	bool WorldSoundsIs(const colony::Command& Command)
	{
		return (std::holds_alternative<Types>(Command) || ...);
	}

	/** What an order sounds like; null for the many that make no sound (walking about, aiming, developer switches). */
	const TCHAR* WorldSoundsOrder(const colony::Command& Command)
	{
		if (const colony::DraftCommand* Draft = std::get_if<colony::DraftCommand>(&Command))
		{
			return Draft->drafted ? TEXT("Ui_Draft") : TEXT("Ui_Undraft");
		}
		if (const colony::InventoryCommand* Bag = std::get_if<colony::InventoryCommand>(&Command))
		{
			return Bag->action == "Wear" || Bag->action == "OffHand" ? TEXT("Ui_Equip") : Bag->action == "Take" ? TEXT("Ui_ItemLift") : TEXT("Ui_ItemDrop");
		}
		if (WorldSoundsIs<colony::PlaceBlueprintCommand, colony::PlaceFloorCommand, colony::PlaceUpperFloorCommand, colony::RoadCommand, colony::WireCommand,
			colony::MoveBuildingCommand>(Command))
		{
			return TEXT("Ui_Place");
		}
		if (WorldSoundsIs<colony::DesignateCommand, colony::DeconstructCommand, colony::CreateStockpileCommand, colony::CreateGrowingZoneCommand, colony::CreateAnimalZoneCommand,
			colony::SetHomeAreaCommand, colony::PaintAreaCommand, colony::SetRoofAreaCommand, colony::LevelEarthCommand, colony::ThingMarkCommand, colony::MarkAnimalCommand,
			colony::MarkAnimalsInAreaCommand>(Command))
		{
			return TEXT("Ui_Mark");
		}
		if (WorldSoundsIs<colony::CancelBuildCommand, colony::CancelDesignationsCommand, colony::CancelEarthworksCommand, colony::RemoveZoneCellsCommand,
			colony::RemoveGrowingZoneCellsCommand, colony::RemoveAnimalZoneCellsCommand>(Command))
		{
			return TEXT("Ui_Cancel");
		}
		if (WorldSoundsIs<colony::MoveOrderCommand, colony::AttackOrderCommand, colony::DraftOrderCommand, colony::OrderHaulCommand, colony::PrioritizeWorkCommand>(Command))
		{
			return TEXT("Ui_Order");
		}
		if (WorldSoundsIs<colony::EquipCommand>(Command))
		{
			return TEXT("Ui_Equip");
		}
		if (WorldSoundsIs<colony::TradeCommand>(Command))
		{
			return TEXT("Ui_Coin");
		}
		if (WorldSoundsIs<colony::SpendTalentPointCommand>(Command))
		{
			return TEXT("Talent_Learned");
		}
		return nullptr;
	}

	template <typename MapType>
	void WorldSoundsUnsee(MapType& Entries)
	{
		for (auto& Entry : Entries)
		{
			Entry.Value.bSeen = false;
		}
	}

	template <typename MapType>
	void WorldSoundsForget(MapType& Entries)
	{
		for (auto It = Entries.CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				It.RemoveCurrent();
			}
		}
	}

	uint32 WorldSoundsId(colony::Entity Thing) { return static_cast<uint32>(entt::to_integral(Thing)); }
}

bool UWorldSoundsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWorldSoundsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldSoundsSubsystem, STATGROUP_Tickables);
}

void UWorldSoundsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Sounds = Collection.InitializeDependency<USoundSubsystem>();
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UWorldSoundsSubsystem::OnSimEvent);
		CommandHandle = Bridge->OnCommandGiven.AddUObject(this, &UWorldSoundsSubsystem::OnCommand);
		EventSource = Bridge;
	}
}

void UWorldSoundsSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = EventSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
		Bridge->OnCommandGiven.Remove(CommandHandle);
	}
	Super::Deinitialize();
}

const FString& UWorldSoundsSubsystem::Slot(const USimSubsystem& Bridge, colony::DefId Def, const TCHAR* Name)
{
	static const FString None;
	if (!Def.valid() || !Bridge.GetDefs())
	{
		return None;
	}
	TMap<FName, FString>& Known = Slots.FindOrAdd(Def.value);
	const FName Which(Name);
	if (const FString* Have = Known.Find(Which))
	{
		return *Have;
	}
	return Known.Add(Which, UTF8_TO_TCHAR(colony::soundSlot(Bridge.GetDefs()->get(Def), TCHAR_TO_UTF8(Name)).c_str()));
}

void UWorldSoundsSubsystem::Play(const FString& Cue, const FVector& At, float After, bool bEverywhere)
{
	if (Cue.IsEmpty())
	{
		return;
	}
	if (After > 0.0f)
	{
		Later.Add(FLater{Cue, At, Now + After, bEverywhere});
	}
	else if (USoundSubsystem* Sound = Sounds.Get())
	{
		Sound->PlayCue(Cue, At, bEverywhere);
	}
}

void UWorldSoundsSubsystem::OnCommand(const colony::Command& Command)
{
	if (const TCHAR* Cue = WorldSoundsOrder(Command))
	{
		UiSounds::Say(Cue);
	}
}

void UWorldSoundsSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Bridge = EventSource.Get();
	if (!Bridge || GWorldSoundsOn.GetValueOnGameThread() == 0)
	{
		return;
	}
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	switch (Event.type)
	{
	case colony::EventType::PawnDied:
		// One of the player's own people: a low stroke, a moment after the fall.
		if (const colony::ThingView* Dead = Snap.find(Event.thing); Dead && Dead->lifeStage < 0 && Dead->faction == colony::kPlayerFaction && Bridge->GetDefs() &&
			Dead->def == Bridge->GetDefs()->idOf("Things", "Human"))
		{
			Play(TEXT("Letter_Death"), Ears, 1.2f, true);
		}
		break;
	case colony::EventType::ThingSpawned:
		// A meal out of a paste machine drops on its tray.
		if (Bridge->GetDefs() && Event.def.valid() && Bridge->GetDefs()->get(Event.def).defName() == "MealNutrientPaste")
		{
			for (const colony::ThingView& View : Snap.things)
			{
				if (View.category == colony::ThingCategory::Building && FMath::Abs(View.x - Event.cell.x - 0.5f) < 3.0f && FMath::Abs(View.y - Event.cell.y - 0.5f) < 3.0f &&
					View.level == Event.cell.level && View.power == colony::PowerState::Powered)
				{
					if (const FString& Cue = Slot(*Bridge, View.def, TEXT("dispense")); !Cue.IsEmpty())
					{
						Play(Cue, Bridge->SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 100.0));
						break;
					}
				}
			}
		}
		break;
	case colony::EventType::VisitArrived:
		// A trade ship calls: every console that has power buzzes.
		if (static_cast<colony::VisitKind>(static_cast<int32>(Event.amount)) == colony::VisitKind::Orbital)
		{
			for (const colony::ThingView& View : Snap.things)
			{
				if (View.category == colony::ThingCategory::Building && View.power == colony::PowerState::Powered)
				{
					Play(Slot(*Bridge, View.def, TEXT("call")), Bridge->SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 100.0));
				}
			}
		}
		break;
	default:
		break;
	}
}

void UWorldSoundsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Now += DeltaTime;
	USoundSubsystem* Sound = Sounds.Get();
	if (!Sound)
	{
		return;
	}
	Ears = Sound->GetEars();
	for (const FString& Cue : UiSounds::Take())
	{
		Sound->PlayCue(Cue, Ears, true);
	}
	for (int32 I = Later.Num() - 1; I >= 0; --I)
	{
		if (Now >= Later[I].When)
		{
			const FLater Due = Later[I];
			Later.RemoveAtSwap(I);
			Sound->PlayCue(Due.Cue, Due.At, Due.bEverywhere);
		}
	}
	const USimSubsystem* Bridge = EventSource.Get();
	if (!Bridge || !Bridge->GetSim() || !Bridge->GetDefs() || GWorldSoundsOn.GetValueOnGameThread() == 0)
	{
		return;
	}
	const uint32 Defs = static_cast<uint32>(Bridge->GetDefs()->size());
	if (Defs != SlotsOf)
	{
		SlotsOf = Defs;
		Slots.Reset();
	}
	const colony::Snapshot& Snap = Bridge->GetCurrentSnapshot();
	Crafts(*Bridge, Snap);
	Trains(*Bridge, DeltaTime);
	Wagons(*Bridge, Snap);
	Landings(*Bridge, Snap);
	Bodies(*Bridge, Snap);
	Buildings(*Bridge, Snap);
}

// ---- Vehicles and craft ---------------------------------------------------------------------------------------------

void UWorldSoundsSubsystem::Crafts(const USimSubsystem& Bridge, const colony::Snapshot& Snap)
{
	USoundSubsystem& Sound = *Sounds;
	WorldSoundsUnsee(Craft);
	const UProtagonistSubsystem* Player = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Entity Me = Player ? Player->GetControlled() : colony::kNoEntity;
	for (const colony::AircraftView& Air : Snap.aircraft)
	{
		if (!Air.def.valid())
		{
			continue;
		}
		const FVector At = Bridge.SimToWorld(Air.x, Air.y, 0) + FVector(0.0, 0.0, (Air.z - Air.ground) * 100.0 + 80.0);
		const float Away = static_cast<float>(FVector::Dist(At, Ears) / 100.0);
		if (Away > WorldSoundsCraftFar)
		{
			continue;
		}
		const bool bNew = !Craft.Contains(Air.id);
		FCraftSound& C = Craft.FindOrAdd(Air.id);
		C.bSeen = true;
		const colony::Def& Def = Bridge.GetDefs()->get(Air.def);
		const FString& Idle = Slot(Bridge, Air.def, TEXT("engineIdle"));
		const FString& Start = Slot(Bridge, Air.def, TEXT("engineStart"));
		const FString& Stop = Slot(Bridge, Air.def, TEXT("engineStop"));
		const bool bEngine = !Idle.IsEmpty();
		const colony::AircraftPhase Phase = static_cast<colony::AircraftPhase>(Air.phase);
		const bool bBroken = Phase == colony::AircraftPhase::Wreck || Phase == colony::AircraftPhase::Overturned;
		const bool bRidden = Air.rider != colony::kNoEntity;
		const float Most = FMath::Max(5.0f, static_cast<float>(Def.number("aircraft.maxSpeed", 20.0)));
		const FVector Place(Air.x, Air.y, Air.z);
		if (bNew)
		{
			C.At = Place;
			C.LookedAt = Now;
			C.Phase = Air.phase;
			C.Health = Air.health;
			C.Gear = Air.gear;
			C.bRidden = bRidden;
			C.bRunning = bRidden;
		}
		const double Passed = Now - C.LookedAt;
		if (Passed >= WorldSoundsLook)
		{
			const FVector Went = (Place - C.At) / Passed;
			const float Speed = FMath::Min(Most * 2.0f, static_cast<float>(Went.Size2D()));
			const float Climb = static_cast<float>(Went.Z);
			const float Lost = C.Speed - Speed;
			if (bEngine)
			{
				// Something in the way: it stops dead, or its plates take harm while it does.
				if (Now > C.Quiet && C.Speed > 3.0f && (Lost > 5.0f || (Lost > 2.5f && Air.health < C.Health - 0.001f)))
				{
					Play(Lost > 9.0f || Air.health < C.Health - 0.12f ? TEXT("Vehicle_CrashHeavy") : TEXT("Vehicle_CrashLight"), At);
					C.Quiet = Now + 1.0;
				}
				else if (Now > C.Quiet && Speed > 4.0f && FMath::Abs(Climb - C.Climb) > 2.2f)
				{
					Play(TEXT("Vehicle_Bump"), At);
					C.Quiet = Now + 0.8;
				}
				// Sliding: braking hard, or going another way than it points.
				const FVector2D Nose(FMath::Cos(Air.yaw), FMath::Sin(Air.yaw));
				const float Aside = Speed > 5.0f ? FMath::Abs(static_cast<float>(FVector2D::CrossProduct(Nose, FVector2D(Went.X, Went.Y)))) / Speed : 0.0f;
				const bool bSlides = Speed > 5.0f && (Aside > 0.3f || Lost / static_cast<float>(Passed) > 8.5f);
				if (bSlides && C.Slide <= 0.0f)
				{
					Play(TEXT("Tyres_Skid"), At);
					C.Slide = 1.2f;
				}
				C.Slide = FMath::Max(0.0f, C.Slide - static_cast<float>(Passed));
				// Revs follow the speed, higher while it gathers way.
				const float Aim = FMath::Clamp(Speed / Most + 0.12f * FMath::Clamp(-Lost / static_cast<float>(Passed) / 5.0f, 0.0f, 1.0f), 0.0f, 1.15f);
				C.Revs = FMath::Lerp(C.Revs, Aim, 0.35f);
			}
			else
			{
				// Something large that comes close, fast and low, and goes again.
				const bool bMine = Air.rider == Me && Me != colony::kNoEntity;
				if (!bMine && Speed > 16.0f && C.Nearest < 60.0f && Away > C.Nearest + 1.0f)
				{
					Play(TEXT("Craft_FlyBy"), At);
					C.Nearest = -1.0f;  // once a pass
				}
				C.Nearest = Away > 160.0f ? 1.0e9f : C.Nearest < 0.0f ? -1.0f : FMath::Min(C.Nearest, Away);
			}
			C.Speed = Speed;
			C.Climb = Climb;
			C.At = Place;
			C.Health = Air.health;
			C.LookedAt = Now;
		}

		if (bEngine)
		{
			if (bRidden != C.bRidden && !bNew)
			{
				Play(TEXT("Vehicle_Mount"), At);
			}
			C.bRidden = bRidden;
			// It runs while somebody is at the wheel or it drives itself (one that comes when called).
			const bool bRuns = !bBroken && (bRidden || C.Speed > 1.0f);
			if (bRuns != C.bRunning)
			{
				Play(bRuns ? Start : Stop, At, bRuns ? 0.25f : 0.0f);
				C.bRunning = bRuns;
			}
			if (bRuns)
			{
				// Two recordings of one engine, idling and pulling, traded by the revs at equal power.
				const float Pull = FMath::SmoothStep(0.03f, 0.3f, C.Revs);
				Sound.HoldLoop(Idle, Key(LoopIdle, Air.id), At, FMath::Cos(Pull * UE_HALF_PI), 1.0f + 0.5f * C.Revs);
				Sound.HoldLoop(Slot(Bridge, Air.def, TEXT("engineRun")), Key(LoopRun, Air.id), At, FMath::Sin(Pull * UE_HALF_PI) * (0.75f + 0.25f * C.Revs), 0.7f + 0.65f * FMath::Min(1.0f, C.Revs));
			}
			if (C.Speed > 2.0f && !bBroken)
			{
				Sound.HoldLoop(TEXT("Tyres_Dirt"), Key(LoopTyres, Air.id), At, FMath::Clamp(C.Speed / 14.0f, 0.0f, 1.0f), FMath::Clamp(0.75f + C.Speed / 40.0f, 0.75f, 1.3f));
			}
		}
		else if (Def.number("aircraft.gearSeconds", 0.0) >= 1.0 || !Start.IsEmpty())
		{
			if (Air.phase != C.Phase)
			{
				if (Phase == colony::AircraftPhase::Spooling)
				{
					Play(Start, At);
				}
				else if (Phase == colony::AircraftPhase::Settling)
				{
					Play(TEXT("Craft_Touchdown"), At);
					Play(Stop, At, 0.6f);
					Play(TEXT("Craft_Ramp"), At, 3.0f);
				}
			}
			if (C.Gear >= 0.99f && Air.gear < 0.99f)
			{
				Play(TEXT("Craft_GearUp"), At);
			}
			else if (C.Gear <= 0.01f && Air.gear > 0.01f)
			{
				Play(TEXT("Craft_GearDown"), At);
			}
			C.Gear = Air.gear;
			// The starship's main engines, and its plates taking the load (heard inside).
			if (const FString& Burn = Slot(Bridge, Air.def, TEXT("burn")); !Burn.IsEmpty() && Air.spin > 0.5f)
			{
				const bool bUp = Phase == colony::AircraftPhase::Lifting || Phase == colony::AircraftPhase::Flying || Phase == colony::AircraftPhase::Landing;
				if (bUp)
				{
					Sound.HoldLoop(Burn, Key(LoopBurn, Air.id), At, 0.6f + 0.4f * FMath::Clamp(C.Speed / Most, 0.0f, 1.0f), 0.9f + 0.15f * FMath::Clamp(C.Speed / Most, 0.0f, 1.0f));
					if (Away < 38.0f && Now > C.GroanAt)
					{
						Play(C.GroanAt > 0.0 ? TEXT("Ship_HullGroan") : TEXT(""), Ears);
						C.GroanAt = Now + FMath::FRandRange(9.0, 24.0);
					}
				}
			}
		}
		C.Phase = Air.phase;
	}
	WorldSoundsForget(Craft);
}

// ---- Trains and wagons ----------------------------------------------------------------------------------------------

void UWorldSoundsSubsystem::Trains(const USimSubsystem& Bridge, float Delta)
{
	USoundSubsystem& Sound = *Sounds;
	WorldSoundsUnsee(Train);
	const colony::TrainSystem* const Running = Bridge.GetSim()->trains();
	if (!Running)
	{
		Train.Reset();
		return;
	}
	const FVector Origin = Bridge.GetWorldOrigin();
	for (const colony::TrainView& View : Running->trains())
	{
		if (View.cars.empty())
		{
			continue;
		}
		const auto PlaceOf = [&](const colony::TrainCar& Car) { return Origin + FVector(Car.pose.x, Car.pose.y, Car.pose.z) * 100.0 + FVector(0.0, 0.0, 120.0); };
		const colony::TrainCar* Close = &View.cars.front();
		float Nearest = 1.0e9f;
		for (const colony::TrainCar& Car : View.cars)
		{
			if (const float Away = static_cast<float>(FVector::Dist(PlaceOf(Car), Ears) / 100.0); Away < Nearest)
			{
				Nearest = Away;
				Close = &Car;
			}
		}
		if (Nearest > WorldSoundsTrainFar)
		{
			continue;
		}
		const uint32 Id = (static_cast<uint32>(View.line) << 16) | ((static_cast<uint32>(View.number) & 0x7FFFu) << 1) | (View.outward ? 1u : 0u);
		const bool bNew = !Train.Contains(Id);
		FTrainSound& T = Train.FindOrAdd(Id);
		T.bSeen = true;
		const FVector Here = PlaceOf(*Close);
		const FVector Front = PlaceOf(View.outward ? View.cars.back() : View.cars.front());
		if (bNew)
		{
			T.bStanding = View.standing;
			T.Speed = View.speed;
			// It is heard before it is seen, now and then.
			if (Nearest > 700.0f && !View.standing)
			{
				Play(TEXT("Train_HornFar"), Front);
				T.HornAt = Now + 45.0;
			}
		}
		const float Slows = Delta > 0.0f ? (T.Speed - View.speed) / Delta : 0.0f;
		T.Brake = FMath::FInterpTo(T.Brake, Slows > 0.15f && View.speed > 0.4f && View.speed < 14.0f ? 1.0f : 0.0f, Delta, 2.5f);
		T.Speed = View.speed;
		if (View.standing != T.bStanding)
		{
			if (View.standing)
			{
				Play(TEXT("Train_AirRelease"), Front, 0.4f);
				Play(TEXT("Train_Doors"), Here, 1.6f);
			}
			else
			{
				Play(TEXT("Train_Doors"), Here);
				Play(TEXT("Train_Horn"), Front, 1.2f);
				Play(TEXT("Train_Couplers"), Here, 2.6f);
				T.HornAt = Now + 40.0;
			}
			T.bStanding = View.standing;
		}
		// Coming up to somebody by the line it blows, once.
		if (View.speed > 8.0f && Now > T.HornAt && FVector::Dist(Front, Ears) < 28000.0 && FVector::Dist(Front, Ears) > 9000.0)
		{
			Play(TEXT("Train_Horn"), Front);
			T.HornAt = Now + 90.0;
		}
		if (View.speed > 9.0f && Now > T.PassAt && FVector::Dist(Front, Ears) < 1400.0)
		{
			Play(TEXT("Train_Pass"), Front);
			T.PassAt = Now + 20.0;
		}
		const float Pull = FMath::SmoothStep(0.5f, 6.0f, View.speed);
		for (uint32 End = 0; End < 2; ++End)
		{
			const colony::TrainCar& Car = End == 0 ? View.cars.front() : View.cars.back();
			const float Heard = Car.off ? 0.25f : 1.0f;  // in a tunnel, or high on its piers
			Sound.HoldLoop(TEXT("Train_Engine_Idle"), Key(LoopTrainIdle + End, Id), PlaceOf(Car), FMath::Cos(Pull * UE_HALF_PI) * Heard, 1.0f);
			Sound.HoldLoop(TEXT("Train_Engine_Run"), Key(LoopTrainRun + End, Id), PlaceOf(Car), FMath::Sin(Pull * UE_HALF_PI) * Heard, FMath::Clamp(0.8f + View.speed / 85.0f, 0.8f, 1.15f));
		}
		if (View.speed > 0.4f)
		{
			// The recording is a train at 60 km/h, 17 m/s: its joints go by slower and faster with this one.
			Sound.HoldLoop(TEXT("Train_Wheels"), Key(LoopTrainWheels, Id), Here, FMath::Clamp(View.speed / 14.0f, 0.12f, 1.0f) * (Close->off ? 0.3f : 1.0f), FMath::Clamp(View.speed / 17.0f, 0.5f, 1.4f));
		}
		if (T.Brake > 0.05f)
		{
			Sound.HoldLoop(TEXT("Train_Brake"), Key(LoopTrainBrake, Id), Here, T.Brake, FMath::Clamp(0.85f + View.speed / 60.0f, 0.85f, 1.1f));
		}
	}
	WorldSoundsForget(Train);
}

void UWorldSoundsSubsystem::Wagons(const USimSubsystem& Bridge, const colony::Snapshot& Snap)
{
	WorldSoundsUnsee(Wagon);
	for (const colony::ConvoyView& Convoy : Snap.convoys)
	{
		for (size_t I = 0; I < Convoy.carriers.size(); ++I)
		{
			const colony::ConvoyCarrierView& Cart = Convoy.carriers[I];
			if (Cart.kind != 1)
			{
				continue;
			}
			const FVector At = Bridge.SimToWorld(Cart.x, Cart.y, 0) + FVector(0.0, 0.0, 60.0);
			if (FVector::DistSquared(At, Ears) > FMath::Square(9000.0))
			{
				continue;
			}
			const uint32 Id = (Convoy.visit << 6) | (static_cast<uint32>(I) & 63u);
			const bool bNew = !Wagon.Contains(Id);
			FWagonSound& W = Wagon.FindOrAdd(Id);
			W.bSeen = true;
			if (bNew)
			{
				W.Rolled = Cart.rolled;
				W.LookedAt = Now;
			}
			if (const double Passed = Now - W.LookedAt; Passed >= WorldSoundsLook)
			{
				const float Speed = FMath::Min(8.0f, FMath::Abs(Cart.rolled - W.Rolled) / static_cast<float>(Passed));
				if ((Speed > 0.25f) != (W.Speed > 0.25f))
				{
					Play(TEXT("Wagon_Creak"), At);
				}
				W.Speed = FMath::Lerp(W.Speed, Speed, 0.4f);
				W.Rolled = Cart.rolled;
				W.LookedAt = Now;
			}
			if (W.Speed > 0.1f)
			{
				Sounds->HoldLoop(TEXT("Wagon_Roll"), Key(LoopWagon, Id), At, FMath::Clamp(W.Speed / 1.6f, 0.2f, 1.0f), FMath::Clamp(0.75f + W.Speed / 6.0f, 0.75f, 1.3f));
				if (Now > W.JingleAt)
				{
					Play(TEXT("Harness_Jingle"), At);
					W.JingleAt = Now + FMath::FRandRange(1.2, 3.5);
				}
			}
		}
	}
	WorldSoundsForget(Wagon);
}

// ---- Craft that land by themselves ----------------------------------------------------------------------------------

void UWorldSoundsSubsystem::Landings(const USimSubsystem& Bridge, const colony::Snapshot& Snap)
{
	WorldSoundsUnsee(Landing);
	const UShuttleSubsystem* Drawn = GetWorld()->GetSubsystem<UShuttleSubsystem>();
	for (const colony::ShuttleView& View : Snap.shuttles)
	{
		const colony::DefId Def = Bridge.GetDefs()->idOf("Things", View.craft);
		const bool bNew = !Landing.Contains(View.id);
		FLandingSound& L = Landing.FindOrAdd(View.id);
		L.bSeen = true;
		FVector At = Bridge.SimToWorld(View.x, View.y, 0);
		if (Drawn)
		{
			Drawn->GetLocation(View.id, At);  // where it is in the air; else where it will land
		}
		At.Z += 150.0;
		const colony::ShuttlePhase Phase = static_cast<colony::ShuttlePhase>(View.phase);
		if (bNew)
		{
			L.Phase = View.phase;
			L.DownAt = Phase == colony::ShuttlePhase::Landed ? Now - 60.0 : 0.0;
		}
		else if (View.phase != L.Phase)
		{
			if (Phase == colony::ShuttlePhase::Landed)
			{
				Play(TEXT("Craft_Touchdown"), At);
				Play(Slot(Bridge, Def, TEXT("engineStop")), At, 0.5f);
				Play(TEXT("Craft_Ramp"), At, 1.5f);
				L.DownAt = Now;
			}
			else if (Phase == colony::ShuttlePhase::Ascending)
			{
				Play(TEXT("Craft_Ramp"), At);
				Play(Slot(Bridge, Def, TEXT("engineStart")), At, 0.2f);
				Play(TEXT("Craft_GearUp"), At, 3.0f);
			}
			L.Phase = View.phase;
		}
		const bool bAir = Phase == colony::ShuttlePhase::Descending || Phase == colony::ShuttlePhase::Ascending || Phase == colony::ShuttlePhase::Crashing;
		// On the ground they run down over a few seconds.
		const float Power = bAir ? 1.0f : Phase == colony::ShuttlePhase::Landed ? FMath::Clamp(1.0f - static_cast<float>(Now - L.DownAt) / 7.0f, 0.0f, 1.0f) : 0.0f;
		if (const FString& Engines = Slot(Bridge, Def, TEXT("loop")); Power > 0.02f && !Engines.IsEmpty())
		{
			Sounds->HoldLoop(Engines, Key(LoopLanding, View.id), At, FMath::Sqrt(Power), Phase == colony::ShuttlePhase::Crashing ? 0.8f : 0.6f + 0.42f * Power);
		}
	}
	// Those that only fly over (paratroopers).
	for (const colony::AirdropView& Over : Snap.airdrops)
	{
		const FString& Engines = Slot(Bridge, Bridge.GetDefs()->idOf("Things", Over.craft), TEXT("loop"));
		if (!Engines.IsEmpty())
		{
			Sounds->HoldLoop(Engines, Key(LoopLanding, 0x80000000u | Over.id), Bridge.GetWorldOrigin() + FVector(Over.x, Over.y, Over.z) * 100.0, 1.0f, 1.02f);
		}
	}
	WorldSoundsForget(Landing);
}

// ---- Bodies ---------------------------------------------------------------------------------------------------------

void UWorldSoundsSubsystem::Bodies(const USimSubsystem& Bridge, const colony::Snapshot& Snap)
{
	WorldSoundsUnsee(Body);
	const UProtagonistSubsystem* Player = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::Entity Me = Player ? Player->GetControlled() : colony::kNoEntity;
	for (const colony::ThingView& View : Snap.things)
	{
		if (View.category != colony::ThingCategory::Pawn || View.dead)
		{
			continue;
		}
		FVector At;
		if (!Bridge.GetBlendedLocation(View.id, At) || FVector::DistSquared(At, Ears) > FMath::Square(WorldSoundsBodies * 100.0))
		{
			continue;
		}
		const uint32 Id = WorldSoundsId(View.id);
		const bool bNew = !Body.Contains(Id);
		FBodySound& B = Body.FindOrAdd(Id);
		B.bSeen = true;
		const bool bMe = View.id == Me;  // sneed: the player's own body makes no footsteps, so no rungs and no wading either
		const FVector Middle = At + FVector(0.0, 0.0, 90.0);
		const colony::TraverseKind Kind = View.traverse.kind;
		const uint32 Weapon = View.weapon.valid() ? View.weapon.value : ~0u;
		const float Speed = FMath::Sqrt(View.vx * View.vx + View.vy * View.vy);  // metres a step
		if (bNew)
		{
			B.Move = View.traverse.started;
			B.Kind = static_cast<uint8>(Kind);
			B.bSwims = View.swimming;
			B.Weapon = Weapon;
			B.RestlessAt = Now + FMath::FRandRange(4.0, 30.0);
		}

		// Over, up and down things.
		if (Kind != colony::TraverseKind::None && (View.traverse.started != B.Move || static_cast<uint8>(Kind) != B.Kind))
		{
			switch (Kind)
			{
			case colony::TraverseKind::Vault: Play(TEXT("Vault"), Middle); break;
			case colony::TraverseKind::Mantle:
			case colony::TraverseKind::Climb:
			case colony::TraverseKind::HangUp:
			case colony::TraverseKind::HangDown:
			case colony::TraverseKind::DownFace:
				Play(TEXT("Climb_Grip"), Middle);
				B.NextAt = Now + 0.65;
				break;
			case colony::TraverseKind::Land: Play(View.traverse.landing == colony::LandingKind::Hard ? TEXT("Land_Hard") : TEXT("Land_Soft"), At); break;
			default: break;
			}
		}
		const colony::TraverseKind Before = static_cast<colony::TraverseKind>(B.Kind);
		if (Kind == colony::TraverseKind::None && (Before == colony::TraverseKind::Drop || Before == colony::TraverseKind::Leap || Before == colony::TraverseKind::Jet))
		{
			Play(TEXT("Land_Soft"), At);
		}
		B.Move = View.traverse.started;
		B.Kind = static_cast<uint8>(Kind);

		if (View.swimming != B.bSwims && !bNew)
		{
			Play(View.swimming ? TEXT("Water_In") : TEXT("Water_Out"), At);
			B.NextAt = Now + 0.9;
		}
		B.bSwims = View.swimming;

		if (Now > B.NextAt)
		{
			const bool bHauls = Kind == colony::TraverseKind::Climb || Kind == colony::TraverseKind::DownFace || (View.climb > 0.0f && View.wallClimb);
			const bool bRungs = View.climb > 0.0f && View.ladder;
			const bool bMoves = Speed > 0.01f;
			const TCHAR* Cue = bHauls ? TEXT("Climb_Grip") : bRungs && !bMe ? TEXT("Ladder_Step") : View.swimming && bMoves ? TEXT("Swim_Stroke")
				: View.waterDepth > 0.45f && !View.swimming && bMoves && !bMe && View.mount == colony::kNoEntity && View.riding == 0 ? TEXT("Water_Wade") : nullptr;
			if (Cue)
			{
				Play(Cue, Middle);
				B.NextAt = Now + (bHauls ? 0.62 : bRungs ? 0.42 : View.swimming ? 1.15 : 0.7) * FMath::FRandRange(0.88, 1.12);
			}
		}

		// A blade that gave way to another weapon went into its sheath.
		if (Weapon != B.Weapon)
		{
			if (B.Weapon != ~0u && !bNew)
			{
				colony::DefId Old;
				Old.value = static_cast<decltype(Old.value)>(B.Weapon);
				Play(Slot(Bridge, Old, TEXT("sheathe")), Middle);
			}
			B.Weapon = Weapon;
		}

		// A saddled animal: its tack as it goes, and a shake of the neck when it stands about.
		if (View.tacked && Now > B.RestlessAt)
		{
			const bool bGoes = Speed > 0.04f;
			Play(bGoes ? TEXT("Harness_Jingle") : TEXT("Mount_Shake"), Middle);
			B.RestlessAt = Now + (bGoes ? FMath::FRandRange(1.5, 4.0) : FMath::FRandRange(18.0, 50.0));
		}

		// A game, a pipe or a book: the building it is at names the sound of a move (`play`).
		if (Now > B.PlayAt && View.jobTarget != colony::kNoEntity && Speed < 0.01f && !View.asleep && !View.downed)
		{
			B.PlayAt = Now + 0.5;
			const colony::ThingView* Table = Snap.find(View.jobTarget);
			const FString& Move = Table && FMath::Square(Table->x - View.x) + FMath::Square(Table->y - View.y) < 25.0f ? Slot(Bridge, Table->def, TEXT("play")) : FString();
			const colony::Def* Cue = Move.IsEmpty() ? nullptr : Bridge.GetDefs()->find("SoundCues", TCHAR_TO_UTF8(*Move));
			if (Cue)
			{
				Play(Move, Middle, FMath::FRandRange(0.0f, 1.0f));
				B.PlayAt = Now + Cue->number("repeat", 6.0) * FMath::FRandRange(0.7, 1.4);
			}
		}
	}
	WorldSoundsForget(Body);
}

// ---- Buildings ------------------------------------------------------------------------------------------------------

void UWorldSoundsSubsystem::Buildings(const USimSubsystem& Bridge, const colony::Snapshot& Snap)
{
	if (Now >= BuildingsAt)
	{
		BuildingsAt = Now + WorldSoundsBuildings;
		WorldSoundsUnsee(Turret);
		for (const colony::ThingView& View : Snap.things)
		{
			if (View.category != colony::ThingCategory::Building || View.stage != colony::ConstructionStage::Built)
			{
				continue;
			}
			if (FMath::Square(View.x * 100.0 - (Ears.X - Bridge.GetWorldOrigin().X)) + FMath::Square(View.y * 100.0 - (Ears.Y - Bridge.GetWorldOrigin().Y)) > FMath::Square(6000.0))
			{
				continue;
			}
			const uint32 Id = WorldSoundsId(View.id);
			if (!Slot(Bridge, View.def, TEXT("turn")).IsEmpty())
			{
				const bool bNew = !Turret.Contains(Id);
				FTurretSound& T = Turret.FindOrAdd(Id);
				T.bSeen = true;
				if (!bNew && T.Phase == static_cast<uint8>(colony::TurretPhase::Idle) && View.turretPhase != T.Phase)
				{
					T.Until = Now + WorldSoundsTurn;
					Play(Slot(Bridge, View.def, TEXT("lock")), Bridge.SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 120.0), WorldSoundsTurn);
				}
				T.Phase = View.turretPhase;
			}
			// A monitor's blip while it has power.
			if (const FString& Blip = Slot(Bridge, View.def, TEXT("tick")); !Blip.IsEmpty() && View.power == colony::PowerState::Powered)
			{
				double& Next = Ticking.FindOrAdd(Id, 0.0);
				if (Now >= Next)
				{
					const colony::Def* Cue = Bridge.GetDefs()->find("SoundCues", TCHAR_TO_UTF8(*Blip));
					Next = Now + (Cue ? Cue->number("repeat", 2.4) : 2.4);
					Play(Blip, Bridge.SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 120.0));
				}
			}
		}
		WorldSoundsForget(Turret);
	}
	for (const auto& Entry : Turret)
	{
		if (Now < Entry.Value.Until)
		{
			for (const colony::ThingView& View : Snap.things)
			{
				if (WorldSoundsId(View.id) == Entry.Key)
				{
					Sounds->HoldLoop(Slot(Bridge, View.def, TEXT("turn")), Key(LoopTurret, Entry.Key), Bridge.SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 120.0));
					break;
				}
			}
		}
	}
}
