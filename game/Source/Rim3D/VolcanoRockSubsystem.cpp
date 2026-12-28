#include "VolcanoRockSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

#include "BlastFxSubsystem.h"
#include "FrameCost.h"
#include "LavaFxData.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Floors.h"
#include "ColonySim/LavaField.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/VolcanoShape.h"

namespace
{
	TAutoConsoleVariable<int32> GVolcanoRocks(TEXT("Lava.Rocks"), 1, TEXT("1 draws obsidian, boulders and loose stones on a volcano, 0 none of it."), ECVF_Default);

	constexpr int32 VolcRockSide = 16;          // cells a block of loose pieces is wide
	constexpr double VolcRockLooseM = 44.0;     // how far round the eye they lie
	constexpr double VolcRockLooseCm = 5200.0;  // and are drawn at all
	constexpr double VolcRockStandCm = 60000.0;
	constexpr int32 VolcRockRows = 8;           // rows of the map looked through a frame
	constexpr double VolcRockSink = 0.04;       // of a model's size goes into the ground

	constexpr int32 VolcRockBoulders = colony::shards::kObsidianModels;
	constexpr int32 VolcRockSplinters = VolcRockBoulders + colony::shards::kBoulderModels;
	constexpr int32 VolcRockModels = VolcRockSplinters + colony::shards::kSplinterModels;

	FTransform VolcRockPlace(const colony::Map& Map, const FVector& Origin, const colony::shards::Lying& Lying)
	{
		const double Ground = static_cast<double>(Map.landHeight(Lying.x, Lying.y)) - VolcRockSink * static_cast<double>(Lying.size);
		return FTransform(FQuat(FVector::UpVector, static_cast<double>(Lying.turn)), Origin + FVector(Lying.x, Lying.y, Ground) * 100.0, FVector(Lying.size));
	}
}

bool UVolcanoRockSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UVolcanoRockSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVolcanoRockSubsystem, STATGROUP_Tickables);
}

void UVolcanoRockSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UVolcanoRockSubsystem::OnSimEvent);
	}
}

void UVolcanoRockSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = Bridge.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Forget();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Super::Deinitialize();
}

void UVolcanoRockSubsystem::Drop(FBlock& Block)
{
	for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& Part : Block.Parts)
	{
		if (UInstancedStaticMeshComponent* Mesh = Part.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Stats.Loose -= Block.Count;
	Block = FBlock();
}

void UVolcanoRockSubsystem::Forget()
{
	for (TPair<FIntPoint, FBlock>& Pair : Blocks)
	{
		Drop(Pair.Value);
	}
	Blocks.Reset();
	for (UInstancedStaticMeshComponent* Mesh : Stand)
	{
		if (Mesh)
		{
			Mesh->DestroyComponent();
		}
	}
	Stand.Reset();
	Found.Reset();
	Standing.Reset();
	FoundHash = DrawnHash = 0;
	NextRow = 0;
	Stats.Obsidian = Stats.Boulders = Stats.Loose = 0;
}

bool UVolcanoRockSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		const auto Load = [this](const TCHAR* Name, int32 Count)
		{
			for (int32 I = 0; I < Count; ++I)
			{
				const FString Path = FString::Printf(TEXT("%s/%s_%d.%s_%d"), LavaFxData::Folder, Name, I, Name, I);
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					Models.Add(Mesh);
				}
			}
		};
		Load(LavaFxData::ObsidianModel, colony::shards::kObsidianModels);
		Load(LavaFxData::BoulderModel, colony::shards::kBoulderModels);
		Load(LavaFxData::SplinterModel, colony::shards::kSplinterModels);
		if (Models.Num() != VolcRockModels)
		{
			UE_LOG(LogTemp, Warning, TEXT("Only %d of the volcano's %d rock models are in %s (art step lava-art): obsidian and boulders can't be seen"), Models.Num(), VolcRockModels, LavaFxData::Folder);
			Models.Reset();
		}
	}
	return Models.Num() == VolcRockModels;
}

