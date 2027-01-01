#include "FaceHold.h"

#include "Components/SkeletalMeshComponent.h"

#include "HoldDraw.h"
#include "PawnActor.h"

#include "ColonySim/Defs.h"
#include "ColonySim/PairFit.h"

namespace
{
	colony::arm::V3 FaceHoldV(const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; }
	FVector FaceHoldF(const colony::arm::V3& P) { return FVector(P.x, P.y, P.z); }

	bool FaceHoldHand(const USkeletalMeshComponent& Mesh, double Size, colony::holds::Hand& Out)
	{
		static const FName Bones[] = {TEXT("hand_r"), TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"), TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("pinky_01_r"), TEXT("thumb_03_r")};
		colony::arm::V3* const Joints[] = {&Out.wrist, &Out.index1, &Out.index2, &Out.index3, &Out.middle1, &Out.middle2, &Out.pinky1, &Out.thumb3};
		static_assert(UE_ARRAY_COUNT(Bones) == UE_ARRAY_COUNT(Joints), "one joint for each bone");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Bones); ++I)
		{
			if (Mesh.GetBoneIndex(Bones[I]) == INDEX_NONE)
			{
				return false;
			}
			*Joints[I] = FaceHoldV(Mesh.GetBoneLocation(Bones[I]));
		}
		Out.right = true;
		Out.size = Size;
		return true;
	}

	FVector FaceHoldPoint(const colony::Def& Tools, const std::string& At)
	{
		return FVector(Tools.number((At + ".x").c_str(), 0.0), Tools.number((At + ".y").c_str(), 0.0), Tools.number((At + ".z").c_str(), 0.0)) * 100.0;
	}
}

bool FaceHold::Of(const colony::DefDatabase* Defs, const std::string& Tool, FThing& Out)
{
	const colony::Def* Tools = Defs && !Tool.empty() ? Defs->find("Rules", "WorkTools") : nullptr;
	if (!Tools)
	{
		return false;
	}
	const std::string At = "motionTools." + Tool;
	Out.Hold = colony::holds::holdFrom(Tools->text((At + ".hold").c_str()));
	if (Out.Hold == colony::holds::Hold::None)
	{
		return false;
	}
	Out.Goal = colony::holds::goalFrom(Tools->text((At + ".goal").c_str()));
	Out.Thick = Tools->number((At + ".thickM").c_str(), 0.01) * 100.0;
	Out.Meets = FaceHoldPoint(*Tools, At + ".meets");
	Out.Lit = FaceHoldPoint(*Tools, At + ".lit");
	Out.bLit = !Out.Lit.IsNearlyZero();
	Out.Tail = FaceHoldPoint(*Tools, At + ".tail");
	Out.bHose = !Out.Tail.IsNearlyZero();
	Out.bGone = Tools->flag((At + ".swallowed").c_str(), false);
	return true;
}

bool FaceHold::Place(const ASimPawnActor& Actor, const FThing& Thing, float Near, FPlaced& Out)
{
	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	const double Size = Actor.GetBodyScale();
	colony::holds::Hand Hand;
	FVector Lips, Ahead;
	if (!Mesh || !FaceHoldHand(*Mesh, Size, Hand) || !Actor.GetLips(Lips, Ahead))
	{
		return false;
	}
	colony::holds::Face Face;
	Face.goal = FaceHoldV(Lips);
	Face.ahead = FaceHoldV(Ahead);
	if (Thing.Goal == colony::holds::Goal::Nose)
	{
		Face = colony::holds::under(Face, Size);
	}
	else if (Thing.Goal == colony::holds::Goal::Arm)
	{
		colony::pairfit::Body Body;
		if (!Actor.GetFitBody(Body))
		{
			return false;
		}
		Face = colony::holds::crook(Body.elbow[0], Body.wrist[0], Hand.wrist, Body.girth, Size);
	}
	const colony::holds::Placed Placed = colony::holds::place(Thing.Hold, Hand, Face, Thing.Thick, Near);
	Out.Thing = FTransform(FRotationMatrix::MakeFromXZ(FaceHoldF(Placed.x), FaceHoldF(Placed.z)).ToQuat(), FaceHoldF(Placed.at));
	Out.Meets = Out.Thing.TransformPosition(Thing.Meets);
	Out.Goal = FaceHoldF(Face.goal);
	return true;
}
