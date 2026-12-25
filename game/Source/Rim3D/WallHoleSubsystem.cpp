#include "WallHoleSubsystem.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "BlastFxSubsystem.h"
#include "BuildingSubsystem.h"
#include "LevelsSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "VisualMesh.h"
#include "WallKitSubsystem.h"
#include "WreckSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/WallKit.h"

#include <algorithm>

namespace wfx = colony::wallfx;

namespace
{
	TAutoConsoleVariable<int32> GHolesEnable(TEXT("Holes.Enable"), 1,
		TEXT("Walls with hits in them drawn from their pieces, with holes and chunks (docs/design/wall-holes.md); 0 draws them whole."));
	TAutoConsoleVariable<int32> GHolesMaxChunks(TEXT("Holes.MaxChunks"), 500, TEXT("Chunks lying about at most (the oldest go)."));
	TAutoConsoleVariable<float> GHolesChunkRange(TEXT("Holes.ChunkRange"), 70.0f, TEXT("Metres from the camera past which no chunks fly (holes still open)."));
	TAutoConsoleVariable<float> GHolesFullRange(TEXT("Holes.FullRange"), 30.0f, TEXT("Metres from the camera within which even small chunks fly."));
	TAutoConsoleVariable<float> GHolesThrow(TEXT("Holes.Throw"), 1.0f, TEXT("How hard knocked-out chunks are thrown (1 normal)."));

	constexpr float HoleGravity = 980.0f;
	constexpr float HoleRubbleCellCm = 10.0f;
	constexpr float HoleOrphanSeconds = 240.0f;
	constexpr int32 HoleKitThreads = 4;  // kits cut at the same time; the next walls' wait a frame or two

	uint64 HoleMix(uint64 H, uint64 V)
	{
		H ^= V + 0x9E3779B97F4A7C15ULL + (H << 6) + (H >> 2);
		return H;
	}

	uint64 HoleFloatBits(float F)
	{
		return static_cast<uint64>(FMath::RoundToInt64(static_cast<double>(F) * 1000.0));
	}

	int64 HoleRubbleKey(float X, float Y)
	{
		const int64 CX = FMath::FloorToInt64(X / HoleRubbleCellCm);
		const int64 CY = FMath::FloorToInt64(Y / HoleRubbleCellCm);
		return (CX << 32) ^ (CY & 0xFFFFFFFFLL);
	}

	/** How the wall is built: stone in blocks, wood as planks on studs, metal as plates on studs, no stuff as concrete. */
	wfx::Pattern HolePatternOf(const colony::Sim& Sim, colony::DefId Def, colony::DefId Stuff, uint8& OutDust, bool& bOutMetal)
	{
		const std::string Forced = Sim.defs().get(Def).text("visual.holes");
		OutDust = static_cast<uint8>(EImpactDust::Stone);
		bOutMetal = false;
		if (Forced == "concrete" || !Stuff.valid())
		{
			return Forced == "masonry" ? wfx::Pattern::Masonry : wfx::Pattern::Concrete;
		}
		const colony::Def& StuffDef = Sim.defs().get(Stuff);
		const std::string Category = StuffDef.count("stuffProps.categories") > 0 ? StuffDef.textAt("stuffProps.categories", 0) : std::string();
		if (Category == "Woody")
		{
			OutDust = static_cast<uint8>(EImpactDust::Wood);
			return wfx::Pattern::Frame;
		}
		if (Category == "Metallic")
		{
			OutDust = static_cast<uint8>(EImpactDust::Metal);
			bOutMetal = true;
			return wfx::Pattern::Sheet;
		}
		return wfx::Pattern::Masonry;
	}

	/** Appends a face's triangles (kit metres) to a section, flat shaded, around `Origin` (cm). */
	void HoleAppendFace(const wfx::Face& Face, const FVector& Origin, const FLinearColor& Color, bool bProjectUV, TArray<FVector>& Pos, TArray<int32>& Tris,
		TArray<FVector>& Normals, TArray<FVector2D>& UVs, TArray<FLinearColor>& Colors)
	{
		for (size_t T = 0; T + 2 < Face.tris.size(); T += 3)
		{
			const FVector A(Face.tris[T].x * 100.0f, Face.tris[T].y * 100.0f, Face.tris[T].z * 100.0f);
			const FVector B(Face.tris[T + 1].x * 100.0f, Face.tris[T + 1].y * 100.0f, Face.tris[T + 1].z * 100.0f);
			const FVector C(Face.tris[T + 2].x * 100.0f, Face.tris[T + 2].y * 100.0f, Face.tris[T + 2].z * 100.0f);
			FVector N = FVector::CrossProduct(B - A, C - A);
			if (N.SizeSquared() < 1.0e-8)
			{
				continue;
			}
			N.Normalize();
			// Counter-clockwise from outside in the kit (right-handed); Unreal's front faces wind the other way.
			const int32 Base = Pos.Num();
			const FVector Corners[3] = {A, C, B};
			for (const FVector& P : Corners)
			{
				Pos.Add(P - Origin);
				Normals.Add(N);
				Colors.Add(Color);
				if (bProjectUV)
				{
					// Box projection, metres over about 0.6 m a repeat of the inside texture.
					const FVector M = P / 60.0f;
					const FVector AN = N.GetAbs();
					UVs.Add(AN.X >= AN.Y && AN.X >= AN.Z ? FVector2D(M.Y, M.Z) : (AN.Y >= AN.Z ? FVector2D(M.X, M.Z) : FVector2D(M.X, M.Y)));
				}
				else
				{
					UVs.Add(FVector2D::ZeroVector);
				}
			}
			Tris.Add(Base);
			Tris.Add(Base + 1);
			Tris.Add(Base + 2);
		}
	}

