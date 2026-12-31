#include "CityBreakView.h"

#include "BlastFxSubsystem.h"
#include "DistrictShared.h"
#include "DistrictSubsystem.h"
#include "SimSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include "ColonySim/CityBreak.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/Sim.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GCityBreakBits(TEXT("City.BreakBits"), 160, TEXT("How many bits of one material may lie about where the big city was broken (0: none)."));

	constexpr double CityBreakLies = 40.0;     // seconds a bit lies before it sinks away
	constexpr double CityBreakSight = 14000.0; // cm: further off nobody sees bits fly
	constexpr double CityBreakG = 981.0;

	TArray<float> CityBreakNumbers(const colony::district::BreakOp& Op, bool bBroken)
	{
		TArray<float> Data{Op.at.seed, Op.at.style, Op.at.lit, Op.at.tone, FMath::Max(Op.at.wear, 0.0f)};
		if (bBroken)
		{
			Data.SetNumZeroed(DistrictShared::BrokenFloats);
			for (int32 I = 0; I < FMath::Min(static_cast<int32>(Op.bites.size()), DistrictShared::MostBites); ++I)
			{
				const colony::district::Bite& B = Op.bites[static_cast<std::size_t>(I)];
				const float Mine[6] = {B.x, B.y, B.z, B.round ? B.rx : -B.rx, B.ry, B.rz};
				for (int32 K = 0; K < 6; ++K)
				{
					Data[DistrictShared::PlainFloats + I * 6 + K] = Mine[K];
				}
			}
		}
		return Data;
	}

	void CityBreakAddTo(UInstancedStaticMeshComponent* Lot, const FTransform& Where, const TArray<float>& Data)
	{
		const int32 Index = Lot->AddInstance(Where);
		Lot->SetCustomData(Index, MakeArrayView(Data), true);
	}
}

/** Where the bulb of a room behind a hole hangs (room() in tools/citygen/district/break_kit.py), under the stage. */
static FVector CityBreakBulb(const UDistrictSubsystem& City, const colony::district::Instance& Room)
{
	colony::district::Instance Bulb = Room;
	const double Yaw = FMath::DegreesToRadians(static_cast<double>(Room.yaw));
	const double In = 1.6 * static_cast<double>(Room.sy);
	Bulb.x -= static_cast<float>(FMath::Sin(Yaw) * In);
	Bulb.y += static_cast<float>(FMath::Cos(Yaw) * In);
	Bulb.z += 2.3f * Room.sz;
	return City.PlaceOf(Bulb).GetLocation();
}

static bool CityBreakIsRoom(const FString& Name)
{
	return Name.StartsWith(TEXT("BR_Room"));
}

static_assert(DistrictShared::MostBites == colony::district::kMostBites, "the material reads as many bites as the rules give");

bool UCityBreakView::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCityBreakView::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCityBreakView, STATGROUP_Tickables);
}

void UCityBreakView::Forget()
{
	// What was drawn hung under the city's own actor and went with it.
	Own.Reset();
	Lots.Reset();
	Movers.Reset();
	Heaps.Reset();
	Played = 0;
}

void UCityBreakView::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	UDistrictSubsystem* const City = GetWorld()->GetSubsystem<UDistrictSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	const colony::CityDamage* const Damage = Viewed ? Viewed->cityDamage() : nullptr;
	if (!Damage || !City || !City->GetStage())
	{
		if (Seen)
		{
			Forget();
			Seen = nullptr;
		}
		return;
	}
	const colony::district::Breaking& Broken = Damage->breaking();
	const std::vector<colony::district::BreakOp>& Ops = Broken.ops();
	bool bCatchUp = false;
	if (Seen != &Broken || Epoch != Broken.epoch() || Generation != City->GetGeneration())
	{
		if (Seen == &Broken && Epoch != Broken.epoch() && Generation == City->GetGeneration() && Played > 0)
		{
			City->Redraw();  // it mended, or an older game was loaded: the houses as they were built, on the next frame, then what is still broken
			Forget();
			Epoch = Broken.epoch();
			Generation = -1;
			return;
		}
		Forget();
		Seen = &Broken;
		Epoch = Broken.epoch();
		Generation = City->GetGeneration();
		bCatchUp = true;
	}
	if (Played < static_cast<int32>(Ops.size()))
	{
		const double Start = FPlatformTime::Seconds();
		for (; Played < static_cast<int32>(Ops.size()); ++Played)
		{
			const colony::district::BreakOp& Op = Ops[static_cast<std::size_t>(Played)];
			Play(*City, Op, bCatchUp || Op.quiet);
			++Stats.Ops;
		}
		Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Start) * 1000.0));
	}
	const float Paced = FMath::Min(DeltaTime, 0.1f) * static_cast<float>(FMath::Clamp(Bridge->GetSpeed(), 0, 4));
	Move(Paced);
	Fly(Paced);
}

