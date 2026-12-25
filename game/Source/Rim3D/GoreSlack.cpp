#include "GoreSlack.h"

#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"

#include "GoreOrgans.h"
#include "LooseSubsystem.h"

namespace
{
	goreshape::V3 SlackShape(const FVector& V)
	{
		return goreshape::V3(static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z));
	}

	FVector SlackVector(const goreshape::V3& V)
	{
		return FVector(V.x, V.y, V.z);
	}

	/** To the rule: metres. */
	colony::loose::V3 SlackMetres(const FVector& V)
	{
		return {static_cast<float>(V.X * 0.01), static_cast<float>(V.Y * 0.01), static_cast<float>(V.Z * 0.01)};
	}
}

bool FGoreTongue::Make(AActor* Owner, const std::vector<goreshape::V3>& Jaw, const FVector& Ahead, const FVector& Up, const FTransform& ToOwner, int32 Seed,
	TFunctionRef<FVector(const FVector&)> JawMove)
{
	const goreshape::TongueBed Bed = goreshape::measureTongueBed(Jaw, SlackShape(Ahead), SlackShape(Up));
	if (!Owner || !Owner->GetRootComponent() || !Bed.good)
	{
		return false;
	}
	Shape = goreshape::makeTongue(Bed, static_cast<uint32>(Seed));
	Placed = ToOwner;
	const FVector AtLip = JawMove(SlackVector(Bed.lip));
	WithJaw.Reset(static_cast<int32>(Shape.rides.size()));
	for (const float Rides : Shape.rides)
	{
		WithJaw.Add(AtLip * Rides);
	}
	UProceduralMeshComponent* Made = GoreMakeTissueMesh(Owner, Owner->GetRootComponent(), Shape.mesh, 0.0f, Seed);
	Made->ComponentTags.Add(ULooseSubsystem::HangsTag);
	Made->SetCullDistance(6000.0f);
	Made->SetRelativeTransform(ToOwner);
	Drawn = Made;
	return true;
}

void FGoreTongue::AddShapes(std::vector<colony::loose::ShapeMove>& Out, int32 Part) const
{
	if (!Drawn.IsValid())
	{
		return;
	}
	const auto Add = [&](const char* Name, const goreshape::V3& Moves)
	{
		colony::loose::ShapeMove One;
		One.name = Name;
		One.tip = SlackMetres(Placed.TransformPosition(SlackVector(Shape.tip)));
		One.moves = SlackMetres(Placed.TransformVector(SlackVector(Moves)));
		One.part = Part;
		Out.push_back(One);
	};
	Add("tongueHang", Shape.tipHangs);
	Add("tongueSide", Shape.tipLolls);
}

