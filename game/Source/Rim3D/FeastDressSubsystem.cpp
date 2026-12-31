#include "FeastDressSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectGlobals.h"

#include "BuildingSubsystem.h"
#include "LevelsSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	TAutoConsoleVariable<int32> GFeastDress(TEXT("Feast.Dress"), 1, TEXT("1 draws the poles, bunting, lanterns and plates of a feast (docs/design/gatherings.md)."));

	// tools/towns/feast.py and more.py
	const TCHAR* const FeastDressPole = TEXT("TW_Feast_Pole");
	const TCHAR* const FeastDressLantern = TEXT("TW_Feast_Lantern");
	constexpr double FeastDressTieCm = 290.0;     // the bunting's ends, on the pole and in its own model
	constexpr double FeastDressPegOutCm = 30.0;   // the pole's peg a lantern hangs on
	constexpr double FeastDressPegUpCm = 253.5;
	constexpr double FeastDressSpareM = 0.75;     // PR_Line_Flags_<n> is n + 0.75 m long
	constexpr float FeastDressCullCm = 12000.0f;
	constexpr float FeastDressLightCandela = 9.0f;
	constexpr double FeastDressTableCm = 75.0;    // a table with no model yet

	uint64 FeastDressMix(uint64 H, uint64 V)
	{
		H ^= V + 0x9E3779B97F4A7C15ULL + (H << 6) + (H >> 2);
		return H;
	}

	uint64 FeastDressMixCell(uint64 H, colony::CellPos Cell)
	{
		return FeastDressMix(FeastDressMix(FeastDressMix(H, static_cast<uint64>(Cell.x)), static_cast<uint64>(Cell.y)), static_cast<uint64>(Cell.level));
	}

	FVector FeastDressGround(const USimSubsystem& Bridge, float X, float Y, int32 Level)
	{
		return Bridge.GetWorldOrigin() + FVector(X, Y, Bridge.GetSim()->map().heightAt(X, Y, Level)) * 100.0;
	}

	/** The way a model reaches out from its own origin along the ground, by its bounds: bunting runs off to one side. */
	FVector FeastDressReach(const UStaticMesh& Mesh)
	{
		const FVector Middle = Mesh.GetBoundingBox().GetCenter();
		return FMath::Abs(Middle.X) > FMath::Abs(Middle.Y) ? FVector(Middle.X < 0.0 ? -1.0 : 1.0, 0.0, 0.0) : FVector(0.0, Middle.Y < 0.0 ? -1.0 : 1.0, 0.0);
	}
}

bool UFeastDressSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFeastDressSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFeastDressSubsystem, STATGROUP_Tickables);
}

void UFeastDressSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

void UFeastDressSubsystem::Clear()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Lights.Reset();
	Layers.Reset();
	Stats = FFeastDressStats();
	Signature = 0;
}

bool UFeastDressSubsystem::MakeHolder()
{
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (Holder)
		{
			USceneComponent* Root = NewObject<USceneComponent>(Holder);
			Holder->SetRootComponent(Root);
			Root->RegisterComponent();
		}
	}
	return Holder != nullptr;
}

UStaticMesh* UFeastDressSubsystem::Model(const FString& Name)
{
	if (const TObjectPtr<UStaticMesh>* Found = Models.Find(Name))
	{
		return *Found;
	}
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Models.Add(Name, Mesh);
	if (!Mesh)
	{
		++Stats.Missing;
		UE_LOG(LogTemp, Display, TEXT("Feast: no model %s on this PC (art step codex-art)"), *Name);
	}
	return Mesh;
}

void UFeastDressSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (DrawnSim != Sim)
	{
		Clear();
		DrawnSim = Sim;
	}
	if (!Sim)
	{
		return;
	}
	const colony::GatheringView& Now = Bridge->GetCurrentSnapshot().gathering;
	if (Now.id == 0 || GFeastDress.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Clear();
		}
		return;
	}
	uint64 Wanted = FeastDressMix(FeastDressMix(Now.id, Now.evening ? 2ULL : 1ULL), static_cast<uint64>(static_cast<uint32>(ULevelsSubsystem::TopShownLevel(World))));
	Wanted = FeastDressMix(Wanted, Now.state);
	for (const colony::GatherPoleView& Pole : Now.poles)
	{
		Wanted = FeastDressMix(FeastDressMixCell(Wanted, Pole.cell), (Pole.up ? 1ULL : 0ULL) + 2ULL * static_cast<uint64>(Pole.next + 1));
	}
	for (const colony::GatherPlateView& Plate : Now.plates)
	{
		Wanted = FeastDressMix(FeastDressMix(FeastDressMixCell(Wanted, Plate.cell), Plate.def.value), static_cast<uint64>(Plate.nth));
	}
	if (Wanted != Signature && MakeHolder())
	{
		Signature = Wanted;
		Lay(*Bridge);
	}
}