	/** A steel bar along the points (cm), square, 1.6 cm across. */
	void HoleAppendBar(const std::vector<wfx::V3>& Run, TArray<FVector>& Pos, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
		TArray<FLinearColor>& Colors)
	{
		const float R = wfx::kBarRadius * 100.0f;
		for (size_t I = 0; I + 1 < Run.size(); ++I)
		{
			const FVector A(Run[I].x * 100.0f, Run[I].y * 100.0f, Run[I].z * 100.0f);
			const FVector B(Run[I + 1].x * 100.0f, Run[I + 1].y * 100.0f, Run[I + 1].z * 100.0f);
			const FVector Dir = (B - A).GetSafeNormal();
			if (Dir.IsNearlyZero())
			{
				continue;
			}
			FVector Side = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
			FVector Up = FVector::CrossProduct(Side, Dir);
			const FVector Off[4] = {Side * R + Up * R, -Side * R + Up * R, -Side * R - Up * R, Side * R - Up * R};
			for (int32 K = 0; K < 4; ++K)
			{
				const FVector& O1 = Off[K];
				const FVector& O2 = Off[(K + 1) % 4];
				const FVector N = ((O1 + O2) * 0.5f).GetSafeNormal();
				const int32 Base = Pos.Num();
				Pos.Append({A + O1, B + O1, B + O2, A + O2});
				for (int32 V = 0; V < 4; ++V)
				{
					Normals.Add(N);
					Colors.Add(FLinearColor::White);
				}
				const float L = static_cast<float>((B - A).Size()) / 20.0f;
				UVs.Append({FVector2D(0.0, 0.0), FVector2D(L, 0.0), FVector2D(L, 0.1), FVector2D(0.0, 0.1)});
				Tris.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
			}
		}
	}
}

void UWallHoleSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<UBuildingSubsystem>();
	KitsDone = MakeShared<FKitQueue, ESPMode::ThreadSafe>();
	Random.Initialize(0x401E5);
}

void UWallHoleSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

bool UWallHoleSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWallHoleSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWallHoleSubsystem, STATGROUP_Tickables);
}

void UWallHoleSubsystem::Clear()
{
	for (TPair<uint32, FHoled>& Pair : Walls)
	{
		if (Pair.Value.Mesh)
		{
			Pair.Value.Mesh->DestroyComponent();
		}
	}
	Walls.Reset();
	for (FChunk& Chunk : Chunks)
	{
		if (Chunk.Mesh)
		{
			Chunk.Mesh->DestroyComponent();
		}
	}
	Chunks.Reset();
	RubbleTop.Reset();
	Drawn.Reset();
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
}

void UWallHoleSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	++Frame;
	// Kits finished off the game thread.
	TPair<uint64, TSharedPtr<const wfx::Kit>> Done;
	bool bNewKit = false;
	while (KitsDone.IsValid() && KitsDone->Dequeue(Done))
	{
		Kits.Add(Done.Key, Done.Value);
		KitsBuilding.Remove(Done.Key);
		++Stats.KitsMade;
		bNewKit = true;
	}
	USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim())
	{
		return;
	}
	const double Seconds = Sim->GetCurrentSnapshot().gameSeconds;
	if (Seconds != LastSeconds || bNewKit || !bSettled)
	{
		LastSeconds = Seconds;
		UpdateWalls();
	}
	StepChunks(DeltaTime);
	// Levels cut away above the one looked at hide their walls too.
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	const int32 Low = ULevelsSubsystem::LowWallsLevel(GetWorld());
	const UBuildingSubsystem* CutBuildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
	const uint32 CutNow = CutBuildings ? CutBuildings->GetCutSerial() : 0;
	if (Top != ShownTop || Low != ShownLow || CutNow != ShownCut)
	{
		ShownTop = Top;
		ShownLow = Low;
		ShownCut = CutNow;
		for (TPair<uint32, FHoled>& Pair : Walls)
		{
			if (Pair.Value.Mesh)
			{
				const FVector At = (Pair.Value.World.GetLocation() - Sim->GetWorldOrigin()) * 0.01;
				const bool bCut = CutBuildings && CutBuildings->IsCut(static_cast<colony::Entity>(Pair.Key), static_cast<float>(At.X), static_cast<float>(At.Y), Pair.Value.Level);
				Pair.Value.Mesh->SetVisibility(Pair.Value.Level <= Top && Pair.Value.Level != Low && !bCut);
			}
		}
	}
}

