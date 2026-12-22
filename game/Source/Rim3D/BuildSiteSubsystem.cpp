#include "BuildSiteSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

#include "BuildingSubsystem.h"
#include "LevelsSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GBuildSitesEnable(TEXT("BuildSites.Enable"), 1,
		TEXT("1 dresses building sites with frames, scaffolding and materials (docs/design/build-stages.md), 0 draws only the building itself."));

	// How often the sites are looked at again (real seconds), and how long the leftovers of a finished one lie there.
	constexpr double BuildSiteLookSeconds = 0.25;
	constexpr double BuildSiteFadeSeconds = 45.0;
	// Leftovers shrink in this many steps, and of this many finished sites at most (the oldest go first).
	constexpr int32 BuildSiteFadeSteps = 12;
	constexpr int32 BuildSiteMostFading = 60;
	constexpr float BuildSiteCullCm = 9000.0f;

	namespace bs = colony::stages;

	uint64 BuildSiteMix(uint64 H, uint64 V)
	{
		H ^= V + 0x9E3779B97F4A7C15ULL + (H << 6) + (H >> 2);
		return H;
	}

	/** The import turns Blender's +y into Unreal's -y: the pieces that reach out one way are turned back. */
	float BuildSiteImportYaw(bs::Piece Piece)
	{
		return Piece == bs::Piece::Scaffold || Piece == bs::Piece::Ladder || Piece == bs::Piece::Toolbox ? 180.0f : 0.0f;
	}
}

bool UBuildSiteSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBuildSiteSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBuildSiteSubsystem, STATGROUP_Tickables);
}

void UBuildSiteSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

void UBuildSiteSubsystem::Clear()
{
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Components.Reset();
	Sites.Reset();
	Fading.Reset();
	PiecesDrawn = 0;
	DrawnSignature = 0;
	DrawnSim = nullptr;
	ShownTop = -2;
}

bool UBuildSiteSubsystem::LoadPieces()
{
	if (!bLoaded)
	{
		bLoaded = true;
		Meshes.SetNum(bs::kPieces);
		for (int32 I = 0; I < bs::kPieces; ++I)
		{
			const FString Name = FString(TEXT("BuildSite_")) + UTF8_TO_TCHAR(bs::pieceName(static_cast<bs::Piece>(I)));
			const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Name, *Name, *Name);
			Meshes[I] = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			bAnyMesh |= Meshes[I] != nullptr;
		}
		UE_LOG(LogTemp, Display, TEXT("BuildSites: %s"), bAnyMesh ? TEXT("site pieces ready") : TEXT("site pieces not imported on this PC (art step codex-art)"));
	}
	return bAnyMesh;
}

void UBuildSiteSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	const USimSubsystem* Sim = Game ? Game->GetSubsystem<USimSubsystem>() : nullptr;
	const UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (!Sim || !Sim->GetSim() || !Buildings || !Buildings->IsBuilt() || GBuildSitesEnable.GetValueOnGameThread() == 0 || !LoadPieces())
	{
		if (Holder)
		{
			Clear();
		}
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (DrawnSim != Sim->GetSim())
	{
		Clear();
		DrawnSim = Sim->GetSim();
		NextLook = 0.0;
	}
	if (Now >= NextLook)
	{
		NextLook = Now + BuildSiteLookSeconds;
		ReadSites(Now);
		Draw(Now);
	}
	const int32 Top = ULevelsSubsystem::TopShownLevel(World);
	if (Top != ShownTop)
	{
		ShownTop = Top;
		for (const TPair<int32, FPieces>& Pair : Components)
		{
			if (Pair.Value.Component)
			{
				Pair.Value.Component->SetVisibility(Top < 0 || Pair.Key / bs::kPieces <= Top);
			}
		}
	}
}

