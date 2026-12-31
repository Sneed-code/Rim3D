#include "LavaSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "FrameCost.h"
#include "LavaFxData.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellGasSubsystem.h"
#include "WindSubsystem.h"

#include "ColonySim/Disasters.h"
#include "ColonySim/Events.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/VolcanoShape.h"

#include <algorithm>

namespace
{
	TAutoConsoleVariable<int32> GLavaDraw(TEXT("Lava.Draw"), 1, TEXT("1 draws lava and the volcano, 0 nothing of it."), ECVF_Default);
	TAutoConsoleVariable<int32> GLavaChunks(TEXT("Lava.Chunks"), 10, TEXT("Blocks of flowing lava laid afresh a frame at most, the nearest first."), ECVF_Default);
	TAutoConsoleVariable<float> GLavaSteps(TEXT("Lava.Steps"), 64.0f, TEXT("Steps the eye takes through the column of smoke (24 rough, 64 as made, 128 at most)."), ECVF_Default);
	TAutoConsoleVariable<float> GLavaAsh(TEXT("Lava.Ash"), 1.0f, TEXT("How many flakes of ash are seen falling, times the usual (0 none)."), ECVF_Default);

	constexpr int32 LavaSide = colony::LavaField::kChunk;
	constexpr int32 LavaFirstChunks = 40;    // blocks not seen before are laid faster: an eruption one comes back to
	constexpr float LavaSkirt = 0.20f;       // metres its edge dives under the ground
	constexpr float LavaLift = 0.03f;        // and cold rock that is ground by now stands over it
	constexpr float LavaFarLift = 0.5f;      // over the coarse land of another tile
	constexpr int32 LavaLamps = 6;           // the first is the crater's
	constexpr int32 LavaSteamMost = 4;
	constexpr int32 LavaHolesMost = 5;       // of the holes that always steam, drawn at once
	constexpr double LavaHoleSeen = 320.0;   // metres
	constexpr int32 LavaFlakes = 900;
	constexpr double LavaFlakeWide = 26.0;   // metres: the block of falling ash round the eye
	constexpr double LavaFlakeTall = 14.0;
	constexpr uint64 LavaLoopRumble = 0x564f4c00ull;
	constexpr uint64 LavaLoopRoar = 0x564f4c01ull;
	constexpr uint64 LavaLoopFlow = 0x564f4c02ull;
	constexpr int32 LavaFarTile = -2;

	uint64 LavaKey(int32 Tile, int32 Chunk) { return (static_cast<uint64>(static_cast<uint32>(Tile + 8)) << 32) | static_cast<uint32>(Chunk); }

	/** 0 to 1, the same for the same numbers. */
	float LavaUnit(int32 I, uint32 Salt) { return colony::VolcanoShape::hash((static_cast<uint64>(static_cast<uint32>(I)) << 32 | Salt) * 0x9E3779B97F4A7C15ull); }

	double LavaWrap(double Value, double Middle, double Wide)
	{
		return Value - Wide * FMath::RoundToDouble((Value - Middle) / Wide);
	}
}

bool ULavaSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULavaSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULavaSubsystem, STATGROUP_Tickables);
}

void ULavaSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &ULavaSubsystem::OnSimEvent);
	}
}

void ULavaSubsystem::Deinitialize()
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

