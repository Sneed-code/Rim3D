#include "WallKitSubsystem.h"

#include "PhysicsEngine/BodySetup.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "BuildingSubsystem.h"
#include "IsmDiff.h"
#include "LevelsSubsystem.h"
#include "SimSubsystem.h"
#include "WetnessShared.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

#include <vector>

namespace wk = colony::wallkit;

namespace
{
	TAutoConsoleVariable<int32> GWallKitsEnable(TEXT("WallKits.Enable"), 1,
		TEXT("Walls with a photoreal kit laid piece by piece (docs/design/wall-kits.md); 0 draws every wall the old way."));

	TAutoConsoleVariable<int32> GWallKitsLightProxies(TEXT("WallKits.LightProxies"), 1,
		TEXT("Bounced light and reflections see each kit wall as one plain box in its surface, not as its dozens of pieces (docs/design/big-bases.md); 0 the pieces themselves."));

	constexpr int32 WallKitChunkCells = 16;
	// The boxes stay this far inside the wall (metres): rays leaving the wall's face start outside them.
	constexpr float WallKitProxyInset = 0.03f;

	uint64 WallKitCellKey(int32 X, int32 Y, int32 Level)
	{
		return (static_cast<uint64>(static_cast<uint32>(Level)) << 48) ^ (static_cast<uint64>(static_cast<uint32>(X) & 0xFFFFFF) << 24) ^ (static_cast<uint64>(static_cast<uint32>(Y)) & 0xFFFFFF);
	}

	uint64 WallKitMix(uint64 H, uint64 V)
	{
		H ^= V + 0x9E3779B97F4A7C15ULL + (H << 6) + (H >> 2);
		return H;
	}

	uint64 WallKitFloatBits(float F)
	{
		return static_cast<uint64>(FMath::RoundToInt64(static_cast<double>(F) * 1000.0));
	}

	/** The kind's name in assets/wall_kits.json "variants" (as WallKit.h names it). */
	int32 WallKitKindOf(const FString& Name)
	{
		for (int32 K = 0; K < wk::kKinds; ++K)
		{
			if (Name == UTF8_TO_TCHAR(wk::kindName(static_cast<wk::Kind>(K))))
			{
				return K;
			}
		}
		return -1;
	}

	/** The pieces each style can't do without. */
	bool WallKitHasNeeds(const wk::Spec& Spec)
	{
		const auto Has = [&Spec](wk::Kind K) { return Spec.variants[static_cast<int32>(K)] > 0; };
		switch (Spec.style)
		{
			case wk::Style::Masonry: return Has(wk::Kind::Block);
			case wk::Style::Plank: return Has(wk::Kind::Plank) && Has(wk::Kind::Stud) && Has(wk::Kind::Plate);
			case wk::Style::Log: return Has(wk::Kind::Log);
			case wk::Style::Steel: return Has(wk::Kind::Sheet1) && Has(wk::Kind::Post) && Has(wk::Kind::Rail);
		}
		return false;
	}

	/**
	 * The turn a piece's mesh needs on top of the layout's: the FBX import mirrors Blender's -Y (the face the briefs model
	 * outward) to Unreal's +Y, so every piece turns half round to bring its outer face back to the layout's -Y. The corner
	 * angle's heel ends up a quarter turn off from that.
	 */
	float WallKitImportYaw(wk::Kind Kind)
	{
		return Kind == wk::Kind::CornerAngle ? 90.0f : 180.0f;
	}
}

bool UWallKitSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UWallKitSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bridge = Collection.InitializeDependency<USimSubsystem>();
	Collection.InitializeDependency<UBuildingSubsystem>();
}

void UWallKitSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

TStatId UWallKitSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWallKitSubsystem, STATGROUP_Tickables);
}