void UWallHoleSubsystem::UpdateWalls()
{
	USimSubsystem* Sim = Bridge.Get();
	UWorld* World = GetWorld();
	UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (!Sim || !Buildings || !Buildings->IsBuilt() || !Buildings->GetDrawActor())
	{
		return;
	}
	const colony::Sim& Game = *Sim->GetSim();
	const colony::Snapshot& Snapshot = Sim->GetCurrentSnapshot();
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (Holder)
		{
			USceneComponent* Root = NewObject<USceneComponent>(Holder);
			Holder->SetRootComponent(Root);
			Root->RegisterComponent();
		}
		BarMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Breakable/Materials/MI_Inside_iron_rusted.MI_Inside_iron_rusted"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		ConcreteInside = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Breakable/Materials/MI_Inside_concrete_plain.MI_Inside_concrete_plain"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Holder)
	{
		return;
	}
	const bool bOn = GHolesEnable.GetValueOnGameThread() != 0;
	const FTransform ActorWorld = Buildings->GetDrawActor()->GetActorTransform();
	UWreckSubsystem* Wrecks = World->GetSubsystem<UWreckSubsystem>();
	UBlastFxSubsystem* Fx = World->GetSubsystem<UBlastFxSubsystem>();
	UWallKitSubsystem* KitLayer = World->GetSubsystem<UWallKitSubsystem>();
	FVector Camera = FVector::ZeroVector;
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		Camera = Cam->GetCameraLocation();
	}
	// The walls holed when this game was first seen count as loaded.
	if (PrimedFor != static_cast<const void*>(&Game))
	{
		PrimedFor = static_cast<const void*>(&Game);
		LoadedHoles.Reset();
		for (const TPair<uint32, UBuildingSubsystem::FHoleWall>& Pair : Buildings->GetHoledWalls())
		{
			LoadedHoles.Add(Pair.Key);
		}
	}
	bSettled = true;
	TSet<uint32> Seen;
	static const TMap<uint32, UBuildingSubsystem::FHoleWall> NoWalls;
	const TMap<uint32, UBuildingSubsystem::FHoleWall>& Holed = bOn ? Buildings->GetHoledWalls() : NoWalls;
	for (const TPair<uint32, UBuildingSubsystem::FHoleWall>& Pair : Holed)
	{
		const UBuildingSubsystem::FHoleWall& Info = Pair.Value;
		const auto Found = std::lower_bound(Snapshot.things.begin(), Snapshot.things.end(), Info.Thing,
			[](const colony::ThingView& V, colony::Entity E) { return V.id < E; });
		if (Found == Snapshot.things.end() || Found->id != Info.Thing || Found->holeCount == 0)
		{
			continue;
		}
		const colony::ThingView& View = *Found;
		// The wall's boxes, in metres.
		TArray<VisualMesh::FPart> Parts;
		Buildings->GetWallParts(Info, Parts);
		if (Parts.IsEmpty())
		{
			continue;
		}
		uint8 Dust = 3;
		bool bMetal = false;
		wfx::Pattern Pattern = HolePatternOf(Game, Info.Def, Info.Stuff, Dust, bMetal);
		std::vector<wfx::Box> Boxes;
		// A kit wall breaks along its own laid pieces (docs/design/wall-kits.md): every block, plank, log or sheet is cut by itself.
		const TArray<colony::wallkit::Piece>* KitPieces = KitLayer ? KitLayer->GetPieces(Pair.Key) : nullptr;
		const colony::wallkit::Spec* KitSpec = KitPieces ? KitLayer->GetSpec(KitLayer->GetKitOf(Pair.Key)) : nullptr;
		std::vector<wfx::Laid> KitLaid;
		std::vector<int> KitPieceOf;
		if (KitPieces && KitSpec)
		{
			Pattern = colony::wallkit::holePattern(KitSpec->style);
			const std::vector<colony::wallkit::Piece> All(KitPieces->GetData(), KitPieces->GetData() + KitPieces->Num());
			KitLaid = colony::wallkit::holeBoxes(*KitSpec, All, KitPieceOf);
			const FString KitDust = KitLayer->GetHoleDust(KitLayer->GetKitOf(Pair.Key));
			if (KitDust == TEXT("Metal"))
			{
				Dust = static_cast<uint8>(EImpactDust::Metal);
				bMetal = true;
			}
			else if (KitDust == TEXT("Wood"))
			{
				Dust = static_cast<uint8>(EImpactDust::Wood);
			}
			else if (KitDust == TEXT("Stone"))
			{
				Dust = static_cast<uint8>(EImpactDust::Stone);
			}
		}
		uint64 KitKey = HoleMix(KitLaid.empty() ? 0x6B17ULL : 0x6B18ULL, static_cast<uint64>(Pattern));
		for (const wfx::Laid& One : KitLaid)
		{
			Boxes.push_back(One.box);
		}
		for (const VisualMesh::FPart& Part : Parts)
		{
			if (!KitLaid.empty())
			{
				break;
			}
			wfx::Box Box;
			Box.half = wfx::V3{Part.Size.X * 0.005f, Part.Size.Y * 0.005f, Part.Size.Z * 0.005f};
			Box.centre = wfx::V3{Part.At.X * 0.01f, Part.At.Y * 0.01f, Part.At.Z * 0.01f + Box.half.z};
			Box.yaw = FMath::DegreesToRadians(Part.Rotation.Yaw);
			Boxes.push_back(Box);
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.centre.x));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.centre.y));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.centre.z));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.half.x));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.half.y));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.half.z));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.yaw));
		}
		for (const wfx::Laid& One : KitLaid)
		{
			const wfx::Box& Box = One.box;
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.centre.x));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.centre.y));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.centre.z));
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.half.x) * 3ULL + HoleFloatBits(Box.half.y) * 5ULL + HoleFloatBits(Box.half.z) * 7ULL);
			KitKey = HoleMix(KitKey, HoleFloatBits(Box.yaw) + One.role);
		}
		const TSharedPtr<const wfx::Kit>* KitFound = Kits.Find(KitKey);
		if (!KitFound)
		{
			bSettled = false;
			if (!KitsBuilding.Contains(KitKey) && KitsBuilding.Num() < HoleKitThreads)
			{
				KitsBuilding.Add(KitKey);
				TSharedPtr<FKitQueue, ESPMode::ThreadSafe> Queue = KitsDone;
				const uint32 Seed = static_cast<uint32>(KitKey ^ (KitKey >> 32));
				// Its own short-lived thread (a kit takes 10 to 20 ms). In the shared pool it waited behind the engine's
				// distance field builds for longer than 14 s: shot walls showed no holes at all (PC test at a7a144bb).
				Async(EAsyncExecution::Thread, [Queue, Boxes, KitLaid, Pattern, Seed, KitKey]() {
					TSharedPtr<const wfx::Kit> Made = MakeShared<const wfx::Kit>(KitLaid.empty() ? wfx::makeKit(Boxes, Pattern, Seed) : wfx::makeKitLaid(KitLaid, Pattern, Seed));
					Queue->Enqueue(TPair<uint64, TSharedPtr<const wfx::Kit>>(KitKey, Made));
				});
			}
			continue;
		}
		Seen.Add(Pair.Key);
		// A wall holed when the game was loaded shows its holes without chunks (rubble only); a wall first holed later is
		// live damage and throws its pieces, even when every hit of a burst landed before its kit was ready (PC test at
		// 5ef81c2: 24 shots in 6 frames, no chunks).
		const bool bNew = !Walls.Contains(Pair.Key) && LoadedHoles.Contains(Pair.Key);
		FHoled& Wall = Walls.FindOrAdd(Pair.Key);
		Wall.SeenFrame = Frame;
		Wall.Level = Info.Level;
		Wall.Stuff = Info.Stuff;
		Wall.Dust = Dust;
		Wall.bMetal = bMetal;
		Wall.World = Info.Placed * ActorWorld;
		Wall.bKitWall = !KitLaid.empty();
		Wall.KitPieceOf.Reset();
		for (const int Of : KitPieceOf)
		{
			Wall.KitPieceOf.Add(Of);
		}
		if (Wall.bKitWall)
		{
			// The kit layer drops pieces it was told to hide whenever it lays the walls again: tell it every pass.
			KitLayer->SetHidden(Pair.Key, Wall.KitHidden);
		}
		// The hits, in the wall's frame.
		std::vector<wfx::Hit> Hits;
		uint64 Signature = HoleMix(KitKey, static_cast<uint64>(View.maxHitPoints));
		const FVector PlacedAt = Info.Placed.GetLocation();
		TArray<FVector> HitsWorld;
		for (uint32 H = 0; H < View.holeCount; ++H)
		{
			const colony::HoleView& Hole = Snapshot.holes[View.firstHole + H];
			wfx::Hit One;
			One.at = wfx::V3{Hole.x - static_cast<float>(PlacedAt.X) * 0.01f, Hole.y - static_cast<float>(PlacedAt.Y) * 0.01f, Hole.z - static_cast<float>(PlacedAt.Z) * 0.01f};
			One.at.z = FMath::Clamp(One.at.z, 0.05f, 2.9f);
			One.damage = Hole.damage;
			One.kind = Hole.kind;
			Hits.push_back(One);
			HitsWorld.Add(Wall.World.TransformPosition(FVector(One.at.x * 100.0f, One.at.y * 100.0f, One.at.z * 100.0f)));
			Signature = HoleMix(Signature, static_cast<uint64>(Hole.damage) * 131ULL + Hole.kind);
		}
		// hpBefore from the shown damage, newest last: the hit points it had before each, as the sim logged them.
		int32 Hp = View.hitPoints;
		for (int32 H = static_cast<int32>(Hits.size()) - 1; H >= 0; --H)
		{
			Hp += Hits[static_cast<size_t>(H)].damage;
			Hits[static_cast<size_t>(H)].hpBefore = FMath::Min(Hp, View.maxHitPoints);
		}
		if (!bNew && Wall.Signature == Signature && Wall.KitKey == KitKey)
		{
			continue;
		}
		const bool bKitChanged = Wall.KitKey != KitKey;
		Wall.KitKey = KitKey;
		Wall.Kit = *KitFound;
		Wall.Signature = Signature;
		const wfx::Kit& Kit = *Wall.Kit;
		const wfx::Carved Carved = wfx::carve(Kit, Hits, View.maxHitPoints);
		// What changed since it was last drawn.
		TArray<int32> Knocked, Fell, Back;
		if (Wall.State.Num() != static_cast<int32>(Kit.pieces.size()) || bKitChanged)
		{
			Wall.State.Init(0, static_cast<int32>(Kit.pieces.size()));
			if (!bNew && bKitChanged)
			{
				TakeBack(Pair.Key, TArray<int32>());
			}
		}
		for (int32 P = 0; P < Wall.State.Num(); ++P)
		{
			const uint8 Now = static_cast<uint8>(Carved.state[static_cast<size_t>(P)]);
			if (Wall.State[P] == 0 && Now == 1)
			{
				Knocked.Add(P);
			}
			else if (Wall.State[P] == 0 && Now == 2)
			{
				Fell.Add(P);
			}
			else if (Wall.State[P] != 0 && Now == 0)
			{
				Back.Add(P);
			}
			Wall.State[P] = Now;
		}
		if (Wall.bKitWall)
		{
			// Laid pieces with any gap are drawn here, cut; the rest stay the kit's modelled pieces.
			Wall.KitAffected.Init(false, Wall.KitPieceOf.Num());
			for (size_t P = 0; P < Kit.pieces.size(); ++P)
			{
				const int32 Source = P < Kit.source.size() ? Kit.source[P] : -1;
				if (Carved.state[P] != wfx::PieceState::There && Wall.KitAffected.IsValidIndex(Source))
				{
					Wall.KitAffected[Source] = true;
				}
			}
			Wall.KitHidden.Reset();
			for (int32 L = 0; L < Wall.KitAffected.Num(); ++L)
			{
				if (Wall.KitAffected[L])
				{
					Wall.KitHidden.Add(Wall.KitPieceOf[L]);
				}
			}
			KitLayer->SetHidden(Pair.Key, Wall.KitHidden);
		}
		FLinearColor Color = Buildings->GetStuffColor(Info.Stuff);
		UMaterialInterface* Surface = Buildings->GetWallSurface(Info.Def, Info.Stuff);
		UMaterialInterface* Outer = Surface ? Surface : Buildings->GetSolidMaterial();
		UMaterialInterface* Inside = Pattern == wfx::Pattern::Concrete && ConcreteInside ? ConcreteInside.Get() : (Wrecks ? Wrecks->GetInsideMaterial(Info.Stuff, TEXT("Stony")) : nullptr);
		if (!Inside)
		{
			Inside = Outer;
		}
		DrawWall(Pair.Key, Wall, Carved, Outer, Inside, Color, Surface == nullptr);
		if (!Back.IsEmpty())
		{
			TakeBack(Pair.Key, Back);
		}
		if (bNew)
		{
			// First seen (a load, or the wall came into view): no chunks for holes already there, just rubble under them.
			continue;
		}
		const float Distance = static_cast<float>(FVector::Dist(Camera, Wall.World.GetLocation())) * 0.01f;
		if (Distance <= GHolesChunkRange.GetValueOnGameThread())
		{
			ThrowPieces(Pair.Key, Wall, Carved, Knocked, Fell, Outer, Inside, Color, Surface == nullptr, HitsWorld);
		}
		// Dust where each new piece came out, in the stuff's colour.
		if (Fx && Fx->IsReady() && (!Knocked.IsEmpty() || !Fell.IsEmpty()))
		{
			TMap<int32, float> ByHit;
			for (const int32 P : Knocked)
			{
				ByHit.FindOrAdd(Carved.by[static_cast<size_t>(P)]) += Kit.pieces[static_cast<size_t>(P)].volume;
			}
			const FLinearColor Tint = Color;
			for (const TPair<int32, float>& Each : ByHit)
			{
				if (!HitsWorld.IsValidIndex(Each.Key) || Each.Key >= static_cast<int32>(Carved.push.size()))
				{
					continue;
				}
				const wfx::V3 Push = Carved.push[static_cast<size_t>(Each.Key)];
				const FVector Out = -Wall.World.TransformVectorNoScale(FVector(Push.x, Push.y, Push.z));
				const float Strength = FMath::Clamp(Each.Value * 120.0f, 0.6f, 5.0f);
				Fx->AddSurfaceImpact(HitsWorld[Each.Key], Out, Out, Strength, static_cast<EImpactDust>(Dust), bMetal ? nullptr : &Tint);
				if (Strength > 1.5f)
				{
					Fx->AddDebrisTrail(HitsWorld[Each.Key] - FVector(0.0, 0.0, 30.0), 60.0f * FMath::Sqrt(Strength));
				}
			}
			if (!Fell.IsEmpty())
			{
				FVector Mid = FVector::ZeroVector;
				float Vol = 0.0f;
				for (const int32 P : Fell)
				{
					const wfx::Piece& Piece = Kit.pieces[static_cast<size_t>(P)];
					Mid += FVector(Piece.centre.x, Piece.centre.y, Piece.centre.z) * 100.0f;
					Vol += Piece.volume;
				}
				Mid = Wall.World.TransformPosition(Mid / static_cast<float>(Fell.Num()));
				Fx->AddDebrisTrail(Mid, FMath::Clamp(Vol * 600.0f, 60.0f, 260.0f));
				if (Wall.bMetal && Wall.bKitWall)
				{
					// A steel wall losing a whole section groans as the frame takes the weight.
					if (USoundSubsystem* Sounds = World->GetSubsystem<USoundSubsystem>())
					{
						Sounds->PlayCue(TEXT("SteelWall_Creak"), Mid);
					}
				}
			}
		}
	}
	// Walls no longer struck (mended whole) or gone (wrecked: the wreck's own pieces take over; its chunks stay a while).
	TArray<uint32> Gone;
	for (TPair<uint32, FHoled>& Pair : Walls)
	{
		if (!Seen.Contains(Pair.Key))
		{
			Gone.Add(Pair.Key);
		}
	}
	for (const uint32 Id : Gone)
	{
		FHoled& Wall = Walls[Id];
		if (Wall.bKitWall && KitLayer)
		{
			KitLayer->SetHidden(Id, TArray<int32>());
		}
		if (Wall.Mesh)
		{
			Wall.Mesh->DestroyComponent();
		}
		const colony::Entity Thing = static_cast<colony::Entity>(Id);
		const auto Still = std::lower_bound(Snapshot.things.begin(), Snapshot.things.end(), Thing,
			[](const colony::ThingView& V, colony::Entity E) { return V.id < E; });
		const bool bStanding = Still != Snapshot.things.end() && Still->id == Thing;
		if (bStanding && bOn)
		{
			TakeBack(Id, TArray<int32>());  // mended: its chunks go back into it
		}
		else
		{
			for (FChunk& Chunk : Chunks)
			{
				if (Chunk.Wall == Id)
				{
					Chunk.bOrphan = true;
				}
			}
		}
		Walls.Remove(Id);
	}
	Drawn.Reset();
	Stats.Walls = 0;
	Stats.PiecesGone = 0;
	for (const TPair<uint32, FHoled>& Pair : Walls)
	{
		if (Pair.Value.Mesh)
		{
			Drawn.Add(Pair.Key);
			++Stats.Walls;
			for (const uint8 S : Pair.Value.State)
			{
				Stats.PiecesGone += S != 0 ? 1 : 0;
			}
		}
	}
	Buildings->SetHoleDrawn(Drawn);
}