void ULavaSubsystem::Forget()
{
	for (TPair<uint64, FChunk>& Pair : Chunks)
	{
		if (UProceduralMeshComponent* Mesh = Pair.Value.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Chunks.Reset();
	const auto Drop = [](FPlume& Plume)
	{
		if (UStaticMeshComponent* Mesh = Plume.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
		Plume = FPlume();
	};
	Drop(Column);
	for (FPlume& Plume : SteamPlumes)
	{
		Drop(Plume);
	}
	SteamPlumes.Reset();
	for (FPlume& Plume : HolePlumes)
	{
		Drop(Plume);
	}
	HolePlumes.Reset();
	Steams.Reset();
	for (FLamp& Lamp : Lamps)
	{
		if (UPointLightComponent* Light = Lamp.Light.Get())
		{
			Light->DestroyComponent();
		}
	}
	Lamps.Reset();
	for (UInstancedStaticMeshComponent* Mesh : {Clots.Get(), Flakes.Get()})
	{
		if (Mesh)
		{
			Mesh->DestroyComponent();
		}
	}
	Clots = nullptr;
	Flakes = nullptr;
	AshFall = 0.0f;
	Flash = 0.0f;
	Waiting = 0;
	Stats.Chunks = Stats.FarChunks = Stats.Triangles = Stats.Lights = 0;
}

bool ULavaSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		LavaBase = LoadObject<UMaterialInterface>(nullptr, LavaFxData::LavaMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		PlumeBase = LoadObject<UMaterialInterface>(nullptr, LavaFxData::PlumeMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		ClotBase = LoadObject<UMaterialInterface>(nullptr, LavaFxData::ClotMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!LavaBase || !PlumeBase || !ClotBase)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s, %s or %s (art step lava-art): lava burns things but can't be seen"), LavaFxData::LavaMaterial, LavaFxData::PlumeMaterial, LavaFxData::ClotMaterial);
		}
	}
	return Cube && Ball && LavaBase && PlumeBase && ClotBase;
}

bool ULavaSubsystem::EnsureScene()
{
	if (!IsReady())
	{
		return false;
	}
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
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("LavaRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	if (!LavaMaterial)
	{
		LavaMaterial = UMaterialInstanceDynamic::Create(LavaBase, this);
	}
	return LavaMaterial != nullptr;
}

void ULavaSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || Event.type != colony::EventType::Volcano)
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (Event.message == "erupts")
	{
		Flash = 1.0f;
		if (Sounds)
		{
			Sounds->PlayCue(TEXT("Volcano_Blast"), At, true);
		}
		if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
		{
			Feel->AddShake(1.2f, 4.0f, 7.0f);
		}
	}
	else if (Event.message == "fissure")
	{
		if (Sounds)
		{
			Sounds->PlayCue(TEXT("Volcano_Crack"), At);
		}
	}
	else if (Event.message == "bomb" || Event.message == "splash")
	{
		if (Sounds)
		{
			Sounds->PlayCue(TEXT("Volcano_Bomb"), At);
		}
	}
	if (Event.message == "steam" || Event.message == "splash")
	{
		// One column for each stretch of shore: those near by feed the same.
		FSteam* Near = Steams.FindByPredicate([&At](const FSteam& S) { return FVector::DistSquared2D(S.At, At) < FMath::Square(1800.0); });
		if (!Near && Steams.Num() < LavaSteamMost)
		{
			Near = &Steams.AddDefaulted_GetRef();
			Near->At = At;
			if (Sounds)
			{
				Sounds->PlayCue(TEXT("Lava_Steam"), At);
			}
		}
		if (Near)
		{
			Near->Left = FMath::Min(Near->Left + 6.0f, 25.0f);
		}
	}
}

void ULavaSubsystem::FindSources(const USimSubsystem& Source, TArray<FSource>& Out) const
{
	const colony::Sim* const Viewed = Source.GetSim();
	const colony::Sim* const Colony = Source.GetColonySim();
	const int32 ViewedTile = Source.GetViewedTile();
	if (const colony::LavaField* Field = Viewed->volcano().field())
	{
		Out.Add(FSource{Field, Viewed, Source.GetWorldOrigin(), ViewedTile});
	}
	if (!Colony || !Source.IsJoined() || !Source.IsJoinedTile(ViewedTile))
	{
		return;
	}
	if (Colony != Viewed && Colony->volcano().field())
	{
		Out.Add(FSource{Colony->volcano().field(), Colony, Source.GetHomeOrigin(), -1});
	}
	for (const colony::OtherMap& Map : Colony->otherMaps())
	{
		if (Map.sim && Map.sim.get() != Viewed && Source.IsJoinedTile(Map.tile) && Map.sim->volcano().field())
		{
			Out.Add(FSource{Map.sim->volcano().field(), Map.sim.get(), Source.GetHomeOrigin() + Source.GetTileOffset(Map.tile), Map.tile});
		}
	}
	if (const colony::LavaField* Field = Colony->volcano().farField())
	{
		Out.Add(FSource{Field, nullptr, Source.GetHomeOrigin() + FVector(Colony->volcano().farX() * 100.0, Colony->volcano().farY() * 100.0, 0.0), LavaFarTile});
	}
}

void ULavaSubsystem::DrawLava(const USimSubsystem& Source, const TArray<FSource>& Fields, const FVector& Eye)
{
	++Frame;
	struct FStale
	{
		uint64 Key;
		int32 From;
		const colony::LavaField::Chunk* Lava;
		double Far;
	};
	TArray<FStale> Stale;
	int32 New = 0;
	for (int32 F = 0; F < Fields.Num(); ++F)
	{
		for (const auto& [Number, Lava] : Fields[F].Field->chunks())
		{
			const uint64 Key = LavaKey(Fields[F].Tile, Number);
			FChunk& Chunk = Chunks.FindOrAdd(Key);
			Chunk.SeenFrame = Frame;
			if (Chunk.Version != Lava->version)
			{
				const FVector Middle = Fields[F].Origin + FVector((Lava->cx + 0.5) * LavaSide * 100.0, (Lava->cy + 0.5) * LavaSide * 100.0, 0.0);
				const bool bNew = Chunk.Version == MAX_uint64;
				New += bNew ? 1 : 0;
				// What hasn't been laid at all goes before what only looks a little old.
				Stale.Add(FStale{Key, F, Lava.get(), FVector::DistSquared2D(Middle, Eye) * (bNew ? 0.01 : 1.0)});
			}
		}
	}
	for (auto It = Chunks.CreateIterator(); It; ++It)
	{
		if (It.Value().SeenFrame != Frame)
		{
			if (UProceduralMeshComponent* Mesh = It.Value().Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
			Stats.Triangles -= It.Value().Triangles;
			It.RemoveCurrent();
		}
	}
	Stale.Sort([](const FStale& A, const FStale& B) { return A.Far < B.Far; });
	const int32 Budget = FMath::Max(1, GLavaChunks.GetValueOnGameThread()) + FMath::Min(New, LavaFirstChunks);
	for (int32 I = 0; I < Stale.Num() && I < Budget; ++I)
	{
		FChunk& Chunk = Chunks.FindChecked(Stale[I].Key);
		Chunk.Version = Stale[I].Lava->version;
		BuildChunk(Fields[Stale[I].From], *Stale[I].Lava, Chunk, Fields[Stale[I].From].Sim == Source.GetSim());
	}
	Waiting = FMath::Max(0, Stale.Num() - Budget);
	Stats.Chunks = Chunks.Num();
	Stats.FarChunks = 0;
	for (const TPair<uint64, FChunk>& Pair : Chunks)
	{
		Stats.FarChunks += (Pair.Key >> 32) != (LavaKey(Source.GetViewedTile(), 0) >> 32) ? 1 : 0;
	}
}

void ULavaSubsystem::BuildChunk(const FSource& From, const colony::LavaField::Chunk& Lava, FChunk& Chunk, bool bNear)
{
	const colony::LavaField& Field = *From.Field;
	const colony::Map* const Map = From.Sim ? &From.Sim->map() : nullptr;
	const int32 X0 = Lava.cx * LavaSide;
	const int32 Y0 = Lava.cy * LavaSide;
	// The corners of the block and one more round it. A cell's numbers are its corner's, as the ground's height is.
	constexpr int32 Row = LavaSide + 3;
	float High[Row * Row];
	const colony::LavaCell* Cells[Row * Row];
	bool Shown[Row * Row];
	float Last = 0.0f;
	const float Lift = bNear ? 0.0f : LavaFarLift;
	for (int32 J = 0; J < Row; ++J)
	{
		for (int32 I = 0; I < Row; ++I)
		{
			const int32 At = J * Row + I;
			const int32 X = FMath::Clamp(X0 + I - 1, 0, Field.width() - 1);
			const int32 Y = FMath::Clamp(Y0 + J - 1, 0, Field.height() - 1);
			const colony::LavaCell* Cell = Field.at(X, Y);
			float Bed = Last;
			const colony::CellPos Place{X, Y, 0};
			if (Map)
			{
				Bed = Map->groundHeight(Place) + (Map->terrain(Place) == colony::Terrain::Rock ? Map->rockHeight(Place) : 0.0f);
			}
			else if (const colony::LavaField::Chunk* Block = Field.chunk(X / LavaSide, Y / LavaSide); Block && Block->fresh)
			{
				Bed = Block->floor[static_cast<size_t>((Y % LavaSide) * LavaSide + X % LavaSide)].height;
			}
			Last = Bed;
			Cells[At] = Cell;
			const bool bLive = Cell && (Cell->melt > 0.01f || Cell->rock > 0.01f || Cell->heat > 0.02f);
			// Rock that is the map's ground by now keeps its skin, till somebody lays a floor or builds on it.
			const bool bLaid = Cell && Cell->laid > 0.02f && Map && Map->buildingAt(Place) == colony::kNoEntity && !From.Sim->floors().at(Place).valid();
			Shown[At] = bLive || bLaid;
			High[At] = Shown[At] ? Bed + Cell->rock + Cell->melt + LavaLift + Lift : Bed - LavaSkirt;
		}
	}
	constexpr int32 Side = LavaSide + 1;
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0, UV1, UV2;
	TArray<FColor> Colors;
	TArray<int32> Triangles;
	Positions.Reserve(Side * Side);
	FVector Middle = FVector::ZeroVector;
	float Glow = 0.0f;
	for (int32 J = 0; J < Side; ++J)
	{
		for (int32 I = 0; I < Side; ++I)
		{
			const int32 At = (J + 1) * Row + I + 1;
			const colony::LavaCell* Cell = Shown[At] ? Cells[At] : nullptr;
			if (!Cell)
			{
				// Its edge is as hot as the lava beside it.
				for (const int32 By : {At + 1, At - 1, At + Row, At - Row, At + Row + 1, At - Row - 1, At + Row - 1, At - Row + 1})
				{
					if (Shown[By])
					{
						Cell = Cells[By];
						break;
					}
				}
			}
			Positions.Add(FVector((X0 + I) * 100.0, (Y0 + J) * 100.0, High[At] * 100.0));
			Normals.Add(FVector(High[At - 1] - High[At + 1], High[At - Row] - High[At + Row], 2.0).GetSafeNormal());
			UV0.Add(FVector2D(X0 + I, Y0 + J));
			UV1.Add(Cell ? FVector2D(Cell->vx, Cell->vy) : FVector2D::ZeroVector);
			UV2.Add(Cell ? FVector2D(Cell->heat, Cell->crust) : FVector2D(0.0, 1.0));
			Colors.Add(FColor(Cell && Cell->melt > 0.0f ? 255 : 0, 0, 0, 255));
			if (Shown[At] && Cell && I < LavaSide && J < LavaSide && Cell->heat > 0.25f)
			{
				const float Gives = FMath::Cube(Cell->heat) * (1.0f - 0.7f * Cell->crust) * (Cell->melt > 0.0f ? 1.0f : 0.3f);
				Middle += Positions.Last() * static_cast<double>(Gives);
				Glow += Gives;
			}
		}
	}
	for (int32 J = 0; J < LavaSide; ++J)
	{
		for (int32 I = 0; I < LavaSide; ++I)
		{
			const int32 At = (J + 1) * Row + I + 1;
			if (Shown[At] || Shown[At + 1] || Shown[At + Row] || Shown[At + Row + 1])
			{
				const int32 A = J * Side + I;
				Triangles.Append({A, A + Side, A + 1, A + 1, A + Side, A + Side + 1});
			}
		}
	}
	Chunk.Glow = Glow;
	Chunk.Hot = Glow > 0.0f ? From.Origin + Middle / static_cast<double>(Glow) : FVector::ZeroVector;
	Stats.Triangles += Triangles.Num() / 3 - Chunk.Triangles;
	Chunk.Triangles = Triangles.Num() / 3;
	++Stats.Rebuilds;
	UProceduralMeshComponent* Mesh = Chunk.Mesh.Get();
	if (Triangles.IsEmpty())
	{
		if (Mesh)
		{
			Mesh->ClearAllMeshSections();
		}
		Chunk.Shape.Reset();
		return;
	}
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(Holder);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->RegisterComponent();
		Chunk.Mesh = Mesh;
	}
	Mesh->SetWorldLocation(From.Origin);
	if (Chunk.Shape == Triangles)
	{
		Mesh->UpdateMeshSection(0, Positions, Normals, UV0, UV1, UV2, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>());
	}
	else
	{
		Mesh->CreateMeshSection(0, Positions, Triangles, Normals, UV0, UV1, UV2, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, LavaMaterial);
		Chunk.Shape = MoveTemp(Triangles);
	}
}

float ULavaSubsystem::SurfaceAt(const colony::Sim& Sim, float X, float Y) const
{
	const colony::Map& Map = Sim.map();
	const float Px = FMath::Clamp(X, 0.5f, static_cast<float>(Map.width()) - 0.5f);
	const float Py = FMath::Clamp(Y, 0.5f, static_cast<float>(Map.height()) - 0.5f);
	const colony::LavaField* Field = Sim.volcano().field();
	const colony::LavaCell* Cell = Field ? Field->at(FMath::FloorToInt32(Px), FMath::FloorToInt32(Py)) : nullptr;
	return Map.heightAt(Px, Py, 0) + (Cell ? Cell->rock + Cell->melt : 0.0f);
}

void ULavaSubsystem::DrawPlume(FPlume& Plume, const FVector& Foot, float Scale, float Vent, float Power, float Smoke, float Fire, float Ash, float Seed, float Steps, float Delta)
{
	UStaticMeshComponent* Mesh = Plume.Mesh.Get();
	if (!Mesh)
	{
		Mesh = NewObject<UStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bVisibleInRayTracing = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->TranslucencySortPriority = Scale < 1.0f ? 0 : -5;  // the great one behind every other smoke
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(PlumeBase, Mesh);
		Mesh->SetMaterial(0, Own);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		Plume.Mesh = Mesh;
		Plume.Material = Own;
	}
	UMaterialInstanceDynamic* Material = Plume.Material.Get();
	Mesh->SetVisibility(Smoke > 0.01f);
	if (!Material || Smoke <= 0.01f)
	{
		return;
	}
	// The box VolcanoPlume marches through, its x down the wind; in the plume's own metres, `Scale` real ones each.
	const float Blow = FMath::Max(static_cast<float>(Wind.Size()), 0.5f);
	const float Top = LavaFxData::PlumeTop(Smoke, Power);
	const FVector Low(-0.42 * Top, -1.7 * Top, -6.0);
	const FVector Size(5.02 * Top, 3.4 * Top, 1.75 * Top + 6.0);
	const FVector At = Low + Size * 0.5;
	const FQuat Turn = FRotationMatrix::MakeFromX(FVector(Wind.X, Wind.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)).ToQuat();
	Mesh->SetWorldTransform(FTransform(Turn, Foot + Turn.RotateVector(At) * (100.0 * Scale), Size * static_cast<double>(Scale)));
	if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Gas->SetDaylight(*Material, Turn);
	}
	// A small one boils faster.
	Plume.Clock += Delta / FMath::Sqrt(FMath::Max(Scale, 0.01f));
	Material->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(At));
	Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(Size));
	Material->SetScalarParameterValue(TEXT("Vent"), Vent / Scale);
	Material->SetScalarParameterValue(TEXT("Power"), Power);
	Material->SetScalarParameterValue(TEXT("Smoke"), Smoke);
	Material->SetScalarParameterValue(TEXT("Fire"), Fire);
	Material->SetScalarParameterValue(TEXT("Ash"), Ash);
	Material->SetScalarParameterValue(TEXT("Blow"), Blow);
	Material->SetScalarParameterValue(TEXT("Clock"), Plume.Clock);
	Material->SetScalarParameterValue(TEXT("Seed"), Seed);
	Material->SetScalarParameterValue(TEXT("Flash"), Scale < 1.0f ? 0.0f : Flash);
	Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(Steps, 12.0f, 128.0f));
	++Stats.PlumeFrames;
}

