#include "RailwaySubsystem.h"

#include "ConvoySubsystem.h"
#include "DistrictSubsystem.h"
#include "JoinedPictures.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

#include "ColonySim/CityDistrict.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Map.h"
#include "ColonySim/RailDress.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogRailway, Log, All);

namespace
{
	const TCHAR* const RailwayMeshes = TEXT("/Game/Rim3D/Generated/District/Meshes");
	constexpr int32 RailwayDataFloats = 3;
	constexpr float RailwayBeyondM = 1000.0f;      // the line is laid this far over the neighbouring tiles, as far as a train is seen
	constexpr float RailwayLookEvery = 3.0f;       // seconds between looks whether a road or a bridge changed the track
	constexpr int32 RailwayLights[] = {4, 8, 14, 24};  // real lamps by graphics setting; the others only glow

	FTransform RailwayTransform(const colony::district::Instance& I)
	{
		const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(I.yaw)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(I.pitch)) *
			FQuat(FVector::XAxisVector, FMath::DegreesToRadians(I.roll));
		return FTransform(Turn, FVector(I.x, I.y, I.z) * 100.0, FVector(I.sx, I.sy, I.sz));
	}

	uint32 RailwayHash(const colony::district::Output& Out)
	{
		uint32 Hash = 0;
		for (const auto& [Key, List] : Out.pieces)
		{
			Hash = HashCombine(Hash, GetTypeHash(FString(UTF8_TO_TCHAR(Key.c_str()))));
			for (const colony::district::Instance& I : List)
			{
				Hash = HashCombine(Hash, HashCombine(GetTypeHash(I.x), GetTypeHash(I.y)));
			}
		}
		return Hash;
	}
}

bool URailwaySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URailwaySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URailwaySubsystem, STATGROUP_Tickables);
}

void URailwaySubsystem::Hide()
{
	if (Stage)
	{
		for (const TArray<TObjectPtr<UStaticMeshComponent>>* const Cars : {&MiddleCars, &HeadCars})
		{
			for (UStaticMeshComponent* const Body : *Cars)
			{
				Body->SetVisibility(false);  // a train doesn't stand still in the picture of the map left behind
			}
		}
		for (UStaticMeshComponent* const Body : GoodsCars)
		{
			Body->SetVisibility(false, true);  // nor do the towns' goods on it
		}
		JoinedPictures::Leave(Stage, BuiltGeneration);  // stays to be seen from a joined tile
	}
	Stage = nullptr;
	MiddleCars.Reset();
	HeadCars.Reset();
	GoodsCars.Reset();
	Lights.Reset();
	OnGround.Reset();
	LampSpots.Reset();
	Stats = FRailwayStats();
}

UStaticMesh* URailwaySubsystem::Piece(const FString& Name)
{
	const FString Package = FString(RailwayMeshes) / Name;
	UStaticMesh* const Mesh = FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	if (!Mesh)
	{
		Stats.Missing.AddUnique(Name);
	}
	return Mesh;
}

UMaterialInterface* URailwaySubsystem::Grounded(UMaterialInterface* Material, float GroundZ)
{
	if (!Material)
	{
		return nullptr;
	}
	TObjectPtr<UMaterialInstanceDynamic>& Made = OnGround.FindOrAdd(Material);
	if (!Made)
	{
		Made = UMaterialInstanceDynamic::Create(Material, this);
		Made->SetScalarParameterValue(TEXT("GroundZ"), GroundZ);
	}
	return Made;
}