void FGoreTongue::Show(float JawOn, float HangOn, float LollOn)
{
	UProceduralMeshComponent* Mesh = Drawn.Get();
	const FVector Now(JawOn, HangOn, LollOn);
	if (!Mesh || Now.Equals(Last, 0.003))
	{
		return;
	}
	Last = Now;
	goreshape::Mesh Moved;
	Moved.T = Shape.mesh.T;
	Moved.P.reserve(Shape.mesh.P.size());
	for (size_t I = 0; I < Shape.mesh.P.size(); ++I)
	{
		Moved.P.push_back(Shape.mesh.P[I] + SlackShape(WithJaw[static_cast<int32>(I)]) * JawOn + Shape.hang[I] * HangOn + Shape.loll[I] * LollOn);
	}
	Moved.computeNormals();
	TArray<FVector> Points;
	TArray<FVector> Normals;
	for (size_t I = 0; I < Moved.P.size(); ++I)
	{
		Points.Add(SlackVector(Moved.P[I]));
		Normals.Add(SlackVector(Moved.N[I]));
	}
	Mesh->UpdateMeshSection(0, Points, Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
}

bool FGoreSlack::AddFlap(const char* Shape, const FVector& Hinge, const FVector& Axis, float Degrees, float Measured, TFunctionRef<bool(int32, int32)> Has)
{
	FGoreFlap Flap;
	Flap.Shape = Shape;
	Flap.Measured = Measured;
	const FQuat Turn(Axis.GetSafeNormal(), FMath::DegreesToRadians(Degrees));
	for (int32 S = 0; S < Base.Num(); ++S)
	{
		for (int32 V = 0; V < Base[S].Num(); ++V)
		{
			if (Has(S, V))
			{
				const FVector Arm = Base[S][V] - Hinge;
				Flap.Points.Add(FIntPoint(S, V));
				Flap.Moves.Add(Turn.RotateVector(Arm) - Arm);
			}
		}
	}
	if (Flap.Points.Num() < 6)
	{
		return false;
	}
	Flaps.Add(MoveTemp(Flap));
	return true;
}

void FGoreSlack::AddTongue(AActor* Owner, const FVector& Hinge, const FVector& Axis, int32 Seed)
{
	if (Flaps.IsEmpty())
	{
		return;
	}
	std::vector<goreshape::V3> Jaw;
	FVector Middle = FVector::ZeroVector;
	for (const FIntPoint& Point : Flaps[0].Points)
	{
		const FVector P = Base[Point.X][Point.Y];
		Jaw.push_back(SlackShape(P));
		Middle += P / static_cast<double>(Flaps[0].Points.Num());
	}
	// Out of the mouth is along the jaw from its hinge; up is against the way it opens.
	const FVector Ahead = FVector::VectorPlaneProject(Middle - Hinge, Axis).GetSafeNormal();
	const FVector Opens = FVector::CrossProduct(Axis, Ahead).GetSafeNormal();
	Tongue.Make(Owner, Jaw, Ahead, -Opens, FTransform::Identity, Seed, [&](const FVector& At)
	{
		// As the nearest point of the jaw goes.
		double Near = TNumericLimits<double>::Max();
		FVector Goes = FVector::ZeroVector;
		for (int32 I = 0; I < Flaps[0].Points.Num(); ++I)
		{
			const double Far = FVector::DistSquared(Base[Flaps[0].Points[I].X][Flaps[0].Points[I].Y], At);
			if (Far < Near)
			{
				Near = Far;
				Goes = Flaps[0].Moves[I];
			}
		}
		return Goes;
	});
}

void FGoreSlack::Draw(UProceduralMeshComponent& Chunk, const TArray<float>& On)
{
	TArray<TArray<FVector>> Now;
	Now.SetNum(Base.Num());
	for (int32 F = 0; F < Flaps.Num(); ++F)
	{
		for (int32 I = 0; I < Flaps[F].Points.Num(); ++I)
		{
			const FIntPoint& Point = Flaps[F].Points[I];
			if (Now[Point.X].IsEmpty())
			{
				Now[Point.X] = Base[Point.X];
			}
			Now[Point.X][Point.Y] += Flaps[F].Moves[I] * On[F];
		}
	}
	for (int32 S = 0; S < Now.Num(); ++S)
	{
		if (!Now[S].IsEmpty())
		{
			// (What is left empty stays as it was: the light hardly changes on a jaw that opens this far.)
			Chunk.UpdateMeshSection(S, Now[S], TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
		}
	}
	Shown = On;
}

void FGoreSlack::Lay(UProceduralMeshComponent& Chunk)
{
	TArray<float> On;
	for (const FGoreFlap& Flap : Flaps)
	{
		On.Add(Flap.Measured);
	}
	Draw(Chunk, On);
	Tongue.Show(On.IsEmpty() ? 0.0f : On[0], 0.3f, 0.0f);
	bHung = false;
}

void FGoreSlack::Hang(ULooseSubsystem& Loose, uint32 Id)
{
	std::vector<colony::loose::ShapeMove> Shapes;
	for (const FGoreFlap& Flap : Flaps)
	{
		colony::loose::ShapeMove One;
		One.name = Flap.Shape;
		double Most = 0.0;
		for (int32 I = 0; I < Flap.Points.Num(); ++I)
		{
			One.skin.push_back({SlackMetres(Base[Flap.Points[I].X][Flap.Points[I].Y]), SlackMetres(Flap.Moves[I])});
			if (Flap.Moves[I].SizeSquared() > Most)
			{
				Most = Flap.Moves[I].SizeSquared();
				One.tip = SlackMetres(Base[Flap.Points[I].X][Flap.Points[I].Y]);
				One.moves = SlackMetres(Flap.Moves[I]);
			}
		}
		Shapes.push_back(One);
	}
	Tongue.AddShapes(Shapes, 0);
	const colony::loose::Hangs What = colony::loose::readHangs(Shapes, Loose.GetRules());
	for (int32 F = 0; F < Flaps.Num(); ++F)
	{
		Flaps[F].Of = What.of[static_cast<size_t>(F)];
	}
	if (Tongue.IsMade())
	{
		TongueHangs = What.of[static_cast<size_t>(Flaps.Num())];
		TongueLolls = What.of[static_cast<size_t>(Flaps.Num() + 1)];
	}
	Loose.Hang(Id, What);
	bHung = true;
}

void FGoreSlack::Follow(const ULooseSubsystem& Loose, uint32 Id, UProceduralMeshComponent& Chunk)
{
	if (!bHung)
	{
		return;
	}
	TArray<float> On;
	bool bMoved = false;
	for (int32 F = 0; F < Flaps.Num(); ++F)
	{
		On.Add(Loose.GetHung(Id, Flaps[F].Of, Shown.IsValidIndex(F) ? Shown[F] : Flaps[F].Measured));
		bMoved |= !Shown.IsValidIndex(F) || FMath::Abs(On[F] - Shown[F]) > 0.004f;
	}
	if (bMoved)
	{
		Draw(Chunk, On);
	}
	Tongue.Show(On.IsEmpty() ? 0.0f : On[0], Loose.GetHung(Id, TongueHangs, 0.3f), Loose.GetHung(Id, TongueLolls, 0.0f));
}