UInstancedStaticMeshComponent* ULavaSubsystem::NewClots() const
{
	UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Ball);
	Mesh->SetMaterial(0, ClotBase);
	Mesh->NumCustomDataFloats = LavaFxData::ClotData;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->RegisterComponent();
	return Mesh;
}

void ULavaSubsystem::DrawClots(const USimSubsystem& Source, float Delta)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	const colony::Snapshot& Before = Source.GetPreviousSnapshot();
	const colony::Sim& Sim = *Source.GetSim();
	const FVector Origin = Source.GetWorldOrigin();
	Places.Reset();
	PlaceData.Reset();
	const auto Put = [this](const FVector& At, const FVector& Speed, float Size, float Heat, float Light)
	{
		// Drawn out along the way it goes, as an eye sees something that fast.
		const double Pace = Speed.Size();
		const double Long = static_cast<double>(Size) + 0.012 * Pace;
		const FQuat Turn = Pace > 0.1 ? FRotationMatrix::MakeFromZ(Speed).ToQuat() : FQuat::Identity;
		Places.Emplace(Turn, At, FVector(2.0 * Size, 2.0 * Size, 2.0 * Long));
		PlaceData.Append({Heat, Light});
	};
	const colony::VolcanoShape& Shape = Now.volcanoShape;
	if (Shape.on && Now.volcano.fire > 0.3f)
	{
		Made.clear();
		// The mountain on the next tile isn't this map's ground: there the lake's own height is known well enough.
		const bool bHere = Sim.volcano().here();
		const float Foot = bHere ? SurfaceAt(Sim, Shape.x, Shape.y) : Shape.ground + Shape.height - 0.75f * Shape.depth;
		const float Speed = 34.0f * FMath::Sqrt(FMath::Clamp(Now.volcano.power, 0.2f, 2.5f)) * FMath::Sqrt(Shape.crater / 48.0f);
		colony::fountain::clots(Made, 520, Now.volcano.fire, Speed, 0.2f * Shape.crater, 0.0f, 0.0f, Clock, Now.volcano.seed, -Shape.depth);
		for (const colony::fountain::Clot& Clot : Made)
		{
			Put(Origin + FVector(Shape.x + Clot.x, Shape.y + Clot.y, Foot + Clot.z) * 100.0, FVector(Clot.vx, Clot.vy, Clot.vz), Clot.size, Clot.heat, 0.5f);
		}
	}
	for (const colony::LavaVent& Vent : Now.lavaVents)
	{
		Made.clear();
		const float Open = FMath::Clamp(static_cast<float>(Vent.age) / 300.0f, 0.1f, 1.0f) * FMath::Clamp(static_cast<float>(Vent.left) / 900.0f, 0.0f, 1.0f);
		const float Half = 0.45f * Vent.length * Open;
		const float Speed = 6.0f + 1.6f * FMath::Sqrt(Vent.rate);
		const float Foot = SurfaceAt(Sim, Vent.x, Vent.y);
		colony::fountain::clots(Made, FMath::Clamp(FMath::RoundToInt32(8.0f * Vent.length), 40, 260), 0.85f * Open, Speed, 0.8f, Vent.dirX * Half, Vent.dirY * Half, Clock, Vent.id * 31u + 5u, -1.0f);
		for (const colony::fountain::Clot& Clot : Made)
		{
			Put(Origin + FVector(Vent.x + Clot.x, Vent.y + Clot.y, Foot + Clot.z) * 100.0, FVector(Clot.vx, Clot.vy, Clot.vz), Clot.size, Clot.heat, 0.5f);
		}
	}
	const float Alpha = Source.GetBlendAlpha();
	for (const colony::LavaBomb& Bomb : Now.lavaBombs)
	{
		FVector At(Bomb.x, Bomb.y, Bomb.z);
		if (const auto Was = std::find_if(Before.lavaBombs.begin(), Before.lavaBombs.end(), [&Bomb](const colony::LavaBomb& Old) { return Old.id == Bomb.id; }); Was != Before.lavaBombs.end())
		{
			At = FMath::Lerp(FVector(Was->x, Was->y, Was->z), At, static_cast<double>(Alpha));
		}
		const FVector Speed(Bomb.vx, Bomb.vy, Bomb.vz);
		Put(Origin + At * 100.0, FVector::ZeroVector, Bomb.size, 0.72f, 0.35f);
		// Sparks that come off it hang where it has been.
		for (int32 I = 1; I <= 14; ++I)
		{
			const double Ago = 0.05 * I + 0.03 * LavaUnit(static_cast<int32>(Bomb.id) * 31 + I, 1u);
			const FVector Back = At - Speed * Ago - FVector(0.0, 0.0, 0.5 * 9.81 * Ago * Ago);
			const FVector Off(LavaUnit(static_cast<int32>(Bomb.id) * 31 + I, 2u) - 0.5, LavaUnit(static_cast<int32>(Bomb.id) * 31 + I, 3u) - 0.5, 0.3);
			Put(Origin + (Back + Off * (1.2 * Ago + 0.5 * Bomb.size)) * 100.0, Speed * 0.2, Bomb.size * (0.16f - 0.008f * I), 0.78f - 0.04f * I, 0.3f);
		}
		++Stats.BombFrames;
	}
	if (Places.IsEmpty() && !Clots)
	{
		return;
	}
	if (!Clots)
	{
		Clots = NewClots();
	}
	if (Clots->GetInstanceCount() != Places.Num())
	{
		Clots->ClearInstances();
		Clots->AddInstances(Places, false, true);
	}
	else if (!Places.IsEmpty())
	{
		Clots->BatchUpdateInstancesTransforms(0, Places, true, false, true);
	}
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		Clots->SetCustomData(I, TArrayView<const float>(PlaceData.GetData() + I * LavaFxData::ClotData, LavaFxData::ClotData), I == Places.Num() - 1);
	}
	Stats.MostClots = FMath::Max(Stats.MostClots, Places.Num());
}

