#include "WireSubsystem.h"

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
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectGlobals.h"

#include "BlastFxSubsystem.h"
#include <imgui.h>
#include "JoinedPictures.h"
#include "LevelsSubsystem.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "WindSubsystem.h"
#include "WireShared.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GWiresEnable(TEXT("Wires.Enable"), 1, TEXT("1 draws hanging power wires (docs/design/power-wires.md)."));
	TAutoConsoleVariable<int32> GWiresLoose(TEXT("Wires.Loose"), 1, TEXT("1 lets torn and carried wires fall and swing, 0 leaves them lying as the sim has them."));

	const TCHAR* const WireSubPieceNames[] = {TEXT("WireGrip"), TEXT("WireBracket"), TEXT("WireMastHead"), TEXT("WireMastPipe"), TEXT("WireMastFoot"),
		TEXT("WireTornEnd"), TEXT("BuildSite_Ladder")};
	const TCHAR* const WireSubGhostPath = TEXT("/Game/Rim3D/Generated/Buildings/M_BuildingGhost.M_BuildingGhost");
	constexpr float WireSubPieceCullCm = 14000.0f;
	constexpr double WireSubRopeNearCm = 9000.0;    // farther ropes lie as the sim has them
	constexpr double WireSubSparkNearCm = 9000.0;
	constexpr double WireSubAimM = 140.0;
	constexpr float WireSubLadderM = 3.1f;          // BuildSite_Ladder's own height and reach
	constexpr float WireSubLadderOutM = 0.77f;
	constexpr float WireSubMastDropM = 0.42f;       // WireMastHead ends that far under the wire

	uint64 WireSubMix(uint64 H, uint64 V)
	{
		H ^= V + 0x9E3779B97F4A7C15ULL + (H << 6) + (H >> 2);
		return H;
	}

	uint64 WireSubCm(float Metres)
	{
		return static_cast<uint64>(static_cast<uint32>(FMath::RoundToInt32(Metres * 100.0f)));
	}

	uint64 WireSubPoint(uint64 H, const colony::WirePoint& P)
	{
		return WireSubMix(WireSubMix(WireSubMix(H, WireSubCm(P.x)), WireSubCm(P.y)), WireSubCm(P.z));
	}

	FVector WireSubWorld(const FVector& Origin, const colony::WirePoint& P)
	{
		return Origin + FVector(P.x, P.y, P.z) * 100.0;
	}

	/** An always different, always the same number for a wire: 0 to 1. */
	float WireSubSeed(uint32 Id)
	{
		return FMath::Frac(static_cast<float>(Id % 4096u) * 0.61803f);
	}

	/** The straight tube from one point to the other, upright across. */
	FTransform WireSubTube(const FVector& From, const FVector& To, float Thick)
	{
		const FVector Way = To - From;
		const double Long = FMath::Max(Way.Size(), 0.1);
		const FVector X = Way / Long;
		const FQuat Turn = FRotationMatrix::MakeFromXZ(X, FMath::Abs(X.Z) > 0.999 ? FVector::ForwardVector : FVector::UpVector).ToQuat();
		return FTransform(Turn, From, FVector(Long / 100.0, Thick, Thick));
	}

	/** Which way the wire leaves an end: along its own slope there. */
	FVector WireSubLeaves(const colony::WireSpan& Span, bool bFromB)
	{
		const colony::WirePoint P = Span.at(bFromB ? 1.0f : 0.0f);
		const colony::WirePoint Q = Span.at(bFromB ? 0.98f : 0.02f);
		return FVector(Q.x - P.x, Q.y - P.y, Q.z - P.z).GetSafeNormal(1.0e-8, FVector::ForwardVector);
	}

	double WireSubYaw(double X, double Y)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Y, X));
	}
}

bool UWireSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWireSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWireSubsystem, STATGROUP_Tickables);
}

void UWireSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

void UWireSubsystem::Clear()
{
	if (Holder)
	{
		JoinedPictures::Leave(Holder, BuiltGeneration);  // stays to be seen from a joined tile
	}
	Holder = nullptr;
	Whole = nullptr;
	Loose = nullptr;
	GhostPlan = nullptr;
	GhostGood = nullptr;
	GhostBad = nullptr;
	GhostLooks.Reset();
	for (FPieces& Each : Pieces)
	{
		Each.Component = nullptr;
		Each.Diff.Reset();
	}
	Ropes.Reset();
	const bool bArt = Stats.bArt;
	const int32 Missing = Stats.Missing;
	Stats = FWireStats();
	Stats.bArt = bArt;
	Stats.Missing = Missing;
	Aim = FAim();
	bLine = false;
	DrawnSim = nullptr;
	WholeSignature = PiecesSignature = PlanShown = GoodShown = BadShown = 0;
}

bool UWireSubsystem::LoadArt()
{
	if (!bLoaded)
	{
		bLoaded = true;
		Tube = LoadObject<UStaticMesh>(nullptr, WireShared::MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Meshes.SetNum(static_cast<int32>(EPiece::Count));
		for (int32 I = 0; I < Meshes.Num(); ++I)
		{
			const TCHAR* const Name = WireSubPieceNames[I];
			Meshes[I] = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), Name, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			Stats.Missing += Meshes[I] ? 0 : 1;
		}
		Stats.bArt = Tube != nullptr;
		UE_LOG(LogTemp, Display, TEXT("Wires: %s, %d fittings missing"), Tube ? TEXT("wire ready") : TEXT("no wire mesh on this PC (art step wire-art)"), Stats.Missing);
	}
	return Tube != nullptr;
}