void UFeastDressSubsystem::Lay(const USimSubsystem& Bridge)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::GatheringView& Now = Bridge.GetCurrentSnapshot().gathering;
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	const int32 StillMissing = Stats.Missing;
	Stats = FFeastDressStats();
	Stats.Missing = StillMissing;
	TMap<UStaticMesh*, TArray<FTransform>> Batches;
	TArray<FVector> Lit;

	bool bAnyUp = false;
	for (const colony::GatherPoleView& Pole : Now.poles)
	{
		if (!Pole.up || Pole.cell.level > Top)
		{
			continue;
		}
		bAnyUp = true;
		const FVector Foot = FeastDressGround(Bridge, static_cast<float>(Pole.cell.x) + 0.5f, static_cast<float>(Pole.cell.y) + 0.5f, Pole.cell.level);
		// Its peg points to the middle of the floor, the lantern on it.
		const FVector In = FVector(Now.floor.x - Pole.cell.x, Now.floor.y - Pole.cell.y, 0.0).GetSafeNormal(1.0e-6, FVector::ForwardVector);
		if (UStaticMesh* Mesh = Model(FeastDressPole))
		{
			const FQuat Turn = FRotationMatrix::MakeFromXZ(In, FVector::UpVector).ToQuat() * FRotationMatrix::MakeFromXZ(FeastDressReach(*Mesh), FVector::UpVector).ToQuat().Inverse();
			Batches.FindOrAdd(Mesh).Add(FTransform(Turn, Foot));
			++Stats.Poles;
		}
		if (UStaticMesh* Mesh = Model(FeastDressLantern))
		{
			const FVector At = Foot + In * FeastDressPegOutCm + FVector(0.0, 0.0, FeastDressPegUpCm);
			Batches.FindOrAdd(Mesh).Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)), 0.0), At));
			Lit.Add(At - FVector(0.0, 0.0, 22.0));
			++Stats.Lanterns;
		}
		if (Pole.next < 0 || Pole.next >= static_cast<int32>(Now.poles.size()))
		{
			continue;
		}
		const colony::CellPos Other = Now.poles[static_cast<size_t>(Pole.next)].cell;
		const FVector From = Foot + FVector(0.0, 0.0, FeastDressTieCm);
		const FVector To = FeastDressGround(Bridge, static_cast<float>(Other.x) + 0.5f, static_cast<float>(Other.y) + 0.5f, Other.level) + FVector(0.0, 0.0, FeastDressTieCm);
		const double Long = FVector::Dist(From, To);
		if (Long < 50.0)
		{
			continue;
		}
		const int32 Size = FMath::Clamp(FMath::RoundToInt32(Long / 100.0 - FeastDressSpareM), 2, 7);
		if (UStaticMesh* Mesh = Model(FString::Printf(TEXT("PR_Line_Flags_%d"), Size)))
		{
			const FVector Reach = FeastDressReach(*Mesh);
			const FQuat Turn = FRotationMatrix::MakeFromXZ((To - From) / Long, FVector::UpVector).ToQuat() * FRotationMatrix::MakeFromXZ(Reach, FVector::UpVector).ToQuat().Inverse();
			const double Stretch = Long / ((Size + FeastDressSpareM) * 100.0);
			const FVector Scale = FMath::Abs(Reach.X) > 0.5 ? FVector(Stretch, 1.0, 1.0) : FVector(1.0, Stretch, 1.0);
			Batches.FindOrAdd(Mesh).Add(FTransform(Turn, From - Turn.RotateVector(FVector(0.0, 0.0, FeastDressTieCm)), Scale));
			++Stats.Lines;
		}
	}

	// The day's own thing in the middle of the floor, its face to those who throw (+y).
	const std::string Thing = Now.def.valid() ? Sim.defs().get(Now.def).text("standsThere") : std::string();
	if ((bAnyUp || Now.underway) && !Thing.empty() && Now.floor.level <= Top)
	{
		if (UStaticMesh* Mesh = Model(UTF8_TO_TCHAR(Thing.c_str())))
		{
			const FQuat Turn = FRotationMatrix::MakeFromXZ(FVector(0.0, 1.0, 0.0), FVector::UpVector).ToQuat() * FRotationMatrix::MakeFromXZ(FeastDressReach(*Mesh), FVector::UpVector).ToQuat().Inverse();
			Batches.FindOrAdd(Mesh).Add(FTransform(Turn, FeastDressGround(Bridge, static_cast<float>(Now.floor.x) + 0.5f, static_cast<float>(Now.floor.y) + 0.5f, Now.floor.level)));
		}
	}
	PlacePlates(Bridge, Batches);

	for (const TPair<UStaticMesh*, TArray<FTransform>>& Batch : Batches)
	{
		FLayer& Layer = Layers.FindOrAdd(Batch.Key);
		if (!Layer.Component)
		{
			UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
			Component->SetStaticMesh(Batch.Key);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->bAffectDistanceFieldLighting = false;
			Component->SetCullDistances(static_cast<int32>(FeastDressCullCm * 0.8f), static_cast<int32>(FeastDressCullCm));
			Component->SetupAttachment(Holder->GetRootComponent());
			Component->RegisterComponent();
			Layer.Component = Component;
		}
	}
	for (TPair<UStaticMesh*, FLayer>& Each : Layers)
	{
		const TArray<FTransform>* Batch = Batches.Find(Each.Key);
		Each.Value.Diff.Apply(*Each.Value.Component, Batch ? *Batch : TArray<FTransform>());
	}

	// The lanterns' own light on faces and plates, after dark only.
	const int32 Burning = Now.evening ? Lit.Num() : 0;
	while (Lights.Num() < Burning)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(FeastDressLightCandela);
		Light->SetAttenuationRadius(800.0f);
		Light->SetSourceRadius(5.0f);
		Light->SetCastShadows(false);
		Light->SetLightColor(FLinearColor(1.0f, 0.72f, 0.4f));
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->RegisterComponent();
		Lights.Add(Light);
	}
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		Lights[I]->SetVisibility(I < Burning);
		if (I < Burning)
		{
			Lights[I]->SetWorldLocation(Lit[I]);
		}
	}
}