void UWallKitSubsystem::LoadKits()
{
	if (bLoaded)
	{
		return;
	}
	bLoaded = true;
	const USimSubsystem* Source = Bridge.Get();
	const FString Repo = Source && !Source->GetDataRoot().IsEmpty() ? Source->GetDataRoot() / TEXT("..") : FPaths::ProjectDir() / TEXT("..");
	const FString File = FPaths::ConvertRelativePathToFull(Repo / TEXT("assets/wall_kits.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("WallKits: %s not read; walls drawn the old way"), *File);
		return;
	}
	const TSharedPtr<FJsonObject>* KitsObject = nullptr;
	if (Root->TryGetObjectField(TEXT("kits"), KitsObject))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*KitsObject)->Values)
		{
			const TSharedPtr<FJsonObject> Each = Pair.Value->AsObject();
			if (!Each.IsValid())
			{
				continue;
			}
			FKit Kit;
			Kit.Name = Pair.Key;
			const FString Style = Each->GetStringField(TEXT("style"));
			Kit.Spec.style = Style == TEXT("Plank") ? wk::Style::Plank : Style == TEXT("Log") ? wk::Style::Log : Style == TEXT("Steel") ? wk::Style::Steel : wk::Style::Masonry;
			const auto Num = [&Each](const TCHAR* Key, float& Into)
			{
				double V = 0.0;
				if (Each->TryGetNumberField(Key, V))
				{
					Into = static_cast<float>(V);
				}
			};
			Num(TEXT("course"), Kit.Spec.course);
			Num(TEXT("blockLength"), Kit.Spec.blockLength);
			Num(TEXT("tooth"), Kit.Spec.tooth);
			Num(TEXT("fillRecess"), Kit.Spec.fillRecess);
			Num(TEXT("overhang"), Kit.Spec.overhang);
			Num(TEXT("board"), Kit.Spec.board);
			Num(TEXT("studSpacing"), Kit.Spec.studSpacing);
			Num(TEXT("sheet"), Kit.Spec.sheet);
			Num(TEXT("frame"), Kit.Spec.frame);
			Each->TryGetStringField(TEXT("holeDust"), Kit.HoleDust);
			const TSharedPtr<FJsonObject>* Sounds = nullptr;
			if (Each->TryGetObjectField(TEXT("sounds"), Sounds))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& S : (*Sounds)->Values)
				{
					Kit.Sounds.Add(S.Key, S.Value->AsString());
				}
			}
			// The meshes: <Kit>_<Kind>_<A, B, ...> (or <Kit>_<Kind> for a single one), as many as are imported here.
			Kit.Meshes.SetNum(wk::kKinds);
			const TSharedPtr<FJsonObject>* Variants = nullptr;
			if (Each->TryGetObjectField(TEXT("variants"), Variants))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& V : (*Variants)->Values)
				{
					const int32 KindIndex = WallKitKindOf(V.Key);
					if (KindIndex < 0)
					{
						continue;
					}
					const int32 Want = FMath::Clamp(static_cast<int32>(V.Value->AsNumber()), 0, 26);
					for (int32 I = 0; I < Want; ++I)
					{
						const FString Letter = FString::Chr(static_cast<TCHAR>('A' + I));
						const FString Lettered = Pair.Key + TEXT("_") + V.Key + TEXT("_") + Letter;
						FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Lettered, *Lettered, *Lettered);
						UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
						if (!Mesh && I == 0)
						{
							const FString Plain = Pair.Key + TEXT("_") + V.Key;
							Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), *Plain, *Plain, *Plain);
							Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
						}
						if (!Mesh)
						{
							break;
						}
						Kit.Meshes[KindIndex].Add(Mesh);
						KeepMeshes.Add(Mesh);
					}
					Kit.Spec.variants[KindIndex] = Kit.Meshes[KindIndex].Num();
				}
			}
			Kit.bReady = WallKitHasNeeds(Kit.Spec);
			UE_LOG(LogTemp, Display, TEXT("WallKits: %s %s"), *Kit.Name, Kit.bReady ? TEXT("ready") : TEXT("not imported on this PC (walls drawn the old way)"));
			Stats.Kits += Kit.bReady ? 1 : 0;
			KitByName.Add(Kit.Name, Kits.Add(Kit));
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Use = nullptr;
	if (Root->TryGetArrayField(TEXT("use"), Use))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Use)
		{
			const TSharedPtr<FJsonObject> Each = Value->AsObject();
			if (!Each.IsValid())
			{
				continue;
			}
			const int32* Kit = KitByName.Find(Each->GetStringField(TEXT("kit")));
			if (Kit && Kits[*Kit].bReady)
			{
				UseByName.Add(Each->GetStringField(TEXT("def")) + TEXT("|") + Each->GetStringField(TEXT("stuff")), *Kit);
			}
		}
	}
}