const colony::Sim* UWireSubsystem::GetSimNow() const
{
	const USimSubsystem* Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	return Bridge ? Bridge->GetSim() : nullptr;
}

UInstancedStaticMeshComponent* UWireSubsystem::NewTube(UMaterialInterface* Material, bool bShadow)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
	Component->SetStaticMesh(Tube);
	if (Material)
	{
		Component->SetMaterial(0, Material);
	}
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bShadow);
	Component->bReceivesDecals = false;
	Component->bAffectDistanceFieldLighting = false;
	Component->NumCustomDataFloats = WireShared::DataFloats;
	Component->SetupAttachment(Holder->GetRootComponent());
	Component->RegisterComponent();
	return Component;
}

void UWireSubsystem::MakeHolder()
{
	if (Holder)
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
	Whole = NewTube(nullptr, true);
	Loose = NewTube(nullptr, true);
	UMaterialInterface* Ghost = LoadObject<UMaterialInterface>(nullptr, WireSubGhostPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	const auto Look = [this, Ghost](const FLinearColor& Colour) -> UInstancedStaticMeshComponent*
	{
		UMaterialInstanceDynamic* Made = Ghost ? UMaterialInstanceDynamic::Create(Ghost, this) : nullptr;
		if (Made)
		{
			Made->SetVectorParameterValue(TEXT("Color"), Colour);
			Made->SetScalarParameterValue(TEXT("Opacity"), Colour.A);
			GhostLooks.Add(Made);
		}
		return NewTube(Made, false);
	};
	GhostPlan = Look(FLinearColor(0.45f, 0.72f, 1.0f, 0.55f));
	GhostGood = Look(FLinearColor(0.15f, 0.85f, 0.25f, 0.75f));
	GhostBad = Look(FLinearColor(0.95f, 0.18f, 0.15f, 0.75f));
}

void UWireSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Begin = FPlatformTime::Seconds();
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::Sim* Sim = Bridge ? Bridge->GetSim() : nullptr;
	if (!Sim || DrawnSim != Sim)
	{
		if (DrawnSim)
		{
			Clear();
		}
		DrawnSim = Sim;
		BuiltGeneration = Bridge ? Bridge->GetSimGeneration() : -1;
	}
	if (!Sim)
	{
		return;
	}
	UpdateAim();
	if (GWiresEnable.GetValueOnGameThread() == 0 || !LoadArt())
	{
		if (Holder)
		{
			Holder->SetActorHiddenInGame(true);
		}
		return;
	}
	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	if (Snapshot.wires.empty() && !Aim.bOn && !Holder)
	{
		return;  // a colony without wires pays for nothing
	}
	MakeHolder();
	if (!Holder)
	{
		return;
	}
	Holder->SetActorHiddenInGame(false);
	DrawWhole(*Bridge);
	DrawPieces(*Bridge);
	StepRopes(*Bridge, FMath::Min(DeltaTime, 0.1f) * static_cast<float>(FMath::Clamp(Bridge->GetSpeed(), 0, 3)));
	DrawRopes(*Bridge);
	DrawGhosts(*Bridge);
	Stats.LastMs = static_cast<float>((FPlatformTime::Seconds() - Begin) * 1000.0);
}

// ---- Drawing -------------------------------------------------------------------------------------

namespace
{
	/** With the levels above cut away, a wire between two of them is cut away too. */
	bool WireSubShown(const colony::Sim& Sim, uint32 Id, int32 Top)
	{
		const colony::Wire* Wire = Sim.wires().find(Id);
		return !Wire || std::min(Wire->a.cell.level, Wire->b.cell.level) <= Top;
	}
}

void UWireSubsystem::DrawWhole(const USimSubsystem& Bridge)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const std::vector<colony::WireView>& Wires = Bridge.GetCurrentSnapshot().wires;
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	uint64 Signature = WireSubMix(1, static_cast<uint64>(static_cast<uint32>(Top)));
	for (const colony::WireView& Wire : Wires)
	{
		if (Wire.state == colony::WireState::Strung)
		{
			Signature = WireSubPoint(WireSubPoint(WireSubMix(Signature, Wire.id), Wire.span.a), Wire.span.b);
		}
	}
	if (Signature == WholeSignature)
	{
		return;
	}
	WholeSignature = Signature;
	const FVector Origin = Bridge.GetWorldOrigin();
	TArray<FTransform> Tubes;
	TArray<float> Data;
	for (const colony::WireView& Wire : Wires)
	{
		if (Wire.state != colony::WireState::Strung || !WireSubShown(Sim, Wire.id, Top))
		{
			continue;
		}
		Tubes.Add(WireSubTube(WireSubWorld(Origin, Wire.span.a), WireSubWorld(Origin, Wire.span.b), 1.0f));
		Data.Append({Wire.span.sag * 100.0f, Wire.span.length, 1.0f, WireSubSeed(Wire.id)});
	}
	Whole->ClearInstances();
	Whole->AddInstances(Tubes, false, true);
	for (int32 I = 0; I < Tubes.Num(); ++I)
	{
		Whole->SetCustomData(I, TArrayView<const float>(Data.GetData() + I * WireShared::DataFloats, WireShared::DataFloats), false);
	}
	Whole->MarkRenderStateDirty();
	Stats.Strung = Tubes.Num();
}

