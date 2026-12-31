#include "CycloneSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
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

#include "FrameCost.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellGasSubsystem.h"
#include "WreckSubsystem.h"

#include "ColonySim/Cyclone.h"
#include "ColonySim/Events.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Map.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Waves.h"

namespace
{
	TAutoConsoleVariable<float> GCycloneSteps(
		TEXT("Cyclone.Steps"), 72.0f, TEXT("Steps the eye takes through a twister (24 rough, 72 as made, 128 at most); a big storm takes half as many."), ECVF_Default);
	TAutoConsoleVariable<int32> GCyclonePieces(
		TEXT("Cyclone.Pieces"), 400, TEXT("Most boards, sheets, stones and twigs a storm carries at once (0 none)."), ECVF_Default);
	TAutoConsoleVariable<float> GCycloneLitter(
		TEXT("Cyclone.Litter"), 1.0f, TEXT("How much litter a storm picks up off the ground, times the usual."), ECVF_Default);

	constexpr float CycloneKeep = 25.0f;         // seconds a piece lies before it is taken away
	constexpr float CycloneShrinks = 2.0f;       // of those, the last ones: it goes little by little
	constexpr float CycloneDrawTwister = 11.5f;  // cores to the cloud it hangs from
	constexpr float CycloneDrawTall = 220.0f;    // metres of a big storm that are drawn
	constexpr double CyclonePieceSight = 30000.0;  // cm: past it nobody sees a board
	constexpr uint64 CycloneRoar = 0x43590000ull;
	constexpr uint64 CycloneHowl = 0x4359ffffull;

	bool CycloneIsWide(const colony::CycloneStorm& Storm) { return Storm.kind == colony::CycloneKind::Cyclone; }
}

bool UCycloneSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCycloneSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCycloneSubsystem, STATGROUP_Tickables);
}

void UCycloneSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UCycloneSubsystem::OnSimEvent);
	}
}

void UCycloneSubsystem::Deinitialize()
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