bool UWallKitSubsystem::IsOn()
{
	return GWallKitsEnable.GetValueOnGameThread() != 0;
}

int32 UWallKitSubsystem::KitFor(colony::DefId Def, colony::DefId Stuff)
{
	if (GWallKitsEnable.GetValueOnGameThread() == 0)
	{
		return -1;
	}
	LoadKits();
	const USimSubsystem* Sim = Bridge.Get();
	if (!Sim || !Sim->GetSim() || UseByName.IsEmpty())
	{
		return -1;
	}
	const colony::DefDatabase& Defs = Sim->GetSim()->defs();
	if (UseFor != &Defs)
	{
		UseFor = &Defs;
		UseById.Reset();
		for (const TPair<FString, int32>& Pair : UseByName)
		{
			FString DefName, StuffName;
			Pair.Key.Split(TEXT("|"), &DefName, &StuffName);
			const colony::DefId D = Defs.idOf("Things", TCHAR_TO_UTF8(*DefName));
			const colony::DefId S = Defs.idOf("Things", TCHAR_TO_UTF8(*StuffName));
			if (D.valid() && S.valid())
			{
				UseById.Add((static_cast<uint64>(D.value) << 32) | S.value, Pair.Value);
			}
		}
	}
	if (!Def.valid() || !Stuff.valid())
	{
		return -1;
	}
	const int32* Found = UseById.Find((static_cast<uint64>(Def.value) << 32) | Stuff.value);
	return Found ? *Found : -1;
}

FString UWallKitSubsystem::GetSound(int32 Kit, const FString& Event) const
{
	if (!Kits.IsValidIndex(Kit))
	{
		return FString();
	}
	const FString* Found = Kits[Kit].Sounds.Find(Event);
	return Found ? *Found : FString();
}

const TArray<wk::Piece>* UWallKitSubsystem::GetPieces(uint32 Id) const
{
	const FLaid* Found = Laid.Find(Id);
	return Found ? &Found->Pieces : nullptr;
}

int32 UWallKitSubsystem::GetKitOf(uint32 Id) const
{
	const FLaid* Found = Laid.Find(Id);
	return Found ? Found->Kit : -1;
}

void UWallKitSubsystem::SetHidden(uint32 Id, const TArray<int32>& Pieces)
{
	const TArray<int32>* Now = Hidden.Find(Id);
	if ((Now == nullptr && Pieces.IsEmpty()) || (Now && *Now == Pieces))
	{
		return;
	}
	if (Pieces.IsEmpty())
	{
		Hidden.Remove(Id);
	}
	else
	{
		Hidden.Add(Id, Pieces);
	}
	if (const FLaid* Wall = Laid.Find(Id))
	{
		DirtyChunks.Add(Wall->Chunk);  // redrawn on the next tick
	}
}

int32 UWallKitSubsystem::CountDrawn() const
{
	int32 Count = 0;
	for (const TPair<int32, FChunkDraw>& Pair : Chunks)
	{
		for (const TPair<UStaticMesh*, FPieces>& Each : Pair.Value.Pieces)
		{
			Count += Each.Value.Component ? Each.Value.Component->GetInstanceCount() : 0;
		}
	}
	return Count;
}

