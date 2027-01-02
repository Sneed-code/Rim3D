#include "FaceHold.h"

#include "Components/SkeletalMeshComponent.h"

#include "HoldDraw.h"
#include "PawnActor.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Exhale.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/WorkMotions.h"

namespace
{
	colony::arm::V3 FaceHoldV(const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; }
	FVector FaceHoldF(const colony::arm::V3& P) { return FVector(P.x, P.y, P.z); }

	bool FaceHoldHand(const USkeletalMeshComponent& Mesh, double Size, bool bRight, colony::holds::Hand& Out)
	{
		static const FName Sides[2][8] = {
			{TEXT("hand_l"), TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l"), TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("pinky_01_l"), TEXT("thumb_03_l")},
			{TEXT("hand_r"), TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"), TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("pinky_01_r"), TEXT("thumb_03_r")}};
		const FName (&Bones)[8] = Sides[bRight ? 1 : 0];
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
		Out.right = bRight;
		Out.size = Size;
		return true;
	}

	FVector FaceHoldPoint(const colony::Def& Tools, const std::string& At)
	{
		return FVector(Tools.number((At + ".x").c_str(), 0.0), Tools.number((At + ".y").c_str(), 0.0), Tools.number((At + ".z").c_str(), 0.0)) * 100.0;
	}
}

std::string FaceHold::RowFor(const colony::DefDatabase* Defs, const std::string& Tool, uint32 Who)
{
	const colony::Def* Tools = Defs && !Tool.empty() ? Defs->find("Rules", "WorkTools") : nullptr;
	const std::string At = "motionTools." + Tool + ".looks";
	const size_t Looks = Tools ? Tools->count(At.c_str()) : 0;
	return Looks == 0 ? Tool : Tools->textAt(At.c_str(), (Who * 2654435761u >> 16) % Looks);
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
	Out.Far = Out.bLit ? Out.Lit : FaceHoldPoint(*Tools, At + ".far");
	Out.bFlame = Tools->flag((At + ".flame").c_str(), false);
	Out.bGone = Tools->flag((At + ".swallowed").c_str(), false);
	return true;
}

bool FaceHold::HandOf(const ASimPawnActor& Actor, bool bRight, colony::holds::Hand& Out)
{
	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	return Mesh && FaceHoldHand(*Mesh, Actor.GetBodyScale(), bRight, Out);
}

bool FaceHold::Place(const ASimPawnActor& Actor, const FThing& Thing, float Near, FPlaced& Out, bool bRight)
{
	const USkeletalMeshComponent* Mesh = HoldDraw::VisibleMesh(Actor);
	const double Size = Actor.GetBodyScale();
	colony::holds::Hand Hand;
	FVector Lips, Ahead;
	if (!Mesh || !FaceHoldHand(*Mesh, Size, bRight, Hand) || !Actor.GetLips(Lips, Ahead))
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

const std::string& FaceHold::ToolOf(const colony::WorkMotion& Motion, const colony::MotionTake& Take)
{
	return Take.tool.empty() ? Motion.tool : Take.tool;
}

float FaceHold::NearOf(const colony::MotionTake& Take, float Time)
{
	return Take.lights.to > 0.0f ? Take.lightsNear(Time) : colony::exhale::atLips(Take.draws, Time, Take.seconds, Take.loop, colony::exhale::kToLipsSeconds);
}

bool FaceHold::EndOf(const ASimPawnActor& Actor, const colony::DefDatabase* Defs, const colony::MotionBook& Book, uint32 Who, FVector& Out)
{
	const colony::MotionTrack& Track = Actor.GetMotionTrack();
	const colony::MotionTrack::Frame& Frame = Track.now();
	const colony::WorkMotion* Motion = Book.find(Track.playing());
	if (!Motion || Frame.take < 0 || static_cast<size_t>(Frame.take) >= Book.takes.size())
	{
		return false;
	}
	const colony::MotionTake& Take = Book.takes[static_cast<size_t>(Frame.take)];
	FThing Thing;
	FPlaced Placed;
	if (!Take.inHand(Track.atMain(), Frame.time) || !Of(Defs, RowFor(Defs, ToolOf(*Motion, Take), Who), Thing) || !Place(Actor, Thing, NearOf(Take, Frame.time), Placed))
	{
		return false;
	}
	Out = Placed.Thing.TransformPosition(Thing.Far);
	return true;
}

bool FaceHold::PlaceOther(const ASimPawnActor& Actor, const colony::DefDatabase* Defs, const colony::MotionTake& Take, float Time, uint32 Who, const FThing& First,
	const FPlaced& FirstPlaced, FOther& Out)
{
	if (!Take.otherInHand(Time))
	{
		return false;
	}
	Out.Row = RowFor(Defs, Take.other, Who);
	Out.Near = Take.otherNear(Time);
	if (!Of(Defs, Out.Row, Out.Thing) || !Place(Actor, Out.Thing, Out.Near, Out.Placed, false))
	{
		return false;
	}
	// A flame burns upward: the wick stays a little under the end it lights.
	Out.Placed.Goal = FirstPlaced.Thing.TransformPosition(First.Far);
	Out.Placed.Goal.Z -= Out.Thing.bFlame ? 1.2 * Actor.GetBodyScale() : 0.0;
	return true;
}