void UCycloneSubsystem::Forget()
{
	for (TPair<uint32, FLook>& Pair : Looks)
	{
		if (UStaticMeshComponent* Mesh = Pair.Value.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Looks.Reset();
	for (FHeap& Heap : Heaps)
	{
		if (UInstancedStaticMeshComponent* Mesh = Heap.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Heaps.Reset();
	HeapByStuff.Reset();
	Debris.clear();
	Blowing.clear();
	Pulling.clear();
	LitterOwed = 0.0f;
	GritOwed = 0.0f;
}

bool UCycloneSubsystem::IsReady()
{
	if (!bArtTried)
	{
		bArtTried = true;
		Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		StormMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::CycloneMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!StormMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step cyclone-art): a storm breaks things but can't be seen"), SpellFxData::CycloneMaterial);
		}
	}
	return Cube && StormMaterial;
}

bool UCycloneSubsystem::EnsureScene()
{
	IsReady();
	if (Holder)
	{
		return true;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("CycloneRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

uint16 UCycloneSubsystem::HeapOf(colony::DefId Stuff, const TCHAR* Category)
{
	const int32 Key = Stuff.valid() ? static_cast<int32>(Stuff.value) : -1 - static_cast<int32>(GetTypeHash(FString(Category)) & 0xffffu);
	if (const uint16* Found = HeapByStuff.Find(Key))
	{
		return *Found;
	}
	UWreckSubsystem* Wrecks = GetWorld()->GetSubsystem<UWreckSubsystem>();
	UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Holder);
	Mesh->SetStaticMesh(Cube);
	// What shows where that stuff breaks: raw boards, bare sheet, rough stone, with their own grain.
	if (UMaterialInterface* Inside = Wrecks ? Wrecks->GetInsideMaterial(Stuff, Category) : nullptr)
	{
		Mesh->SetMaterial(0, Inside);
	}
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->bVisibleInRayTracing = false;
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->RegisterComponent();
	FHeap& Heap = Heaps.AddDefaulted_GetRef();
	Heap.Mesh = Mesh;
	const uint16 Number = static_cast<uint16>(Heaps.Num() - 1);
	HeapByStuff.Add(Key, Number);
	return Number;
}

void UCycloneSubsystem::Throw(const FVector3f& At, const FVector3f& Half, float Density, uint16 Heap)
{
	colony::DebrisPiece Piece;
	Piece.kind = Heap;
	Piece.x = At.X;
	Piece.y = At.Y;
	Piece.z = At.Z;
	Piece.hx = Half.X;
	Piece.hy = Half.Y;
	Piece.hz = Half.Z;
	Piece.kg = 8.0f * Half.X * Half.Y * Half.Z * Density;
	for (const colony::CycloneStorm& Storm : Blowing)
	{
		const colony::CycloneWind Wind = colony::cyclone::windAt(Storm, At.X, At.Y, 2.0f);
		Piece.vx += Wind.x * 0.08f;
		Piece.vy += Wind.y * 0.08f;
	}
	Piece.vx += ThrownOut.X * Random.FRandRange(0.6f, 1.4f);
	Piece.vy += ThrownOut.Y * Random.FRandRange(0.6f, 1.4f);
	Piece.vz = ThrownUp * Random.FRandRange(0.5f, 1.3f);
	Piece.vz += Pulling.empty() ? Random.FRandRange(1.0f, 3.0f) : Random.FRandRange(0.6f, 1.6f);
	Piece.wx = Random.FRandRange(-1.5f, 1.5f);
	Piece.wy = Random.FRandRange(-1.5f, 1.5f);
	Piece.wz = Random.FRandRange(-1.0f, 1.0f);
	Debris.add(Piece);
}

void UCycloneSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	const colony::Sim* Sim = Source ? Source->GetSim() : nullptr;
	const bool bRoof = Event.type == colony::EventType::RoofCollapsed && Event.message == "blown";
	if (!Sim || (!bRoof && Event.type != colony::EventType::BuildingWrecked) || (Sim->cyclones().storms().empty() && Sim->gravity().wells().empty() && Sim->meteors().all().empty() && Sim->waves().all().empty()))
	{
		return;
	}
	colony::CycloneWind Wind = Sim->cyclones().windAt(Event.x, Event.y, 2.0f);
	const colony::GravityPull Pull = Sim->gravity().pullAt(Event.x, Event.y, Event.z + 1.5f);
	const bool bPulled = Pull.size() > 4.0f;
	if (bPulled)
	{
		// Towards the singularity, as a wind would.
		Wind.x += Pull.x;
		Wind.y += Pull.y;
	}
	// A meteor throws what it breaks outwards, the nearer the harder.
	float Lift = 0.0f;
	for (const colony::MeteorFall& Fall : Sim->meteors().all())
	{
		const FVector2f Out(Event.x - Fall.x, Event.y - Fall.y);
		const float Far = Out.Size();
		if (Far < 14.0f)
		{
			const float Hard = 1.0f - Far / 14.0f;
			const FVector2f Way = Far > 0.05f ? Out / Far : FVector2f(Fall.dirX, Fall.dirY);
			Wind.x += Way.X * (13.0f + 60.0f * Hard);
			Wind.y += Way.Y * (13.0f + 60.0f * Hard);
			Lift = FMath::Max(Lift, 8.0f * Hard);
		}
	}
	// Water that broke it carries it along: the fastest that stands within a stride of it.
	FVector2f Flood = FVector2f::ZeroVector;
	bool bFlood = false;
	for (const colony::Wave& Wave : Sim->waves().all())
	{
		for (int32 I = 0; I < 9; ++I)
		{
			float Depth = 0.0f;
			FVector2f Flow = FVector2f::ZeroVector;
			if (Wave.water.sample(Event.x + static_cast<float>(I % 3 - 1) * 1.1f, Event.y + static_cast<float>(I / 3 - 1) * 1.1f, Depth, Flow.X, Flow.Y) && Depth > 0.3f)
			{
				// At least as fast as water runs through a gap that opens.
				Flow = Flow.Size() < 3.0f ? FVector2f(Wave.dx, Wave.dy) * 3.0f : Flow;
				Flood = !bFlood || Flow.SizeSquared() > Flood.SizeSquared() ? Flow : Flood;
				bFlood = true;
			}
		}
	}
	if (bFlood)
	{
		Wind.x += Flood.X * 2.0f;
		Wind.y += Flood.Y * 2.0f;
	}
	const TGuardValue<float> Lifting(ThrownUp, bFlood ? FMath::Max(Lift, 1.5f) : Lift);
	const TGuardValue<FVector2f> Shoving(ThrownOut, Lift > 0.0f ? FVector2f(Wind.x, Wind.y) * 0.11f : Flood * 0.5f);
	const float Speed = FMath::Max(Wind.speed(), 0.1f);
	if ((!bPulled && !bFlood && Speed < 12.0f) || GCyclonePieces.GetValueOnGameThread() <= 0 || !EnsureScene() || !Cube)
	{
		return;  // something else broke it, or there is nothing to draw with
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector World = Source->SimToWorld(Event.x, Event.y, Event.cell.level);
	const bool bNear = !PC || !PC->PlayerCameraManager || FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), World) < FMath::Square(CyclonePieceSight);
	const float Ground = Sim->map().inBounds(Event.cell) ? Sim->map().heightAt(Event.x, Event.y, Event.cell.level) : 0.0f;
	if (bRoof)
	{
		++Stats.RoofCells;
		if (!bNear)
		{
			return;
		}
		// A square of roof is four boards, and every second one a rafter's end.
		const uint16 Wood = HeapOf(Sim->defs().idOf("Things", "WoodLog"), TEXT("Woody"));
		for (int32 I = 0; I < 4; ++I)
		{
			Throw(FVector3f(Event.x - 0.375f + 0.25f * static_cast<float>(I), Event.y, Ground + 3.05f), FVector3f(0.12f, 0.5f, 0.018f), 480.0f, Wood);
		}
		if (Random.FRand() < 0.5f)
		{
			Throw(FVector3f(Event.x, Event.y, Ground + 2.95f), FVector3f(0.05f, 0.7f, 0.05f), 520.0f, Wood);
		}
		Stats.PiecesThrown += 4;
		return;
	}
	++Stats.Walls;
	// The broken wall itself falls as any wreck does (UWreckSubsystem), away from the wind.
	if (UWreckSubsystem* Wrecks = GetWorld()->GetSubsystem<UWreckSubsystem>())
	{
		Wrecks->NoteBlast(World + FVector(-Wind.x, -Wind.y, 0.0) * static_cast<double>(160.0f / Speed) + FVector(0.0, 0.0, 120.0), 2.5f);
	}
	if (!bNear)
	{
		return;
	}
	// And what is light enough of it flies.
	const colony::DefId Stuff = Event.message.empty() ? colony::DefId{} : Sim->defs().idOf("Things", Event.message);
	std::string Category = "Woody";
	if (Stuff.valid() && Sim->defs().get(Stuff).count("stuffProps.categories") > 0)
	{
		Category = Sim->defs().get(Stuff).textAt("stuffProps.categories", 0);
	}
	const uint16 Heap = HeapOf(Stuff, UTF8_TO_TCHAR(Category.c_str()));
	const int32 Cells = FMath::Clamp(Event.count * Event.part, 1, 6);
	for (int32 I = 0; I < 8 * Cells; ++I)
	{
		const FVector3f At(Event.x + Random.FRandRange(-0.5f, 0.5f) * static_cast<float>(FMath::Max(Event.count, 1)), Event.y + Random.FRandRange(-0.5f, 0.5f) * static_cast<float>(FMath::Max(Event.part, 1)),
			Ground + Random.FRandRange(0.6f, 2.6f));
		if (Category == "Woody")
		{
			Throw(At, FVector3f(0.095f, 0.022f, Random.FRandRange(0.3f, 1.3f)), 480.0f, Heap);
		}
		else if (Category == "Metallic")
		{
			Throw(At, FVector3f(Random.FRandRange(0.15f, 0.45f), Random.FRandRange(0.25f, 0.6f), 0.002f), 7800.0f, Heap);
		}
		else
		{
			Throw(At, FVector3f(Random.FRandRange(0.05f, 0.13f), Random.FRandRange(0.05f, 0.10f), Random.FRandRange(0.04f, 0.09f)), 2500.0f, Heap);
		}
		++Stats.PiecesThrown;
	}
}

void UCycloneSubsystem::ThrowLitter(const USimSubsystem& Source, const colony::CycloneStorm& Storm, float Delta)
{
	const colony::Sim& Sim = *Source.GetSim();
	// More the more ground it goes over. A piece off the ground wherever the wind is hard enough to lift it.
	LitterOwed += Delta * 9.0f * Storm.strength * GCycloneLitter.GetValueOnGameThread();
	const int32 Room = GCyclonePieces.GetValueOnGameThread() / 2 - GetPieces();
	const int32 Now = FMath::Min(FMath::FloorToInt32(LitterOwed), 6);
	LitterOwed = FMath::Min(LitterOwed - static_cast<float>(Now), 2.0f);
	if (Now <= 0 || Room <= 0)
	{
		return;
	}
	const uint16 Wood = HeapOf(Sim.defs().idOf("Things", "WoodLog"), TEXT("Woody"));
	for (int32 I = 0; I < FMath::Min(Now, Room); ++I)
	{
		const float Turn = Random.FRandRange(0.0f, UE_TWO_PI);
		const float Out = Storm.core * Random.FRandRange(0.7f, 1.7f);
		const float X = Storm.x + Out * FMath::Cos(Turn);
		const float Y = Storm.y + Out * FMath::Sin(Turn);
		const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
		if (!Sim.map().inBounds(Cell) || Sim.map().roof(Cell) != colony::Roof::None)
		{
			continue;
		}
		const float Slim = Random.FRandRange(0.006f, 0.02f);
		Throw(FVector3f(X, Y, Sim.map().heightAt(X, Y, 0) + 0.3f), FVector3f(Slim, Slim * 0.8f, Random.FRandRange(0.08f, 0.45f)), 420.0f, Wood);
		++Stats.LitterThrown;
	}
}

void UCycloneSubsystem::ThrowGrit(const USimSubsystem& Source, const colony::GravityWell& Well, float Delta)
{
	const colony::Sim& Sim = *Source.GetSim();
	GritOwed += Delta * 48.0f * FMath::Min(1.0f, colony::gravity::strength(Well)) * GCycloneLitter.GetValueOnGameThread();
	const int32 Room = GCyclonePieces.GetValueOnGameThread() / 2 - GetPieces();
	const int32 Now = FMath::Min(FMath::FloorToInt32(GritOwed), 8);
	GritOwed = FMath::Min(GritOwed - static_cast<float>(Now), 2.0f);
	if (Now <= 0 || Room <= 0)
	{
		return;
	}
	const uint16 Wood = HeapOf(Sim.defs().idOf("Things", "WoodLog"), TEXT("Woody"));
	const uint16 Stone = HeapOf(Sim.defs().idOf("Things", "BlocksGranite"), TEXT("Stony"));
	for (int32 I = 0; I < FMath::Min(Now, Room); ++I)
	{
		const float Turn = Random.FRandRange(0.0f, UE_TWO_PI);
		const float Out = 1.5f + 8.0f * FMath::Sqrt(Random.FRand());
		const float X = Well.x + Out * FMath::Cos(Turn);
		const float Y = Well.y + Out * FMath::Sin(Turn);
		const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), Well.level};
		if (!Sim.map().inBounds(Cell) || Sim.map().roof(Cell) != colony::Roof::None)
		{
			continue;
		}
		const FVector3f At(X, Y, Sim.map().heightAt(X, Y, Well.level) + 0.05f);
		if (Random.FRand() < 0.35f)
		{
			const float Slim = Random.FRandRange(0.006f, 0.016f);
			Throw(At, FVector3f(Slim, Slim * 0.8f, Random.FRandRange(0.06f, 0.31f)), 420.0f, Wood);
		}
		else
		{
			const float Half = 0.012f + 0.035f * FMath::Square(Random.FRand());
			Throw(At, FVector3f(Half, Half * 0.8f, Half * 0.7f), 1500.0f, Stone);
		}
		++Stats.LitterThrown;
	}
}