void ULavaSubsystem::DrawAsh(const USimSubsystem& Source, const FVector& Eye, float Delta)
{
	const colony::Sim& Sim = *Source.GetSim();
	const colony::VolcanoState& State = Source.GetCurrentSnapshot().volcano;
	float Want = Sim.disasters().felt(colony::DisasterKind::VolcanicAsh) ? 0.7f : 0.0f;
	if (Sim.volcano().here())
	{
		Want = FMath::Max(Want, 0.8f * State.smoke * State.ash);
	}
	AshFall = FMath::FInterpConstantTo(AshFall, Want, Delta, 0.05f);
	const int32 Count = FMath::RoundToInt32(static_cast<float>(LavaFlakes) * FMath::Clamp(AshFall * GLavaAsh.GetValueOnGameThread(), 0.0f, 3.0f));
	if (Count <= 0 && !Flakes)
	{
		return;
	}
	Places.Reset();
	PlaceData.Reset();
	const colony::Map& Map = Sim.map();
	const FVector Origin = Source.GetWorldOrigin();
	const FVector Middle = (Eye - Origin) / 100.0 + FVector(0.0, 0.0, 2.0);
	for (int32 I = 0; I < Count; ++I)
	{
		// Each falls at its own pace and comes in again at the top of the block round the eye.
		const double Fall = 0.45 + 0.75 * LavaUnit(I, 14u);
		const double Sway = 0.35 * FMath::Sin(Clock * (0.7 + LavaUnit(I, 15u)) + 6.28 * LavaUnit(I, 16u));
		const FVector At(LavaWrap(LavaFlakeWide * LavaUnit(I, 11u) + 0.55 * Wind.X * Clock + Sway, Middle.X, LavaFlakeWide),
			LavaWrap(LavaFlakeWide * LavaUnit(I, 12u) + 0.55 * Wind.Y * Clock + 0.6 * Sway, Middle.Y, LavaFlakeWide),
			LavaWrap(LavaFlakeTall * LavaUnit(I, 13u) - Fall * Clock, Middle.Z, LavaFlakeTall));
		const colony::CellPos Cell{FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), 0};
		const bool bIn = Map.inBounds(Cell);
		if (bIn && (Map.roof(Cell) != colony::Roof::None || At.Z < Map.heightAt(static_cast<float>(At.X), static_cast<float>(At.Y), 0)))
		{
			continue;
		}
		const double Size = 0.007 + 0.011 * LavaUnit(I, 17u);
		const double Turned = 2.0 * Clock * (0.5 + LavaUnit(I, 18u));
		Places.Emplace(FRotator(57.3 * Turned, 360.0 * LavaUnit(I, 19u), 40.0 * Turned).Quaternion(), Origin + At * 100.0, FVector(Size, Size * 0.7, Size * 0.12));
		PlaceData.Append({0.0f, 0.55f + 0.45f * LavaUnit(I, 20u)});
	}
	if (!Flakes)
	{
		Flakes = NewClots();
	}
	if (Flakes->GetInstanceCount() != Places.Num())
	{
		Flakes->ClearInstances();
		Flakes->AddInstances(Places, false, true);
		for (int32 I = 0; I < Places.Num(); ++I)
		{
			Flakes->SetCustomData(I, TArrayView<const float>(PlaceData.GetData() + I * LavaFxData::ClotData, LavaFxData::ClotData), I == Places.Num() - 1);
		}
	}
	else if (!Places.IsEmpty())
	{
		Flakes->BatchUpdateInstancesTransforms(0, Places, true, true, true);
	}
	Stats.AshFrames += Places.IsEmpty() ? 0 : 1;
}