bool UVolcanoRockSubsystem::EnsureHolder()
{
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return false;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("VolcanoRockRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	return true;
}

UInstancedStaticMeshComponent* UVolcanoRockSubsystem::NewPart(UStaticMesh* Mesh, double SeenCm)
{
	UInstancedStaticMeshComponent* Part = NewObject<UInstancedStaticMeshComponent>(Holder);
	Part->SetStaticMesh(Mesh);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // what one bumps into is the sim's
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetNumCustomDataFloats(1);
	Part->SetCullDistances(0, static_cast<int32>(SeenCm));
	Part->SetupAttachment(Holder->GetRootComponent());
	Part->RegisterComponent();
	return Part;
}

void UVolcanoRockSubsystem::OnSimEvent(const colony::Event& Event)
{
	// Glass bursts into splinters, a boulder into dust and lumps; what it leaves falls out of the cell by itself.
	const USimSubsystem* Source = Bridge.Get();
	UBlastFxSubsystem* Blast = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Event.type != colony::EventType::CellMined || Event.cell.level != 0 || !Source || !Source->GetSim() || !Blast || !Holder)
	{
		return;
	}
	const std::string& Name = Source->GetSim()->defs().get(Event.def).defName();
	const bool bGlass = Name == "Ore_Obsidian";
	if (!bGlass && Name != "Rock_LavaBoulder")
	{
		return;
	}
	++Stats.Broken;
	// Gone at once, not when its row comes round.
	const int32 Cell = Event.cell.y * Source->GetSim()->map().width() + Event.cell.x;
	const int32 Which = Standing.IndexOfByPredicate([Cell](const FStanding& One) { return One.Cell == Cell; });
	if (Which != INDEX_NONE)
	{
		const int32 Model = Standing[Which].Model;
		Standing.RemoveAtSwap(Which);
		DrawStanding(Model);
	}
	NextRow = 0;
	const FVector Foot = Source->SimToWorld(static_cast<float>(Event.cell.x) + 0.5f, static_cast<float>(Event.cell.y) + 0.5f, 0);
	for (int32 I = 0; I < (bGlass ? 3 : 2); ++I)
	{
		Blast->AddSurfaceImpact(Foot + FVector(0.0, 0.0, 25.0 + 45.0 * I), FVector::UpVector, FVector::UpVector, bGlass ? 1.3f : 1.8f, EImpactDust::Stone);
	}
}

void UVolcanoRockSubsystem::LookForStanding(const colony::Sim& Sim, const FVector& Origin)
{
	const colony::Map& Map = Sim.map();
	const colony::VolcanoShape& Shape = Sim.volcano().shape();
	const int32 FirstRow = FMath::Clamp(FMath::FloorToInt32(Shape.y - Shape.reach()), 0, Map.height());
	const int32 EndRow = FMath::Clamp(FMath::CeilToInt32(Shape.y + Shape.reach()), FirstRow, Map.height());
	if (NextRow == 0)
	{
		Found.Reset();
		FoundHash = 1;
	}
	// The first time all of it at once: nothing should be seen to come up out of the ground.
	const int32 Rows = DrawnHash == 0 ? EndRow - FirstRow : VolcRockRows;
	for (int32 Row = 0; Row < Rows && FirstRow + NextRow < EndRow; ++Row, ++NextRow)
	{
		const int32 Y = FirstRow + NextRow;
		for (int32 X = 0; X < Map.width(); ++X)
		{
			const colony::CellPos Cell{X, Y, 0};
			if (Map.terrain(Cell) != colony::Terrain::RoughStone || !Map.hasStandingSolid(Cell))
			{
				continue;
			}
			const colony::DefId Def = Sim.mineables().defAt(Cell);
			if (!Def.valid() || !Sim.mineables().isStanding(Def))
			{
				continue;
			}
			const std::string& Name = Sim.defs().get(Def).defName();
			const bool bGlass = Name == "Ore_Obsidian";
			if (!bGlass && Name != "Rock_LavaBoulder")
			{
				continue;
			}
			const colony::shards::Lying Lying = colony::shards::standing(X, Y, bGlass);
			FStanding& One = Found.AddDefaulted_GetRef();
			One.At = VolcRockPlace(Map, Origin, Lying);
			One.Model = (bGlass ? 0 : VolcRockBoulders) + Lying.model;
			One.Cell = Y * Map.width() + X;
			FoundHash = HashCombine(FoundHash, HashCombine(GetTypeHash(One.Cell), GetTypeHash(FMath::RoundToInt32(One.At.GetLocation().Z * 0.1))));
		}
	}
	if (FirstRow + NextRow < EndRow)
	{
		return;
	}
	NextRow = 0;
	if (FoundHash == DrawnHash)
	{
		return;
	}
	DrawnHash = FoundHash;
	Standing = Found;
	for (int32 M = 0; M < VolcRockSplinters; ++M)
	{
		DrawStanding(M);
	}
}