void UCycloneSubsystem::DrawStorm(const USimSubsystem& Source, FLook& Look, float Delta)
{
	const colony::CycloneStorm& Storm = Look.Storm;
	const bool bWide = CycloneIsWide(Storm);
	const float Top = bWide ? CycloneDrawTall : Storm.core * CycloneDrawTwister;
	UStaticMeshComponent* Mesh = Look.Mesh.Get();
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
		Mesh->TranslucencySortPriority = 1;
		UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(StormMaterial, Mesh);
		Mesh->SetMaterial(0, Own);
		Mesh->SetupAttachment(Holder->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->RegisterComponent();
		Look.Mesh = Mesh;
		Look.Material = Own;
	}
	UMaterialInstanceDynamic* Material = Look.Material.Get();
	if (!Material)
	{
		return;
	}
	const colony::Map& Map = Source.GetSim()->map();
	const float GroundX = FMath::Clamp(Look.At.X, 0.5f, static_cast<float>(Map.width()) - 0.5f);
	const float GroundY = FMath::Clamp(Look.At.Y, 0.5f, static_cast<float>(Map.height()) - 0.5f);
	const double Foot = static_cast<double>(Map.heightAt(GroundX, GroundY, 0)) * 100.0;
	const float Half = bWide ? Storm.outer : Storm.core * 4.5f;
	const FVector Middle = Source.GetWorldOrigin() + FVector(static_cast<double>(Look.At.X) * 100.0, static_cast<double>(Look.At.Y) * 100.0, Foot);
	const double Tall = static_cast<double>(Top) + 2.0;
	Mesh->SetWorldTransform(FTransform(FQuat::Identity, Middle + FVector(0.0, 0.0, (Tall * 0.5 - 2.0) * 100.0), FVector(2.0 * Half, 2.0 * Half, Tall)));
	Mesh->SetVisibility(Look.Strength > 0.01f);
	if (const USpellGasSubsystem* Gas = GetWorld()->GetSubsystem<USpellGasSubsystem>())
	{
		Gas->SetDaylight(*Material, FQuat::Identity);
	}
	Look.Clock += Delta;
	Material->SetVectorParameterValue(TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, static_cast<float>(Tall * 0.5 - 2.0)));
	Material->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(2.0f * Half, 2.0f * Half, static_cast<float>(Tall)));
	Material->SetScalarParameterValue(TEXT("Core"), Storm.core);
	Material->SetScalarParameterValue(TEXT("Outer"), Storm.outer);
	Material->SetScalarParameterValue(TEXT("Peak"), Storm.peak);
	Material->SetScalarParameterValue(TEXT("Spin"), Storm.spin);
	Material->SetScalarParameterValue(TEXT("Strong"), Look.Strength);
	Material->SetScalarParameterValue(TEXT("Clock"), Look.Clock);
	Material->SetScalarParameterValue(TEXT("Wide"), bWide ? 1.0f : 0.0f);
	Material->SetScalarParameterValue(TEXT("Top"), Top);
	Material->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(Storm.seed % 97u) / 97.0f);
	Material->SetScalarParameterValue(TEXT("Dry"), bWide ? 0.4f : 1.0f);
	Material->SetScalarParameterValue(TEXT("Steps"), FMath::Clamp(GCycloneSteps.GetValueOnGameThread() * (bWide ? 0.5f : 1.0f), 12.0f, 128.0f));
	++Stats.StormFrames;
}