void UWallHoleSubsystem::DrawWall(uint32 Id, FHoled& Wall, const wfx::Carved& Carved, UMaterialInterface* Outer, UMaterialInterface* Inside, const FLinearColor& Color,
	bool bTinted)
{
	const wfx::Kit& Kit = *Wall.Kit;
	if (!Wall.Mesh)
	{
		Wall.Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Wall.Mesh->SetupAttachment(Holder->GetRootComponent());
		Wall.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wall.Mesh->SetCastShadow(true);
		WetnessShared::MarkBasePiece(Wall.Mesh);
		Wall.Mesh->bUseAsyncCooking = true;
		Wall.Mesh->RegisterComponent();
		Wall.Mesh->SetVisibility(ShownTop < 0 || Wall.Level <= ShownTop);
		ShownTop = -2;  // the rest of the cut is worked out again this frame
	}
	Wall.Mesh->SetWorldTransform(Wall.World);
	TArray<FVector> Pos[3];
	TArray<int32> Tris[3];
	TArray<FVector> Normals[3];
	TArray<FVector2D> UVs[3];
	TArray<FLinearColor> Colors[3];
	const FLinearColor OuterColor = bTinted ? Color : FLinearColor::White;
	// The cut faces' photo inside is tinted toward the stuff colour, never darkened by it: dark stuffs (granite, steel)
	// multiplied the insides and chunks nearly black (PC pictures at 461ff03).
	const FLinearColor InsideColor = FMath::Lerp(Color, FLinearColor::White, 0.65f);
	for (size_t P = 0; P < Kit.pieces.size(); ++P)
	{
		if (Carved.state[P] != wfx::PieceState::There)
		{
			continue;
		}
		if (Wall.bKitWall)
		{
			const int32 Source = P < Kit.source.size() ? Kit.source[P] : -1;
			if (!Wall.KitAffected.IsValidIndex(Source) || !Wall.KitAffected[Source])
			{
				continue;  // whole: the kit's own modelled piece shows
			}
		}
		for (const wfx::Face& Face : Kit.pieces[P].faces)
		{
			bool bShow = false;
			for (const int32 Other : Face.across)
			{
				bShow = bShow || Other < 0 || Carved.state[static_cast<size_t>(Other)] != wfx::PieceState::There;
			}
			if (!bShow)
			{
				continue;
			}
			const int32 S = Face.outer ? 0 : 1;
			HoleAppendFace(Face, FVector::ZeroVector, Face.outer ? OuterColor : InsideColor, !Face.outer, Pos[S], Tris[S], Normals[S], UVs[S], Colors[S]);
		}
	}
	int32 Runs = 0;
	for (const wfx::Bar& Bar : Kit.bars)
	{
		// Bent the way the nearest hit pushed.
		wfx::V3 Bend{0.0f, 0.0f, -1.0f};
		if (!Carved.push.empty())
		{
			Bend = Carved.push.back();
		}
		for (const std::vector<wfx::V3>& Run : wfx::barRuns(Kit, Bar, Carved, Bend))
		{
			HoleAppendBar(Run, Pos[2], Tris[2], Normals[2], UVs[2], Colors[2]);
			++Runs;
		}
	}
	Stats.BarRuns = Runs;
	UMaterialInterface* Materials[3] = {Outer, Inside, BarMaterial ? BarMaterial.Get() : Inside};
	for (int32 S = 0; S < 3; ++S)
	{
		if (Tris[S].IsEmpty())
		{
			Wall.Mesh->ClearMeshSection(S);
			continue;
		}
		Wall.Mesh->CreateMeshSection_LinearColor(S, Pos[S], Tris[S], Normals[S], UVs[S], Colors[S], TArray<FProcMeshTangent>(), false);
		Wall.Mesh->SetMaterial(S, Materials[S]);
	}
	(void)Id;
}