void UWireSubsystem::DrawPieces(const USimSubsystem& Bridge)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const int32 Top = ULevelsSubsystem::TopShownLevel(GetWorld());
	uint64 Signature = WireSubMix(2, static_cast<uint64>(static_cast<uint32>(Top)));
	for (const colony::WireView& Wire : Snapshot.wires)
	{
		Signature = WireSubPoint(WireSubPoint(WireSubMix(WireSubMix(Signature, Wire.id), static_cast<uint64>(Wire.state)), Wire.span.a), Wire.span.b);
		Signature = WireSubMix(Signature, (Wire.tails[0].there ? 1ULL : 0ULL) + (Wire.tails[1].there ? 2ULL : 0ULL));
	}
	for (const colony::WireHandView& Hand : Snapshot.wireHands)
	{
		if (Hand.pose.ladder)
		{
			Signature = WireSubMix(WireSubMix(WireSubMix(Signature, WireSubCm(Hand.pose.footX)), WireSubCm(Hand.pose.footY)), WireSubCm(Hand.pose.height));
		}
	}
	if (Signature == PiecesSignature)
	{
		return;
	}
	PiecesSignature = Signature;
	TArray<FTransform> Batches[static_cast<int32>(EPiece::Count)];
	const auto Put = [&Batches](EPiece Piece, const FTransform& At) { Batches[static_cast<int32>(Piece)].Add(At); };
	const FVector Origin = Bridge.GetWorldOrigin();
	for (const colony::WireView& Wire : Snapshot.wires)
	{
		const colony::Wire* Known = Sim.wires().find(Wire.id);
		if (!Known || Wire.state == colony::WireState::Planned || !WireSubShown(Sim, Wire.id, Top))
		{
			continue;
		}
		for (int32 K = 0; K < 2; ++K)
		{
			const bool bTied = Wire.state == colony::WireState::Strung || (Wire.state == colony::WireState::Hoisted && K == 0) ||
				(Wire.state == colony::WireState::Broken && Wire.tails[static_cast<size_t>(K)].there);
			if (!bTied)
			{
				continue;
			}
			const FVector At = WireSubWorld(Origin, K == 0 ? Wire.span.a : Wire.span.b);
			const FVector Leaves = Wire.state == colony::WireState::Strung ? WireSubLeaves(Wire.span, K == 1)
				: (WireSubLeaves(Wire.span, K == 1) * FVector(1.0, 1.0, 0.0) * 0.25 + FVector(0.0, 0.0, -1.0)).GetSafeNormal();
			Put(EPiece::Grip, FTransform(FRotationMatrix::MakeFromXZ(Leaves, FVector::UpVector).ToQuat(), At));
			const double Yaw = WireSubYaw(Leaves.X, Leaves.Y);
			const colony::WireEndKind Kind = Wire.kinds[static_cast<size_t>(K)];
			if (Kind == colony::WireEndKind::Pole || Kind == colony::WireEndKind::None)
			{
				continue;
			}
			const colony::WireEnd End = Sim.wires().end(*Known, K);
			if (Kind == colony::WireEndKind::Wall && !(K == 0 ? Known->a : Known->b).high)
			{
				// The bracket's plate is on its -y after the import: that side to the wall's middle, square to its face.
				const double ToX = static_cast<double>(End.rect.minX) + 0.5 * End.rect.sizeX - End.at.x;
				const double ToY = static_cast<double>(End.rect.minY) + 0.5 * End.rect.sizeY - End.at.y;
				const FVector2D Wall = FMath::Abs(ToX) > FMath::Abs(ToY) ? FVector2D(FMath::Sign(ToX), 0.0) : FVector2D(0.0, FMath::Sign(ToY));
				Put(EPiece::Bracket, FTransform(FRotator(0.0, WireSubYaw(Wall.X, Wall.Y) + 90.0, 0.0), At));
				continue;
			}
			// A mast: its pipe stands behind the spool the wire is tied to.
			const FRotator Turn(0.0, Yaw + 180.0, 0.0);
			const double FootZ = Origin.Z + (Wire.mastFrom[static_cast<size_t>(K)] + (Kind == colony::WireEndKind::Machine ? 0.1f : 0.0f)) * 100.0;
			const double PipeTop = At.Z - WireSubMastDropM * 100.0;
			Put(EPiece::MastHead, FTransform(Turn, At));
			Put(EPiece::MastPipe, FTransform(Turn, FVector(At.X, At.Y, PipeTop), FVector(1.0, 1.0, FMath::Max(0.02, (PipeTop - FootZ) / 100.0))));
			Put(EPiece::MastFoot, FTransform(Turn, FVector(At.X, At.Y, FootZ)));
		}
	}
	for (const colony::WireHandView& Hand : Snapshot.wireHands)
	{
		const colony::WirePose& Pose = Hand.pose;
		if (!Pose.ladder)
		{
			continue;
		}
		const double OutX = Pose.topX - Pose.footX;
		const double OutY = Pose.topY - Pose.footY;
		const double Out = FMath::Sqrt(OutX * OutX + OutY * OutY);
		const float Ground = Sim.map().heightAt(Pose.footX, Pose.footY, 0);
		const colony::ThingView* Pawn = Snapshot.find(Hand.pawn);
		const float Foot = Pawn && Pawn->level > 0 ? Sim.map().heightAt(Pose.footX, Pose.footY, Pawn->level) : Ground;
		// It leans to its +y after the import.
		Put(EPiece::Ladder, FTransform(FRotator(0.0, WireSubYaw(OutX, OutY) - 90.0, 0.0), Origin + FVector(Pose.footX, Pose.footY, Foot) * 100.0,
			FVector(1.0, FMath::Clamp(Out / WireSubLadderOutM, 0.4, 1.8), FMath::Clamp(Pose.height / WireSubLadderM, 0.6f, 1.7f))));
	}
	Stats.Fittings = 0;
	for (int32 I = 0; I < static_cast<int32>(EPiece::Count); ++I)
	{
		FPieces& Drawn = Pieces[I];
		if (!Meshes[I] || (Batches[I].IsEmpty() && !Drawn.Component))
		{
			continue;
		}
		if (!Drawn.Component)
		{
			UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
			Component->SetStaticMesh(Meshes[I]);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->bAffectDistanceFieldLighting = false;
			Component->SetCullDistances(static_cast<int32>(WireSubPieceCullCm * 0.8f), static_cast<int32>(WireSubPieceCullCm));
			Component->SetupAttachment(Holder->GetRootComponent());
			Component->RegisterComponent();
			Drawn.Component = Component;
		}
		if (I != static_cast<int32>(EPiece::TornEnd))  // those ride on the ropes (DrawRopes)
		{
			Drawn.Diff.Apply(*Drawn.Component, Batches[I]);
		}
		Stats.Fittings += Batches[I].Num();
	}
}