void UBuildSiteSubsystem::ReadSites(double Now)
{
	const USimSubsystem* Sim = GetWorld()->GetGameInstance()->GetSubsystem<USimSubsystem>();
	const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const colony::Sim& Core = *Sim->GetSim();
	const colony::Map& Map = Core.map();
	const colony::Construction& Works = Core.construction();
	const colony::DefDatabase& Defs = Core.defs();
	const auto& Registry = Core.things().registry();
	// Open ground to put things on: walkable, with nothing built or planned there.
	const auto Free = [&Map, &Works](int32 X, int32 Y, int32 Level)
	{
		const colony::CellPos Cell{X, Y, Level};
		return Map.inBounds(Cell) && Map.walkable(Cell) && Map.buildingAt(Cell) == colony::kNoEntity && Works.siteAt(Cell) == colony::kNoEntity;
	};
	const auto JoinsWall = [&Map, &Works, &Defs, &Registry](int32 X, int32 Y, int32 Level)
	{
		const colony::CellPos Cell{X, Y, Level};
		if (!Map.inBounds(Cell))
		{
			return false;
		}
		const colony::Entity Built = Map.buildingAt(Cell);
		const colony::Entity There = Built != colony::kNoEntity ? Built : Works.siteAt(Cell);
		if (There == colony::kNoEntity || !Registry.valid(There) || !Registry.all_of<colony::Thing>(There))
		{
			return false;
		}
		return bs::shapeOf(Defs.get(Registry.get<colony::Thing>(There).def), 3.0f) == bs::Shape::Wall;
	};

	TMap<uint32, FSite> Seen;
	for (const colony::ThingView& View : Sim->GetCurrentSnapshot().things)
	{
		const bool bTaking = View.stage == colony::ConstructionStage::Built && View.takenDown > 0.0f && !View.toppled;
		if (View.category != colony::ThingCategory::Building || !(View.stage == colony::ConstructionStage::Frame || bTaking) || View.floor.valid())
		{
			continue;
		}
		float FootCm = 0.0f;
		float TopCm = 0.0f;
		FSite Site;
		if (!Buildings->GetSiteLook(View, FootCm, TopCm, Site.Subject.ownFrame))
		{
			continue;
		}
		const colony::Def& Def = Defs.get(View.def);
		const uint32 Id = static_cast<uint32>(entt::to_integral(View.id));
		const int32 X0 = FMath::RoundToInt32(View.x - static_cast<float>(View.sizeX) * 0.5f);
		const int32 Y0 = FMath::RoundToInt32(View.y - static_cast<float>(View.sizeY) * 0.5f);
		Site.Def = View.def;
		Site.Cell = colony::CellPos{X0, Y0, View.level};
		Site.Middle = FVector2D(View.x, View.y);
		Site.bTakingDown = bTaking;
		bs::Subject& S = Site.Subject;
		S.sizeX = View.sizeX;
		S.sizeY = View.sizeY;
		S.foot = FMath::Max(0.0f, FootCm * 0.01f);
		S.height = FMath::Max(0.02f, (TopCm - FootCm) * 0.01f);
		S.shape = bs::shapeOf(Def, S.height);
		S.kind = bs::kindOf(Defs, Works.mainMaterial(View.def, View.stuff));
		S.machine = bs::isMachine(Def);
		S.seed = Id;
		if (S.shape == bs::Shape::Slab && View.level > 0)
		{
			S.foot = FMath::Max(S.foot, 0.5f);  // in the air: no stakes, piles or dust on it
		}
		S.freeSides = 0;
		const auto Side = [&](int32 Bit, int32 FromX, int32 FromY, int32 StepX, int32 StepY, int32 Count)
		{
			bool bOpen = true;
			for (int32 I = 0; I < Count && bOpen; ++I)
			{
				bOpen = Free(FromX + StepX * I, FromY + StepY * I, View.level);
			}
			S.freeSides |= bOpen ? Bit : 0;
		};
		Side(bs::kNorth, X0, Y0 + View.sizeY, 1, 0, View.sizeX);
		Side(bs::kSouth, X0, Y0 - 1, 1, 0, View.sizeX);
		Side(bs::kEast, X0 + View.sizeX, Y0, 0, 1, View.sizeY);
		Side(bs::kWest, X0 - 1, Y0, 0, 1, View.sizeY);
		if (S.shape == bs::Shape::Wall)
		{
			S.arms = (JoinsWall(X0, Y0 + 1, View.level) ? bs::kNorth : 0) | (JoinsWall(X0 + 1, Y0, View.level) ? bs::kEast : 0) |
				(JoinsWall(X0, Y0 - 1, View.level) ? bs::kSouth : 0) | (JoinsWall(X0 - 1, Y0, View.level) ? bs::kWest : 0);
		}
		float Foot = View.z;
		for (int32 Y = Y0; Y <= Y0 + View.sizeY; ++Y)
		{
			for (int32 X = X0; X <= X0 + View.sizeX; ++X)
			{
				Foot = FMath::Min(Foot, Map.groundHeight(colony::CellPos{FMath::Clamp(X, 0, Map.width() - 1), FMath::Clamp(Y, 0, Map.height() - 1), View.level}));
			}
		}
		Site.FootZ = Foot;
		const float Materials = View.materialsNeeded > 0 ? static_cast<float>(View.materialsHave) / static_cast<float>(View.materialsNeeded) : 1.0f;
		Site.Look = bTaking ? bs::takenDownLook(View.takenDown) : bs::lookOf(Materials, FMath::Min(View.buildProgress, 0.999f));
		Seen.Add(Id, MoveTemp(Site));
	}
	// A site that is gone because its building stands there now leaves its offcuts.
	for (const TPair<uint32, FSite>& Pair : Sites)
	{
		if (Seen.Contains(Pair.Key) || Pair.Value.bTakingDown || Pair.Value.Subject.foot >= 0.5f || !Map.inBounds(Pair.Value.Cell))
		{
			continue;
		}
		const colony::Entity Built = Map.buildingAt(Pair.Value.Cell);
		if (Built != colony::kNoEntity && Registry.valid(Built) && Registry.all_of<colony::Thing>(Built) && Registry.get<colony::Thing>(Built).def == Pair.Value.Def)
		{
			FSite& Done = Fading.Add_GetRef(Pair.Value);
			Done.DoneAt = Now;
		}
	}
	Fading.RemoveAll([Now](const FSite& Each) { return Now - Each.DoneAt >= BuildSiteFadeSeconds; });
	if (Fading.Num() > BuildSiteMostFading)
	{
		Fading.RemoveAt(0, Fading.Num() - BuildSiteMostFading);
	}
	Sites = MoveTemp(Seen);
}

