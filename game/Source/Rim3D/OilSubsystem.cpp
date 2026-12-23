#include "OilSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "SimSubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

DEFINE_LOG_CATEGORY_STATIC(LogOil, Log, All);

namespace
{
	TAutoConsoleVariable<int32> GOilEnable(TEXT("Oil.Enable"), 1, TEXT("Draw pipes, tar pools and what pours out of broken pipes (docs/design/oil.md)."));

	const TCHAR* const OilSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const OilPlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	// The wounds' wet drops and soft puffs (BloodArt): colour and strength come with each instance, so they do for any fluid.
	const TCHAR* const OilDropPath = TEXT("/Game/Rim3D/Generated/Blood/M_BloodDrop.M_BloodDrop");
	const TCHAR* const OilPuffPath = TEXT("/Game/Rim3D/Generated/Blood/M_BloodMist.M_BloodMist");
	const TCHAR* const OilTarPath = TEXT("/Game/Rim3D/Generated/Oil/Materials/MI_OI_Tar.MI_OI_Tar");
	const TCHAR* const OilCrustPath = TEXT("/Game/Rim3D/Generated/Oil/Materials/MI_OI_Crust.MI_OI_Crust");

	constexpr double OilRaisedCm = 400.0;       // a raised pipe runs this much higher than one on the ground (tools/oil/pipes.py)
	constexpr double OilPipeCm = 30.0;          // the middle of a pipe over the ground
	constexpr double OilFlatCm = 2.5;           // an elbow's arms may differ this much in height
	constexpr double OilSeenM = 140.0;          // spray and vapour are made within this distance
	constexpr double OilHeardM = 70.0;
	constexpr double OilBubbleSeenM = 60.0;
	constexpr int32 OilMostDrops = 1400;
	constexpr int32 OilMostPuffs = 260;
	constexpr int32 OilMostSounds = 8;
	constexpr double OilGravity = 981.0;
	constexpr uint32 OilRingParts = 56;

	uint64 OilMix(uint64 Seed, uint64 Value)
	{
		Value += 0x9E3779B97F4A7C15ULL + Seed * 0x100000001B3ULL;
		Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ULL;
		Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBULL;
		return Value ^ (Value >> 31);
	}

	/** The four sides in the order of OilPart::arms: north (+y), east (+x), south, west. */
	constexpr int32 OilSideX[4] = {0, 1, 0, -1};
	constexpr int32 OilSideY[4] = {1, 0, -1, 0};

	/** A model's front (Unreal +Y as made) turned to where the sim says it faces. */
	double OilYawOf(uint8 Rotation)
	{
		switch (static_cast<colony::Rot4>(Rotation))
		{
			case colony::Rot4::East: return -90.0;
			case colony::Rot4::South: return 180.0;
			case colony::Rot4::West: return 90.0;
			default: return 0.0;
		}
	}

	bool OilRunsEast(uint8 Rotation)
	{
		return Rotation == static_cast<uint8>(colony::Rot4::East) || Rotation == static_cast<uint8>(colony::Rot4::West);
	}

	/** The ground's height at a cell corner, cm. */
	double OilCorner(const colony::Map& Map, int32 X, int32 Y, int32 Level)
	{
		return 100.0 * Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), Level});
	}

	/** The middle of a cell, or (Side 0 to 3) of one of its sides, on the ground, map cm. Two cells agree on the side they share. */
	FVector OilSpot(const colony::Map& Map, int32 X, int32 Y, int32 Level, int32 Side = -1)
	{
		const double SW = OilCorner(Map, X, Y, Level);
		const double SE = OilCorner(Map, X + 1, Y, Level);
		const double NW = OilCorner(Map, X, Y + 1, Level);
		const double NE = OilCorner(Map, X + 1, Y + 1, Level);
		const double CX = X * 100.0 + 50.0;
		const double CY = Y * 100.0 + 50.0;
		switch (Side)
		{
			case 0: return FVector(CX, CY + 50.0, 0.5 * (NW + NE));
			case 1: return FVector(CX + 50.0, CY, 0.5 * (SE + NE));
			case 2: return FVector(CX, CY - 50.0, 0.5 * (SW + SE));
			case 3: return FVector(CX - 50.0, CY, 0.5 * (SW + NW));
			default: return FVector(CX, CY, 0.25 * (SW + SE + NW + NE));
		}
	}

	/** The ground under any point, map cm. */
	double OilGroundAt(const colony::Map& Map, double XCm, double YCm)
	{
		const double GX = XCm * 0.01;
		const double GY = YCm * 0.01;
		const int32 X = FMath::FloorToInt32(GX);
		const int32 Y = FMath::FloorToInt32(GY);
		return FMath::BiLerp(OilCorner(Map, X, Y, 0), OilCorner(Map, X + 1, Y, 0), OilCorner(Map, X, Y + 1, 0), OilCorner(Map, X + 1, Y + 1, 0), GX - X, GY - Y);
	}

	/** Lays a piece made along +X, LengthCm long, from one point to another: leaning and stretched to fit. bMiddle: its origin is
	 *  in its middle, else at its start. */
	FTransform OilBetween(const FVector& From, const FVector& To, double LengthCm, bool bMiddle)
	{
		const FVector Way = To - From;
		const double Length = FMath::Max(Way.Size(), 1.0);
		return FTransform(FRotationMatrix::MakeFromXZ(Way / Length, FVector::UpVector).ToQuat(), bMiddle ? (From + To) * 0.5 : From,
			FVector(Length / LengthCm, 1.0, 1.0));
	}

	/** A fluid's drops: linear colour. */
	FLinearColor OilColorOf(colony::Fluid Fluid)
	{
		switch (Fluid)
		{
			case colony::Fluid::Crude: return FLinearColor(0.010f, 0.008f, 0.006f);
			case colony::Fluid::Fuel: return FLinearColor(0.16f, 0.12f, 0.05f);
			case colony::Fluid::Gas: return FLinearColor(0.62f, 0.64f, 0.62f);
			default: return FLinearColor(0.42f, 0.50f, 0.52f);
		}
	}
}

void UOilSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
}

void UOilSubsystem::Deinitialize()
{
	Reset();
	Super::Deinitialize();
}