void UWireSubsystem::StepRopes(const USimSubsystem& Bridge, float Seconds)
{
	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Map& Map = Sim.map();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const FVector Origin = Bridge.GetWorldOrigin();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
	// What the rope in hand comes down on: an upper floor under its fastened end, else the ground.
	float RopeTop = 0.0f;
	const colony::WireRope::Ground Ground = [&Map, &RopeTop](float X, float Y)
	{
		return colony::wireGround(Map, FMath::Clamp(X, 0.0f, static_cast<float>(Map.width()) - 0.01f), FMath::Clamp(Y, 0.0f, static_cast<float>(Map.height()) - 0.01f), RopeTop);
	};
	const colony::WireRopeRules Rules;
	const double Now = GetWorld()->GetTimeSeconds();
	for (TPair<uint64, FRope>& Each : Ropes)
	{
		Each.Value.bSeen = false;
	}
	// Where the free end is in the builder's hands: the right hand as drawn, else in front of the chest.
	const auto Hands = [&](colony::Entity Pawn, colony::WirePoint& Out)
	{
		const colony::ThingView* View = Snapshot.find(Pawn);
		FVector At;
		if (!View || !Bridge.GetBlendedLocation(Pawn, At))
		{
			return false;
		}
		At += FVector(View->facingX * 25.0f, View->facingY * 25.0f, 110.0f);
		if (const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Pawn) : nullptr)
		{
			const USkeletalMeshComponent* Body = Actor->FindComponentByClass<USkeletalMeshComponent>();
			if (Body && Body->DoesSocketExist(TEXT("hand_r")))
			{
				At = Body->GetSocketLocation(TEXT("hand_r"));
			}
		}
		const FVector M = (At - Origin) / 100.0;
		Out = colony::WirePoint{static_cast<float>(M.X), static_cast<float>(M.Y), static_cast<float>(M.Z)};
		return true;
	};
	const auto Apart = [](const colony::WirePoint& A, const colony::WirePoint& B)
	{
		return static_cast<float>(FVector::Dist(FVector(A.x, A.y, A.z), FVector(B.x, B.y, B.z)));
	};
	for (const colony::WireView& Wire : Snapshot.wires)
	{
		if (Wire.state != colony::WireState::Broken && Wire.state != colony::WireState::Hoisted)
		{
			continue;
		}
		for (int32 K = 0; K < 2; ++K)
		{
			const colony::WireTail& Tail = Wire.tails[static_cast<size_t>(K)];
			const bool bHoisted = Wire.state == colony::WireState::Hoisted && K == 0;
			if (!bHoisted && !Tail.there)
			{
				continue;
			}
			const uint64 Key = static_cast<uint64>(Wire.id) * 2ULL + static_cast<uint64>(K);
			FRope* Known = Ropes.Find(Key);
			const bool bNew = Known == nullptr;
			FRope& Rope = Known ? *Known : Ropes.Add(Key);
			Rope.bSeen = true;
			Rope.bTorn = !bHoisted;
			Rope.bLive = Tail.there && Tail.live;
			Rope.Top = K == 0 ? Wire.span.a : Wire.span.b;
			RopeTop = Rope.Top.z;
			const bool bWasHeld = Rope.bHeld;
			Rope.bHeld = bHoisted && Wire.carrier != colony::kNoEntity && Hands(Wire.carrier, Rope.End);
			float Length = Tail.length;
			if (bHoisted)
			{
				// Paid out as the builder walks: a little slack, so it trails in a curve; let go, it hangs to the ground.
				const float Drop = Rope.Top.z - Ground(Rope.Top.x, Rope.Top.y);
				Length = Rope.bHeld ? Apart(Rope.Top, Rope.End) * 1.05f + 0.35f : Drop + 1.2f;
			}
			if (bNew)
			{
				Rope.Seed = WireSubSeed(Wire.id * 2u + static_cast<uint32>(K));
				std::vector<colony::WirePoint> Line;
				const bool bJustTorn = Rope.bTorn && Seconds > 0.0f && WholeSignature != 0 && Now > 5.0;
				if (Rope.bHeld)
				{
					Line = {Rope.Top, Rope.End};
				}
				else if (bJustTorn)
				{
					// It starts where it hung, and whips down from there.
					const float Share = K == 0 ? Wire.breakAt : 1.0f - Wire.breakAt;
					for (int32 I = 0; I <= 24; ++I)
					{
						const float T = Share * static_cast<float>(I) / 24.0f;
						Line.push_back(Wire.span.at(K == 0 ? T : 1.0f - T));
					}
				}
				else
				{
					Line = {Rope.Top, bHoisted ? colony::WirePoint{Rope.Top.x, Rope.Top.y, Rope.Top.z - Length} : Tail.foot};
					if (Tail.onGround)
					{
						Line.push_back(Tail.tip);
					}
				}
				Rope.Rope.lay(Line, FMath::Clamp(FMath::CeilToInt32(FMath::Max(Length, 1.0f) / 0.35f), 8, 48), Length);
			}
			if (bWasHeld != Rope.bHeld)
			{
				Rope.Rope.wake();
			}
			Rope.Rope.holdEnd(Rope.bHeld);
			Rope.Rope.setLength(Length);
			const FVector TopWorld = WireSubWorld(Origin, Rope.Top);
			const bool bNear = FVector::DistSquared(TopWorld, Eye) < WireSubRopeNearCm * WireSubRopeNearCm;
			if (Seconds > 0.0f && !Rope.Rope.still() && (bNear || bNew || Rope.bHeld) && GWiresLoose.GetValueOnGameThread() != 0)
			{
				const FVector Blow = Wind ? Wind->GetVelocityAt(TopWorld) / 100.0 : FVector::ZeroVector;
				Rope.Rope.step(Rules, Seconds, Rope.Top, Rope.End, colony::WirePoint{static_cast<float>(Blow.X), static_cast<float>(Blow.Y), static_cast<float>(Blow.Z)}, Ground);
			}
			// A live end spits now and then where it touches.
			if (Rope.bLive && Fx && Seconds > 0.0f && Now >= Rope.NextSpark && !Rope.Rope.points().empty())
			{
				Rope.NextSpark = Now + FMath::FRandRange(0.35, 2.2);
				const FVector Tip = WireSubWorld(Origin, Rope.Rope.points().back());
				if (FVector::DistSquared(Tip, Eye) < WireSubSparkNearCm * WireSubSparkNearCm)
				{
					const bool bArc = FMath::FRand() < 0.4f;
					Fx->SpawnFx(bArc ? UBlastFxSubsystem::EFx::ElectricArc : UBlastFxSubsystem::EFx::SparkShower, Tip + FVector(0.0, 0.0, 8.0),
						bArc ? FMath::FRandRange(18.0f, 34.0f) : FMath::FRandRange(45.0f, 80.0f), bArc ? 0.18f : 0.45f);
					++Stats.Sparks;
				}
			}
		}
	}
	for (auto It = Ropes.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			It.RemoveCurrent();
		}
	}
	Stats.Ropes = Ropes.Num();
}

