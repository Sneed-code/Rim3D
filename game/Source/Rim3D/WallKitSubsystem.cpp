#include "WallKitSubsystem.h"

#include "PhysicsEngine/BodySetup.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "BuildingSubsystem.h"
#include "LevelsSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

namespace wk = colony::wallkit;

namespace
{
	TAutoConsoleVariable<int32> GWallKitsEnable(TEXT("WallKits.Enable"), 1,
		TEXT("Walls with a photoreal kit laid piece by piece (docs/design/wall-kits.md); 0 draws every wall the old way."));

	constexpr int32 WallKitChunkCells = 16;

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
		if (FChunkDraw* Chunk = Chunks.Find(Wall->Chunk))
		{
			Chunk->Signature = 0;  // redrawn on the next tick
		}
	}
	bDirty = true;
}

void UWallKitSubsystem::Clear()
{
	for (TPair<int32, FChunkDraw>& Pair : Chunks)
	{
		for (TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& C : Pair.Value.Components)
		{
			if (C.Value)
			{
				C.Value->DestroyComponent();
			}
		}
	}
	Chunks.Reset();
	Laid.Reset();
	Hidden.Reset();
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
		bDirty = true;
	}
	if (Buildings->GetKitWallsSignature() != BuiltSignature)
	{
		BuiltSignature = Buildings->GetKitWallsSignature();
		Relay();
		bDirty = true;
	}
	if (bDirty)
	{
		bDirty = false;
		// Chunks whose pieces or hidden pieces changed.
		TMap<int32, uint64> Want;
		for (const TPair<uint32, FLaid>& Pair : Laid)
		{
			uint64& H = Want.FindOrAdd(Pair.Value.Chunk);
			H += WallKitMix(Pair.Value.Signature, static_cast<uint64>(Pair.Key));
			if (const TArray<int32>* Hide = Hidden.Find(Pair.Key))
			{
				for (const int32 P : *Hide)
				{
					H += WallKitMix(static_cast<uint64>(Pair.Key) * 31ULL, static_cast<uint64>(P) + 1ULL);
				}
			}
		}
		TArray<int32> Stale;
		for (TPair<int32, FChunkDraw>& Pair : Chunks)
		{
			if (!Want.Contains(Pair.Key))
			{
				Stale.Add(Pair.Key);
			}
		}
		for (const int32 C : Stale)
		{
			for (TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& Comp : Chunks[C].Components)
			{
				if (Comp.Value)
				{
					Comp.Value->DestroyComponent();
				}
			}
			Chunks.Remove(C);
		}
		for (const TPair<int32, uint64>& Pair : Want)
		{
			FChunkDraw& Chunk = Chunks.FindOrAdd(Pair.Key);
			if (Chunk.Signature != Pair.Value || Chunk.Components.IsEmpty())
			{
				Chunk.Signature = Pair.Value;
				RebuildChunk(Pair.Key);
			}
		}
		Stats.Walls = Laid.Num();
		Stats.Pieces = 0;
		Stats.Hidden = 0;
		Stats.Components = 0;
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
			Stats.Components += Pair.Value.Components.Num();
		}
		ShownTop = -2;  // re-apply the cut below
	}
	// Levels cut away above the one looked at hide their walls too.
	const int32 Top = ULevelsSubsystem::TopShownLevel(World);
	if (Top != ShownTop)
	{
		ShownTop = Top;
		for (TPair<int32, FChunkDraw>& Pair : Chunks)
		{
			const int32 Level = Pair.Key / 1000000;
			for (TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& Comp : Pair.Value.Components)
			{
				if (Comp.Value)
				{
					Comp.Value->SetVisibility(Top < 0 || Level <= Top);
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
	// Every kit wall's cell, by level, for the layout's look-ups along runs.
	TMap<uint64, const UBuildingSubsystem::FKitWall*> ByCell;
	const auto CellKey = [](int32 X, int32 Y, int32 Level) {
		return (static_cast<uint64>(static_cast<uint32>(Level)) << 48) ^ (static_cast<uint64>(static_cast<uint32>(X) & 0xFFFFFF) << 24) ^ (static_cast<uint64>(static_cast<uint32>(Y)) & 0xFFFFFF);
	};
	for (const TPair<uint32, UBuildingSubsystem::FKitWall>& Pair : Walls)
	{
		ByCell.Add(CellKey(Pair.Value.X, Pair.Value.Y, Pair.Value.Level), &Pair.Value);
	}
	TMap<uint32, FLaid> Next;
	for (const TPair<uint32, UBuildingSubsystem::FKitWall>& Pair : Walls)
	{
		const UBuildingSubsystem::FKitWall& Wall = Pair.Value;
		if (!Kits.IsValidIndex(Wall.Kit))
		{
			continue;
		}
		const int32 Level = Wall.Level;
		const wk::Query Query = [&ByCell, &CellKey, Level](int X, int Y) {
			const UBuildingSubsystem::FKitWall* const* Found = ByCell.Find(CellKey(X, Y, Level));
			return Found ? (*Found)->Sides : wk::CellSides();
		};
		wk::Cell Cell;
		Cell.x = Wall.X;
		Cell.y = Wall.Y;
		Cell.storey = Wall.Level;
		Cell.outsideX = Wall.OutsideX;
		Cell.outsideY = Wall.OutsideY;
		const std::vector<wk::Piece> Pieces = wk::layout(Kits[Wall.Kit].Spec, Cell, Query);
		FLaid L;
		L.Kit = Wall.Kit;
		L.Level = Level;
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
		Next.Add(Pair.Key, MoveTemp(L));
	}
	// Hidden pieces of walls whose pieces changed no longer match: UWallHoleSubsystem sets them again.
	for (TPair<uint32, TArray<int32>>& Pair : Hidden)
	{
		const FLaid* Old = Laid.Find(Pair.Key);
		const FLaid* New = Next.Find(Pair.Key);
		if (!Old || !New || Old->Signature != New->Signature)
		{
			Pair.Value.Reset();
		}
	}
	for (auto It = Hidden.CreateIterator(); It; ++It)
	{
		if (It->Value.IsEmpty())
		{
			It.RemoveCurrent();
		}
	}
	Laid = MoveTemp(Next);
}

void UWallKitSubsystem::RebuildChunk(int32 ChunkKey)
{
	FChunkDraw& Chunk = Chunks.FindOrAdd(ChunkKey);
	for (TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& Comp : Chunk.Components)
	{
		if (Comp.Value)
		{
			Comp.Value->ClearInstances();
		}
	}
	++Stats.Rebuilds;
	TMap<UStaticMesh*, TArray<FTransform>> ByMesh;
	for (const TPair<uint32, FLaid>& Pair : Laid)
	{
		const FLaid& Wall = Pair.Value;
		if (Wall.Chunk != ChunkKey || !Kits.IsValidIndex(Wall.Kit))
		{
			continue;
		}
		const FKit& Kit = Kits[Wall.Kit];
		const TArray<int32>* Hide = Hidden.Find(Pair.Key);
		for (int32 I = 0; I < Wall.Pieces.Num(); ++I)
		{
			const wk::Piece& P = Wall.Pieces[I];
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
			ByMesh.FindOrAdd(Mesh).Add(Local * Wall.World);
		}
	}
	for (TPair<UStaticMesh*, TArray<FTransform>>& Pair : ByMesh)
	{
		UInstancedStaticMeshComponent*& Comp = Chunk.Components.FindOrAdd(Pair.Key);
		if (!Comp)
		{
			Comp = NewObject<UInstancedStaticMeshComponent>(Holder);
			Comp->SetStaticMesh(Pair.Key);
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			// Pieces with their simple box (GunArt "boxCollision"): solid to loose things in the world's physics only, as
			// UBuildingSubsystem's measured models are (ragdolls, wrecks, thrown things, wall chunks of other walls).
			if (Pair.Key->GetBodySetup() && Pair.Key->GetBodySetup()->AggGeom.BoxElems.Num() > 0)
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
			Comp->bAffectDistanceFieldLighting = true;
			Comp->SetupAttachment(Holder->GetRootComponent());
			Comp->RegisterComponent();
		}
		Comp->AddInstances(Pair.Value, false, true);
	}
}