void URailwaySubsystem::Show()
{
	namespace district = colony::district;
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge->GetSim();
	const colony::RailLayout* const Layout = Viewed->railway();
	const double Start = FPlatformTime::Seconds();
	Hide();
	Stage = GetWorld()->SpawnActor<AActor>();
	BuiltGeneration = Bridge->GetSimGeneration();
	USceneComponent* const Root = NewObject<USceneComponent>(Stage);
	Root->SetMobility(EComponentMobility::Movable);
	Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	Stage->SetActorLocation(Bridge->GetWorldOrigin());

	const colony::RailRules Rules = colony::RailRules::read(Viewed->defs());
	const std::uint64_t Seed = Viewed->site() ? Viewed->site()->mapSeed : 0;  // as the sim gave them their solid shapes (Sim::makeRailway)
	const district::Output Stands = colony::railStands(Viewed->map(), *Layout, Rules, Seed);
	const district::Output Track = colony::railTrack(Viewed->map(), Viewed->defs(), Viewed->floors(), *Layout, Seed, RailwayBeyondM);
	ShownTrack = RailwayHash(Track);
	const district::Quality Detail = static_cast<district::Quality>(FMath::Clamp(ShownQuality, 0, 3));
	const colony::RailRoute& First = Layout->routes.front();
	const float GroundZ = static_cast<float>(Bridge->GetWorldOrigin().Z / 100.0) + First.at(FMath::Max(First.stopAt, 0.0f)).z - 0.2f;

	for (const district::Output* const Out : {&Stands, &Track})
	{
		for (const auto& [Key, List] : Out->pieces)
		{
			const FString Name(UTF8_TO_TCHAR(Key.c_str()));
			UStaticMesh* const Mesh = Piece(Name);
			if (!Mesh)
			{
				continue;
			}
			UInstancedStaticMeshComponent* const Component = Mesh->IsNaniteEnabled() ? NewObject<UInstancedStaticMeshComponent>(Stage)
																					 : NewObject<UHierarchicalInstancedStaticMeshComponent>(Stage);
			Component->SetStaticMesh(Mesh);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // the sim has the solid shapes
			Component->SetCanEverAffectNavigation(false);
			Component->SetNumCustomDataFloats(RailwayDataFloats);
			if (const float See = district::viewDistance(Key, Detail); See > 0.0f)
			{
				Component->SetCullDistances(static_cast<int32>(See * 85.0f), static_cast<int32>(See * 100.0f));
			}
			Component->SetupAttachment(Root);
			Component->RegisterComponent();
			TArray<FTransform> Where;
			Where.Reserve(static_cast<int32>(List.size()));
			for (const district::Instance& I : List)
			{
				Where.Add(RailwayTransform(I));
				if (Name == TEXT("VN_RW_Lamp"))
				{
					LampSpots.Add(Bridge->GetWorldOrigin() + Where.Last().TransformPosition(FVector(0.0, -90.0, 355.0)));
				}
			}
			Component->AddInstances(Where, false, false, false);
			for (int32 I = 0; I < Where.Num(); ++I)
			{
				const district::Instance& At = List[static_cast<std::size_t>(I)];
				const float Data[RailwayDataFloats] = {At.seed, At.style, At.lit};
				Component->SetCustomData(I, MakeArrayView(Data, RailwayDataFloats), false);
			}
			Component->MarkRenderStateDirty();
			for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				Component->SetMaterial(Slot, Grounded(Mesh->GetStaticMaterials()[Slot].MaterialInterface, GroundZ));
			}
			++Stats.Kinds;
			Stats.Pieces += Where.Num();
		}
	}
	const int32 Real = FMath::Min(RailwayLights[FMath::Clamp(ShownQuality, 0, 3)], LampSpots.Num());
	for (int32 I = 0; I < Real; ++I)
	{
		UPointLightComponent* const Light = NewObject<UPointLightComponent>(Stage);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetUseTemperature(true);
		Light->SetTemperature(2700.0f);
		Light->SetAttenuationRadius(1200.0f);
		Light->SetSourceRadius(8.0f);
		Light->SetupAttachment(Root);
		Light->RegisterComponent();
		Lights.Add(Light);
	}
	Stats.Lamps = LampSpots.Num();
	Stats.DrawMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	SinceLights = 1.0f;
	UE_LOG(LogRailway, Display, TEXT("tile %d: %d pieces of %d kinds, %d lamps, %.0f ms; missing: %s"), ShownTile, Stats.Pieces, Stats.Kinds, Stats.Lamps, Stats.DrawMs,
		*FString::Join(Stats.Missing, TEXT(" ")));
}

UStaticMeshComponent* URailwaySubsystem::PoolCar(TArray<TObjectPtr<UStaticMeshComponent>>& Pool, int32 Index, UStaticMesh* Model)
{
	if (Index < Pool.Num())
	{
		return Pool[Index];
	}
	if (!Model)
	{
		return nullptr;
	}
	UStaticMeshComponent* const Made = NewObject<UStaticMeshComponent>(Stage);
	Made->SetStaticMesh(Model);
	Made->SetMobility(EComponentMobility::Movable);
	Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Made->SetCanEverAffectNavigation(false);
	Made->SetCustomPrimitiveDataFloat(0, 0.37f);
	Made->SetCustomPrimitiveDataFloat(2, 1.0f);
	Made->SetupAttachment(Stage->GetRootComponent());
	Made->RegisterComponent();
	Pool.Add(Made);
	return Made;
}