void UWireSubsystem::DrawRopes(const USimSubsystem& Bridge)
{
	const FVector Origin = Bridge.GetWorldOrigin();
	TArray<FTransform> Links;
	TArray<FTransform> Torn;
	TArray<float> Data;
	for (const TPair<uint64, FRope>& Each : Ropes)
	{
		const std::vector<colony::WirePoint>& Points = Each.Value.Rope.points();
		for (size_t I = 1; I < Points.size(); ++I)
		{
			const FVector From = WireSubWorld(Origin, Points[I - 1]);
			const FVector To = WireSubWorld(Origin, Points[I]);
			Links.Add(WireSubTube(From, To + (To - From).GetSafeNormal() * 0.4, 1.0f));  // a hair over, so no joint shows
			Data.Append({0.0f, static_cast<float>(FVector::Dist(From, To) / 100.0), 0.0f, FMath::Frac(Each.Value.Seed + static_cast<float>(I) * 0.37f)});
		}
		if (Each.Value.bTorn && Points.size() > 1)
		{
			const FVector To = WireSubWorld(Origin, Points.back());
			const FVector Way = (To - WireSubWorld(Origin, Points[Points.size() - 2])).GetSafeNormal(1.0e-8, FVector::ForwardVector);
			Torn.Add(FTransform(FRotationMatrix::MakeFromX(Way).ToQuat(), To));
		}
	}
	if (Links.IsEmpty() && Loose->GetInstanceCount() == 0)
	{
		return;
	}
	if (Loose->GetInstanceCount() == Links.Num())
	{
		Loose->BatchUpdateInstancesTransforms(0, Links, false, true, false);
	}
	else
	{
		Loose->ClearInstances();
		Loose->AddInstances(Links, false, true);
		for (int32 I = 0; I < Links.Num(); ++I)
		{
			Loose->SetCustomData(I, TArrayView<const float>(Data.GetData() + I * WireShared::DataFloats, WireShared::DataFloats), false);
		}
		Loose->MarkRenderStateDirty();
	}
	FPieces& Ends = Pieces[static_cast<int32>(EPiece::TornEnd)];
	UStaticMesh* const TornMesh = Meshes[static_cast<int32>(EPiece::TornEnd)];
	if (!Ends.Component && TornMesh && !Torn.IsEmpty())
	{
		Ends.Component = NewObject<UInstancedStaticMeshComponent>(Holder);
		Ends.Component->SetStaticMesh(TornMesh);
		Ends.Component->SetMobility(EComponentMobility::Movable);
		Ends.Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ends.Component->SetCanEverAffectNavigation(false);
		Ends.Component->SetCullDistances(4000, 5000);
		Ends.Component->SetupAttachment(Holder->GetRootComponent());
		Ends.Component->RegisterComponent();
	}
	if (Ends.Component)
	{
		if (Ends.Component->GetInstanceCount() == Torn.Num())
		{
			if (!Torn.IsEmpty())
			{
				Ends.Component->BatchUpdateInstancesTransforms(0, Torn, false, true, false);
			}
		}
		else
		{
			Ends.Component->ClearInstances();
			Ends.Component->AddInstances(Torn, false, true);
		}
	}
}