void UWallHoleSubsystem::ThrowPieces(uint32 Id, FHoled& Wall, const wfx::Carved& Carved, const TArray<int32>& Knocked, const TArray<int32>& Fell,
	UMaterialInterface* Outer, UMaterialInterface* Inside, const FLinearColor& Color, bool bTinted, const TArray<FVector>& HitsWorld)
{
	const wfx::Kit& Kit = *Wall.Kit;
	UWorld* World = GetWorld();
	FVector Camera = Wall.World.GetLocation();
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		Camera = Cam->GetCameraLocation();
	}
	const float Distance = static_cast<float>(FVector::Dist(Camera, Wall.World.GetLocation())) * 0.01f;
	const float MinVolume = Distance <= GHolesFullRange.GetValueOnGameThread() ? 0.00015f : 0.0025f;
	const float Throw = GHolesThrow.GetValueOnGameThread();
	int32 Budget = 90;
	for (const int32 P : Knocked)
	{
		const wfx::Piece& Piece = Kit.pieces[static_cast<size_t>(P)];
		if (Piece.volume < MinVolume || Budget <= 0)
		{
			continue;
		}
		--Budget;
		const int32 By = Carved.by[static_cast<size_t>(P)];
		const wfx::V3 PushKit = By >= 0 && By < static_cast<int32>(Carved.push.size()) ? Carved.push[static_cast<size_t>(By)] : wfx::V3{0.0f, -1.0f, 0.0f};
		const FVector Push = Wall.World.TransformVectorNoScale(FVector(PushKit.x, PushKit.y, PushKit.z)).GetSafeNormal();
		const FVector Centre = Wall.World.TransformPosition(FVector(Piece.centre.x, Piece.centre.y, Piece.centre.z) * 100.0f);
		FVector Way;
		float Speed;
		const bool bHasHit = By >= 0 && HitsWorld.IsValidIndex(By);
		if (bHasHit && FVector::DotProduct(Centre - HitsWorld[By], Push) < 10.0f)
		{
			// Spalled off the face struck: thrown back out of it.
			Way = -Push;
			Speed = Random.FRandRange(120.0f, 380.0f);
		}
		else
		{
			// Through the wall: thrown out the far side.
			Way = Push;
			Speed = Random.FRandRange(200.0f, 600.0f);
		}
		const FVector Velocity = (Way + Random.VRand() * 0.45f + FVector(0.0, 0.0, 0.25)).GetSafeNormal() * Speed * Throw;
		SpawnChunk(Id, Wall, {P}, Velocity, Outer, Inside, Color, bTinted);
	}
	// Loose lumps fall as one, sliding off a little.
	TMap<int32, TArray<int32>> Islands;
	for (const int32 P : Fell)
	{
		Islands.FindOrAdd(Carved.island[static_cast<size_t>(P)]).Add(P);
	}
	for (TPair<int32, TArray<int32>>& Island : Islands)
	{
		// A big lump breaks into a few as it goes (each up to about a quarter cubic metre).
		TArray<int32>& Members = Island.Value;
		Members.Sort([&Kit](int32 A, int32 B) { return Kit.pieces[static_cast<size_t>(A)].centre.z > Kit.pieces[static_cast<size_t>(B)].centre.z; });
		TArray<int32> Lump;
		float LumpVolume = 0.0f;
		const auto Drop = [&]() {
			if (Lump.IsEmpty())
			{
				return;
			}
			const FVector Side = Random.VRand().GetSafeNormal2D();
			SpawnChunk(Id, Wall, Lump, Side * Random.FRandRange(20.0f, 90.0f) - FVector(0.0, 0.0, 30.0), Outer, Inside, Color, bTinted);
			++Stats.IslandsFallen;
			Lump.Reset();
			LumpVolume = 0.0f;
		};
		for (const int32 P : Members)
		{
			Lump.Add(P);
			LumpVolume += Kit.pieces[static_cast<size_t>(P)].volume;
			if (LumpVolume > 0.06f)
			{
				Drop();
			}
		}
		Drop();
	}
}

