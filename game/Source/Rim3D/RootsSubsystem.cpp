#include "RootsSubsystem.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BlastFxSubsystem.h"
#include "LooseSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "SpellFxData.h"
#include "SpellSubsystem.h"
#include "WorkPool.h"

#include "ColonySim/CastMotion.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	TAutoConsoleVariable<float> GRootsMetres(
		TEXT("Spells.RootsMetres"), 90.0f, TEXT("Metres from the eye past which no roots are drawn round a body, only the earth they throw up."), ECVF_Default);

	constexpr float RootsCatchSeconds = 0.20f;   // the ground heaves for that long; then the skin is taken, in the pose the first jerk leaves it in
	constexpr float RootsLetGoSeconds = 1.0f;    // before the end they begin to dry and draw back, so that nobody walks off through them
	constexpr float RootsWitherSeconds = 1.25f;
	constexpr float RootsTornSeconds = 0.45f;    // the thin ones that are left when the thick ones are torn
	constexpr float RootsEaseSeconds = 0.18f;    // from the way it leant to the way it stands
	constexpr int32 RootsLots = 8;               // shares of the work, a thread each
	constexpr int32 RootsMostClods = 1200;
	constexpr int32 RootsClodRoom = 260;         // of one shape
	constexpr int32 RootsMostPieces = 110;
	constexpr float RootsSinkSeconds = 2.5f;
	constexpr float RootsSkinCm = 1.3f;          // between two points of a man's skin

	uint32 RootsId(colony::Entity Thing) { return static_cast<uint32>(Thing); }
	FVector RootsVector(const colony::roots::V3& V) { return FVector(static_cast<double>(V.x), static_cast<double>(V.y), static_cast<double>(V.z)); }
	colony::roots::V3 RootsPlace(const FVector& V) { return {static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z)}; }
	float RootsEase(float X)
	{
		const float T = FMath::Clamp(X, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	/** Metres to centimetres; the triangles turned over, since the engine sees a face from the other side. Any thread. */
	void RootsConvert(const colony::roots::Mesh& From, bool bTriangles, FRootMesh& Out)
	{
		const int32 Count = static_cast<int32>(From.vertices.size());
		Out.Places.SetNumUninitialized(Count);
		Out.Normals.SetNumUninitialized(Count);
		Out.Bark.SetNumUninitialized(Count);
		Out.Kind.SetNumUninitialized(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			const colony::roots::Vertex& V = From.vertices[static_cast<size_t>(I)];
			Out.Places[I] = RootsVector(V.at) * 100.0;
			Out.Normals[I] = RootsVector(V.normal);
			Out.Bark[I] = FVector2D(static_cast<double>(V.round), static_cast<double>(V.along));
			Out.Kind[I] = FVector2D(static_cast<double>(V.young), static_cast<double>(V.earth));
		}
		if (!bTriangles)
		{
			return;
		}
		Out.Triangles.Reset(static_cast<int32>(From.triangles.size()));
		for (size_t T = 0; T + 2 < From.triangles.size(); T += 3)
		{
			Out.Triangles.Add(static_cast<int32>(From.triangles[T]));
			Out.Triangles.Add(static_cast<int32>(From.triangles[T + 2]));
			Out.Triangles.Add(static_cast<int32>(From.triangles[T + 1]));
		}
	}

	/** Heaves against them: a pull to one side, held, let go, then to the other. The same as the preview film's (tools/rootfx/film.py). */
	FQuat RootsHeave(float Clock, uint32 Seed, float Tall)
	{
		const float Beat = Clock * 1.05f + static_cast<float>(Seed % 97u) * 0.37f;
		const float Part = FMath::Frac(Beat);
		const float Pull = RootsEase((Part - 0.1f) / 0.16f) * (1.0f - RootsEase((Part - 0.55f) / 0.3f));
		const float Side = FMath::FloorToInt32(Beat) % 2 != 0 ? 1.0f : -1.0f;
		const float Small = 1.0f / (1.0f + Tall);  // the bigger the slower it tips
		const FQuat Roll(FVector::ForwardVector, static_cast<double>(Side * Pull * 0.035f * Small + 0.006f * Pull * FMath::Sin(Clock * 47.0f) * Small));
		const FQuat Lean(FVector::RightVector, static_cast<double>(-Side * Pull * 0.045f * Small));
		const FQuat Twist(FVector::UpVector, static_cast<double>(Side * Pull * 0.03f * Small));
		return Roll * Lean * Twist;
	}
}

bool URootsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URootsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URootsSubsystem, STATGROUP_Tickables);
}

void URootsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Source = Collection.InitializeDependency<USimSubsystem>())
	{
		Bridge = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &URootsSubsystem::OnSimEvent);
	}
}

void URootsSubsystem::Deinitialize()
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
	ClodMeshes.Reset();
	Super::Deinitialize();
}