void UWireSubsystem::AddCurve(const colony::WireSpan& Span, const FVector& Origin, float Thick, TArray<FTransform>& Out) const
{
	// The ghost's material doesn't bend, so a planned wire is a chain of short straight pieces.
	const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Span.ground / 1.5f), 6, 24);
	FVector From = WireSubWorld(Origin, Span.a);
	for (int32 I = 1; I <= Parts; ++I)
	{
		const FVector To = WireSubWorld(Origin, Span.at(static_cast<float>(I) / static_cast<float>(Parts)));
		Out.Add(WireSubTube(From, To, Thick));
		From = To;
	}
}

void UWireSubsystem::Fill(UInstancedStaticMeshComponent* Component, const TArray<FTransform>& Tubes, uint64& Shown) const
{
	const uint64 Hash = Tubes.IsEmpty() ? 0 : FIsmDiff::HashOf(Tubes);
	if (!Component || Hash == Shown)
	{
		return;
	}
	Shown = Hash;
	Component->ClearInstances();
	if (!Tubes.IsEmpty())
	{
		Component->AddInstances(Tubes, false, true);
	}
}

void UWireSubsystem::DrawGhosts(const USimSubsystem& Bridge)
{
	const FVector Origin = Bridge.GetWorldOrigin();
	TArray<FTransform> Plans;
	Stats.Planned = 0;
	for (const colony::WireView& Wire : Bridge.GetCurrentSnapshot().wires)
	{
		if (Wire.state == colony::WireState::Planned)
		{
			AddCurve(Wire.span, Origin, 1.8f, Plans);
			++Stats.Planned;
		}
	}
	Fill(GhostPlan, Plans, PlanShown);
	TArray<FTransform> Good;
	TArray<FTransform> Bad;
	if (Aim.bOn && Aim.Plan.span.ground > 0.01f)
	{
		AddCurve(Aim.Plan.span, Origin, 2.4f, Aim.WhyNot.empty() ? Good : Bad);
	}
	Fill(GhostGood, Good, GoodShown);
	Fill(GhostBad, Bad, BadShown);
}

// ---- The tool ------------------------------------------------------------------------------------

bool UWireSubsystem::IsToolOut() const
{
	const UOrdersSubsystem* Orders = GetWorld() ? GetWorld()->GetSubsystem<UOrdersSubsystem>() : nullptr;
	return Orders && Orders->IsWireTool();
}

bool UWireSubsystem::AimRay(FVector& OutFrom, FVector& OutWay) const
{
	const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!PC || !Orders)
	{
		return false;
	}
	if ((Overseer && Overseer->IsOverseerCamera()) || !Orders->IsDirectBuilding())
	{
		FVector2D Pixel;
		return Orders->CursorViewportPosition(Pixel) && PC->DeprojectScreenPositionToWorld(static_cast<float>(Pixel.X), static_cast<float>(Pixel.Y), OutFrom, OutWay);
	}
	if (!PC->PlayerCameraManager)
	{
		return false;
	}
	OutFrom = PC->PlayerCameraManager->GetCameraLocation();
	OutWay = PC->PlayerCameraManager->GetCameraRotation().Vector();
	return true;
}

bool UWireSubsystem::AimCell(colony::CellPos& OutCell) const
{
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* Sim = GetSimNow();
	FVector From;
	FVector Way;
	if (!Bridge || !Sim || !AimRay(From, Way))
	{
		return false;
	}
	// The first thing under the cursor a wire can be tied to, however high up it is hit; else the ground there.
	TArray<colony::Entity> Things;
	FSimPick Ground;
	SimPicking::PickAllFromRay(*Bridge, From, Way, Things, Ground);
	for (const colony::Entity Thing : Things)
	{
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Thing);
		if (!View || View->category != colony::ThingCategory::Building)
		{
			continue;
		}
		const colony::CellPos Cell{FMath::FloorToInt32(View->x), FMath::FloorToInt32(View->y), View->level};
		if (Sim->wires().whyNoEnd(Cell).empty())
		{
			OutCell = Cell;
			return true;
		}
	}
	if (Ground.Kind != ESimPickKind::Cell || FVector::Dist(From, Ground.Location) > WireSubAimM * 100.0)
	{
		return false;
	}
	OutCell = Ground.Cell;
	// A pole is thin: a click beside its foot means the pole.
	if (!Sim->wires().whyNoEnd(OutCell).empty())
	{
		for (int32 I = 0; I < 9; ++I)
		{
			const colony::CellPos Beside{Ground.Cell.x + I % 3 - 1, Ground.Cell.y + I / 3 - 1, Ground.Cell.level};
			const colony::Entity There = Sim->map().inBounds(Beside) ? Sim->map().buildingAt(Beside) : colony::kNoEntity;
			const colony::ThingView* View = There != colony::kNoEntity ? Bridge->GetCurrentSnapshot().find(There) : nullptr;
			if (View && Sim->wires().pole(View->def) != nullptr)
			{
				OutCell = Beside;
				break;
			}
		}
	}
	return true;
}