bool UCityBreakView::Take(UDistrictSubsystem& City, const FString& Name, const colony::district::Instance& At)
{
	const FVector3f Place(City.PlaceOf(At).GetLocation());
	const FTransform None(FQuat::Identity, FVector(Place), FVector::ZeroVector);
	constexpr float Near = 2.0f * 2.0f;
	if (TArray<FOwn>* const Mine = Own.Find(Name))
	{
		for (int32 I = Mine->Num() - 1; I >= 0; --I)
		{
			const FOwn One = (*Mine)[I];
			if (FVector3f::DistSquared(One.At, Place) < Near)
			{
				if (UInstancedStaticMeshComponent* const Drawn = One.Drawn.Get())
				{
					Drawn->UpdateInstanceTransform(One.Index, None, false, true, true);
				}
				Mine->RemoveAtSwap(I);
				if (CityBreakIsRoom(Name))
				{
					City.PutOut(CityBreakBulb(City, At), 30.0);
				}
				return true;
			}
		}
	}
	const UDistrictSubsystem::FKind* const Kind = City.FindKind(Name);
	UInstancedStaticMeshComponent* const Drawn = Kind ? Kind->Drawn.Get() : nullptr;
	for (int32 I = 0; Drawn && I < Kind->At.Num(); ++I)
	{
		FTransform Now;
		if (FVector3f::DistSquared(Kind->At[I], Place) < Near && Drawn->GetInstanceTransform(I, Now) && !Now.GetScale3D().IsNearlyZero())
		{
			Drawn->UpdateInstanceTransform(I, None, false, true, true);
			return true;
		}
	}
	return false;
}

void UCityBreakView::Put(UDistrictSubsystem& City, const colony::district::BreakOp& Op)
{
	const FString Name(UTF8_TO_TCHAR(Op.mesh.c_str()));
	const bool bBroken = !Op.bites.empty();
	const FString Key = bBroken ? TEXT("!") + Name : Name;
	UInstancedStaticMeshComponent* Lot = Lots.FindRef(Key).Get();
	if (!Lot)
	{
		Lot = City.AddEmpty(Name, City.GetStage()->GetRootComponent(), bBroken);
		if (!Lot)
		{
			++Stats.Missing;
			return;
		}
		Lots.Add(Key, Lot);
	}
	const FTransform Where = City.PlaceOf(Op.at);
	FOwn One;
	One.At = FVector3f(Where.GetLocation());
	One.Drawn = Lot;
	One.Index = Lot->GetInstanceCount();
	CityBreakAddTo(Lot, Where, CityBreakNumbers(Op, bBroken));
	Own.FindOrAdd(Name).Add(One);
	if (CityBreakIsRoom(Name))
	{
		City.Light(CityBreakBulb(City, Op.at), 60.0f, 2700.0f);  // somebody's bulb still burns, so that one sees into the room by day too
	}
	++Stats.Put;
}