void URailwaySubsystem::MoveTrains()
{
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::TrainSystem* const Trains = Bridge->GetSim()->trains();
	int32 Middles = 0;
	int32 Heads = 0;
	int32 Goods = 0;
	UConvoySubsystem* const Convoys = GetWorld()->GetSubsystem<UConvoySubsystem>();
	UStaticMesh* const GoodsCar = Convoys ? Convoys->GoodsCar() : nullptr;
	Stats.Trains = 0;
	if (Trains)
	{
		// The sim's newest step is where the trains will be when the frame's blend is full: until then they lie that much further back.
		const float Behind = (1.0f - Bridge->GetBlendAlpha()) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
		for (const colony::TrainView& Train : Trains->trains())
		{
			++Stats.Trains;
			const float Back = Train.speed * Behind * (Train.outward ? -1.0f : 1.0f);
			const size_t Middle = Train.cars.size() / 2;
			for (size_t Index = 0; Index < Train.cars.size(); ++Index)
			{
				const colony::TrainCar& C = Train.cars[Index];
				const bool bGoods = GoodsCar && !C.head && (Index == Middle || Index == Middle + 1);  // as ConvoySystem has them
				UStaticMeshComponent* const Body = bGoods ? PoolCar(GoodsCars, Goods, GoodsCar)
					: C.head ? PoolCar(HeadCars, Heads, Piece(TEXT("VN_RW_CarEnd"))) : PoolCar(MiddleCars, Middles, Piece(TEXT("VN_RW_Car")));
				if (!Body)
				{
					continue;
				}
				++(bGoods ? Goods : C.head ? Heads : Middles);
				if (bGoods)
				{
					Convoys->DressCar(*Body, Train.line, Train.number, static_cast<int32>(Index));
				}
				const FVector Along(C.pose.dirX, C.pose.dirY, C.pose.slope);
				const FVector At = FVector(C.pose.x, C.pose.y, C.pose.z) + Along * Back;
				const FRotator Turn = (C.flipped ? -Along : Along).Rotation();
				const FVector Place = At * 100.0;
				// A car taken from another train, or from the depot, must not smear across the picture.
				const bool bJump = !Body->IsVisible() || FVector::DistSquared(Body->GetRelativeLocation(), Place) > FMath::Square(2000.0);
				Body->SetRelativeLocationAndRotation(Place, Turn, false, nullptr, bJump ? ETeleportType::TeleportPhysics : ETeleportType::None);
				if (!Body->IsVisible())
				{
					Body->SetVisibility(true, true);
				}
			}
		}
	}
	for (int32 I = Middles; I < MiddleCars.Num(); ++I)
	{
		MiddleCars[I]->SetVisibility(false);
	}
	for (int32 I = Heads; I < HeadCars.Num(); ++I)
	{
		HeadCars[I]->SetVisibility(false);
	}
	for (int32 I = Goods; I < GoodsCars.Num(); ++I)
	{
		GoodsCars[I]->SetVisibility(false, true);
	}
	Stats.Cars = Middles + Heads + Goods;
}

void URailwaySubsystem::TurnLights()
{
	UDistrictSubsystem* const District = GetWorld()->GetSubsystem<UDistrictSubsystem>();
	if (!District)
	{
		return;
	}
	District->TurnLampsWithSun();
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (Lights.IsEmpty() || !Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	LampSpots.Sort([&Eye](const FVector& A, const FVector& B) { return FVector::DistSquared(A, Eye) < FVector::DistSquared(B, Eye); });
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		Lights[I]->SetWorldLocation(LampSpots[I]);
		Lights[I]->SetIntensity(2400.0f * District->GetNight());
	}
}

void URailwaySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* const Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* const Viewed = Bridge ? Bridge->GetSim() : nullptr;
	const colony::RailLayout* const Layout = Viewed ? Viewed->railway() : nullptr;
	if (!Layout || !Layout->any())
	{
		if (Shown)
		{
			Hide();
			Shown = nullptr;
		}
		return;
	}
	const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const int32 Quality = FMath::Clamp(Sky ? Sky->GetQualityLevel() : 2, 0, 3);
	const int32 Tile = Bridge->GetViewedTile();
	SinceLook += DeltaTime;
	bool bAnew = Shown != Layout || ShownTile != Tile || ShownQuality != Quality || !Stage;
	if (!bAnew && SinceLook >= RailwayLookEvery)
	{
		SinceLook = 0.0f;
		bAnew = ShownTrack != RailwayHash(colony::railTrack(Viewed->map(), Viewed->defs(), Viewed->floors(), *Layout, Viewed->site() ? Viewed->site()->mapSeed : 0, RailwayBeyondM));
	}
	if (bAnew)
	{
		Shown = Layout;
		ShownTile = Tile;
		ShownQuality = Quality;
		SinceLook = 0.0f;
		Show();
	}
	MoveTrains();
	SinceLights += DeltaTime;
	if (SinceLights >= 0.5f)
	{
		SinceLights = 0.0f;
		TurnLights();
	}
}