colony::CellPos UWireSubsystem::PoleOrigin(colony::CellPos Cell) const
{
	const colony::Def& Def = GetSimNow()->defs().get(PoleDef);
	const int32 SizeX = FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Def.numberAt("size", 0, 1.0))));
	const int32 SizeY = FMath::Max(1, FMath::RoundToInt32(static_cast<float>(Def.numberAt("size", 1, 1.0))));
	return colony::CellPos{Cell.x - (SizeX - 1) / 2, Cell.y - (SizeY - 1) / 2, Cell.level};
}

void UWireSubsystem::UpdateAim()
{
	const colony::Sim* Sim = GetSimNow();
	const UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	Aim = FAim();
	if (!Sim || !Orders)
	{
		return;
	}
	// The pole last chosen from the build menu is the one that goes on open ground.
	if (Orders->GetTool() == EOrderTool::Build && Orders->GetBuildDef().valid() && Sim->wires().pole(Orders->GetBuildDef()) != nullptr)
	{
		PoleDef = Orders->GetBuildDef();
	}
	if (!PoleDef.valid())
	{
		PoleDef = Sim->defs().idOf("Things", "PowerPost");
	}
	if (!IsToolOut())
	{
		bLine = false;
		return;
	}
	const std::string Lost = bLine ? Sim->wires().whyNoEnd(LineFrom) : std::string();
	if (!Lost.empty() && FPlatformTime::Seconds() - LineSince > 3.0)
	{
		bLine = false;  // the pole it started from was cancelled or is gone
	}
	if (!AimCell(Aim.Cell))
	{
		return;
	}
	Aim.bOn = true;
	Aim.bEnd = Sim->wires().whyNoEnd(Aim.Cell).empty();
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	Aim.At = Bridge->SimToWorld(static_cast<float>(Aim.Cell.x) + 0.5f, static_cast<float>(Aim.Cell.y) + 0.5f, Aim.Cell.level);
	if (!Aim.bEnd)
	{
		Aim.WhyNot = Sim->construction().whyNotBlueprint(PoleDef, colony::DefId(), PoleOrigin(Aim.Cell), colony::Rot4::North);
	}
	if (bLine && Lost.empty())
	{
		Aim.Plan = Aim.bEnd ? Sim->wires().plan(LineFrom, Aim.Cell) : Sim->wires().planToNew(LineFrom, PoleDef, PoleOrigin(Aim.Cell));
		if (Aim.WhyNot.empty())
		{
			Aim.WhyNot = Aim.Plan.whyNot;
		}
	}
}

bool UWireSubsystem::Click()
{
	colony::CellPos Cell;
	return GetSimNow() && AimCell(Cell) && ClickAt(Cell);
}

bool UWireSubsystem::ClickAt(colony::CellPos Cell)
{
	const colony::Sim* Sim = GetSimNow();
	UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	if (!Sim || !Orders || !Sim->map().inBounds(Cell))
	{
		return false;
	}
	if (!PoleDef.valid())
	{
		PoleDef = Sim->defs().idOf("Things", "PowerPost");
	}
	const auto Refuse = [Orders](const std::string& Why)
	{
		Orders->SayText(FString::Printf(TEXT("No wire there: %s"), UTF8_TO_TCHAR(Why.c_str())));
		return false;
	};
	const auto Go = [this](const colony::CellPos& From)
	{
		bLine = true;
		LineFrom = From;
		LineSince = FPlatformTime::Seconds();
	};
	const bool bFrom = bLine && Sim->wires().whyNoEnd(LineFrom).empty();
	if (Sim->wires().whyNoEnd(Cell).empty())
	{
		if (!bFrom)
		{
			Go(Cell);
			Orders->SayText(TEXT("Now click where the wire goes: a pole, a machine, a wall, or open ground for a new pole"));
			return true;
		}
		const colony::WirePlan Plan = Sim->wires().plan(LineFrom, Cell);
		if (!Plan.whyNot.empty())
		{
			return Refuse(Plan.whyNot);
		}
		Orders->SubmitCommand(colony::WireCommand{colony::WireAction::Place, LineFrom, Cell, 0});
		Orders->SayText(FString::Printf(TEXT("Wire planned: %.0f m, %d copper%s"), Plan.span.length, Plan.copper,
			Plan.warning.empty() ? TEXT("") : *(FString(TEXT(". Careful: ")) + UTF8_TO_TCHAR(Plan.warning.c_str()))));
		Go(Cell);
		return true;
	}
	// Open ground: a new pole there, and the wire to it.
	const colony::CellPos Origin = PoleOrigin(Cell);
	if (const std::string Why = Sim->construction().whyNotBlueprint(PoleDef, colony::DefId(), Origin, colony::Rot4::North); !Why.empty())
	{
		return Refuse(Why);
	}
	const FString Pole = UTF8_TO_TCHAR(Sim->defs().get(PoleDef).label().c_str());
	if (bFrom)
	{
		const colony::WirePlan Plan = Sim->wires().planToNew(LineFrom, PoleDef, Origin);
		if (!Plan.whyNot.empty())
		{
			return Refuse(Plan.whyNot);
		}
		Orders->SayText(FString::Printf(TEXT("Planned a %s and %.0f m of wire to it"), *Pole, Plan.span.length));
	}
	else
	{
		Orders->SayText(FString::Printf(TEXT("Planned a %s; click where its wire goes"), *Pole));
	}
	Orders->SubmitCommand(colony::PlaceBlueprintCommand{Sim->defs().get(PoleDef).defName(), std::string(), Origin, colony::Rot4::North});
	if (bFrom)
	{
		Orders->SubmitCommand(colony::WireCommand{colony::WireAction::Place, LineFrom, Origin, 0});
	}
	Go(Origin);
	return true;
}