void UWallKitSubsystem::DropChunk(int32 ChunkKey)
{
	if (FChunkDraw* Chunk = Chunks.Find(ChunkKey))
	{
		for (TPair<UStaticMesh*, FPieces>& C : Chunk->Pieces)
		{
			if (C.Value.Component)
			{
				C.Value.Component->DestroyComponent();
			}
		}
		for (TPair<uint32, FPieces>& C : Chunk->Proxies)
		{
			if (C.Value.Component)
			{
				C.Value.Component->DestroyComponent();
			}
		}
		Chunks.Remove(ChunkKey);
	}
}

void UWallKitSubsystem::Clear()
{
	TArray<int32> All;
	Chunks.GetKeys(All);
	for (const int32 C : All)
	{
		DropChunk(C);
	}
	Laid.Reset();
	ByCell.Reset();
	ChunkWalls.Reset();
	DirtyChunks.Reset();
	Hidden.Reset();
	Cut.Reset();
	BuiltSignature = 0;
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
}

void UWallKitSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	USimSubsystem* Sim = Bridge.Get();
	if (!Buildings || !Sim || !Sim->GetSim() || !Buildings->IsBuilt() || !Buildings->GetDrawActor())
	{
		if (Holder)
		{
			Clear();
		}
		return;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	const double Start = FPlatformTime::Seconds();
	const bool bProxies = GWallKitsLightProxies.GetValueOnGameThread() != 0;
	if (bProxies != bProxiesDrawn)
	{
		bProxiesDrawn = bProxies;
		TArray<int32> All;
		Chunks.GetKeys(All);
		for (const int32 C : All)
		{
			DropChunk(C);
			DirtyChunks.Add(C);
		}
	}
	if (Buildings->GetKitWallsSignature() != BuiltSignature)
	{
		BuiltSignature = Buildings->GetKitWallsSignature();
		Relay();
	}
	if (Buildings->GetCutSerial() != CutSerial)
	{
		CutSerial = Buildings->GetCutSerial();
		TSet<uint32> Now;
		for (const TPair<uint32, FLaid>& Pair : Laid)
		{
			const FLaid& Wall = Pair.Value;
			if (Buildings->IsCut(static_cast<colony::Entity>(Pair.Key), static_cast<float>(Wall.X) + 0.5f, static_cast<float>(Wall.Y) + 0.5f, Wall.Level))
			{
				Now.Add(Pair.Key);
			}
			if (Now.Contains(Pair.Key) != Cut.Contains(Pair.Key))
			{
				DirtyChunks.Add(Wall.Chunk);
			}
		}
		Cut = MoveTemp(Now);
	}
	if (!DirtyChunks.IsEmpty())
	{
		for (const int32 C : DirtyChunks)
		{
			const TSet<uint32>* Walls = ChunkWalls.Find(C);
			if (!Walls || Walls->IsEmpty())
			{
				ChunkWalls.Remove(C);
				DropChunk(C);
			}
			else
			{
				RebuildChunk(C);
			}
		}
		DirtyChunks.Reset();
		Stats.Walls = Laid.Num();
		Stats.Pieces = 0;
		Stats.Hidden = 0;
		Stats.Components = 0;
		Stats.Proxies = 0;
		for (const TPair<uint32, FLaid>& Pair : Laid)
		{
			Stats.Pieces += Pair.Value.Pieces.Num();
		}
		for (const TPair<uint32, TArray<int32>>& Pair : Hidden)
		{
			Stats.Hidden += Pair.Value.Num();
		}
		for (const TPair<int32, FChunkDraw>& Pair : Chunks)
		{
			Stats.Components += Pair.Value.Pieces.Num() + Pair.Value.Proxies.Num();
			for (const TPair<uint32, FPieces>& Proxy : Pair.Value.Proxies)
			{
				Stats.Proxies += Proxy.Value.Component ? Proxy.Value.Component->GetInstanceCount() : 0;
			}
		}
		Stats.LastMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		Stats.SlowestMs = FMath::Max(Stats.SlowestMs, Stats.LastMs);
		ShownTop = -2;  // re-apply the cut below
	}
	// Levels cut away above the one looked at hide their walls too.
	const int32 Top = ULevelsSubsystem::TopShownLevel(World);
	const int32 Low = ULevelsSubsystem::LowWallsLevel(World);
	if (Top != ShownTop || Low != ShownLow)
	{
		ShownTop = Top;
		ShownLow = Low;
		for (TPair<int32, FChunkDraw>& Pair : Chunks)
		{
			const int32 Level = Pair.Key / 1000000;
			// The walls of the storey looked at may be drawn low instead (URoomViewSubsystem).
			const bool bShow = (Top < 0 || Level <= Top) && Level != Low;
			for (TPair<UStaticMesh*, FPieces>& Comp : Pair.Value.Pieces)
			{
				if (Comp.Value.Component)
				{
					Comp.Value.Component->SetVisibility(bShow);
				}
			}
			for (TPair<uint32, FPieces>& Comp : Pair.Value.Proxies)
			{
				// Never seen itself; a level cut away leaves the light too.
				if (Comp.Value.Component)
				{
					Comp.Value.Component->SetAffectIndirectLightingWhileHidden(bShow);
				}
			}
		}
	}
}

