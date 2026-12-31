#include "GoreRag.h"

#include "Camera/PlayerCameraManager.h"
#include "ColonySim/ClothVec.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ProceduralMeshComponent.h"

namespace
{
	TAutoConsoleVariable<float> GGoreRagNear(
		TEXT("Cloth.TornNear"), 14.0f, TEXT("Clothes on torn pieces within this many metres of the camera move as they fly and land; further away they are settled once."), ECVF_Default);

	/** The most that move at once. */
	constexpr int32 GoreRagMost = 8;
	/** How long one further off is let settle, all at once, and the longest a near one may take once its piece lies still. */
	constexpr float GoreRagSettle = 1.4f;
	constexpr float GoreRagLongest = 5.0f;
	/** No torn edge needs more points than this to be found. */
	constexpr size_t GoreRagEdges = 360;
	int32 GoreRagLive = 0;

	colony::cloth::Vec GoreRagMetres(const FVector& At)
	{
		return {static_cast<float>(At.X * 0.01), static_cast<float>(At.Y * 0.01), static_cast<float>(At.Z * 0.01)};
	}
}

FGoreRag::~FGoreRag()
{
	if (bBusy)
	{
		Work.Wait();
	}
	GoreRagLive -= bLive ? 1 : 0;
}

void FGoreRag::AddDrawn(UProceduralMeshComponent& Mesh, int32 Section, const TArray<FVector>& Points, const TArray<FVector>& Normals, bool bCloth)
{
	if (Points.IsEmpty() || Normals.Num() != Points.Num())
	{
		return;
	}
	FDrawn& One = Drawn.AddDefaulted_GetRef();
	One.Mesh = &Mesh;
	One.Section = Section;
	One.Home = Points;
	One.HomeN = Normals;
	if (bCloth)
	{
		for (const FVector& Point : Points)
		{
			In.cloth.push_back(GoreRagMetres(Point));
		}
	}
}

void FGoreRag::AddUnder(const TArray<FVector>& Points)
{
	for (const FVector& Point : Points)
	{
		In.body.push_back(GoreRagMetres(Point));
	}
}

void FGoreRag::AddEdge(const FVector& Point)
{
	In.edge.push_back(GoreRagMetres(Point));
}

void FGoreRag::Begin(const FVector& Up, const FVector& Front, const colony::cloth::Fabric& Fabric, float Scale, uint32 Seed)
{
	In.up = {static_cast<float>(Up.X), static_cast<float>(Up.Y), static_cast<float>(Up.Z)};
	In.front = {static_cast<float>(Front.X), static_cast<float>(Front.Y), static_cast<float>(Front.Z)};
	In.fabric = Fabric;
	In.scale = Scale;
	In.seed = Seed;
	if (In.edge.size() > GoreRagEdges)
	{
		std::vector<colony::cloth::Vec> Fewer;
		Fewer.reserve(GoreRagEdges);
		for (size_t N = 0; N < GoreRagEdges; ++N)
		{
			Fewer.push_back(In.edge[N * In.edge.size() / GoreRagEdges]);
		}
		In.edge = MoveTemp(Fewer);
	}
	bFailed = In.cloth.empty();
}

void FGoreRag::Launch(float Seconds, const FVector& Down, const FVector& Air, const FVector& GroundUp, float GroundAt)
{
	bBusy = true;
	Work = UE::Tasks::Launch(TEXT("GoreRag"), [this, Seconds, Down, Air, GroundUp, GroundAt]()
	{
		if (!bStarted)
		{
			bStarted = true;
			bFailed = !Cloth.start(In);
			In = {};
		}
		if (bFailed)
		{
			return;
		}
		const auto Plain = [](const FVector& Of) { return colony::cloth::Vec{static_cast<float>(Of.X), static_cast<float>(Of.Y), static_cast<float>(Of.Z)}; };
		colony::cloth::Plane Ground;
		Ground.normal = Plain(GroundUp);
		Ground.offset = GroundAt;
		Cloth.step(Seconds, Clock, Plain(Down), Plain(Air), GroundUp.IsNearlyZero() ? nullptr : &Ground, 0.4f);
		Clock += Seconds;
		Cloth.finish();
		for (FDrawn& One : Drawn)
		{
			One.P.SetNumUninitialized(One.Home.Num());
			One.N.SetNumUninitialized(One.Home.Num());
			for (int32 K = 0; K < One.Home.Num(); ++K)
			{
				colony::cloth::Vec Turn;
				const colony::cloth::Vec Move = Cloth.moveOf(GoreRagMetres(One.Home[K]), &Turn);
				One.P[K] = One.Home[K] + FVector(Move.x, Move.y, Move.z) * 100.0;
				One.N[K] = (One.HomeN[K] + FVector(Turn.x, Turn.y, Turn.z)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			}
		}
	});
}

void FGoreRag::Apply()
{
	for (const FDrawn& One : Drawn)
	{
		if (UProceduralMeshComponent* const Mesh = One.Mesh.Get(); Mesh && One.P.Num() == One.Home.Num())
		{
			Mesh->UpdateMeshSection(One.Section, One.P, One.N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
		}
	}
}

bool FGoreRag::Tick(const AActor& Owner, float Seconds, bool bResting, double GroundZ)
{
	const FVector At = Owner.GetActorLocation();
	const float Frame = FMath::Max(Seconds, 0.001f);
	const FVector Speed = bKnown ? (At - LastAt) / Frame : FVector::ZeroVector;
	const FVector Jolt = bKnown ? ((Speed - LastSpeed) / Frame).GetClampedToMaxSize(4500.0) : FVector::ZeroVector;
	LastAt = At;
	LastSpeed = Speed;
	bKnown = true;
	Owed = FMath::Min(Owed + Seconds, 1.0f / 12.0f);
	Resting = bResting ? Resting + Seconds : 0.0f;
	if (bBusy)
	{
		if (!Work.IsCompleted())
		{
			return true;
		}
		bBusy = false;
		if (bFailed)
		{
			return false;
		}
		Apply();
		if (bLast || (bResting && (Cloth.still() || Resting > GoreRagLongest)))
		{
			return false;
		}
	}
	if (bFailed)
	{
		return false;
	}
	const APlayerController* const Player = Owner.GetWorld() ? Owner.GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector Eye = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : At;
	if (!bLive && GoreRagLive < GoreRagMost && FVector::Dist(Eye, At) < GGoreRagNear.GetValueOnGameThread() * 100.0f)
	{
		bLive = true;
		++GoreRagLive;
	}
	const FQuat Turned = Owner.GetActorQuat();
	const FVector GroundUp = Turned.UnrotateVector(FVector::UpVector);
	const float GroundAt = static_cast<float>((GroundZ - At.Z) * 0.01);
	if (bLive)
	{
		Launch(Owed, Turned.UnrotateVector(FVector(0.0, 0.0, -9.81) - Jolt * 0.01), Turned.UnrotateVector(-Speed * 0.01), GroundUp, GroundAt);
		Owed = 0.0f;
	}
	else if (bResting)
	{
		bLast = true;
		Launch(GoreRagSettle, Turned.UnrotateVector(FVector(0.0, 0.0, -9.81)), FVector::ZeroVector, GroundUp, GroundAt);
	}
	return true;
}