void ULavaSubsystem::DrawLights(const FVector& Eye, float Delta)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	struct FSpot
	{
		uint64 Key;
		FVector At;
		float Candelas;
		double Worth;
	};
	TArray<FSpot> Spots;
	for (const TPair<uint64, FChunk>& Pair : Chunks)
	{
		const double Far = FVector::Dist(Pair.Value.Hot, Eye);
		if (Pair.Value.Glow > 1.5f && Far < 25000.0)
		{
			const float Candelas = FMath::Min(90.0f * Pair.Value.Glow, 5000.0f);
			Spots.Add(FSpot{Pair.Key, Pair.Value.Hot + FVector(0.0, 0.0, 250.0), Candelas, Candelas / (Far * Far + 400000.0)});
		}
	}
	Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Worth > B.Worth; });
	Spots.SetNum(FMath::Min(Spots.Num(), LavaLamps - 1));
	if (Lamps.IsEmpty() && Spots.IsEmpty() && Now.volcano.fire <= 0.01f)
	{
		return;
	}
	while (Lamps.Num() < LavaLamps)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
		const bool bCrater = Lamps.IsEmpty();
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetLightColor(FLinearColor(1.0f, 0.36f, 0.08f));
		Light->SetAttenuationRadius(bCrater ? 45000.0f : 3600.0f);
		Light->SetSourceRadius(bCrater ? 1500.0f : 250.0f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Holder->GetRootComponent());
		Light->SetUsingAbsoluteLocation(true);
		Light->RegisterComponent();
		Light->SetVisibility(false);
		Lamps.AddDefaulted_GetRef().Light = Light;
	}
	Stats.Lights = 0;
	for (int32 I = 0; I < Lamps.Num(); ++I)
	{
		FLamp& Lamp = Lamps[I];
		float Want = 0.0f;
		if (I == 0)
		{
			if (Now.volcanoShape.on)
			{
				Lamp.At = Source->GetWorldOrigin() + FVector(Now.volcanoShape.x, Now.volcanoShape.y, Now.volcanoShape.ground + Now.volcanoShape.height + 25.0f) * 100.0;
				Want = 160000.0f * FMath::Square(Now.volcano.fire) * Now.volcano.power * (0.85f + 0.15f * FMath::Sin(Clock * 5.1f) * FMath::Sin(Clock * 1.7f));
			}
		}
		else
		{
			// It stays with its block; one that has lost its block goes out before it takes another, so no light jumps.
			int32 Mine = Spots.IndexOfByPredicate([&Lamp](const FSpot& Spot) { return Spot.Key == Lamp.Key; });
			if (Mine == INDEX_NONE && Lamp.Candelas < 1.0f)
			{
				Mine = Spots.IndexOfByPredicate([this](const FSpot& Spot) { return !Lamps.ContainsByPredicate([&Spot](const FLamp& Other) { return Other.Key == Spot.Key; }); });
				if (Mine != INDEX_NONE)
				{
					Lamp.Key = Spots[Mine].Key;
					Lamp.At = Spots[Mine].At;
				}
			}
			if (Mine != INDEX_NONE)
			{
				Want = Spots[Mine].Candelas;
				Lamp.At = FMath::VInterpTo(Lamp.At, Spots[Mine].At, Delta, 1.5f);
			}
		}
		Lamp.Candelas = I == 0 ? Want : FMath::FInterpTo(Lamp.Candelas, Want, Delta, 2.5f);
		if (UPointLightComponent* Light = Lamp.Light.Get())
		{
			const bool bLit = Lamp.Candelas >= 1.0f;
			Light->SetVisibility(bLit);
			if (bLit)
			{
				Light->SetWorldLocation(Lamp.At);
				Light->SetIntensity(Lamp.Candelas);
				++Stats.Lights;
			}
		}
	}
}