bool UOilSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UOilSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOilSubsystem, STATGROUP_Tickables);
}

void UOilSubsystem::Reset()
{
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Pieces.Reset();
	Pools.Reset();
	DropInstances = nullptr;
	PuffInstances = nullptr;
	BuiltSim = nullptr;
	BuiltGeneration = -1;
	Roles.Reset();
	Pipes.Reset();
	PipeAt.Reset();
	Machines.Reset();
	PipeSignature = 0;
	ScanWait = 0.0f;
	Laid.Reset();
	Wheels.Reset();
	WheelTurns.Reset();
	TarSignature = 0;
	Bubbles.Reset();
	Owed.Reset();
	Drops.Reset();
	Puffs.Reset();
	Flames.Reset();
	Stats = FOilStats();
}

UInstancedStaticMeshComponent* UOilSubsystem::NewInstances(UStaticMesh* Mesh, UMaterialInterface* Material, int32 CustomFloats, bool bShadow)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
	Component->SetStaticMesh(Mesh);
	if (Material)
	{
		Component->SetMaterial(0, Material);
	}
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bShadow);
	Component->bReceivesDecals = bShadow;
	Component->SetNumCustomDataFloats(CustomFloats);
	Component->SetupAttachment(Holder->GetRootComponent());
	Component->RegisterComponent();
	return Component;
}

bool UOilSubsystem::Begin()
{
	USimSubsystem* Source = Bridge.Get();
	UWorld* World = GetWorld();
	if (!Source || !Source->GetSim() || !World)
	{
		return false;
	}
	Reset();
	BuiltSim = Source->GetSim();
	BuiltGeneration = Source->GetSimGeneration();
	BuiltOrigin = Source->GetWorldOrigin();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), BuiltOrigin, FRotator::ZeroRotator, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("OilRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(BuiltOrigin);
#if WITH_EDITOR
	Holder->SetActorLabel(TEXT("OilWorks"));
#endif
	const colony::DefDatabase& Defs = BuiltSim->defs();
	const TPair<const char*, colony::OilRole> Known[] = {
		{"Pipe", colony::OilRole::Pipe}, {"Valve", colony::OilRole::Valve}, {"Buried", colony::OilRole::Buried}, {"Post", colony::OilRole::Post},
		{"PumpJack", colony::OilRole::PumpJack}, {"WaterPump", colony::OilRole::WaterPump}, {"Refinery", colony::OilRole::Refinery},
		{"PowerPlant", colony::OilRole::PowerPlant}, {"Tank", colony::OilRole::Tank}, {"FuelPump", colony::OilRole::FuelPump}};
	for (const colony::DefId Id : Defs.idsOfKind("Things"))
	{
		const std::string Role = Defs.get(Id).text("oil.role");
		for (const TPair<const char*, colony::OilRole>& Pair : Known)
		{
			if (Role == Pair.Key)
			{
				if (Roles.Num() <= static_cast<int32>(Id.value))
				{
					Roles.SetNumZeroed(static_cast<int32>(Id.value) + 1);
				}
				Roles[static_cast<int32>(Id.value)] = static_cast<uint8>(Pair.Value);
			}
		}
	}
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, OilSpherePath);
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, OilPlanePath);
	UMaterialInterface* DropMat = LoadObject<UMaterialInterface>(nullptr, OilDropPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* PuffMat = LoadObject<UMaterialInterface>(nullptr, OilPuffPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Sphere && DropMat)
	{
		DropInstances = NewInstances(Sphere, DropMat, 4, false);
	}
	if (Plane && PuffMat)
	{
		PuffInstances = NewInstances(Plane, PuffMat, 4, false);
	}
	return true;
}

UStaticMesh* UOilSubsystem::PieceMesh(const FString& Name)
{
	// The wheel is a moving part of the valve's model: its own mesh, in the frame of the whole valve.
	const FString Path = Name == TEXT("OI_P_Valve_Wheel")
		? FString(TEXT("/Game/Rim3D/Generated/Buildings/OI_P_Valve/OI_P_Valve_Wheel_Game.OI_P_Valve_Wheel_Game"))
		: FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh && !Missing.Contains(Name))
	{
		Missing.Add(Name);
		UE_LOG(LogOil, Warning, TEXT("%s is not made (the codex-art step makes it); that part of the pipes isn't drawn"), *Path);
	}
	return Mesh;
}

void UOilSubsystem::Piece(const TCHAR* Name, const FTransform& At)
{
	Laid.FindOrAdd(Name).Add(At);
}

void UOilSubsystem::Scan(const colony::Snapshot& Current)
{
	Pipes.Reset();
	TMap<uint32, float> Dues;
	for (const FMachine& Machine : Machines)
	{
		Dues.Add(Machine.Id, Machine.Due);
	}
	Machines.Reset();
	uint64 Signature = 1;
	for (const colony::ThingView& View : Current.things)
	{
		const int32 Def = static_cast<int32>(View.def.value);
		if (!Roles.IsValidIndex(Def) || Roles[Def] == 0 || View.category != colony::ThingCategory::Building || View.stage != colony::ConstructionStage::Built)
		{
			continue;
		}
		const colony::OilRole Role = static_cast<colony::OilRole>(Roles[Def]);
		if (Role == colony::OilRole::Pipe || Role == colony::OilRole::Valve || Role == colony::OilRole::Buried || Role == colony::OilRole::Post)
		{
			FPipe Pipe;
			Pipe.Id = static_cast<uint32>(entt::to_integral(View.id));
			Pipe.Role = Roles[Def];
			Pipe.Rotation = static_cast<uint8>(View.rotation);
			Pipe.Arms = View.pipeArms;
			Pipe.Span = View.pipeSpan;
			Pipe.bShut = View.valveShut;
			Pipe.X = FMath::FloorToInt32(View.x);
			Pipe.Y = FMath::FloorToInt32(View.y);
			Pipe.Level = View.level;
			Signature = OilMix(Signature, static_cast<uint64>(Pipe.Id) << 32 | static_cast<uint64>(Pipe.Arms) << 16 | static_cast<uint64>(Pipe.Span) << 8 | Pipe.Rotation);
			Signature = OilMix(Signature, static_cast<uint64>(static_cast<uint32>(FMath::RoundToInt32(View.z * 100.0f))));
			Pipes.Add(Pipe);
		}
		else if (Role != colony::OilRole::Tank && Role != colony::OilRole::FuelPump)
		{
			FMachine Machine;
			Machine.Id = static_cast<uint32>(entt::to_integral(View.id));
			Machine.Role = Roles[Def];
			Machine.Rotation = static_cast<uint8>(View.rotation);
			Machine.Flow = View.oilFlow;
			Machine.Flare = View.oilFlare;
			Machine.At = FVector(View.x * 100.0, View.y * 100.0, View.z * 100.0);
			Machine.Due = Dues.FindRef(Machine.Id);
			Machines.Add(Machine);
		}
	}
	if (Signature != PipeSignature)
	{
		PipeSignature = Signature;
		BuildPipes(BuiltSim->map());
	}
}