void UVolcanoRockSubsystem::DrawStanding(int32 Model)
{
	Stand.SetNum(VolcRockSplinters);
	TArray<FTransform> Places;
	Stats.Obsidian = Stats.Boulders = 0;
	for (const FStanding& One : Standing)
	{
		(One.Model < VolcRockBoulders ? Stats.Obsidian : Stats.Boulders) += 1;
		if (One.Model == Model)
		{
			Places.Add(One.At);
		}
	}
	if (!Stand[Model])
	{
		Stand[Model] = NewPart(Models[Model], VolcRockStandCm);
	}
	UInstancedStaticMeshComponent* const Part = Stand[Model];
	Part->ClearInstances();
	Part->AddInstances(Places, false, true);
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		Part->SetCustomDataValue(I, 0, Model < VolcRockBoulders ? 1.0f : 0.0f, false);
	}
	Part->MarkRenderStateDirty();
}

uint64 UVolcanoRockSubsystem::FreeCells(const colony::Sim& Sim, int32 BlockX, int32 BlockY, TArray<bool>& Out) const
{
	const colony::Map& Map = Sim.map();
	const colony::LavaField* const Field = Sim.volcano().field();
	Out.Init(false, VolcRockSide * VolcRockSide);
	uint64 Hash = 1469598103934665603ull;
	for (int32 I = 0; I < VolcRockSide * VolcRockSide; ++I)
	{
		const int32 X = BlockX * VolcRockSide + I % VolcRockSide;
		const int32 Y = BlockY * VolcRockSide + I / VolcRockSide;
		const colony::CellPos Cell{X, Y, 0};
		bool bFree = Map.inBounds(Cell) && Map.terrain(Cell) == colony::Terrain::RoughStone && !Map.hasStandingSolid(Cell) && !Map.levelled(Cell) && Map.passage(Cell) == colony::Passage::Open
			&& !Sim.floors().at(Cell).valid();
		if (bFree && Field)
		{
			const colony::LavaCell* const Lava = Field->at(X, Y);
			bFree = !Lava || (!Lava->any() && Lava->laid <= 0.0f);
		}
		Out[I] = bFree;
		Hash = (Hash ^ (bFree ? 2u : 1u)) * 1099511628211ull;
	}
	return Hash;
}