void ULavaSubsystem::Hear(const USimSubsystem& Source, const FVector& Eye, float DeltaTime)
{
	const colony::Snapshot& Now = Source.GetCurrentSnapshot();
	const colony::VolcanoShape& Shape = Now.volcanoShape;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (Sounds)
	{
		double Best = FMath::Square(9000.0);
		FVector Near = FVector::ZeroVector;
		for (const TPair<uint64, FChunk>& Pair : Chunks)
		{
			const double Far = Pair.Value.Glow > 1.0f ? FVector::DistSquared(Pair.Value.Hot, Eye) : UE_BIG_NUMBER;
			if (Far < Best)
			{
				Best = Far;
				Near = Pair.Value.Hot;
			}
		}
		if (!Near.IsZero())
		{
			Sounds->HoldLoop(TEXT("Lava_Flow"), LavaLoopFlow, Near, 1.0f);
		}
	}
	if (!Shape.on || Now.volcano.phase == colony::VolcanoPhase::Quiet)
	{
		return;
	}
	const FVector Crater = Source.GetWorldOrigin() + FVector(Shape.x, Shape.y, Shape.ground + Shape.height) * 100.0;
	const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Crater, Eye)) / 250000.0f, 0.0f, 1.0f);
	const bool bErupts = Now.volcano.phase == colony::VolcanoPhase::Erupting;
	if (Sounds && Near > 0.0f)
	{
		Sounds->HoldLoop(TEXT("Volcano_Rumble"), LavaLoopRumble, Crater, FMath::Lerp(0.35f, 1.0f, Now.volcano.smoke));
		if (bErupts)
		{
			Sounds->HoldLoop(TEXT("Volcano_Roar"), LavaLoopRoar, Crater, Now.volcano.fire * FMath::Clamp(0.6f + 0.4f * Now.volcano.power, 0.5f, 1.4f));
		}
	}
	ShakeIn -= DeltaTime;
	if (ShakeIn <= 0.0f && Near > 0.0f && Now.volcano.phase != colony::VolcanoPhase::Waning)
	{
		// Before it blows the ground trembles now and then; while it erupts it never stops, but is only felt near by.
		ShakeIn = bErupts ? 0.8f : Random.FRandRange(14.0f, 34.0f);
		if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
		{
			Feel->AddShake(bErupts ? 0.22f * FMath::Cube(Near) * Now.volcano.power : 0.35f * Near, bErupts ? 1.2f : 2.5f, 8.0f);
		}
	}
}

void ULavaSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("lava");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim() || GLavaDraw.GetValueOnGameThread() == 0)
	{
		if (!Chunks.IsEmpty() || Clots || Flakes || Column.Mesh.IsValid())
		{
			Forget();
		}
		return;
	}
	if (BuiltLand != Source->GetLandGeneration())
	{
		BuiltLand = Source->GetLandGeneration();
		Forget();  // another game, or a load
	}
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	TArray<FSource> Fields;
	FindSources(*Source, Fields);
	const bool bAwake = Now.volcanoShape.on && (Now.volcano.smoke > 0.01f || Now.volcano.fire > 0.01f || Now.volcano.phase != colony::VolcanoPhase::Quiet);
	const bool bAsh = Source->GetSim()->disasters().felt(colony::DisasterKind::VolcanicAsh);
	const bool bLeft = !Chunks.IsEmpty() || !Steams.IsEmpty() || AshFall > 0.0f || Column.Mesh.IsValid() || (Clots && Clots->GetInstanceCount() > 0);
	const bool bHoles = Now.volcanoShape.on && Source->GetSim()->volcano().here();
	if (Fields.IsEmpty() && !bHoles && Now.lavaBombs.empty() && !bAwake && !bAsh && !bLeft)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const float Delta = FMath::Min(DeltaTime, 0.25f) * Pace;
	if (!EnsureScene())
	{
		return;
	}
	Clock = FMath::Fmod(Clock + Delta, 7200.0f);
	if (const UWindSubsystem* Air = GetWorld()->GetSubsystem<UWindSubsystem>())
	{
		// Up there it blows harder than among the trees.
		const FVector Blows = Air->GetVelocity() * 0.018;
		const FVector2D Aim(Blows.X, Blows.Y);
		Wind = bWindKnown ? FMath::Lerp(Wind, Aim, static_cast<double>(1.0f - FMath::Exp(-Delta / 25.0f))) : Aim;
		bWindKnown = true;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	LavaMaterial->SetScalarParameterValue(TEXT("Clock"), Clock);
	DrawLava(*Source, Fields, Eye);

	// Lightning in the column, while it is thick.
	Flash = FMath::Max(0.0f, Flash - Delta * 6.0f);
	FlashIn -= Delta * FMath::Square(Now.volcano.smoke) * Now.volcano.ash * Now.volcano.power;
	if (FlashIn <= 0.0f)
	{
		Flash = 1.0f;
		FlashIn = Random.FRand() < 0.4f ? 0.12f : Random.FRandRange(2.0f, 9.0f);
	}
	const colony::VolcanoShape& Shape = Now.volcanoShape;
	const colony::Sim& Sim = *Source->GetSim();
	if (Shape.on && (Now.volcano.smoke > 0.01f || Column.Mesh.IsValid()))
	{
		const float Foot = Sim.volcano().here() ? SurfaceAt(Sim, Shape.x, Shape.y) : Shape.ground + Shape.height - 0.75f * Shape.depth;
		const float Grow = Shape.crater / 48.0f;
		DrawPlume(Column, Source->GetWorldOrigin() + FVector(Shape.x, Shape.y, Foot) * 100.0, FMath::Max(Grow, 1.0f), 0.8f * Shape.crater, Now.volcano.power, Now.volcano.smoke, Now.volcano.fire,
			Now.volcano.phase == colony::VolcanoPhase::Erupting ? Now.volcano.ash : 0.35f * Now.volcano.ash, static_cast<float>(Now.volcano.seed % 97u) / 97.0f, GLavaSteps.GetValueOnGameThread(), Delta);
	}
	for (int32 I = Steams.Num() - 1; I >= 0; --I)
	{
		FSteam& Steam = Steams[I];
		Steam.Left -= Delta;
		Steam.Strong = FMath::FInterpConstantTo(Steam.Strong, Steam.Left > 3.0f ? 1.0f : 0.0f, Delta, 0.35f);
		if (Steam.Left <= 0.0f && Steam.Strong <= 0.01f)
		{
			Steams.RemoveAtSwap(I);
		}
	}
	while (SteamPlumes.Num() < Steams.Num())
	{
		SteamPlumes.AddDefaulted();
	}
	for (int32 I = 0; I < SteamPlumes.Num(); ++I)
	{
		if (Steams.IsValidIndex(I))
		{
			DrawPlume(SteamPlumes[I], Steams[I].At, 0.05f, 2.5f, 1.0f, 0.75f * Steams[I].Strong, 0.12f, 0.0f, 0.13f + 0.19f * I, 0.5f * GLavaSteps.GetValueOnGameThread(), Delta);
		}
		else if (UStaticMeshComponent* Mesh = SteamPlumes[I].Mesh.Get())
		{
			Mesh->SetVisibility(false);
		}
	}
	if (bHoles)
	{
		// It steams from its holes whether it sleeps or not (VolcanoShape::steam), a little more when it wakes.
		TArray<TPair<double, int32>> Holes;
		for (int32 I = 0; I < colony::VolcanoShape::kSteams; ++I)
		{
			const colony::VolcanoShape::Steam Hole = Shape.steam(I);
			const FVector At = Source->GetWorldOrigin() + FVector(Hole.x, Hole.y, 0.0) * 100.0;
			const double Far = FVector::Dist2D(At, Eye) * 0.01;
			if (Far < LavaHoleSeen && Sim.map().inBounds(colony::CellPos{FMath::FloorToInt32(Hole.x), FMath::FloorToInt32(Hole.y), 0}))
			{
				Holes.Add({Far, I});
			}
		}
		Holes.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
		// Each hole keeps its own plume, or they would jump as the eye moves past.
		HolePlumes.SetNum(colony::VolcanoShape::kSteams);
		for (int32 I = 0; I < HolePlumes.Num(); ++I)
		{
			const int32 Rank = Holes.IndexOfByPredicate([I](const TPair<double, int32>& H) { return H.Value == I; });
			if (Rank == INDEX_NONE || Rank >= LavaHolesMost)
			{
				if (UStaticMeshComponent* Mesh = HolePlumes[I].Mesh.Get())
				{
					Mesh->SetVisibility(false);
				}
				continue;
			}
			const colony::VolcanoShape::Steam Hole = Shape.steam(I);
			const float Strong = FMath::Lerp(0.26f, 0.46f, LavaUnit(I, 91u)) + 0.25f * Now.volcano.smoke;
			const float Fade = 1.0f - FMath::SmoothStep(0.75f, 1.0f, static_cast<float>(Holes[Rank].Key / LavaHoleSeen));
			DrawPlume(HolePlumes[I], Source->GetWorldOrigin() + FVector(Hole.x, Hole.y, SurfaceAt(Sim, Hole.x, Hole.y)) * 100.0, 0.035f * FMath::Clamp(Hole.size * 0.12f, 0.7f, 1.6f), 2.0f, 1.0f, Strong * Fade, 0.0f, 0.0f,
				LavaUnit(I, 17u), 0.4f * GLavaSteps.GetValueOnGameThread(), Delta);
		}
	}
	DrawClots(*Source, Delta);
	DrawAsh(*Source, Eye, Delta);
	DrawLights(Eye, Delta);
	if (Pace > 0.0f)
	{
		Hear(*Source, Eye, DeltaTime);
	}
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