bool UWireSubsystem::EndLine()
{
	const bool bHad = bLine;
	bLine = false;
	return bHad;
}

void UWireSubsystem::NextPole()
{
	const colony::Sim* Sim = GetSimNow();
	if (!Sim)
	{
		return;
	}
	static const char* const Kinds[] = {"PowerPost", "UtilityPole", "PowerPylon"};
	int32 At = 0;
	for (int32 I = 0; I < 3; ++I)
	{
		At = Sim->defs().idOf("Things", Kinds[I]) == PoleDef ? (I + 1) % 3 : At;
	}
	PoleDef = Sim->defs().idOf("Things", Kinds[At]);
	const colony::WirePoleSpec* Spec = Sim->wires().pole(PoleDef);
	if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>(); Orders && Spec)
	{
		Orders->SayText(FString::Printf(TEXT("On open ground: %s (wires up to %.0f m)"), UTF8_TO_TCHAR(Sim->defs().get(PoleDef).label().c_str()), Spec->span));
	}
}

bool UWireSubsystem::RemoveAimed()
{
	const USimSubsystem* Bridge = GetWorld()->GetSubsystem<USimSubsystem>();
	const colony::Sim* Sim = GetSimNow();
	UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	FVector From;
	FVector Way;
	if (!Bridge || !Sim || !Orders || !AimRay(From, Way))
	{
		return false;
	}
	const FVector Origin = Bridge->GetWorldOrigin();
	const auto Metres = [&Origin](const FVector& World)
	{
		const FVector M = (World - Origin) / 100.0;
		return colony::WirePoint{static_cast<float>(M.X), static_cast<float>(M.Y), static_cast<float>(M.Z)};
	};
	const uint32 Id = Sim->wires().nearest(Metres(From), Metres(From + Way * WireSubAimM * 100.0), 0.35f, nullptr);
	const colony::Wire* Wire = Id != 0 ? Sim->wires().find(Id) : nullptr;
	if (!Wire)
	{
		return false;
	}
	const bool bKeep = Wire->remove;
	Orders->SubmitCommand(colony::WireCommand{bKeep ? colony::WireAction::Keep : colony::WireAction::Remove, colony::CellPos(), colony::CellPos(), Id});
	Orders->SayText(bKeep ? TEXT("The wire stays up") : Wire->state == colony::WireState::Planned ? TEXT("Wire plan cancelled") : TEXT("A builder will take the wire down"));
	return true;
}

void UWireSubsystem::DrawHint() const
{
	const colony::Sim* Sim = GetSimNow();
	const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	FVector2D Pixel;
	if (!Aim.bOn || !Sim || !PC || !Viewport || !PC->ProjectWorldLocationToScreen(Aim.At, Pixel, true))
	{
		return;
	}
	TArray<TPair<FString, ImU32>> Lines;
	const ImU32 White = IM_COL32(255, 255, 255, 255);
	const ImU32 Grey = IM_COL32(190, 200, 205, 255);
	const ImU32 Red = IM_COL32(255, 130, 115, 255);
	const ImU32 Amber = IM_COL32(255, 205, 110, 255);
	const FString Pole = PoleDef.valid() ? FString(UTF8_TO_TCHAR(Sim->defs().get(PoleDef).label().c_str())) : FString();
	if (Aim.Plan.span.ground > 0.01f)
	{
		Lines.Emplace(FString::Printf(TEXT("%.1f m of at most %.0f m"), Aim.Plan.span.ground, Aim.Plan.maxSpan), Aim.Plan.span.ground > Aim.Plan.maxSpan ? Red : White);
		if (Aim.WhyNot.empty())
		{
			Lines.Emplace(FString::Printf(TEXT("%.1f m of room under it, %d copper"), Aim.Plan.clearance, Aim.Plan.copper), Grey);
		}
	}
	if (!Aim.WhyNot.empty())
	{
		Lines.Emplace(FString(UTF8_TO_TCHAR(Aim.WhyNot.c_str())), Red);
	}
	else if (!Aim.Plan.warning.empty())
	{
		Lines.Emplace(FString(UTF8_TO_TCHAR(Aim.Plan.warning.c_str())), Amber);
	}
	if (!Aim.bEnd)
	{
		Lines.Emplace(FString::Printf(TEXT("New %s here (R: another kind)"), *Pole), Grey);
	}
	else if (!bLine)
	{
		Lines.Emplace(FString(TEXT("Start a wire here")), Grey);
	}
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	const float Size = ImGui::GetFontSize() * 1.1f;
	const float Pad = Size * 0.35f;
	float Wide = 0.0f;
	for (const TPair<FString, ImU32>& Line : Lines)
	{
		Wide = FMath::Max(Wide, ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, TCHAR_TO_UTF8(*Line.Key)).x);
	}
	const ImVec2 At(Viewport->Pos.x + static_cast<float>(Pixel.X) + 22.0f, Viewport->Pos.y + static_cast<float>(Pixel.Y) + 14.0f);
	Draw->AddRectFilled(ImVec2(At.x - Pad, At.y - Pad), ImVec2(At.x + Wide + Pad, At.y + Size * 1.2f * static_cast<float>(Lines.Num()) + Pad), IM_COL32(8, 14, 12, 200), Pad);
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(At.x, At.y + Size * 1.2f * static_cast<float>(I)), Lines[I].Value, TCHAR_TO_UTF8(*Lines[I].Key));
	}
}