void UVolcanoRockSubsystem::BuildBlock(const colony::Sim& Sim, const FVector& Origin, int32 BlockX, int32 BlockY, const TArray<bool>& Free, FBlock& Block)
{
	const colony::Map& Map = Sim.map();
	const colony::VolcanoShape& Shape = Sim.volcano().shape();
	TArray<FTransform> Places[VolcRockModels];
	TArray<float> Glass[VolcRockModels];
	for (int32 I = 0; I < VolcRockSide * VolcRockSide; ++I)
	{
		if (!Free[I])
		{
			continue;
		}
		const int32 X = BlockX * VolcRockSide + I % VolcRockSide;
		const int32 Y = BlockY * VolcRockSide + I / VolcRockSide;
		const colony::VolcanoShape::Here Here = Shape.at(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
		const float Kind = Here.glass - Here.cinder * (1.0f - Here.glass);
		Some.clear();
		colony::shards::lying(Some, X, Y, Here.own * FMath::Max(Here.bare, Here.flow), Kind);
		for (const colony::shards::Lying& Lying : Some)
		{
			const bool bSplinters = Lying.what == colony::shards::Lying::What::Splinters;
			const int32 M = (bSplinters ? VolcRockSplinters : VolcRockBoulders) + Lying.model;
			Places[M].Add(VolcRockPlace(Map, Origin, Lying));
			Glass[M].Add(bSplinters || Kind > 0.4f ? 1.0f : FMath::Min(Kind, 0.0f));
		}
	}
	for (int32 M = 0; M < VolcRockModels; ++M)
	{
		if (Places[M].IsEmpty())
		{
			continue;
		}
		UInstancedStaticMeshComponent* const Part = NewPart(Models[M], VolcRockLooseCm);
		Part->SetCastShadow(M >= VolcRockSplinters);  // a pebble's shadow isn't worth its cost
		Part->bAffectDistanceFieldLighting = false;
		Part->bVisibleInRayTracing = false;
		Part->AddInstances(Places[M], false, true);
		for (int32 I = 0; I < Glass[M].Num(); ++I)
		{
			Part->SetCustomDataValue(I, 0, Glass[M][I], false);
		}
		Part->MarkRenderStateDirty();
		Block.Parts.Add(Part);
		Block.Count += Places[M].Num();
	}
	Stats.Loose += Block.Count;
}

void UVolcanoRockSubsystem::DrawLoose(const colony::Sim& Sim, const FVector& Origin, const FVector& Eye)
{
	const FVector At = (Eye - Origin) / (100.0 * VolcRockSide);
	const double Reach = VolcRockLooseM / VolcRockSide;
	// From high up none of it is seen.
	const colony::Map& Map = Sim.map();
	const float EyeX = FMath::Clamp(static_cast<float>(At.X * VolcRockSide), 0.0f, static_cast<float>(Map.width() - 1));
	const float EyeY = FMath::Clamp(static_cast<float>(At.Y * VolcRockSide), 0.0f, static_cast<float>(Map.height() - 1));
	const bool bLow = At.Z * VolcRockSide - static_cast<double>(Map.landHeight(EyeX, EyeY)) < VolcRockLooseM;
	const auto Far = [&At](const FIntPoint& P) { return FMath::Square(P.X + 0.5 - At.X) + FMath::Square(P.Y + 0.5 - At.Y); };
	TArray<FIntPoint> Missing;
	if (bLow)
	{
		for (int32 Y = FMath::FloorToInt32(At.Y - Reach); Y <= FMath::FloorToInt32(At.Y + Reach); ++Y)
		{
			for (int32 X = FMath::FloorToInt32(At.X - Reach); X <= FMath::FloorToInt32(At.X + Reach); ++X)
			{
				const FIntPoint P(X, Y);
				if (X >= 0 && Y >= 0 && X * VolcRockSide < Map.width() && Y * VolcRockSide < Map.height() && Far(P) < FMath::Square(Reach) && !Blocks.Contains(P))
				{
					Missing.Add(P);
				}
			}
		}
	}
	for (auto It = Blocks.CreateIterator(); It; ++It)
	{
		if (!bLow || Far(It.Key()) > FMath::Square(Reach + 0.7))
		{
			Drop(It.Value());
			It.RemoveCurrent();
		}
	}
	TArray<bool> Free;
	if (!Missing.IsEmpty())
	{
		Missing.Sort([&Far](const FIntPoint& A, const FIntPoint& B) { return Far(A) < Far(B); });
		for (int32 I = 0; I < FMath::Min(Missing.Num(), 2); ++I)
		{
			FBlock& Block = Blocks.Add(Missing[I]);
			Block.Free = FreeCells(Sim, Missing[I].X, Missing[I].Y, Free);
			BuildBlock(Sim, Origin, Missing[I].X, Missing[I].Y, Free, Block);
		}
		return;
	}
	if (Blocks.IsEmpty())
	{
		return;
	}
	// One of them a frame is looked at again: lava may have come, or a wall.
	NextCheck = (NextCheck + 1) % Blocks.Num();
	int32 I = 0;
	for (TPair<FIntPoint, FBlock>& Pair : Blocks)
	{
		if (I++ != NextCheck)
		{
			continue;
		}
		const uint64 Now = FreeCells(Sim, Pair.Key.X, Pair.Key.Y, Free);
		if (Now != Pair.Value.Free)
		{
			Drop(Pair.Value);
			Pair.Value.Free = Now;
			BuildBlock(Sim, Origin, Pair.Key.X, Pair.Key.Y, Free, Pair.Value);
		}
		break;
	}
}

void UVolcanoRockSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("volcano rock");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* const Sim = Source ? Source->GetSim() : nullptr;
	if (!Sim || GVolcanoRocks.GetValueOnGameThread() == 0 || !Sim->volcano().shape().on || !Sim->volcano().here())
	{
		if (!Stand.IsEmpty() || !Blocks.IsEmpty())
		{
			Forget();
		}
		return;
	}
	if (BuiltLand != Source->GetLandGeneration())
	{
		BuiltLand = Source->GetLandGeneration();
		Forget();  // another game, a load, or another tile
	}
	if (!IsReady() || !EnsureHolder())
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	LookForStanding(*Sim, Source->GetWorldOrigin());
	DrawLoose(*Sim, Source->GetWorldOrigin(), Eye);
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