void UCycloneSubsystem::Hear(const USimSubsystem& Source, uint32 Id, const FLook& Look, const FVector& Eye) const
{
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	if (!Sounds || Look.Strength < 0.03f)
	{
		return;
	}
	// The roar comes from the nearest part of its wall.
	const FVector Middle = Source.GetWorldOrigin() + FVector(static_cast<double>(Look.At.X) * 100.0, static_cast<double>(Look.At.Y) * 100.0, 0.0);
	const FVector Off(Eye.X - Middle.X, Eye.Y - Middle.Y, 0.0);
	const double Reach = FMath::Min(Off.Size(), static_cast<double>(Look.Storm.core) * 100.0);
	const FVector From(Middle.X + Off.GetSafeNormal().X * Reach, Middle.Y + Off.GetSafeNormal().Y * Reach, Eye.Z);
	Sounds->HoldLoop(TEXT("Cyclone_Roar"), CycloneRoar + (Id & 0xffffu), From, FMath::Sqrt(Look.Strength) * FMath::Clamp(Look.Storm.peak / 60.0f, 0.4f, 1.3f));
}

void UCycloneSubsystem::DrawPieces(const USimSubsystem& Source, float Delta)
{
	if (GetPieces() == 0 && Heaps.IsEmpty())
	{
		return;
	}
	const colony::Map& Map = Source.GetSim()->map();
	const auto Ground = [&Map](float X, float Y)
	{
		return Map.heightAt(FMath::Clamp(X, 0.5f, static_cast<float>(Map.width()) - 0.5f), FMath::Clamp(Y, 0.5f, static_cast<float>(Map.height()) - 0.5f), 0);
	};
	const auto Solid = [&Map, &Ground](float X, float Y, float Z)
	{
		const colony::CellPos Cell{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
		return Map.inBounds(Cell) && Map.obstacleDm(Cell) >= 18 && Z < Ground(X, Y) + 3.0f;
	};
	Debris.setMost(static_cast<size_t>(FMath::Clamp(GCyclonePieces.GetValueOnGameThread(), 0, 3000)));
	if (Delta > 0.0f)
	{
		if (const std::vector<colony::Wave>& Waves = Source.GetCurrentSnapshot().waves; !Waves.empty())
		{
			// Boards float off on a crushing wave, bricks roll along under it.
			Debris.wash(Delta, Ground, [&Waves](float X, float Y, float& Depth, float& FlowX, float& FlowY)
			{
				for (const colony::Wave& Wave : Waves)
				{
					if (Wave.water.sample(X, Y, Depth, FlowX, FlowY))
					{
						return true;
					}
				}
				return false;
			});
		}
		Debris.step(Blowing, Delta, Ground, Solid, CycloneKeep, Pulling);
	}
	Stats.MostPieces = FMath::Max(Stats.MostPieces, GetPieces());
	for (FHeap& Heap : Heaps)
	{
		Heap.Places.Reset();
	}
	const FVector Origin = Source.GetWorldOrigin();
	for (const colony::DebrisPiece& Piece : Debris.pieces())
	{
		if (Heaps.IsValidIndex(Piece.kind))
		{
			const double Left = FMath::Clamp((CycloneKeep - Piece.still) / CycloneShrinks, 0.01f, 1.0f);
			Heaps[Piece.kind].Places.Emplace(FQuat(Piece.qx, Piece.qy, Piece.qz, Piece.qw), Origin + FVector(Piece.x, Piece.y, Piece.z) * 100.0, FVector(Piece.hx, Piece.hy, Piece.hz) * 2.0 * Left * FMath::Clamp(1.6 * (1.0 - static_cast<double>(Piece.ground)), 0.02, 1.0));
		}
	}
	for (FHeap& Heap : Heaps)
	{
		UInstancedStaticMeshComponent* Mesh = Heap.Mesh.Get();
		if (!Mesh)
		{
			continue;
		}
		const int32 Want = Heap.Places.Num();
		if (Want == 0)
		{
			if (Mesh->GetInstanceCount() > 0)
			{
				Mesh->ClearInstances();
			}
			continue;
		}
		if (Mesh->GetInstanceCount() != Want)
		{
			Mesh->ClearInstances();
			Mesh->AddInstances(Heap.Places, false, true);
		}
		else
		{
			Mesh->BatchUpdateInstancesTransforms(0, Heap.Places, true, true, true);
		}
	}
}

void UCycloneSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("cyclone");
	Super::Tick(DeltaTime);
	const USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		if (!Looks.IsEmpty() || !Heaps.IsEmpty())
		{
			Forget();
		}
		return;
	}
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();  // another game, or a load
	}
	const std::vector<colony::CycloneStorm>& Now = Source->GetCurrentSnapshot().cyclones;
	Pulling = Source->GetCurrentSnapshot().wells;
	if (Now.empty() && Pulling.empty() && Looks.IsEmpty() && GetPieces() == 0)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	const float Pace = static_cast<float>(FMath::Clamp(Source->GetSpeed(), 0, 4));
	const float Delta = FMath::Min(DeltaTime, 0.25f) * Pace;
	const float Alpha = Source->GetBlendAlpha();
	for (TPair<uint32, FLook>& Pair : Looks)
	{
		Pair.Value.bSeen = false;
	}
	Blowing.clear();
	for (const colony::CycloneStorm& Storm : Now)
	{
		if (Storm.wait > 0)
		{
			continue;  // only the warning so far
		}
		FLook& Look = Looks.FindOrAdd(Storm.id);
		// Between the last two steps, like everything else that moves.
		FVector2f From(Storm.x, Storm.y);
		float Was = Storm.strength;
		for (const colony::CycloneStorm& Before : Source->GetPreviousSnapshot().cyclones)
		{
			if (Before.id == Storm.id)
			{
				From = FVector2f(Before.x, Before.y);
				Was = Before.strength;
			}
		}
		Look.Storm = Storm;
		Look.At = FMath::Lerp(From, FVector2f(Storm.x, Storm.y), Alpha);
		Look.Strength = FMath::Lerp(Was, Storm.strength, Alpha);
		Look.bSeen = true;
		colony::CycloneStorm Drawn = Storm;
		Drawn.x = Look.At.X;
		Drawn.y = Look.At.Y;
		Drawn.strength = Look.Strength;
		Blowing.push_back(Drawn);
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	if (!Blowing.empty() && EnsureScene())
	{
		for (auto It = Looks.CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				continue;
			}
			if (IsReady())
			{
				DrawStorm(*Source, It.Value(), Delta);
			}
			if (Pace > 0.0f)
			{
				Hear(*Source, It.Key(), It.Value(), Eye);
			}
			if (Cube && FVector::DistSquared2D(Eye, Source->SimToWorld(It.Value().At.X, It.Value().At.Y, 0)) < FMath::Square(CyclonePieceSight))
			{
				ThrowLitter(*Source, It.Value().Storm, Delta);
			}
		}
	}
	for (const colony::GravityWell& Well : Pulling)
	{
		if (Delta > 0.0f && EnsureScene() && Cube && FVector::DistSquared2D(Eye, Source->SimToWorld(Well.x, Well.y, Well.level)) < FMath::Square(CyclonePieceSight))
		{
			ThrowGrit(*Source, Well, Delta);
		}
	}
	for (auto It = Looks.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			// It had died down to nothing before the sim let it go.
			if (UStaticMeshComponent* Mesh = It.Value().Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
	if (Holder)
	{
		DrawPieces(*Source, Delta);
	}
	// In it: the howl round the ears, and the ground that shakes.
	float AtEye = 0.0f;
	for (const colony::CycloneStorm& Storm : Blowing)
	{
		const FVector Metres = (Eye - Source->GetWorldOrigin()) * 0.01;
		AtEye += colony::cyclone::windAt(Storm, static_cast<float>(Metres.X), static_cast<float>(Metres.Y), 2.0f).speed();
	}
	if (Pace > 0.0f && AtEye > 8.0f)
	{
		if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
		{
			Sounds->HoldLoop(TEXT("Cyclone_Howl"), CycloneHowl, Eye, FMath::Clamp((AtEye - 8.0f) / 32.0f, 0.05f, 1.0f));
		}
		ShakeIn -= DeltaTime;
		if (UShooterFeelSubsystem* Feel = ShakeIn <= 0.0f && AtEye > 16.0f ? GetWorld()->GetSubsystem<UShooterFeelSubsystem>() : nullptr)
		{
			ShakeIn = 0.35f;
			Feel->AddShake(FMath::Clamp((AtEye - 16.0f) / 90.0f, 0.03f, 0.45f), 0.6f, 9.0f);
		}
	}
	Stats.WorstMs = FMath::Max(Stats.WorstMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}