void UWallHoleSubsystem::SpawnChunk(uint32 Id, FHoled& Wall, const TArray<int32>& Pieces, const FVector& Velocity, UMaterialInterface* Outer,
	UMaterialInterface* Inside, const FLinearColor& Color, bool bTinted)
{
	const wfx::Kit& Kit = *Wall.Kit;
	// Room under the cap: the oldest lying chunks go first.
	const int32 Max = FMath::Max(50, GHolesMaxChunks.GetValueOnGameThread());
	while (Chunks.Num() >= Max)
	{
		int32 Oldest = 0;
		for (int32 I = 0; I < Chunks.Num(); ++I)
		{
			if (Chunks[I].bResting && (!Chunks[Oldest].bResting || Chunks[I].Age > Chunks[Oldest].Age))
			{
				Oldest = I;
			}
		}
		if (Chunks[Oldest].Mesh)
		{
			Chunks[Oldest].Mesh->DestroyComponent();
		}
		Chunks.RemoveAtSwap(Oldest);
	}
	FVector Centre = FVector::ZeroVector;
	float Volume = 0.0f;
	FBox Bounds(ForceInit);
	for (const int32 P : Pieces)
	{
		const wfx::Piece& Piece = Kit.pieces[static_cast<size_t>(P)];
		Centre += FVector(Piece.centre.x, Piece.centre.y, Piece.centre.z) * 100.0f * Piece.volume;
		Volume += Piece.volume;
		Bounds += FVector(Piece.lo.x, Piece.lo.y, Piece.lo.z) * 100.0f;
		Bounds += FVector(Piece.hi.x, Piece.hi.y, Piece.hi.z) * 100.0f;
	}
	if (Volume <= 0.0f)
	{
		return;
	}
	Centre /= Volume;
	TArray<FVector> Pos[2];
	TArray<int32> Tris[2];
	TArray<FVector> Normals[2];
	TArray<FVector2D> UVs[2];
	TArray<FLinearColor> Colors[2];
	const FLinearColor OuterColor = bTinted ? Color : FLinearColor::White;
	// The cut faces' photo inside is tinted toward the stuff colour, never darkened by it: dark stuffs (granite, steel)
	// multiplied the insides and chunks nearly black (PC pictures at 461ff03).
	const FLinearColor InsideColor = FMath::Lerp(Color, FLinearColor::White, 0.65f);
	for (const int32 P : Pieces)
	{
		for (const wfx::Face& Face : Kit.pieces[static_cast<size_t>(P)].faces)
		{
			// Faces against another piece of the same lump stay hidden inside it.
			bool bInner = !Face.across.empty();
			for (const int32 Other : Face.across)
			{
				bInner = bInner && Other >= 0 && Pieces.Contains(Other);
			}
			if (bInner)
			{
				continue;
			}
			const int32 S = Face.outer ? 0 : 1;
			HoleAppendFace(Face, Centre, Face.outer ? OuterColor : InsideColor, !Face.outer, Pos[S], Tris[S], Normals[S], UVs[S], Colors[S]);
		}
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder);
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(Volume > 0.0008f);
	Mesh->RegisterComponent();
	UMaterialInterface* Materials[2] = {Outer, Inside};
	for (int32 S = 0; S < 2; ++S)
	{
		if (!Tris[S].IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(S, Pos[S], Tris[S], Normals[S], UVs[S], Colors[S], TArray<FProcMeshTangent>(), false);
			Mesh->SetMaterial(S, Materials[S]);
		}
	}
	Mesh->SetWorldTransform(FTransform(Wall.World.GetRotation(), Wall.World.TransformPosition(Centre)));
	FChunk& Chunk = Chunks.AddDefaulted_GetRef();
	Chunk.Mesh = Mesh;
	Chunk.Wall = Id;
	Chunk.Pieces = Pieces;
	Chunk.Velocity = Velocity;
	const float SpinMax = FMath::Clamp(0.02f / FMath::Max(Volume, 0.0005f) * 60.0f, 40.0f, 700.0f);
	Chunk.Spin = Random.VRand() * Random.FRandRange(SpinMax * 0.3f, SpinMax);
	const FVector Ext = Bounds.GetExtent();
	Chunk.Radius = FMath::Max(2.0f, static_cast<float>(FMath::Min3(Ext.X, Ext.Y, Ext.Z)) * 0.8f);
	Chunk.FootCm = FMath::Max(4.0f, static_cast<float>(FMath::Max(Ext.X, Ext.Y)));
	Chunk.Volume = Volume;
	Chunk.Level = Wall.Level;
	Chunk.Dust = Wall.Dust;
	++Stats.ChunksMade;
}