void UCityBreakView::Play(UDistrictSubsystem& City, const colony::district::BreakOp& Op, bool bQuiet)
{
	using EWhat = colony::district::BreakOp::What;
	const FString Name(UTF8_TO_TCHAR(Op.mesh.c_str()));
	USceneComponent* const Root = City.GetStage()->GetRootComponent();
	const auto Carry = [&](FMover& Mover)
	{
		UInstancedStaticMeshComponent* Lot = Mover.Parts.FindRef(Name).Get();
		if (!Lot && Mover.Root.IsValid())
		{
			Lot = City.AddEmpty(Name, Mover.Root.Get(), false);
			Mover.Parts.Add(Name, Lot);
		}
		if (Lot)
		{
			CityBreakAddTo(Lot, City.PlaceOf(Op.at), CityBreakNumbers(Op, false));
		}
	};
	const auto NewMover = [&]() -> FMover&
	{
		FMover& Mover = Movers.AddDefaulted_GetRef();
		USceneComponent* const Under = NewObject<USceneComponent>(City.GetStage());
		Under->SetMobility(EComponentMobility::Movable);
		Under->SetupAttachment(Root);
		Under->RegisterComponent();
		Mover.Root = Under;
		return Mover;
	};
	switch (Op.what)
	{
	case EWhat::Remove:
	{
		const bool bWas = Take(City, Name, Op.at);
		Stats.Taken += bWas ? 1 : 0;
		Stats.Lost += bWas ? 0 : 1;
		if (bWas && Op.group > 0 && !bQuiet)
		{
			FMover* Mover = Movers.FindByPredicate([&Op](const FMover& M) { return M.Group == Op.group; });
			if (!Mover)
			{
				Mover = &NewMover();
				Mover->Group = Op.group;
			}
			Carry(*Mover);
		}
		break;
	}
	case EWhat::Add:
		Put(City, Op);
		break;
	case EWhat::Fall:
		if (FMover* const Mover = bQuiet ? nullptr : Movers.FindByPredicate([&Op](const FMover& M) { return M.Group == Op.group; }))
		{
			Mover->bGoes = true;
			Mover->Wait = Op.wait;
			Mover->Deep = FMath::Max(1.0, static_cast<double>(Op.power));
			Mover->Pivot = City.PlaceOf(Op.at).GetLocation();
			const FVector Way(Op.dir.x, Op.dir.y, 0.0);
			Mover->Axis = Way.IsNearlyZero() ? FVector::YAxisVector : FVector::CrossProduct(FVector::ZAxisVector, Way.GetSafeNormal());
			Mover->Tilt = FMath::DegreesToRadians(5.0);
			++Stats.Falls;
		}
		break;
	case EWhat::Topple:
	{
		if (!Take(City, Name, Op.at))
		{
			++Stats.Lost;
			break;
		}
		FMover& Mover = NewMover();
		Carry(Mover);
		Mover.bGoes = true;
		Mover.Pivot = City.PlaceOf(Op.at).GetLocation();
		Mover.Axis = FVector::CrossProduct(FVector::ZAxisVector, FVector(Op.dir.x, Op.dir.y, 0.0).GetSafeNormal());
		Mover.Tilt = FMath::DegreesToRadians(static_cast<double>(Op.tilt));
		Mover.Tall = FMath::Max(1.0, static_cast<double>(Op.power));
		Mover.Age = bQuiet ? 1000.0 : 0.0;
		if (const TWeakObjectPtr<UInstancedStaticMeshComponent>* const Lot = Mover.Parts.Find(Name))
		{
			FOwn One;  // it lies about its foot, so it is found by the same place when something breaks it up
			One.At = FVector3f(Mover.Pivot);
			One.Drawn = *Lot;
			Own.FindOrAdd(Name).Add(One);
		}
		++Stats.Toppled;
		break;
	}
	case EWhat::Dark:
		City.PutOut(City.PlaceOf(Op.at).GetLocation(), Op.power * 100.0);
		break;
	case EWhat::Burst:
		if (!bQuiet)
		{
			Throw(City, Op);
		}
		break;
	}
}