void URootsSubsystem::Forget()
{
	// (What a worker still makes is let go of when it is done: it owns all it reads.)
	for (const TPair<uint32, FHold>& Pair : Holds)
	{
		if (UProceduralMeshComponent* Mesh = Pair.Value.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	for (const FPieceUp& Piece : Pieces)
	{
		if (Loose && Piece.Loose != 0)
		{
			Loose->Release(Piece.Loose);
		}
		if (UProceduralMeshComponent* Mesh = Piece.Mesh.Get())
		{
			Mesh->DestroyComponent();
		}
	}
	Holds.Reset();
	Pieces.Reset();
	Bound.Reset();
	Stiff.Reset();
	bClodsMoved |= !Clods.IsEmpty();
	Clods.Reset();
}

bool URootsSubsystem::EnsureScene()
{
	if (!bArtTried)
	{
		bArtTried = true;
		BarkMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::RootMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		SoilMaterial = LoadObject<UMaterialInterface>(nullptr, SpellFxData::RootSoilMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!BarkMaterial || !SoilMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("No %s (art step roots-art): whoever is bound only stands and struggles"), SpellFxData::RootMaterial);
		}
	}
	if (Holder || !BarkMaterial || !SoilMaterial)
	{
		return Holder != nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("RootsRoot"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	return true;
}

AActor* URootsSubsystem::ActorOf(uint32 Thing) const
{
	const colony::Entity Id = static_cast<colony::Entity>(Thing);
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (ASimPawnActor* Pawn = Pawns ? Pawns->FindPawn(Id) : nullptr)
	{
		return Pawn;
	}
	const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
	return Animals ? Animals->FindAnimal(Id) : nullptr;
}

float URootsSubsystem::Fineness(const FVector& At) const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const double Metres = PC && PC->PlayerCameraManager ? FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) * 0.01 : 0.0;
	return Metres > static_cast<double>(GRootsMetres.GetValueOnGameThread()) ? 0.0f : Metres > 22.0 ? 0.5f : Metres > 9.0 ? 0.75f : 1.0f;
}

FQuat URootsSubsystem::Heave(colony::Entity Thing) const
{
	const FQuat* Lean = Stiff.Find(RootsId(Thing));
	return Lean ? *Lean : FQuat::Identity;
}

UProceduralMeshComponent* URootsSubsystem::NewMesh(UMaterialInstanceDynamic*& OutMaterial)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Holder);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(true);
	Mesh->bVisibleInRayTracing = false;  // it changes every frame
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetupAttachment(Holder->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	OutMaterial = UMaterialInstanceDynamic::Create(BarkMaterial, Mesh);
	Mesh->RegisterComponent();
	return Mesh;
}

void URootsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	USimSubsystem* Source = Bridge.Get();
	if (!Source || !Source->GetSim())
	{
		Bound.Reset();
		Stiff.Reset();
		return;
	}
	Source->AdvanceFrame(DeltaTime);
	if (BuiltGeneration != Source->GetSimGeneration())
	{
		BuiltGeneration = Source->GetSimGeneration();
		Forget();
	}
	const colony::Snapshot& Now = Source->GetCurrentSnapshot();
	Bound.Reset();
	Stiff.Reset();
	if (Now.rooted.empty() && Holds.IsEmpty() && Clods.IsEmpty() && Pieces.IsEmpty() && !bClodsMoved)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	// The sim's own time: it goes faster with the game and stands still with it.
	const float Delta = DeltaTime * static_cast<float>(FMath::Max(Source->GetSpeed(), 0));
	for (TPair<uint32, FHold>& Pair : Holds)
	{
		Pair.Value.bSeen = false;
	}
	for (const colony::Rooted& View : Now.rooted)
	{
		FHold* Known = Holds.Find(View.id);
		if (!Known)
		{
			Known = &Holds.Add(View.id);
			Known->Since = static_cast<float>(View.age) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
			++Stats.Bound;
		}
		Follow(*Known, View, *Source);
	}
	const bool bScene = EnsureScene();
	TickHolds(*Source, Delta);
	if (bScene)
	{
		TickClods(Delta);
		TickPieces(*Source, Delta);
	}
	Stats.WorstFrameMs = FMath::Max(Stats.WorstFrameMs, static_cast<float>((FPlatformTime::Seconds() - Began) * 1000.0));
}

// ---------------------------------------------------------------------------------------------------------------------
// Whom they hold

void URootsSubsystem::Follow(FHold& Hold, const colony::Rooted& View, const USimSubsystem& Source)
{
	Hold.bSeen = true;
	Hold.Thing = RootsId(View.thing);
	Hold.Seed = View.seed | 1u;
	Hold.Foot = Source.GetWorldOrigin() + FVector(View.x, View.y, View.z) * 100.0;
	Hold.Level = View.level;
	Hold.Wide = View.wide;
	Hold.Left = static_cast<float>(View.stepsLeft) / static_cast<float>(colony::kStepsPerRealSecondAt1x);
	Hold.Whose = ActorOf(Hold.Thing);
	Bound.Add(Hold.Thing);
	const ASimPawnActor* Pawn = Cast<ASimPawnActor>(Hold.Whose.Get());
	const USkeletalMeshComponent* Body = Pawn && !Pawn->IsRagdoll() ? Pawn->GetMakeHumanMesh() : nullptr;
	Hold.bArms = Body && Body->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE;
}