void UWallHoleSubsystem::TakeBack(uint32 Id, const TArray<int32>& Pieces)
{
	for (int32 I = Chunks.Num() - 1; I >= 0; --I)
	{
		FChunk& Chunk = Chunks[I];
		if (Chunk.Wall != Id)
		{
			continue;
		}
		bool bMatch = Pieces.IsEmpty();
		for (const int32 P : Chunk.Pieces)
		{
			bMatch = bMatch || Pieces.Contains(P);
		}
		if (bMatch)
		{
			if (Chunk.Mesh)
			{
				Chunk.Mesh->DestroyComponent();
			}
			Chunks.RemoveAtSwap(I);
		}
	}
}

float UWallHoleSubsystem::FloorUnder(const FVector& At, int32 Level) const
{
	const USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim())
	{
		return -1.0e9f;
	}
	const colony::Map& Map = Sim->GetSim()->map();
	const FVector Local = (At - Sim->GetWorldOrigin()) * 0.01;
	const int32 X = FMath::Clamp(FMath::FloorToInt32(static_cast<float>(Local.X)), 0, Map.width() - 1);
	const int32 Y = FMath::Clamp(FMath::FloorToInt32(static_cast<float>(Local.Y)), 0, Map.height() - 1);
	int32 L = FMath::Clamp(Level, 0, colony::Map::kLevels - 1);
	// Down through open air to the first floor (an upper floor, or the ground).
	while (L > 0 && Map.terrain(colony::CellPos{X, Y, L}) == colony::Terrain::Air)
	{
		--L;
	}
	float Floor = static_cast<float>(Sim->SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), L).Z);
	if (const float* Pile = RubbleTop.Find(HoleRubbleKey(static_cast<float>(At.X), static_cast<float>(At.Y))))
	{
		if (*Pile > Floor && *Pile < static_cast<float>(At.Z) + 40.0f)
		{
			Floor = *Pile;
		}
	}
	return Floor;
}