void UCityBreakView::Throw(UDistrictSubsystem& City, const colony::district::BreakOp& Op)
{
	const FVector At = City.PlaceOf(Op.at).GetLocation();
	const FVector World = City.GetStage()->GetActorLocation() + At;
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (Player && Player->PlayerCameraManager && FVector::DistSquared(Player->PlayerCameraManager->GetCameraLocation(), World) > FMath::Square(CityBreakSight))
	{
		return;
	}
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	if (!Viewed || !Viewed->cityDamage())
	{
		return;
	}
	const auto& Made = Viewed->cityDamage()->breaking().rules().made;
	const auto Known = Made.find(Op.made);
	if (Known == Made.end())
	{
		return;
	}
	const FVector Way(Op.dir.x, Op.dir.y, Op.dir.z);
	const double Power = Op.power;
	if (UBlastFxSubsystem* const Fx = Known->second.dust > 0.25f ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr)
	{
		const EImpactDust Dust = Op.made == "wood" ? EImpactDust::Wood : EImpactDust::Stone;
		if (Power > 1.6)
		{
			Fx->SpawnLanding(World, static_cast<float>(FMath::Min(Power, 7.0)), Way, Dust, 0.0f);
		}
		else
		{
			Fx->SpawnGripDust(World, Way);
		}
	}
	const int32 Most = FMath::Clamp(GCityBreakBits.GetValueOnGameThread(), 0, 1000);
	if (Most == 0)
	{
		return;
	}
	const FString Model(UTF8_TO_TCHAR(Known->second.chunk.c_str()));
	FHeap& Heap = Heaps.FindOrAdd(Model);
	UInstancedStaticMeshComponent* Drawn = Heap.Drawn.Get();
	if (!Drawn)
	{
		Drawn = City.AddEmpty(Model, City.GetStage()->GetRootComponent(), false);
		if (!Drawn)
		{
			++Stats.Missing;
			return;
		}
		Drawn->SetCullDistances(6000, 8000);
		Heap.Drawn = Drawn;
	}
	const int32 Count = FMath::Min(3 + FMath::RoundToInt32(9.0 * FMath::Pow(Power, 1.4)), 48);
	const auto Bell = [this]() { return (Random.FRand() + Random.FRand() + Random.FRand() - 1.5f) * 1.15f; };
	for (int32 I = 0; I < Count; ++I)
	{
		FBit Bit;
		Bit.At = At + FVector(Bell(), Bell(), Bell()) * 40.0 * Power;
		Bit.Speed = (Way * Random.FRandRange(0.2f, 1.0f) + FVector(Bell(), Bell(), Bell()) * 0.45) * (180.0 + 140.0 * Power);
		Bit.Speed.Z += Random.FRandRange(0.0f, 220.0f);
		Bit.Axis = Random.VRand();
		const double Big = FMath::Pow(Random.FRandRange(0.25f, 1.0f), 1.6) * 1.4;
		Bit.Size = FVector(Random.FRandRange(0.6f, 1.3f), Random.FRandRange(0.6f, 1.3f), Random.FRandRange(0.6f, 1.3f)) * Big;
		Bit.Spin = Random.FRandRange(-9.0f, 9.0f);
		Bit.bFlies = true;
		const TArray<float> Data{Random.FRand(), 0.0f, 0.0f, Random.FRand(), 0.6f};
		if (Heap.Bits.Num() < Most)
		{
			Heap.Bits.Add(Bit);
			CityBreakAddTo(Drawn, FTransform(FQuat::Identity, Bit.At, Bit.Size), Data);
		}
		else
		{
			Heap.Next = (Heap.Next + 1) % Heap.Bits.Num();
			Heap.Bits[Heap.Next] = Bit;
		}
		++Stats.Bits;
	}
	Heap.Flying = 1;
}