void UWallKitSubsystem::Relay()
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (!Buildings || !Buildings->GetDrawActor())
	{
		return;
	}
	const FTransform ActorWorld = Buildings->GetDrawActor()->GetActorTransform();
	const TMap<uint32, UBuildingSubsystem::FKitWall>& Walls = Buildings->GetKitWalls();
	const bool bAll = !FIsmDiff::IsOn() || !ActorWorld.Equals(LaidWorld, 0.0) || Laid.IsEmpty();
	LaidWorld = ActorWorld;

	// Which walls are new, changed or gone, by level.
	TMap<int32, std::vector<wk::CellXY>> Changed;
	TSet<uint32> Relays;
	for (auto It = Laid.CreateIterator(); It; ++It)
	{
		if (!Walls.Contains(It.Key()))
		{
			Changed.FindOrAdd(It.Value().Level).push_back({It.Value().X, It.Value().Y});
			if (TSet<uint32>* In = ChunkWalls.Find(It.Value().Chunk))
			{
				In->Remove(It.Key());
			}
			DirtyChunks.Add(It.Value().Chunk);
			Hidden.Remove(It.Key());
			It.RemoveCurrent();
		}
	}
	// Every kit wall's cell, by level, for the layout's look-ups along runs.
	ByCell.Reset();
	for (const TPair<uint32, UBuildingSubsystem::FKitWall>& Pair : Walls)
	{
		const UBuildingSubsystem::FKitWall& Wall = Pair.Value;
		ByCell.Add(WallKitCellKey(Wall.X, Wall.Y, Wall.Level), Pair.Key);
		const FLaid* Old = Laid.Find(Pair.Key);
		if (bAll)
		{
			Relays.Add(Pair.Key);
		}
		else if (!Old || Old->WallSignature != Wall.Signature)
		{
			Changed.FindOrAdd(Wall.Level).push_back({Wall.X, Wall.Y});
			if (Old && Old->Level != Wall.Level)
			{
				Changed.FindOrAdd(Old->Level).push_back({Old->X, Old->Y});
			}
		}
	}
	// And the walls in line with those, whose courses and boards run on through them. The rest stay as they are.
	for (const TPair<int32, std::vector<wk::CellXY>>& Pair : Changed)
	{
		const int32 Level = Pair.Key;
		const std::vector<wk::CellXY> Affected = wk::affectedCells(Pair.Value, [this, Level](int X, int Y) { return ByCell.Contains(WallKitCellKey(X, Y, Level)); });
		for (const wk::CellXY& C : Affected)
		{
			if (const uint32* Id = ByCell.Find(WallKitCellKey(C.x, C.y, Level)))
			{
				Relays.Add(*Id);
			}
		}
	}
	Stats.Relaid += Relays.Num();
	for (const uint32 Id : Relays)
	{
		const UBuildingSubsystem::FKitWall& Wall = Walls.FindChecked(Id);
		if (!Kits.IsValidIndex(Wall.Kit))
		{
			continue;
		}
		const int32 Level = Wall.Level;
		const wk::Query Query = [this, &Walls, Level](int X, int Y) {
			const uint32* Found = ByCell.Find(WallKitCellKey(X, Y, Level));
			const UBuildingSubsystem::FKitWall* At = Found ? Walls.Find(*Found) : nullptr;
			return At ? At->Sides : wk::CellSides();
		};
		wk::Cell Cell;
		Cell.x = Wall.X;
		Cell.y = Wall.Y;
		Cell.storey = Wall.Level;
		Cell.outsideX = Wall.OutsideX;
		Cell.outsideY = Wall.OutsideY;
		const std::vector<wk::Piece> Pieces = wk::laidSoFar(wk::layout(Kits[Wall.Kit].Spec, Cell, Query), Wall.Grown);
		FLaid L;
		L.Kit = Wall.Kit;
		L.Level = Level;
		L.X = Wall.X;
		L.Y = Wall.Y;
		L.Cell = Cell;
		L.Sides = Wall.Sides;
		L.Stuff = Wall.Stuff;
		L.WallSignature = Wall.Signature;
		L.bWhole = Wall.Grown >= 1.0f;
		L.World = Wall.Placed * ActorWorld;
		L.Chunk = Level * 1000000 + FMath::FloorToInt32(static_cast<float>(Wall.X) / WallKitChunkCells) * 1000 + FMath::FloorToInt32(static_cast<float>(Wall.Y) / WallKitChunkCells);
		uint64 H = WallKitMix(static_cast<uint64>(Wall.Kit) + 1ULL, static_cast<uint64>(FMath::RoundToInt64(L.World.GetLocation().Z)));
		H = WallKitMix(H, static_cast<uint64>(FMath::RoundToInt64(L.World.GetLocation().X)) * 7ULL + static_cast<uint64>(FMath::RoundToInt64(L.World.GetLocation().Y)));
		L.Pieces.Reserve(static_cast<int32>(Pieces.size()));
		for (const wk::Piece& P : Pieces)
		{
			L.Pieces.Add(P);
			H = WallKitMix(H, static_cast<uint64>(P.kind) * 64ULL + P.variant);
			H = WallKitMix(H, WallKitFloatBits(P.box.centre.x) * 3ULL + WallKitFloatBits(P.box.centre.y) * 5ULL + WallKitFloatBits(P.box.centre.z) * 7ULL);
			H = WallKitMix(H, WallKitFloatBits(P.box.half.x) * 11ULL + WallKitFloatBits(P.box.half.z) * 13ULL + WallKitFloatBits(P.box.yaw));
		}
		L.Signature = H;
		const FLaid* Old = Laid.Find(Id);
		if (!Old || Old->Signature != L.Signature)
		{
			// Hidden pieces of a wall whose pieces changed no longer match: UWallHoleSubsystem sets them again.
			Hidden.Remove(Id);
		}
		if (Old && Old->Chunk != L.Chunk)
		{
			if (TSet<uint32>* In = ChunkWalls.Find(Old->Chunk))
			{
				In->Remove(Id);
			}
			DirtyChunks.Add(Old->Chunk);
		}
		// A change beside a wall can change its stand-in (its Sides) even where its pieces stay the same.
		if (!Old || Old->Signature != L.Signature || Old->Chunk != L.Chunk || Old->WallSignature != L.WallSignature)
		{
			DirtyChunks.Add(L.Chunk);
		}
		ChunkWalls.FindOrAdd(L.Chunk).Add(Id);
		Laid.Add(Id, MoveTemp(L));
	}
}