void URootsSubsystem::Struggle(FHold& Hold, const USimSubsystem& Source)
{
	const colony::Entity Id = static_cast<colony::Entity>(Hold.Thing);
	const colony::ThingView* View = Source.GetCurrentSnapshot().find(Id);
	const AActor* Whose = Hold.Whose.Get();
	if (!View || View->dead || View->downed || !Whose)
	{
		return;  // it lies in them
	}
	if (Hold.bArms)
	{
		if (USpellSubsystem* Spells = Hold.bFree ? nullptr : GetWorld()->GetSubsystem<USpellSubsystem>())
		{
			colony::cast::Input In;
			In.kind = colony::cast::Kind::Bound;
			In.power = RootsEase((Hold.Since - 0.1f) / 0.35f) * RootsEase(Hold.Left / 0.4f);
			In.armed = View->weapon.valid() && View->hands != 2;
			Spells->CastWith(Id, In);
		}
		return;
	}
	const float Loose = Hold.bFree ? 1.0f - Hold.Loosen / RootsEaseSeconds : 1.0f;
	if (Hold.Since < RootsCatchSeconds * 0.5f || Loose <= 0.0f)
	{
		return;
	}
	const float Share = RootsEase((Hold.Clock - 0.3f) / 0.3f) * RootsEase(Loose) * (Hold.bFree ? 1.0f : RootsEase(Hold.Left / 0.4f));
	const float Tall = static_cast<float>(Whose->GetComponentsBoundingBox(true).GetSize().Z) * 0.01f;
	Stiff.Add(Hold.Thing, FQuat::Slerp(FQuat::Identity, RootsHeave(Hold.Clock, Hold.Seed, Tall), static_cast<double>(Share)));
}

void URootsSubsystem::Take(FHold& Hold, const AActor& Whose, const USimSubsystem& Source)
{
	Hold.bAsked = true;
	const float Fine = Fineness(Hold.Foot);
	if (Fine <= 0.0f || Whose.IsHidden())
	{
		return;
	}
	const FTransform Space(Hold.Foot);
	// A big beast's skin is taken as coarsely as it is big: its roots are thicker too.
	const double Big = FMath::Clamp(Whose.GetComponentsBoundingBox(true).GetSize().GetMax() / 210.0, 1.0, 4.0);
	TArray<BodySkin::FPoint> Points;
	BodySkin::Take(Whose, Space, static_cast<double>(RootsSkinCm) * Big, true, Points, Hold.Parts);
	if (Points.IsEmpty())
	{
		return;
	}
	Hold.Caught.Reset();
	for (const BodySkin::FPart& Part : Hold.Parts)
	{
		FTransform At;
		const FMatrix From = Part.Now(At) ? At.ToMatrixWithScale() * Space.ToInverseMatrixWithScale() : FMatrix::Identity;
		Hold.Caught.Add(FMath::Abs(From.Determinant()) > 1.0e-6 ? From.Inverse() : FMatrix::Identity);
	}
	Hold.Moves.assign(static_cast<size_t>(Hold.Parts.Num()), colony::roots::Move());
	std::vector<colony::roots::Skin> Skin;
	Skin.reserve(static_cast<size_t>(Points.Num()));
	for (const BodySkin::FPoint& Point : Points)
	{
		Skin.push_back(colony::roots::Skin{RootsPlace(Point.At * 0.01), Point.Part});
	}
	// The ground round it, as it lies.
	const colony::Map& Map = Source.GetSim()->map();
	const FVector Origin = Source.GetWorldOrigin();
	const float X = static_cast<float>((Hold.Foot.X - Origin.X) * 0.01), Y = static_cast<float>((Hold.Foot.Y - Origin.Y) * 0.01), Z = static_cast<float>((Hold.Foot.Z - Origin.Z) * 0.01);
	colony::roots::Ground Ground;
	const float Half = 1.6f * Hold.Wide + 1.2f;
	Ground.net = 25;
	Ground.step = 2.0f * Half / static_cast<float>(Ground.net - 1);
	Ground.x = Ground.y = -Half;
	Ground.height.reserve(static_cast<size_t>(Ground.net * Ground.net));
	for (int32 J = 0; J < Ground.net; ++J)
	{
		for (int32 I = 0; I < Ground.net; ++I)
		{
			const float GX = FMath::Clamp(X - Half + Ground.step * static_cast<float>(I), 0.05f, static_cast<float>(Map.width()) - 0.05f);
			const float GY = FMath::Clamp(Y - Half + Ground.step * static_cast<float>(J), 0.05f, static_cast<float>(Map.height()) - 0.05f);
			// (A wall's top or a cliff beside them is not the ground they come out of.)
			Ground.height.push_back(FMath::Clamp(Map.heightAt(GX, GY, Hold.Level) - Z, -0.6f, 0.6f));
		}
	}
	colony::roots::Numbers Numbers;
	Numbers.seed = Hold.Seed;
	Numbers.fine = Fine;
	Hold.Making = RimWork::Run([Numbers, Skin = MoveTemp(Skin), Ground = MoveTemp(Ground)]() -> FMade
	{
		const double Start = FPlatformTime::Seconds();
		FMade Made = MakeShared<FRootsMade, ESPMode::ThreadSafe>();
		Made->Bundle = colony::roots::Bundle::wrap(Numbers, Skin, Ground);
		int Torn = 0;
		Made->Lots = Made->Bundle.lots(RootsLots, Torn);
		Made->Torn = Torn;
		Made->Milliseconds = static_cast<float>((FPlatformTime::Seconds() - Start) * 1000.0);
		return Made;
	});
}