void UWallHoleSubsystem::StepChunks(float DeltaTime)
{
	const float Dt = FMath::Min(DeltaTime, 1.0f / 30.0f);
	UBlastFxSubsystem* Fx = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	USoundSubsystem* Sounds = GetWorld() ? GetWorld()->GetSubsystem<USoundSubsystem>() : nullptr;
	int32 Clatters = 0;  // landing sounds this frame (a burst of chunks doesn't play fifty at once)
	int32 Flying = 0;
	for (int32 I = Chunks.Num() - 1; I >= 0; --I)
	{
		FChunk& Chunk = Chunks[I];
		Chunk.Age += DeltaTime;
		if (Chunk.bOrphan)
		{
			Chunk.OrphanAge += DeltaTime;
			if (Chunk.OrphanAge > HoleOrphanSeconds || !Chunk.Mesh)
			{
				if (Chunk.Mesh)
				{
					Chunk.Mesh->DestroyComponent();
				}
				Chunks.RemoveAtSwap(I);
				continue;
			}
		}
		if (Chunk.bResting || !Chunk.Mesh)
		{
			continue;
		}
		++Flying;
		Chunk.Velocity.Z -= HoleGravity * Dt;
		FVector At = Chunk.Mesh->GetComponentLocation() + Chunk.Velocity * Dt;
		FQuat Turn = FQuat(FRotator(Chunk.Spin.Y * Dt, Chunk.Spin.Z * Dt, Chunk.Spin.X * Dt));
		FQuat Rot = Turn * Chunk.Mesh->GetComponentQuat();
		const float Floor = FloorUnder(At, Chunk.Level) + Chunk.Radius;
		if (At.Z <= Floor)
		{
			At.Z = Floor;
			const float Impact = static_cast<float>(-Chunk.Velocity.Z);
			if (!Chunk.bLanded && Fx && Fx->IsReady() && Chunk.Volume > 0.004f && Impact > 250.0f)
			{
				// A heavy lump coming down throws up its own dust.
				Fx->AddSurfaceImpact(At - FVector(0.0, 0.0, Chunk.Radius), FVector::UpVector, FVector::UpVector, FMath::Clamp(Chunk.Volume * 80.0f, 0.6f, 4.0f),
					static_cast<EImpactDust>(Chunk.Dust));
			}
			if (!Chunk.bLanded && Sounds && Chunk.Dust == static_cast<uint8>(EImpactDust::Metal) && Impact > 150.0f && Clatters < 3)
			{
				// Steel wall pieces (Codex Astra 6.3's sounds, sneed 2026-12-14): a scrap of sheet tinkles, a bigger piece
				// clangs on what it lands on (earth, stone, wood, or other steel).
				FString Under = Sounds->SurfaceAt(At, Chunk.Level);
				Under = Under == TEXT("Steel") ? FString(TEXT("Metal")) : Under == TEXT("Stone") || Under == TEXT("Wood") ? Under : FString(TEXT("Dirt"));
				const FString Cue = Chunk.Volume < 0.0006f ? FString(TEXT("SteelDebris_Small")) : TEXT("SteelDebris_") + Under;
				if (Sounds->PlayCue(Cue, At))
				{
					++Clatters;
				}
			}
			Chunk.bLanded = true;
			Chunk.Velocity.Z = Impact * 0.25f;
			Chunk.Velocity.X *= 0.55f;
			Chunk.Velocity.Y *= 0.55f;
			Chunk.Spin *= 0.5f;
			if (Chunk.Velocity.Size() < 60.0f || Chunk.Age > 6.0f)
			{
				// Lies still: settled, it raises the rubble under it so the next one lands on it.
				Chunk.bResting = true;
				At.Z -= Chunk.Radius * 0.25f;
				const float Top = static_cast<float>(At.Z) + Chunk.Radius * 0.6f;
				const int32 Reach = FMath::Clamp(FMath::CeilToInt32(Chunk.FootCm / HoleRubbleCellCm), 0, 4);
				for (int32 DY = -Reach; DY <= Reach; ++DY)
				{
					for (int32 DX = -Reach; DX <= Reach; ++DX)
					{
						float& Pile = RubbleTop.FindOrAdd(HoleRubbleKey(static_cast<float>(At.X) + DX * HoleRubbleCellCm, static_cast<float>(At.Y) + DY * HoleRubbleCellCm), -1.0e9f);
						Pile = FMath::Max(Pile, Top - (FMath::Abs(DX) + FMath::Abs(DY)) * 2.0f);
					}
				}
				// It lies on a face, not on an edge.
				const FRotator R = Rot.Rotator();
				Rot = FQuat(FRotator(FMath::RoundToFloat(R.Pitch / 90.0f) * 90.0f * 0.7f + R.Pitch * 0.3f, R.Yaw,
					FMath::RoundToFloat(R.Roll / 90.0f) * 90.0f * 0.7f + R.Roll * 0.3f));
			}
		}
		Chunk.Mesh->SetWorldLocationAndRotation(At, Rot);
	}
	Stats.ChunksFlying = Flying;
	Stats.ChunksLying = Chunks.Num() - Flying;
}