void UFeastDressSubsystem::PlacePlates(const USimSubsystem& Bridge, TMap<UStaticMesh*, TArray<FTransform>>& Batches)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	if (!Buildings)
	{
		return;
	}
	const entt::registry& Registry = Sim.things().registry();
	for (const colony::GatherPlateView& Plate : Bridge.GetCurrentSnapshot().gathering.plates)
	{
		UStaticMesh* Food = Plate.cell.level <= Top && Plate.def.valid() ? Buildings->GetItemMesh(Plate.def) : nullptr;
		const colony::Entity Table = Sim.map().buildingAt(Plate.cell);
		if (!Food || Table == colony::kNoEntity || !Registry.valid(Table))
		{
			continue;
		}
		const colony::Thing* Thing = Registry.try_get<colony::Thing>(Table);
		const colony::BuiltOf* Made = Registry.try_get<colony::BuiltOf>(Table);
		UStaticMesh* Board = Thing ? Buildings->GetDrawnMesh(Thing->def, Made ? Made->stuff : colony::DefId()) : nullptr;
		const double High = Board ? FMath::Clamp(Board->GetBoundingBox().Max.Z, 30.0, 110.0) : FeastDressTableCm;
		// Four to a cell, none quite straight.
		const float X = static_cast<float>(Plate.cell.x) + (Plate.nth % 2 == 0 ? 0.27f : 0.73f);
		const float Y = static_cast<float>(Plate.cell.y) + (Plate.nth / 2 % 2 == 0 ? 0.27f : 0.73f);
		const double Yaw = static_cast<double>((Plate.cell.x * 37 + Plate.cell.y * 91 + Plate.nth * 53) % 360);
		Batches.FindOrAdd(Food).Add(FTransform(FRotator(0.0, Yaw, 0.0), FeastDressGround(Bridge, X, Y, Plate.cell.level) + FVector(0.0, 0.0, High)));
		++Stats.Plates;
	}
}