void UCityBreakView::Move(float DeltaTime)
{
	for (int32 N = Movers.Num() - 1; N >= 0; --N)
	{
		FMover& Mover = Movers[N];
		USceneComponent* const Root = Mover.Root.Get();
		if (!Root)
		{
			Movers.RemoveAtSwap(N);
			continue;
		}
		if (!Mover.bGoes)
		{
			continue;
		}
		Mover.Age += DeltaTime;
		FQuat Turn = FQuat::Identity;
		FVector Sink = FVector::ZeroVector;
		bool bDone = false;
		if (Mover.Group == 0)
		{
			// Slow at first, as a falling trunk is; then it rocks once.
			const double Takes = 0.42 * FMath::Sqrt(Mover.Tall) + 0.3;
			const double Share = FMath::Clamp(Mover.Age / Takes, 0.0, 1.0);
			const double After = FMath::Max(0.0, Mover.Age - Takes);
			const double Rock = Share < 1.0 ? 0.0 : FMath::DegreesToRadians(2.5) * FMath::Exp(-5.0 * After) * FMath::Abs(FMath::Sin(9.0 * After));
			Turn = FQuat(Mover.Axis, Mover.Tilt * FMath::Pow(Share, 2.4) - Rock);
			bDone = After > 1.5;
		}
		else
		{
			// It groans and trembles, leans the way it was struck, and goes down into its own dust.
			const double Falls = FMath::Max(0.0, Mover.Age - Mover.Wait);
			const double Down = 0.5 * CityBreakG * FMath::Square(Falls);
			const double Creak = FMath::Clamp(Mover.Age / FMath::Max(0.1, Mover.Wait), 0.0, 1.0);
			Turn = FQuat(Mover.Axis, Mover.Tilt * (0.12 * Creak + 0.88 * FMath::Clamp(Falls / 1.6, 0.0, 1.0)));
			Sink = FVector(FMath::Sin(Mover.Age * 47.0) * Creak, FMath::Sin(Mover.Age * 39.0 + 1.0) * Creak, -Down - 4.0 * Creak);
			bDone = Down > Mover.Deep * 100.0;
		}
		Root->SetRelativeTransform(FTransform(-Mover.Pivot) * FTransform(Turn, Mover.Pivot + Sink));
		if (bDone)
		{
			if (Mover.Group != 0)
			{
				for (const TPair<FString, TWeakObjectPtr<UInstancedStaticMeshComponent>>& Part : Mover.Parts)
				{
					if (UInstancedStaticMeshComponent* const Lot = Part.Value.Get())
					{
						Lot->DestroyComponent();
					}
				}
				Root->DestroyComponent();
			}
			Movers.RemoveAtSwap(N);  // what turned over stays where it lies
		}
	}
}

void UCityBreakView::Fly(float DeltaTime)
{
	for (TPair<FString, FHeap>& Pair : Heaps)
	{
		FHeap& Heap = Pair.Value;
		UInstancedStaticMeshComponent* const Drawn = Heap.Drawn.Get();
		if (!Drawn || Heap.Flying == 0 || DeltaTime <= 0.0f)
		{
			continue;
		}
		Heap.Flying = 0;
		TArray<FTransform> Where;
		Where.Reserve(Heap.Bits.Num());
		for (FBit& Bit : Heap.Bits)
		{
			Bit.Age += DeltaTime;
			if (Bit.bFlies)
			{
				Bit.Speed.Z -= CityBreakG * DeltaTime;
				Bit.At += Bit.Speed * DeltaTime;
				Bit.Angle += Bit.Spin * DeltaTime;
				if (Bit.At.Z < 4.0 && Bit.Speed.Z < 0.0)
				{
					Bit.At.Z = 4.0;
					Bit.Speed = FVector(Bit.Speed.X * 0.45, Bit.Speed.Y * 0.45, -Bit.Speed.Z * 0.28);
					Bit.Spin *= 0.5;
					Bit.bFlies = Bit.Speed.SizeSquared() > 60.0 * 60.0;
				}
			}
			const double Left = 1.0 - FMath::Clamp((Bit.Age - CityBreakLies) / 3.0, 0.0, 1.0);
			Heap.Flying += Bit.bFlies || Left > 0.0 ? 1 : 0;
			Where.Emplace(FQuat(Bit.Axis, Bit.Angle), Bit.At, Bit.Size * Left);
		}
		if (!Where.IsEmpty())
		{
			Drawn->BatchUpdateInstancesTransforms(0, Where, false, true, true);
		}
	}
}