void UOilSubsystem::BuildPipes(const colony::Map& Map)
{
	PipeAt.Reset();
	for (int32 I = 0; I < Pipes.Num(); ++I)
	{
		PipeAt.Add(FIntVector(Pipes[I].X, Pipes[I].Y, Pipes[I].Level), I);
	}
	Laid.Reset();
	Wheels.Reset();
	const FVector Raise(0.0, 0.0, OilRaisedCm);
	for (const FPipe& Pipe : Pipes)
	{
		const colony::OilRole Role = static_cast<colony::OilRole>(Pipe.Role);
		const FVector Middle = OilSpot(Map, Pipe.X, Pipe.Y, Pipe.Level);
		const uint8 Arms = Pipe.Arms & 15;
		const uint64 Hash = OilMix(static_cast<uint64>(static_cast<uint32>(Pipe.X)), static_cast<uint64>(static_cast<uint32>(Pipe.Y)));
		const auto Side = [&](int32 S) { return OilSpot(Map, Pipe.X, Pipe.Y, Pipe.Level, S); };
		const auto Arm = [&](int32 S, const TCHAR* Name = TEXT("OI_P_Arm")) { Piece(Name, OilBetween(Middle, Side(S), 50.0, false)); };

		if (Role == colony::OilRole::Buried)
		{
			// It comes in from behind and dives under its front.
			Piece(TEXT("OI_P_Mouth"), FTransform(FRotator(0.0, OilYawOf(Pipe.Rotation), 0.0), Middle));
			continue;
		}
		if (Role == colony::OilRole::Post)
		{
			const bool bEast = OilRunsEast(Pipe.Rotation);
			Piece(TEXT("OI_P_Post"), FTransform(FRotator(0.0, bEast ? 90.0 : 0.0, 0.0), Middle));
			const FVector Top = Middle + Raise;
			const int32 Ahead = bEast ? 1 : 0;  // a span runs north or east
			if (Pipe.Span > 0)
			{
				const FVector Far = OilSpot(Map, Pipe.X + OilSideX[Ahead] * Pipe.Span, Pipe.Y + OilSideY[Ahead] * Pipe.Span, Pipe.Level) + Raise;
				for (int32 K = 0; K < Pipe.Span; ++K)
				{
					const FVector From = FMath::Lerp(Top, Far, static_cast<double>(K) / Pipe.Span);
					const FVector To = FMath::Lerp(Top, Far, static_cast<double>(K + 1) / Pipe.Span);
					Piece(K == Pipe.Span / 2 && Pipe.Span > 2 ? TEXT("OI_P_Flange") : TEXT("OI_P_Straight"), OilBetween(From, To, 100.0, true));
				}
			}
			bool bDown = false;
			for (int32 S = 0; S < 4; ++S)
			{
				if ((Arms & (1 << S)) == 0)
				{
					continue;
				}
				const int32* Next = PipeAt.Find(FIntVector(Pipe.X + OilSideX[S], Pipe.Y + OilSideY[S], Pipe.Level));
				if (Next && static_cast<colony::OilRole>(Pipes[*Next].Role) == colony::OilRole::Post)
				{
					// Two supports side by side: the pipe runs straight on up there. Drawn once, by the one south or west.
					if (S < 2 && !(Pipe.Span > 0 && S == Ahead))
					{
						Piece(TEXT("OI_P_Straight"), OilBetween(Top, OilSpot(Map, Pipe.X + OilSideX[S], Pipe.Y + OilSideY[S], Pipe.Level) + Raise, 100.0, true));
					}
					continue;
				}
				bDown = true;
				Arm(S);
			}
			if (bDown)
			{
				Piece(TEXT("OI_P_Riser"), FTransform(Middle));
				Piece(TEXT("OI_P_Hub"), FTransform(Middle));
				Piece(TEXT("OI_P_HubTop"), FTransform(Top));
			}
			continue;
		}

		const int32 Count = FMath::CountBits(static_cast<uint64>(Arms));
		const bool bNorthSouth = (Arms & 5) != 0 && ((Arms & 10) == 0 || (Arms & 5) == 5);
		if (Role == colony::OilRole::Valve)
		{
			// Its open pipe runs along the line it is in; one that joins nothing there is a mouth.
			const bool bAlongY = Count == 0 ? !OilRunsEast(Pipe.Rotation) : bNorthSouth;
			const FTransform At = OilBetween(Side(bAlongY ? 2 : 3), Side(bAlongY ? 0 : 1), 100.0, true);
			Piece(TEXT("OI_P_Valve"), At);
			for (int32 S = 0; S < 4; ++S)
			{
				if ((Arms & (1 << S)) != 0 && (S % 2 == 0) != bAlongY)
				{
					Arm(S);
				}
			}
			FWheel Wheel;
			Wheel.Id = Pipe.Id;
			Wheel.Rest = FTransform(At.GetRotation(), At.GetLocation());
			Wheel.Turn = WheelTurns.FindOrAdd(Pipe.Id, Pipe.bShut ? 0.0f : 540.0f);
			Piece(TEXT("OI_P_Valve_Wheel"), FTransform(FRotator(0.0, Wheel.Turn, 0.0)) * Wheel.Rest);
			Wheels.Add(Wheel);
			continue;
		}
		if (Count == 2 && (Arms == 5 || Arms == 10))
		{
			// A straight run: a cradle every third metre, a bolted joint every sixth. It lies from side to side, so it never gaps.
			const int32 Along = Arms == 5 ? Pipe.Y : Pipe.X;
			const int32 Beat = ((Along % 6) + 6) % 6;
			const int32 A = Arms == 5 ? 2 : 3;
			const int32 B = Arms == 5 ? 0 : 1;
			const bool bFlip = (Hash & 1) != 0;
			Piece(Beat % 3 == 0 ? TEXT("OI_P_Cradle") : Beat == 1 ? TEXT("OI_P_Flange") : TEXT("OI_P_Straight"),
				OilBetween(Side(bFlip ? B : A), Side(bFlip ? A : B), 100.0, true));
			continue;
		}
		if (Count == 2)
		{
			// A bend: one swept elbow on even ground. It joins +X and +Y as made.
			const int32 Low = Arms == 9 ? 3 : Arms == 3 ? 0 : Arms == 6 ? 1 : 2;  // the side whose next one round is the other
			const FVector P = Side(Low);
			const FVector Q = Side((Low + 1) % 4);
			if (FMath::Abs(P.Z - Middle.Z) < OilFlatCm && FMath::Abs(Q.Z - Middle.Z) < OilFlatCm)
			{
				static constexpr double Yaws[4] = {0.0, -90.0, 180.0, 90.0};  // north and east, east and south, south and west, west and north
				Piece(TEXT("OI_P_Elbow"), FTransform(FRotator(0.0, Yaws[Low], 0.0), Middle));
				continue;
			}
		}
		if (Count == 0)
		{
			const bool bEast = OilRunsEast(Pipe.Rotation);
			Piece(TEXT("OI_P_Cradle"), OilBetween(Side(bEast ? 3 : 2), Side(bEast ? 1 : 0), 100.0, true));
			continue;
		}
		if (Count == 1)
		{
			for (int32 S = 0; S < 4; ++S)
			{
				if ((Arms & (1 << S)) != 0)
				{
					FTransform Lid = OilBetween(Middle, Side(S), 50.0, false);
					Piece(TEXT("OI_P_Arm"), Lid);
					Lid.SetScale3D(FVector::OneVector);
					Piece(TEXT("OI_P_Cap"), Lid);
				}
			}
			continue;
		}
		Piece(TEXT("OI_P_Hub"), FTransform(FRotator(0.0, static_cast<double>(Hash % 4) * 90.0, 0.0), Middle));
		for (int32 S = 0; S < 4; ++S)
		{
			if ((Arms & (1 << S)) != 0)
			{
				Arm(S);
			}
		}
	}

	// Hand the lists over; a piece no longer used is emptied.
	Stats.Pipes = Pipes.Num();
	Stats.Pieces = 0;
	Stats.MissingMeshes = 0;
	for (TPair<FString, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Pieces)
	{
		if (Pair.Value && Pair.Key != TEXT("OI_TarBubble") && Pair.Key != TEXT("OI_TarLumps"))
		{
			Pair.Value->ClearInstances();
		}
	}
	for (const TPair<FString, TArray<FTransform>>& Pair : Laid)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Component = Pieces.FindOrAdd(Pair.Key);
		if (!Component)
		{
			if (UStaticMesh* Mesh = PieceMesh(Pair.Key))
			{
				Component = NewInstances(Mesh, nullptr, 0, true);
			}
		}
		if (!Component)
		{
			Stats.MissingMeshes += Pair.Value.Num();
			continue;
		}
		Component->AddInstances(Pair.Value, false, false);
		Stats.Pieces += Pair.Value.Num();
	}
	Laid.Reset();
	TSet<uint32> Alive;
	for (const FWheel& Wheel : Wheels)
	{
		Alive.Add(Wheel.Id);
	}
	for (auto It = WheelTurns.CreateIterator(); It; ++It)
	{
		if (!Alive.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

void UOilSubsystem::TurnWheels(float Delta)
{
	if (Wheels.IsEmpty() || Delta <= 0.0f)
	{
		return;
	}
	const TObjectPtr<UInstancedStaticMeshComponent>* Component = Pieces.Find(TEXT("OI_P_Valve_Wheel"));
	if (!Component || !*Component)
	{
		return;
	}
	bool bMoved = false;
	int32 Index = 0;
	for (const FPipe& Pipe : Pipes)
	{
		if (static_cast<colony::OilRole>(Pipe.Role) != colony::OilRole::Valve || !Wheels.IsValidIndex(Index))
		{
			continue;
		}
		FWheel& Wheel = Wheels[Index];
		const float Want = Pipe.bShut ? 0.0f : 540.0f;
		if (Wheel.Id == Pipe.Id && Wheel.Turn != Want)
		{
			Wheel.Turn = FMath::FInterpConstantTo(Wheel.Turn, Want, Delta, 360.0f);
			WheelTurns.Add(Wheel.Id, Wheel.Turn);
			(*Component)->UpdateInstanceTransform(Index, FTransform(FRotator(0.0, Wheel.Turn, 0.0)) * Wheel.Rest, false, false, true);
			bMoved = true;
		}
		++Index;
	}
	if (bMoved)
	{
		(*Component)->MarkRenderStateDirty();
	}
}

void UOilSubsystem::BuildPool(const colony::Map& Map, const colony::TarPatch& Patch, int32 Index)
{
	UMaterialInterface* Tar = LoadObject<UMaterialInterface>(nullptr, OilTarPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Crust = LoadObject<UMaterialInterface>(nullptr, OilCrustPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Tar || !Crust)
	{
		UE_LOG(LogOil, Warning, TEXT("The tar's materials are not made (the codex-art step makes them); the pools are not drawn"));
		return;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->RegisterComponent();
	Pools.Add(Mesh);

	// Each ring: how far out (a share of the outline) and how high over the ground, cm. The pool lies a little under its rim,
	// swells where gas pushes up, and the crust breaks off into the soil.
	const auto Lay = [&](int32 Section, TArrayView<const FVector2D> Rings, UMaterialInterface* Material, float Rough, float Repeat)
	{
		TArray<FVector> Points;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FLinearColor> Colors;
		TArray<FProcMeshTangent> Tangents;
		TArray<int32> Triangles;
		const int32 Around = static_cast<int32>(OilRingParts);
		for (int32 R = 0; R < Rings.Num(); ++R)
		{
			for (int32 A = 0; A < Around; ++A)
			{
				const float Angle = 2.0f * PI * static_cast<float>(A) / static_cast<float>(Around);
				const uint64 H = OilMix(Patch.seed + static_cast<uint64>(Section), static_cast<uint64>(R * 1000 + A));
				const float Noise = static_cast<float>(H & 0xFFFF) / 65535.0f - 0.5f;
				const float Out = colony::tarEdge(Patch, Angle) * static_cast<float>(Rings[R].X) * (1.0f + Rough * 0.05f * Noise) * 100.0f;
				const double X = Patch.x * 100.0 + FMath::Cos(Angle) * Out;
				const double Y = Patch.y * 100.0 + FMath::Sin(Angle) * Out;
				Points.Add(FVector(X, Y, OilGroundAt(Map, X, Y) + Rings[R].Y + Rough * Noise * 3.0));
				UVs.Add(FVector2D(X, Y) * (0.01 / Repeat));
				Colors.Add(FLinearColor::White);
				Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
			}
		}
		for (int32 R = 0; R + 1 < Rings.Num(); ++R)
		{
			for (int32 A = 0; A < Around; ++A)
			{
				const int32 I = R * Around + A;
				const int32 INext = R * Around + (A + 1) % Around;
				const int32 J = I + Around;
				const int32 JNext = INext + Around;
				Triangles.Append({I, INext, J, INext, JNext, J});  // seen from above
			}
		}
		Normals.Init(FVector::ZeroVector, Points.Num());
		for (int32 T = 0; T < Triangles.Num(); T += 3)
		{
			const FVector N = FVector::CrossProduct(Points[Triangles[T + 2]] - Points[Triangles[T]], Points[Triangles[T + 1]] - Points[Triangles[T]]);
			for (int32 K = 0; K < 3; ++K)
			{
				Normals[Triangles[T + K]] += N;
			}
		}
		for (FVector& N : Normals)
		{
			N = N.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		}
		Mesh->CreateMeshSection_LinearColor(Section, Points, Triangles, Normals, UVs, Colors, Tangents, false);
		Mesh->SetMaterial(Section, Material);
	};
	const FVector2D PoolRings[] = {{0.002, 4.5}, {0.2, 4.0}, {0.42, 3.4}, {0.62, 3.0}, {0.8, 2.6}, {0.93, 2.6}};
	const FVector2D RimRings[] = {{0.86, 1.4}, {0.92, 4.2}, {0.98, 7.0}, {1.05, 7.6}, {1.13, 5.0}, {1.22, 1.6}, {1.33, -5.0}};
	Lay(0, PoolRings, Tar, 0.12f, 2.0f);
	Lay(1, RimRings, Crust, 1.0f, 2.0f);

	// Where gas comes up, and what has stuck at the rim.
	FRandomStream Seeds(static_cast<int32>(Patch.seed));
	for (int32 I = 0; I < 7; ++I)
	{
		const float Angle = Seeds.FRandRange(0.0f, 2.0f * PI);
		const float Out = colony::tarEdge(Patch, Angle) * 0.8f * FMath::Sqrt(Seeds.FRand()) * 100.0f;
		const double X = Patch.x * 100.0 + FMath::Cos(Angle) * Out;
		const double Y = Patch.y * 100.0 + FMath::Sin(Angle) * Out;
		FBubble Bubble;
		Bubble.At = FVector(X, Y, OilGroundAt(Map, X, Y) + 2.8);
		Bubble.Period = Seeds.FRandRange(4.0f, 11.0f);
		Bubble.Phase = Seeds.FRand();
		Bubble.Size = Seeds.FRandRange(0.5f, 1.5f);
		Bubbles.Add(Bubble);
	}
	for (int32 I = 0; I < 6; ++I)
	{
		const float Angle = 2.0f * PI * (static_cast<float>(I) + Seeds.FRandRange(-0.35f, 0.35f)) / 6.0f;
		const float Out = colony::tarEdge(Patch, Angle) * Seeds.FRandRange(0.96f, 1.16f) * 100.0f;
		const double X = Patch.x * 100.0 + FMath::Cos(Angle) * Out;
		const double Y = Patch.y * 100.0 + FMath::Sin(Angle) * Out;
		Laid.FindOrAdd(TEXT("OI_TarLumps")).Add(FTransform(FRotator(0.0, Seeds.FRandRange(0.0f, 360.0f), 0.0), FVector(X, Y, OilGroundAt(Map, X, Y) + 2.0),
			FVector(Seeds.FRandRange(0.7f, 1.25f))));
	}
	UE_LOG(LogOil, Verbose, TEXT("Tar pool %d at %.1f, %.1f"), Index, Patch.x, Patch.y);
}

void UOilSubsystem::BuildTar(const colony::Snapshot& Current)
{
	uint64 Signature = 1;
	const colony::Map& Map = BuiltSim->map();
	for (const colony::TarPatch& Patch : Current.tar)
	{
		// Its ground too: earthworks beside it move its rim.
		Signature = OilMix(Signature, static_cast<uint64>(Patch.seed) ^ static_cast<uint64>(FMath::RoundToInt64(OilGroundAt(Map, Patch.x * 100.0, Patch.y * 100.0))));
	}
	if (Signature == TarSignature)
	{
		return;
	}
	TarSignature = Signature;
	for (UProceduralMeshComponent* Pool : Pools)
	{
		if (Pool)
		{
			Pool->DestroyComponent();
		}
	}
	Pools.Reset();
	Bubbles.Reset();
	Laid.Reset();
	for (int32 I = 0; I < static_cast<int32>(Current.tar.size()); ++I)
	{
		BuildPool(Map, Current.tar[static_cast<size_t>(I)], I);
	}
	Stats.Patches = Pools.Num();
	Stats.Bubbles = Bubbles.Num();
	TArray<FTransform> Hidden;
	for (const FBubble& Bubble : Bubbles)
	{
		Hidden.Add(FTransform(FQuat::Identity, Bubble.At, FVector(0.001)));
	}
	Laid.Add(TEXT("OI_TarBubble"), MoveTemp(Hidden));
	Laid.FindOrAdd(TEXT("OI_TarLumps"));
	for (const TPair<FString, TArray<FTransform>>& Pair : Laid)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Component = Pieces.FindOrAdd(Pair.Key);
		if (!Component && !Pair.Value.IsEmpty())
		{
			if (UStaticMesh* Mesh = PieceMesh(Pair.Key))
			{
				Component = NewInstances(Mesh, nullptr, 0, Pair.Key == TEXT("OI_TarLumps"));
			}
		}
		if (Component)
		{
			Component->ClearInstances();
			Component->AddInstances(Pair.Value, false, false);
		}
	}
	Laid.Reset();
}

void UOilSubsystem::MoveBubbles(const FVector& Camera)
{
	const TObjectPtr<UInstancedStaticMeshComponent>* Component = Pieces.Find(TEXT("OI_TarBubble"));
	if (Bubbles.IsEmpty() || !Component || !*Component || FVector::DistSquared(Bubbles[0].At, Camera) > FMath::Square(OilBubbleSeenM * 100.0))
	{
		return;
	}
	for (int32 I = 0; I < Bubbles.Num(); ++I)
	{
		// It swells out of the tar for a third of its time, trembles, bursts, and the tar closes over it.
		const FBubble& Bubble = Bubbles[I];
		const float Share = FMath::Frac(Clock / Bubble.Period + Bubble.Phase);
		float Size = 0.0f;
		float Flat = 1.0f;
		if (Share < 0.38f)
		{
			const float T = Share / 0.38f;
			Size = FMath::InterpEaseOut(0.05f, 1.0f, T, 2.0f) * (1.0f + 0.03f * FMath::Sin(Clock * 9.0f) * T);
			Flat = FMath::Lerp(0.35f, 1.0f, T);
		}
		else if (Share < 0.42f)
		{
			const float T = (Share - 0.38f) / 0.04f;
			Size = 1.0f + 0.35f * T;
			Flat = FMath::Max(0.02f, 1.0f - T);
		}
		(*Component)->UpdateInstanceTransform(I, FTransform(FQuat::Identity, Bubble.At, FVector(Size, Size, Size * Flat) * Bubble.Size + FVector(0.001)), false,
			I + 1 == Bubbles.Num(), true);
	}
}

void UOilSubsystem::Pour(const colony::Map& Map, const colony::Snapshot& Current, float Delta, const FVector& Camera)
{
	Stats.Leaks = 0;
	for (const colony::OilLeak& Leak : Current.oilLeaks)
	{
		if (Leak.strength <= 0.02f && !Leak.burning)
		{
			continue;
		}
		++Stats.Leaks;
		const FVector Middle = OilSpot(Map, Leak.cell.x, Leak.cell.y, Leak.cell.level);
		// Where it comes out and which way: out of every stump that was joined to the break, or out of an open valve's free end.
		TArray<TPair<FVector, FVector>, TInlineAllocator<4>> Jets;
		if (Leak.outlet)
		{
			const int32* At = PipeAt.Find(FIntVector(Leak.cell.x, Leak.cell.y, Leak.cell.level));
			const uint8 Arms = At ? Pipes[*At].Arms & 15 : 0;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 Back = (S + 2) % 4;
				if ((Arms & (1 << Back)) != 0 && (Arms & (1 << S)) == 0)
				{
					Jets.Emplace(OilSpot(Map, Leak.cell.x, Leak.cell.y, Leak.cell.level, S) + FVector(0.0, 0.0, OilPipeCm), FVector(OilSideX[S], OilSideY[S], 0.02));
				}
			}
		}
		else
		{
			for (const colony::CellPos& From : Leak.from)
			{
				const int32* At = PipeAt.Find(FIntVector(From.x, From.y, From.level));
				const FVector2D Way = FVector2D(Leak.cell.x - From.x, Leak.cell.y - From.y).GetSafeNormal();
				const int32 Step = FMath::Max(FMath::Abs(Leak.cell.x - From.x), FMath::Abs(Leak.cell.y - From.y));
				if (!At || Way.IsZero())
				{
					continue;
				}
				const colony::OilRole Role = static_cast<colony::OilRole>(Pipes[*At].Role);
				FVector Mouth = OilSpot(Map, From.x, From.y, From.level) + FVector(Way.X * 50.0, Way.Y * 50.0, OilPipeCm);
				if (Role == colony::OilRole::Post)
				{
					Mouth.Z += OilRaisedCm;
				}
				else if (Role == colony::OilRole::Buried && Step > 1)
				{
					Jets.Emplace(Middle + FVector(0.0, 0.0, 5.0), FVector(0.1, 0.0, 1.0));  // its other end is torn: it wells up there
					continue;
				}
				Jets.Emplace(Mouth, FVector(Way.X, Way.Y, 0.22));
			}
		}
		if (Jets.IsEmpty())
		{
			Jets.Emplace(Middle + FVector(0.0, 0.0, 12.0), FVector(0.15, 0.1, 1.0));
		}
		const bool bGas = Leak.fluid == colony::Fluid::Gas;
		if (Leak.burning)
		{
			for (const TPair<FVector, FVector>& Jet : Jets)
			{
				FOilFlame Flame;
				Flame.Position = BuiltOrigin + Jet.Key + Jet.Value * (bGas ? 45.0 : 70.0) - FVector(0.0, 0.0, bGas ? 0.0 : 22.0);
				Flame.Size = FMath::Clamp(0.55f + 0.95f * Leak.strength, 0.5f, 1.6f);
				Flame.Scale = bGas ? 1.1f : 1.35f;
				Flame.SpreadCm = bGas ? 22.0f : 48.0f;
				Flame.bSmoke = !bGas;
				Flames.Add(Flame);
			}
		}
		if (Delta <= 0.0f || FVector::DistSquared(Middle, Camera) > FMath::Square(OilSeenM * 100.0))
		{
			continue;
		}
		const int64 Key = static_cast<int64>(Leak.cell.level) << 48 | static_cast<int64>(Leak.cell.y) << 24 | static_cast<int64>(Leak.cell.x);
		float& Due = Owed.FindOrAdd(Key);
		Due = FMath::Min(Due + Delta * (bGas ? 26.0f : 150.0f) * FMath::Clamp(Leak.strength, 0.1f, 1.0f), 40.0f);
		const FLinearColor Color = OilColorOf(Leak.fluid);
		while (Due >= 1.0f)
		{
			Due -= 1.0f;
			const TPair<FVector, FVector>& Jet = Jets[Random.RandHelper(Jets.Num())];
			const FVector Way = Jet.Value.GetSafeNormal();
			const float Throw = (bGas ? 760.0f : Leak.outlet ? 260.0f : 420.0f) * (0.35f + 0.65f * Leak.strength);
			if (bGas)
			{
				if (!Leak.burning && Puffs.Num() < OilMostPuffs)
				{
					FPuff Puff;
					Puff.Position = Jet.Key + Way * Random.FRandRange(0.0f, 12.0f);
					Puff.Velocity = FMath::VRandCone(Way, FMath::DegreesToRadians(8.0f)) * Throw * Random.FRandRange(0.7f, 1.1f);
					Puff.Color = Color;
					Puff.Radius = Random.FRandRange(7.0f, 12.0f);
					Puff.Grow = Random.FRandRange(6.0f, 11.0f);
					Puff.Opacity = Random.FRandRange(0.10f, 0.2f);
					Puff.Life = Random.FRandRange(0.8f, 1.6f);
					Puffs.Add(Puff);
				}
				continue;
			}
			if (Drops.Num() < OilMostDrops)
			{
				// A solid jet: most of it thick and close together, some torn off round it.
				const bool bLoose = Random.FRand() < 0.3f;
				FDrop Drop;
				Drop.Position = Jet.Key + FMath::VRand() * Random.FRandRange(0.0f, 8.0f);
				Drop.Velocity = FMath::VRandCone(Way, FMath::DegreesToRadians(bLoose ? 16.0f : 4.0f)) * Throw * Random.FRandRange(0.85f, 1.08f);
				Drop.Color = Color * Random.FRandRange(0.8f, 1.2f);
				Drop.Color.A = Leak.fluid == colony::Fluid::Water ? 0.75f : 1.0f;
				Drop.Radius = bLoose ? Random.FRandRange(0.6f, 1.6f) : Random.FRandRange(2.6f, 5.2f);
				Drop.FloorZ = static_cast<float>(OilGroundAt(Map, Drop.Position.X + Way.X * 60.0, Drop.Position.Y + Way.Y * 60.0)) + Leak.cell.level * colony::Map::kLevelHeightM * 100.0f;
				Drop.Life = 3.0f;
				Drops.Add(Drop);
			}
			if (Leak.fluid != colony::Fluid::Crude && Puffs.Num() < OilMostPuffs && Random.FRand() < 0.1f)
			{
				FPuff Puff;
				Puff.Position = Jet.Key + Way * Random.FRandRange(20.0f, 90.0f);
				Puff.Velocity = Way * Throw * 0.35f + FVector(0.0, 0.0, 25.0);
				Puff.Color = Color * 1.4f;
				Puff.Radius = Random.FRandRange(10.0f, 20.0f);
				Puff.Grow = 2.8f;
				Puff.Opacity = 0.16f;
				Puff.Life = Random.FRandRange(0.4f, 0.8f);
				Puffs.Add(Puff);
			}
		}
	}
	if (Current.oilLeaks.empty())
	{
		Owed.Reset();
	}
}

void UOilSubsystem::Vapour(float Delta, const FVector& Camera)
{
	for (FMachine& Machine : Machines)
	{
		const colony::OilRole Role = static_cast<colony::OilRole>(Machine.Role);
		const FQuat Turned = FRotator(0.0, OilYawOf(Machine.Rotation), 0.0).Quaternion();
		// Where the models' flare and stacks end (tools/oil/refinery.py, machines.py; Blender's y turned over), cm.
		if (Role == colony::OilRole::Refinery && Machine.Flare > 0.02f)
		{
			FOilFlame Flame;
			Flame.Position = BuiltOrigin + Machine.At + Turned.RotateVector(FVector(395.0, -295.0, 1062.0));
			Flame.Size = 0.45f + 0.85f * Machine.Flare;
			Flame.Scale = 1.25f;
			Flame.SpreadCm = 9.0f;
			Flame.bSmoke = Machine.Flare > 0.5f;
			Flames.Add(Flame);
		}
		const bool bPlant = Role == colony::OilRole::PowerPlant;
		if (Delta <= 0.0f || (Role != colony::OilRole::Refinery && !bPlant) || Machine.Flow < 0.05f || Puffs.Num() >= OilMostPuffs
			|| FVector::DistSquared(Machine.At, Camera) > FMath::Square(OilSeenM * 100.0))
		{
			continue;
		}
		Machine.Due += Delta * 5.0f * Machine.Flow;
		while (Machine.Due >= 1.0f)
		{
			Machine.Due -= 1.0f;
			FPuff Puff;
			Puff.Position = Machine.At + Turned.RotateVector(bPlant ? FVector(0.0, 35.0, 565.0) : FVector(255.0, -175.0, 778.0)) + FMath::VRand() * 14.0;
			Puff.Velocity = FVector(Random.FRandRange(6.0f, 30.0f), Random.FRandRange(-8.0f, 18.0f), Random.FRandRange(120.0f, 190.0f));
			Puff.Color = FLinearColor(0.42f, 0.42f, 0.42f);
			Puff.Radius = Random.FRandRange(22.0f, 34.0f);
			Puff.Grow = Random.FRandRange(4.0f, 7.0f);
			Puff.Opacity = Random.FRandRange(0.05f, 0.1f);
			Puff.Life = Random.FRandRange(2.6f, 4.5f);
			Puffs.Add(Puff);
		}
	}
}

void UOilSubsystem::MoveBits(float Delta)
{
	for (int32 I = Drops.Num() - 1; I >= 0; --I)
	{
		FDrop& Drop = Drops[I];
		Drop.Age += Delta;
		Drop.Velocity.Z -= OilGravity * Delta;
		Drop.Position += Drop.Velocity * Delta;
		if (Drop.Age > Drop.Life || Drop.Position.Z < Drop.FloorZ)
		{
			Drops.RemoveAtSwap(I, EAllowShrinking::No);
		}
	}
	for (int32 I = Puffs.Num() - 1; I >= 0; --I)
	{
		FPuff& Puff = Puffs[I];
		Puff.Age += Delta;
		Puff.Position += Puff.Velocity * Delta;
		Puff.Velocity *= FMath::Exp(-1.6f * Delta);
		if (Puff.Age >= Puff.Life)
		{
			Puffs.RemoveAtSwap(I, EAllowShrinking::No);
		}
	}
	Stats.Drops = Drops.Num();
	Stats.Puffs = Puffs.Num();
}

void UOilSubsystem::DrawBits(const FVector& Camera)
{
	const auto Push = [](UInstancedStaticMeshComponent* Component, const TArray<FTransform>& Transforms, const TArray<FLinearColor>& Colors)
	{
		if (!Component || (Transforms.IsEmpty() && Component->GetInstanceCount() == 0))
		{
			return;
		}
		if (Component->GetInstanceCount() != Transforms.Num())
		{
			Component->ClearInstances();
			if (!Transforms.IsEmpty())
			{
				Component->AddInstances(Transforms, false, false);
			}
		}
		else
		{
			Component->BatchUpdateInstancesTransforms(0, Transforms, false, false, true);
		}
		for (int32 I = 0; I < Colors.Num(); ++I)
		{
			const float Data[4] = {Colors[I].R, Colors[I].G, Colors[I].B, Colors[I].A};
			Component->SetCustomData(I, TArrayView<const float>(Data, 4), false);
		}
		Component->MarkRenderStateDirty();
	};
	TArray<FTransform> Transforms;
	TArray<FLinearColor> Colors;
	Transforms.Reserve(Drops.Num());
	Colors.Reserve(Drops.Num());
	for (const FDrop& Drop : Drops)
	{
		// The engine sphere is 100 cm across; a drop is stretched along its flight.
		const float R = Drop.Radius / 50.0f;
		const float Stretch = 1.0f + FMath::Min(static_cast<float>(Drop.Velocity.Size()) * 0.005f, 3.5f);
		Transforms.Add(FTransform(Drop.Velocity.Rotation(), Drop.Position, FVector(R * Stretch, R, R)));
		Colors.Add(Drop.Color);
	}
	Push(DropInstances, Transforms, Colors);
	Transforms.Reset();
	Colors.Reset();
	for (const FPuff& Puff : Puffs)
	{
		const float T = Puff.Age / Puff.Life;
		const float Radius = Puff.Radius * (1.0f + (Puff.Grow - 1.0f) * FMath::Sqrt(T));
		const FVector Facing = (Camera - Puff.Position).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		Transforms.Add(FTransform(FRotationMatrix::MakeFromZ(Facing).Rotator(), Puff.Position, FVector(Radius / 50.0f)));
		FLinearColor Color = Puff.Color;
		Color.A = Puff.Opacity * FMath::Min(1.0f, T * 8.0f) * FMath::Square(1.0f - T);
		Colors.Add(Color);
	}
	Push(PuffInstances, Transforms, Colors);
}

void UOilSubsystem::HoldSounds(const colony::Snapshot& Current, const FVector& Camera)
{
	Stats.Sounds = 0;
	USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sound)
	{
		return;
	}
	const auto Hold = [&](const TCHAR* Cue, uint64 Key, const FVector& At, float Gain)
	{
		if (Stats.Sounds < OilMostSounds && FVector::DistSquared(At, Camera) < FMath::Square(OilHeardM * 100.0))
		{
			Sound->HoldLoop(Cue, 0x4F494C0000000000ull ^ Key, BuiltOrigin + At, Gain);
			++Stats.Sounds;
		}
	};
	for (const colony::OilLeak& Leak : Current.oilLeaks)
	{
		if (Leak.strength > 0.02f)
		{
			const FVector At(Leak.cell.x * 100.0 + 50.0, Leak.cell.y * 100.0 + 50.0, OilCorner(BuiltSim->map(), Leak.cell.x, Leak.cell.y, Leak.cell.level));
			Hold(Leak.fluid == colony::Fluid::Water ? TEXT("Amb_Waterfall") : TEXT("Sprinkler_Loop"),
				0x100000000ull | static_cast<uint64>(Leak.cell.y) << 16 | static_cast<uint64>(Leak.cell.x), At, FMath::Lerp(0.15f, 0.5f, FMath::Min(Leak.strength, 1.0f)));
		}
	}
	for (const FMachine& Machine : Machines)
	{
		if (Machine.Flow < 0.05f)
		{
			continue;
		}
		const colony::OilRole Role = static_cast<colony::OilRole>(Machine.Role);
		Hold(Role == colony::OilRole::PowerPlant ? TEXT("SP_AC_Loop") : Role == colony::OilRole::Refinery ? TEXT("SP_Control_Loop") : TEXT("Irrigator_Pump_Loop"),
			Machine.Id, Machine.At, 0.5f + 0.5f * Machine.Flow);
	}
}

void UOilSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Flames.Reset();
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GOilEnable.GetValueOnGameThread() == 0)
	{
		if (Holder)
		{
			Reset();
		}
		return;
	}
	if (!Holder || BuiltGeneration != Source->GetSimGeneration() || BuiltSim != Source->GetSim())
	{
		if (!Begin())
		{
			return;
		}
	}
	if (Source->GetWorldOrigin() != BuiltOrigin)
	{
		BuiltOrigin = Source->GetWorldOrigin();
		Holder->SetActorLocation(BuiltOrigin);
	}
	const colony::Snapshot& Current = Source->GetCurrentSnapshot();
	ScanWait -= DeltaTime;
	if (ScanWait <= 0.0f)
	{
		ScanWait = 0.2f;
		Scan(Current);
		BuildTar(Current);
	}
	const float Delta = Source->GetSpeed() == 0 ? 0.0f : FMath::Min(DeltaTime, 0.05f);
	Clock += Delta;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Camera = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() - BuiltOrigin : FVector::ZeroVector;
	Pour(BuiltSim->map(), Current, Delta, Camera);
	Vapour(Delta, Camera);
	TurnWheels(Delta);
	if (Delta > 0.0f)
	{
		MoveBits(Delta);
		MoveBubbles(Camera);
	}
	DrawBits(Camera);
	HoldSounds(Current, Camera);
}