UInstancedStaticMeshComponent* UWallKitSubsystem::MakePieces(UStaticMesh* Mesh)
{
	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(Holder);
	Comp->SetStaticMesh(Mesh);
	Comp->SetMobility(EComponentMobility::Movable);
	WetnessShared::MarkBasePiece(Comp);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Pieces with their simple box (GunArt "boxCollision"): solid to loose things in the world's physics only, as
	// UBuildingSubsystem's measured models are (ragdolls, wrecks, thrown things, wall chunks of other walls).
	if (Mesh->GetBodySetup() && Mesh->GetBodySetup()->AggGeom.BoxElems.Num() > 0)
	{
		Comp->SetCollisionObjectType(ECC_WorldStatic);
		Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
		Comp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		Comp->SetCollisionResponseToChannel(ECC_Destructible, ECR_Block);
		Comp->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetCastShadow(true);
	// Bounced light and reflections see the plain boxes instead (RebuildProxies): a big base has a hundred thousand pieces,
	// too many to trace, and Unreal drops pieces that small from its ray traced world a few steps away, letting light through.
	Comp->bAffectDistanceFieldLighting = !bProxiesDrawn;
	Comp->SetVisibleInRayTracing(!bProxiesDrawn);
	Comp->SetAffectDynamicIndirectLighting(!bProxiesDrawn);
	Comp->SetupAttachment(Holder->GetRootComponent());
	Comp->RegisterComponent();
	return Comp;
}

void UWallKitSubsystem::RebuildChunk(int32 ChunkKey)
{
	FChunkDraw& Chunk = Chunks.FindOrAdd(ChunkKey);
	++Stats.Rebuilds;
	TMap<UStaticMesh*, TArray<FTransform>> ByMesh;
	for (const uint32 Id : ChunkWalls.FindChecked(ChunkKey))
	{
		const FLaid* Wall = Laid.Find(Id);
		if (!Wall || !Kits.IsValidIndex(Wall->Kit) || Cut.Contains(Id))
		{
			continue;
		}
		const FKit& Kit = Kits[Wall->Kit];
		const TArray<int32>* Hide = Hidden.Find(Id);
		for (int32 I = 0; I < Wall->Pieces.Num(); ++I)
		{
			const wk::Piece& P = Wall->Pieces[I];
			if (Hide && (Hide->Contains(I) || (P.attach >= 0 && Hide->Contains(P.attach))))
			{
				continue;
			}
			const int32 KindIndex = static_cast<int32>(P.kind);
			if (!Kit.Meshes.IsValidIndex(KindIndex) || Kit.Meshes[KindIndex].IsEmpty())
			{
				continue;
			}
			UStaticMesh* Mesh = Kit.Meshes[KindIndex][FMath::Min<int32>(P.variant, Kit.Meshes[KindIndex].Num() - 1)];
			const colony::wallfx::V3 Nominal = wk::nominalSize(P.kind, Kit.Spec.course);
			const FVector Scale(P.box.half.x * 2.0f / FMath::Max(Nominal.x, 0.001f), P.box.half.y * 2.0f / FMath::Max(Nominal.y, 0.001f),
				P.box.half.z * 2.0f / FMath::Max(Nominal.z, 0.001f));
			const FRotator Turn(0.0, FMath::RadiansToDegrees(P.box.yaw) + WallKitImportYaw(P.kind), 0.0);
			const FTransform Local(Turn, FVector(P.box.centre.x * 100.0f, P.box.centre.y * 100.0f, P.box.centre.z * 100.0f), Scale);
			ByMesh.FindOrAdd(Mesh).Add(Local * Wall->World);
		}
	}
	const auto Count = [this](const FIsmDiff::FResult& Did) {
		Stats.PiecesAdded += Did.Added;
		Stats.PiecesRemoved += Did.Removed;
	};
	for (TPair<UStaticMesh*, FPieces>& Pair : Chunk.Pieces)
	{
		if (Pair.Value.Component && !ByMesh.Contains(Pair.Key))
		{
			Count(Pair.Value.Diff.Apply(*Pair.Value.Component, TArray<FTransform>()));
		}
	}
	for (const TPair<UStaticMesh*, TArray<FTransform>>& Pair : ByMesh)
	{
		FPieces& Drawn = Chunk.Pieces.FindOrAdd(Pair.Key);
		if (!Drawn.Component)
		{
			Drawn.Component = MakePieces(Pair.Key);
		}
		Count(Drawn.Diff.Apply(*Drawn.Component, Pair.Value));
	}
	if (bProxiesDrawn)
	{
		RebuildProxies(ChunkKey, Chunk);
	}
}

void UWallKitSubsystem::RebuildProxies(int32 ChunkKey, FChunkDraw& Chunk)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Buildings = World ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (!ProxyBox)
	{
		ProxyBox = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!Buildings || !ProxyBox)
	{
		return;
	}
	// In metres round the draw actor's origin, so runs of walls join into one box each.
	TMap<uint32, std::vector<wk::Slab>> ByStuff;
	for (const uint32 Id : ChunkWalls.FindChecked(ChunkKey))
	{
		const FLaid* Wall = Laid.Find(Id);
		if (!Wall || !Wall->bWhole || !Kits.IsValidIndex(Wall->Kit))
		{
			continue;
		}
		std::vector<bool> Gone;
		if (const TArray<int32>* Hide = Hidden.Find(Id))
		{
			Gone.assign(static_cast<size_t>(Wall->Pieces.Num()), false);
			for (const int32 P : *Hide)
			{
				if (Wall->Pieces.IsValidIndex(P))
				{
					Gone[static_cast<size_t>(P)] = true;
				}
			}
		}
		const std::vector<wk::Piece> Pieces(Wall->Pieces.GetData(), Wall->Pieces.GetData() + Wall->Pieces.Num());
		const FVector At = Wall->World.GetLocation() - LaidWorld.GetLocation();
		const float X = static_cast<float>(At.X * 0.01);
		const float Y = static_cast<float>(At.Y * 0.01);
		const float Z = static_cast<float>(At.Z * 0.01);
		std::vector<wk::Slab>& Into = ByStuff.FindOrAdd(Wall->Stuff.value);
		for (const wk::Slab& Each : wk::lightSlabs(Kits[Wall->Kit].Spec, Wall->Cell, Wall->Sides, Pieces, Gone))
		{
			Into.push_back({{Each.min.x + X, Each.min.y + Y, Each.min.z + Z}, {Each.max.x + X, Each.max.y + Y, Each.max.z + Z}});
		}
	}
	for (TPair<uint32, FPieces>& Pair : Chunk.Proxies)
	{
		if (Pair.Value.Component && !ByStuff.Contains(Pair.Key))
		{
			Pair.Value.Diff.Apply(*Pair.Value.Component, TArray<FTransform>());
		}
	}
	for (const TPair<uint32, std::vector<wk::Slab>>& Pair : ByStuff)
	{
		TArray<FTransform> Boxes;
		for (const wk::Slab& Box : wk::joinSlabs(Pair.Value, WallKitProxyInset))
		{
			const FVector Low(Box.min.x, Box.min.y, Box.min.z);
			const FVector High(Box.max.x, Box.max.y, Box.max.z);
			// The engine's cube is 1 m, its origin in its middle.
			Boxes.Add(FTransform(FQuat::Identity, (Low + High) * 50.0 + LaidWorld.GetLocation(), High - Low));
		}
		FPieces& Drawn = Chunk.Proxies.FindOrAdd(Pair.Key);
		if (!Drawn.Component)
		{
			colony::DefId Stuff;
			Stuff.value = Pair.Key;
			UMaterialInterface* Surface = Buildings->GetStuffSurface(Stuff);
			UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(Holder);
			Comp->SetStaticMesh(ProxyBox);
			Comp->SetMaterial(0, Surface ? Surface : Buildings->GetSolidMaterial());
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCanEverAffectNavigation(false);
			Comp->SetCastShadow(false);
			Comp->SetHiddenInGame(true);
			Comp->SetVisibleInRayTracing(true);
			Comp->bAffectDistanceFieldLighting = true;
			Comp->SetAffectIndirectLightingWhileHidden(true);
			Comp->SetupAttachment(Holder->GetRootComponent());
			Comp->RegisterComponent();
			Drawn.Component = Comp;
		}
		Drawn.Diff.Apply(*Drawn.Component, Boxes);
	}
}