void URootsSubsystem::Move(FHold& Hold) const
{
	const FMatrix Back = FTransform(Hold.Foot).ToInverseMatrixWithScale();
	for (int32 I = 0; I < Hold.Parts.Num(); ++I)
	{
		FTransform At;
		if (!Hold.Parts[I].Now(At))
		{
			continue;  // gone: they stay where they were
		}
		const FMatrix Went = Hold.Caught[I] * At.ToMatrixWithScale() * Back;
		if (FMath::Abs(Went.Determinant()) < 0.3)
		{
			continue;  // cut off: the game shrinks such a bone to nothing
		}
		colony::roots::Move& To = Hold.Moves[static_cast<size_t>(I)];
		To.x = RootsPlace(Went.GetScaledAxis(EAxis::X));
		To.y = RootsPlace(Went.GetScaledAxis(EAxis::Y));
		To.z = RootsPlace(Went.GetScaledAxis(EAxis::Z));
		To.by = RootsPlace(Went.GetOrigin() * 0.01);
	}
}

void URootsSubsystem::Draw(FHold& Hold)
{
	const FRootsMade& Made = *Hold.Made;
	const int32 Count = static_cast<int32>(Made.Lots.size());
	UProceduralMeshComponent* Mesh = Hold.Mesh.Get();
	const bool bFirst = !Mesh;
	if (bFirst)
	{
		UMaterialInstanceDynamic* Own = nullptr;
		Mesh = NewMesh(Own);
		Mesh->SetWorldLocation(Hold.Foot);
		Hold.Mesh = Mesh;
		Hold.Material = Own;
		Hold.Work.resize(static_cast<size_t>(Count));
		Hold.Shown.SetNum(Count);
	}
	const colony::roots::Moment Now{Hold.Clock, Hold.Wither, Hold.bFree ? 0.0f : RootsEase((Hold.Clock - Made.Bundle.bound()) / 0.3f)};
	const int32 From = Hold.bOpen ? Made.Torn : 0;
	ParallelFor(Count - From, [&Hold, &Made, &Now, From, bFirst](int32 I)
	{
		const size_t Lot = static_cast<size_t>(From + I);
		Made.Bundle.mesh(Now, Hold.Moves, Made.Lots[Lot], Hold.Work[Lot]);
		RootsConvert(Hold.Work[Lot], bFirst, Hold.Shown[From + I]);
	});
	int32 Triangles = 0;
	for (int32 Lot = From; Lot < Count; ++Lot)
	{
		const FRootMesh& Part = Hold.Shown[Lot];
		if (bFirst)
		{
			Mesh->CreateMeshSection(Lot, Part.Places, Part.Triangles, Part.Normals, Part.Bark, Part.Kind, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Mesh->SetMaterial(Lot, Hold.Material.Get());
		}
		else
		{
			Mesh->UpdateMeshSection(Lot, Part.Places, Part.Normals, Part.Bark, Part.Kind, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
		}
		Triangles += Part.Triangles.Num() / 3;
	}
	if (UMaterialInstanceDynamic* Own = Hold.Material.Get())
	{
		Own->SetScalarParameterValue(TEXT("Dry"), Hold.Wither);
	}
	Stats.MostTriangles = FMath::Max(Stats.MostTriangles, Triangles);
	++Stats.Frames;
}

void URootsSubsystem::TickHolds(const USimSubsystem& Source, float Delta)
{
	const bool bScene = Holder != nullptr;
	USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>();
	bool bRoom = true;  // one body's skin a frame
	for (auto It = Holds.CreateIterator(); It; ++It)
	{
		FHold& Hold = It.Value();
		Hold.Since += Delta;
		if (!Hold.bSeen && !Hold.bFree)
		{
			Hold.bFree = true;  // (OnSimEvent has said whether they were torn)
			Stats.Withered += Hold.bTorn ? 0 : 1;
		}
		Hold.Loosen += Hold.bFree ? Delta : 0.0f;
		const AActor* Whose = Hold.Whose.Get();
		if (bScene && Whose && !Hold.bAsked && !Hold.bFree && bRoom && Hold.Since >= RootsCatchSeconds)
		{
			Take(Hold, *Whose, Source);
			bRoom = false;
		}
		if (Hold.Making.IsValid() && Hold.Making.IsReady())
		{
			Hold.Made = Hold.Making.Consume();
			if (Hold.Made->Bundle.empty() || Hold.bFree)
			{
				Hold.Made.Reset();
			}
			else
			{
				// A game that was loaded with somebody in them: they have long been there.
				Hold.Clock = Hold.Since < 2.0f ? 0.0f : 9.0f;
				++Stats.Wrapped;
				Stats.Strands = static_cast<int32>(Hold.Made->Bundle.strands().size());
				Stats.LateSeconds = FMath::Max(Stats.LateSeconds, Hold.Since < 2.0f ? Hold.Since : 0.0f);
				Stats.WorstMakeMs = FMath::Max(Stats.WorstMakeMs, Hold.Made->Milliseconds);
			}
		}
		else if (Hold.Made.IsValid())
		{
			Hold.Clock += Delta;
		}
		Struggle(Hold, Source);
		if (Hold.bTorn)
		{
			Scatter(Hold);
			Hold.Wither = Hold.bOpen ? FMath::Min(1.0f, Hold.Wither + Delta / RootsTornSeconds) : Hold.Wither;
		}
		else if (Hold.bFree || Hold.Left < RootsLetGoSeconds)
		{
			if (Hold.Wither <= 0.0f && Delta > 0.0f && Sounds && Hold.Made.IsValid())
			{
				Sounds->PlayCue(TEXT("Spell_RootsWither"), Hold.Foot + FVector(0.0, 0.0, 40.0));
			}
			Hold.Wither = FMath::Min(1.0f, Hold.Wither + Delta / RootsWitherSeconds);
		}
		else
		{
			Hold.Wither = FMath::Max(0.0f, Hold.Wither - Delta / 0.4f);  // called up again: they come back
		}
		if (bScene && Hold.Made.IsValid())
		{
			BreakGround(Hold, Source);
			if (!Hold.bFree)
			{
				Move(Hold);  // once they are let go they no longer follow
			}
			if (Delta > 0.0f || !Hold.Mesh.IsValid())
			{
				Draw(Hold);
			}
			if (Sounds && !Hold.bFree)
			{
				const FVector Middle = Hold.Foot + FVector(0.0, 0.0, 90.0);
				if (!Hold.bTight && Hold.Clock >= Hold.Made->Bundle.bound() * 0.8f)
				{
					Hold.bTight = true;
					Hold.NextCreak = Hold.Clock + 0.9f;
					Sounds->PlayCue(TEXT("Spell_RootsTighten"), Middle);
				}
				if (Hold.bTight && Hold.Clock >= Hold.NextCreak && Hold.Wither <= 0.0f)
				{
					Hold.NextCreak = Hold.Clock + Luck.Between(0.55f, 1.05f);
					Sounds->PlayCue(TEXT("Spell_RootsStrain"), Middle);
				}
			}
		}
		const bool bWaiting = Hold.Making.IsValid() || Hold.Tearing.IsValid() || Hold.Loosen < RootsEaseSeconds;
		if (Hold.bFree && !bWaiting && (Hold.Wither >= 1.0f || !Hold.Made.IsValid()))
		{
			if (UProceduralMeshComponent* Mesh = Hold.Mesh.Get())
			{
				Mesh->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The ground breaks

void URootsSubsystem::Fling(const FVector& At, const FVector& Way, float FatCm, EImpactDust Dust, float Ground)
{
	// Broken earth is pushed up round it, bigger lumps nearer; a few fly.
	const bool bStone = Dust == EImpactDust::Stone;
	for (int32 K = 0; K < 26 && Clods.Num() < RootsMostClods; ++K)
	{
		FClod& Clod = Clods.AddDefaulted_GetRef();
		Clod.bHeap = K < 17;
		const float Round = Luck.Between(0.0f, UE_TWO_PI);
		const float Far = FatCm * (Clod.bHeap ? 1.0f + 2.6f * FMath::Pow(Luck.Next(), 1.5f) : 1.0f);
		const FVector Out(FMath::Cos(Round), FMath::Sin(Round), 0.0);
		Clod.Cm = FatCm * (Clod.bHeap ? Luck.Between(0.25f, 0.75f) * FMath::Max(0.35f, 1.5f - 0.25f * Far / FatCm) : Luck.Between(0.12f, 0.45f));
		Clod.From = At + Out * static_cast<double>(Far);
		Clod.Ground = Ground;
		Clod.Age = Clod.bHeap ? -0.05f * Far / FatCm : 0.0f;
		const float Hard = FMath::Sqrt(FMath::Clamp(FatCm / 4.0f, 0.5f, 4.0f));
		Clod.Speed = (Out * static_cast<double>(Luck.Between(30.0f, 150.0f)) + Way * static_cast<double>(Luck.Between(0.0f, 90.0f)) + FVector(0.0, 0.0, static_cast<double>(Luck.Between(120.0f, 340.0f)))) * static_cast<double>(Hard);
		Clod.Turn = FQuat(FVector(Luck.Between(-1.0f, 1.0f), Luck.Between(-1.0f, 1.0f), 0.2).GetSafeNormal(), static_cast<double>(Luck.Between(0.0f, UE_TWO_PI)));
		Clod.Axis = FVector(Luck.Between(-1.0f, 1.0f), Luck.Between(-1.0f, 1.0f), 0.1).GetSafeNormal();
		Clod.Spin = Luck.Between(-9.0f, 9.0f);
		Clod.Lasts = Luck.Between(14.0f, 24.0f);
		Clod.Mesh = bStone ? 8 + K % 2 : FMath::Min(7, FMath::FloorToInt32(Luck.Between(0.0f, 8.0f)));
		++Stats.Clods;
	}
	bClodsMoved = true;
}

void URootsSubsystem::BreakGround(FHold& Hold, const USimSubsystem& Source)
{
	const std::vector<colony::roots::Burst>& Bursts = Hold.Made->Bundle.bursts();
	if (Hold.Clock > 5.0f && Hold.Burst == 0)
	{
		Hold.Burst = static_cast<int32>(Bursts.size());  // a loaded game: long ago
	}
	const FVector Origin = Source.GetWorldOrigin();
	UBlastFxSubsystem* Blast = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	// (They come in the order they were made in, not of their times: each is asked.)
	int32 Open = 0;
	for (const colony::roots::Burst& One : Bursts)
	{
		Open += One.when <= Hold.Clock + 0.05f ? 1 : 0;
	}
	if (Open <= Hold.Burst)
	{
		return;
	}
	TArray<const colony::roots::Burst*> Order;
	for (const colony::roots::Burst& One : Bursts)
	{
		Order.Add(&One);
	}
	Order.StableSort([](const colony::roots::Burst& A, const colony::roots::Burst& B) { return A.when < B.when; });
	for (int32 I = Hold.Burst; I < Open; ++I)
	{
		const colony::roots::Burst& One = *Order[I];
		const FVector At = Hold.Foot + RootsVector(One.at) * 100.0;
		const EImpactDust Dust = UBlastFxSubsystem::DustOf(Source, static_cast<float>((At.X - Origin.X) * 0.01), static_cast<float>((At.Y - Origin.Y) * 0.01), Hold.Level);
		Fling(At, RootsVector(One.way), One.fat * 100.0f, Dust, static_cast<float>(At.Z));
		if (Blast)
		{
			Blast->AddSurfaceImpact(At, FVector::UpVector, FVector::UpVector, FMath::Clamp(One.fat * 38.0f, 0.7f, 3.5f), Dust);
		}
	}
	Hold.Burst = Open;
}

void URootsSubsystem::TickClods(float Delta)
{
	if (Clods.IsEmpty() && !bClodsMoved)
	{
		return;
	}
	if (ClodMeshes.IsEmpty())
	{
		UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>();
		if (!Feel || Feel->GetClodMeshes().IsEmpty())
		{
			Clods.Reset();
			bClodsMoved = false;
			return;
		}
		for (const TObjectPtr<UStaticMesh>& Shape : Feel->GetClodMeshes())
		{
			UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Holder);
			Mesh->SetStaticMesh(Shape);
			Mesh->SetMaterial(0, SoilMaterial);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(true);
			Mesh->bVisibleInRayTracing = false;
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->SetupAttachment(Holder->GetRootComponent());
			Mesh->RegisterComponent();
			ClodMeshes.Add(Mesh);
		}
	}
	bool bMoves = bClodsMoved;
	bClodsMoved = false;
	for (int32 I = Clods.Num() - 1; I >= 0; --I)
	{
		FClod& Clod = Clods[I];
		bMoves |= Clod.Age < 3.0f || Clod.Age > Clod.Lasts;
		Clod.Age += Delta;
		if (Clod.Age > Clod.Lasts + RootsSinkSeconds)
		{
			Clods.RemoveAtSwap(I);
		}
	}
	if (!bMoves || Delta <= 0.0f)
	{
		bClodsMoved = bMoves && Delta <= 0.0f;
		return;
	}
	TArray<TArray<FTransform>> Places;
	Places.SetNum(ClodMeshes.Num());
	for (const FClod& Clod : Clods)
	{
		TArray<FTransform>& Into = Places[Clod.Mesh % Places.Num()];
		if (Clod.Age <= 0.0f || Into.Num() >= RootsClodRoom)
		{
			continue;
		}
		// In the end the rain and the feet have it: it goes back into the ground it came from.
		const double Sunk = 2.2 * static_cast<double>(Clod.Cm * RootsEase((Clod.Age - Clod.Lasts) / RootsSinkSeconds));
		FVector At = Clod.From;
		FQuat Turn = Clod.Turn;
		if (Clod.bHeap)
		{
			At.Z = static_cast<double>(Clod.Ground - Clod.Cm * 0.9f + 1.15f * Clod.Cm * RootsEase(Clod.Age / 0.16f)) - Sunk;
		}
		else
		{
			// Flung: it falls as things fall, rolls a little and lies.
			const float Lands = (static_cast<float>(Clod.Speed.Z) * 2.0f) / 981.0f;
			const float Flies = FMath::Min(Clod.Age, Lands);
			const float Rolls = 0.12f * (1.0f - FMath::Exp(-FMath::Max(0.0f, Clod.Age - Lands) * 9.0f));
			At.X += Clod.Speed.X * static_cast<double>(Flies + Rolls);
			At.Y += Clod.Speed.Y * static_cast<double>(Flies + Rolls);
			At.Z = static_cast<double>(Clod.Ground) + FMath::Max(static_cast<double>(0.3f * Clod.Cm), Clod.Speed.Z * static_cast<double>(Flies) - 490.5 * static_cast<double>(Flies * Flies)) - Sunk;
			Turn = FQuat(Clod.Axis, static_cast<double>(Clod.Spin * (Flies + Rolls))) * Clod.Turn;
		}
		const double Scale = static_cast<double>(Clod.Cm) / 5.0;  // (the shapes are five centimetres from their middle to their skin)
		Into.Emplace(Turn, At, Clod.bHeap ? FVector(Scale, Scale * 1.15, Scale * 0.8) : FVector(Scale));
	}
	for (int32 Which = 0; Which < ClodMeshes.Num(); ++Which)
	{
		UInstancedStaticMeshComponent* Mesh = ClodMeshes[Which];
		if (!Mesh)
		{
			continue;
		}
		const bool bAny = !Places[Which].IsEmpty();
		if (bAny)
		{
			// Always the same number, the unused ones shrunk to nothing: instances are only ever moved.
			const FTransform None(FQuat::Identity, Places[Which][0].GetLocation(), FVector::ZeroVector);
			while (Places[Which].Num() < RootsClodRoom)
			{
				Places[Which].Add(None);
			}
			if (Mesh->GetInstanceCount() != RootsClodRoom)
			{
				Mesh->ClearInstances();
				Mesh->AddInstances(Places[Which], false, true);
			}
			else
			{
				Mesh->BatchUpdateInstancesTransforms(0, Places[Which], true, true, true);
			}
		}
		Mesh->SetVisibility(bAny);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Torn

void URootsSubsystem::Scatter(FHold& Hold)
{
	if (Hold.bOpen || !Hold.Made.IsValid())
	{
		return;
	}
	if (!Hold.Tearing.IsValid())
	{
		Hold.Tearing = RimWork::Run([Made = Hold.Made, Moves = Hold.Moves, Clock = Hold.Clock, Wither = Hold.Wither]() -> FMade
		{
			for (const colony::roots::Piece& Torn : Made->Bundle.tear(colony::roots::Moment{Clock, Wither, 0.0f}, Moves))
			{
				FRootPiece& Piece = Made->Pieces.AddDefaulted_GetRef();
				RootsConvert(Torn.mesh, true, Piece.Mesh);
				Piece.Middle = RootsVector(Torn.middle) * 100.0;
				Piece.Kg = FMath::Max(0.03f, Torn.litres * 0.75f);
			}
			return Made;
		});
		return;
	}
	if (!Hold.Tearing.IsReady())
	{
		return;
	}
	Hold.Tearing.Consume();
	Hold.bOpen = true;
	// What was torn goes in the same frame the pieces come: the same roots in the same place.
	if (UProceduralMeshComponent* Mesh = Hold.Mesh.Get())
	{
		for (int32 Lot = 0; Lot < Hold.Made->Torn; ++Lot)
		{
			Mesh->ClearMeshSection(Lot);
		}
	}
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	for (const FRootPiece& Piece : Hold.Made->Pieces)
	{
		if (Pieces.Num() >= RootsMostPieces || !Holder)
		{
			break;
		}
		UMaterialInstanceDynamic* Own = nullptr;
		UProceduralMeshComponent* Mesh = NewMesh(Own);
		Mesh->SetWorldLocation(Hold.Foot + Piece.Middle);
		Mesh->CreateMeshSection(0, Piece.Mesh.Places, Piece.Mesh.Triangles, Piece.Mesh.Normals, Piece.Mesh.Bark, Piece.Mesh.Kind, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, Own);
		// They were stretched tight: they fly off the body, the higher the harder.
		const FVector Out = FVector(Piece.Middle.X, Piece.Middle.Y, 0.0).GetSafeNormal(1.0, FVector::ForwardVector);
		const FVector Speed = Out * static_cast<double>(Luck.Between(90.0f, 330.0f)) + FVector(0.0, 0.0, static_cast<double>(Luck.Between(20.0f, 230.0f)));
		const FVector Spin(static_cast<double>(Luck.Between(-7.0f, 7.0f)), static_cast<double>(Luck.Between(-7.0f, 7.0f)), static_cast<double>(Luck.Between(-7.0f, 7.0f)));
		FPieceUp& Up = Pieces.AddDefaulted_GetRef();
		Up.Mesh = Mesh;
		Up.Lasts = Luck.Between(9.0f, 16.0f);
		Up.Speed = Speed;
		Up.Thick = FMath::Max(3.0f, static_cast<float>(Mesh->Bounds.BoxExtent.GetMin()) * 2.2f);
		// A few of its corners are enough to say how it lies.
		TArray<FVector> Corners;
		const int32 Every = FMath::Max(1, Piece.Mesh.Places.Num() / 90);
		for (int32 V = 0; V < Piece.Mesh.Places.Num(); V += Every)
		{
			Corners.Add(Piece.Mesh.Places[V]);
		}
		Up.Loose = Loose ? Loose->TakeShape(Mesh, Corners, colony::loose::Kind::Wood, Piece.Kg, Speed, Spin) : 0;
		++Stats.Pieces;
	}
	Hold.Made->Pieces.Reset();
}

void URootsSubsystem::TickPieces(const USimSubsystem& Source, float Delta)
{
	ULooseSubsystem* Loose = ULooseSubsystem::Get(GetWorld());
	const colony::Map& Map = Source.GetSim()->map();
	const FVector Origin = Source.GetWorldOrigin();
	for (int32 I = Pieces.Num() - 1; I >= 0; --I)
	{
		FPieceUp& Piece = Pieces[I];
		Piece.Age += Delta;
		UProceduralMeshComponent* Mesh = Piece.Mesh.Get();
		if (!Mesh || Piece.Age > Piece.Lasts + RootsSinkSeconds)
		{
			if (Loose && Piece.Loose != 0)
			{
				Loose->Release(Piece.Loose);
			}
			if (Mesh)
			{
				Mesh->DestroyComponent();
			}
			Pieces.RemoveAtSwap(I);
			continue;
		}
		if (Piece.Age > Piece.Lasts)
		{
			// The ground takes it back.
			if (Loose && Piece.Loose != 0)
			{
				Loose->Release(Piece.Loose);
				Piece.Loose = 0;
			}
			Mesh->AddWorldOffset(FVector(0.0, 0.0, static_cast<double>(-Delta * Piece.Thick / RootsSinkSeconds)));
		}
		else if ((!Loose || !Loose->Holds(Piece.Loose)) && Delta > 0.0f)
		{
			// The rule has no room for it: it drops where it is and lies.
			FVector At = Mesh->GetComponentLocation();
			const float Ground = Map.heightAt(static_cast<float>((At.X - Origin.X) * 0.01), static_cast<float>((At.Y - Origin.Y) * 0.01));
			const double Floor = Origin.Z + static_cast<double>(Ground) * 100.0 + 2.0;
			if (At.Z > Floor)
			{
				Piece.Speed.Z -= 981.0 * static_cast<double>(Delta);
				At += Piece.Speed * static_cast<double>(Delta);
				At.Z = FMath::Max(At.Z, Floor);
				Mesh->SetWorldLocation(At);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// What happens

void URootsSubsystem::OnSimEvent(const colony::Event& Event)
{
	const USimSubsystem* Source = Bridge.Get();
	if (Event.type != colony::EventType::Spell || !Source || !Source->GetSim())
	{
		return;
	}
	const bool bBurst = Event.message == "roots";
	const bool bAgain = Event.message == "tighten";
	const bool bSnap = Event.message == "snap";
	if (!bBurst && !bAgain && !bSnap)
	{
		return;
	}
	const FVector At = Source->GetWorldOrigin() + FVector(Event.x, Event.y, Event.z) * 100.0;
	if (bSnap)
	{
		for (TPair<uint32, FHold>& Pair : Holds)
		{
			if (Pair.Value.Thing == RootsId(Event.target) && !Pair.Value.bFree)
			{
				Pair.Value.bFree = Pair.Value.bTorn = true;
				++Stats.Snapped;
			}
		}
	}
	UBlastFxSubsystem* Blast = bBurst ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
	if (Blast)
	{
		// The ground stirs under them at once; it breaks where each root comes up.
		float Debt = 0.5f;
		Blast->AddLiftDust(At, 100.0f * Event.amount, 0.8f, 0.15f, Debt);
	}
	if (USoundSubsystem* Sounds = GetWorld()->GetSubsystem<USoundSubsystem>())
	{
		Sounds->PlayCue(bBurst ? TEXT("Spell_RootsBurst") : bAgain ? TEXT("Spell_RootsTighten") : TEXT("Spell_RootsSnap"), At + FVector(0.0, 0.0, bBurst ? 10.0 : 80.0));
	}
}