void UBuildSiteSubsystem::Draw(double Now)
{
	const USimSubsystem* Sim = GetWorld()->GetGameInstance()->GetSubsystem<USimSubsystem>();
	const colony::Map& Map = Sim->GetSim()->map();
	const auto AgeStep = [Now](const FSite& Site) { return FMath::FloorToInt32((Now - Site.DoneAt) / BuildSiteFadeSeconds * BuildSiteFadeSteps); };
	uint64 Signature = 1;
	for (const TPair<uint32, FSite>& Pair : Sites)
	{
		const FSite& Site = Pair.Value;
		uint64 H = BuildSiteMix(Pair.Key, static_cast<uint64>(Site.Look.stage) + (static_cast<uint64>(Site.Subject.arms) << 4) + (static_cast<uint64>(Site.Subject.freeSides) << 8));
		H = BuildSiteMix(H, static_cast<uint64>(FMath::RoundToInt32(Site.Look.frame * 100.0f)) + 1000ULL * static_cast<uint64>(FMath::RoundToInt32(Site.Look.cover * 100.0f)) +
			1000000ULL * static_cast<uint64>(FMath::RoundToInt32(Site.Look.pile * 100.0f)));
		H = BuildSiteMix(H, static_cast<uint64>(static_cast<int64>(FMath::RoundToInt32(Site.FootZ * 100.0f))) * 2ULL + (Site.Subject.ownFrame ? 1ULL : 0ULL));
		Signature += H;
	}
	for (const FSite& Site : Fading)
	{
		Signature += BuildSiteMix(Site.Subject.seed, 0xFADE0ULL + static_cast<uint64>(AgeStep(Site)));
	}
	if (Signature == DrawnSignature)
	{
		return;
	}
	DrawnSignature = Signature;

	TMap<int32, TArray<FTransform>> Batches;
	const FVector Origin = Sim->GetWorldOrigin();
	const auto Place = [&](const FSite& Site, const std::vector<bs::Placed>& Pieces)
	{
		const float HalfX = 0.5f * static_cast<float>(Site.Subject.sizeX);
		const float HalfY = 0.5f * static_cast<float>(Site.Subject.sizeY);
		for (const bs::Placed& P : Pieces)
		{
			const float X = static_cast<float>(Site.Middle.X) + P.x;
			const float Y = static_cast<float>(Site.Middle.Y) + P.y;
			// What lies beside the footprint follows the ground there, up and down with a slope.
			const bool bBeside = Site.Subject.foot < 0.5f && (FMath::Abs(P.x) > HalfX || FMath::Abs(P.y) > HalfY);
			const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), Site.Cell.level};
			const float Foot = bBeside && Map.inBounds(Cell) ? Map.heightAt(X, Y, Site.Cell.level) : Site.FootZ;
			Batches.FindOrAdd(Site.Cell.level * bs::kPieces + static_cast<int32>(P.piece)).Add(FTransform(FRotator(0.0, P.yaw + BuildSiteImportYaw(P.piece), 0.0),
				Origin + FVector(X * 100.0f, Y * 100.0f, (Foot + P.z) * 100.0f), FVector(P.sx, P.sy, P.sz)));
		}
	};
	for (const TPair<uint32, FSite>& Pair : Sites)
	{
		Place(Pair.Value, bs::dress(Pair.Value.Subject, Pair.Value.Look));
	}
	for (const FSite& Site : Fading)
	{
		Place(Site, bs::leftovers(Site.Subject, static_cast<float>(AgeStep(Site)) / static_cast<float>(BuildSiteFadeSteps)));
	}

	if (!Holder)
	{
		if (Batches.IsEmpty())
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	PiecesDrawn = 0;
	for (TPair<int32, FPieces>& Pair : Components)
	{
		if (Pair.Value.Component && !Batches.Contains(Pair.Key))
		{
			Pair.Value.Diff.Apply(*Pair.Value.Component, TArray<FTransform>());
		}
	}
	for (const TPair<int32, TArray<FTransform>>& Pair : Batches)
	{
		UStaticMesh* Mesh = Meshes[Pair.Key % bs::kPieces];
		if (!Mesh)
		{
			continue;
		}
		FPieces& Drawn = Components.FindOrAdd(Pair.Key);
		if (!Drawn.Component)
		{
			Drawn.Component = NewObject<UInstancedStaticMeshComponent>(Holder);
			Drawn.Component->SetStaticMesh(Mesh);
			Drawn.Component->SetMobility(EComponentMobility::Movable);
			Drawn.Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Drawn.Component->SetCanEverAffectNavigation(false);
			Drawn.Component->bAffectDistanceFieldLighting = false;
			Drawn.Component->SetCullDistances(static_cast<int32>(BuildSiteCullCm * 0.8f), static_cast<int32>(BuildSiteCullCm));
			Drawn.Component->SetupAttachment(Holder->GetRootComponent());
			Drawn.Component->RegisterComponent();
			ShownTop = -2;  // a new component starts shown
		}
		Drawn.Diff.Apply(*Drawn.Component, Pair.Value);
		PiecesDrawn += Pair.Value.Num();
	}
}
