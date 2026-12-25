// Wings and tails out of the way while their owner sits, lies, rides or goes through something narrow
// (docs/design/wings-tails-rest.md). One rule for every winged and every tailed body: colony::WingRest and colony::TailRest do
// the moving; this only tells them what is there, measured from what is drawn.
#include "PawnActor.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformProperties.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "UObject/ObjectKey.h"

#include "BuildingSubsystem.h"
#include "HarpyArt.h"
#include "MakeHumanAnimInstance.h"
#include "PawnFlightNode.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/RestPose.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <vector>

namespace
{
	/** Seconds between two looks at how wide the way is and who stands near. */
	constexpr float PawnRestLookSeconds = 0.12f;
	/** A seat this near (cm, across the ground) has the tail held clear of it, sat on or not. */
	constexpr double PawnRestNearCm = 95.0;
	/** The hips' joints over a seat (cm, at height 1), as the sitting clips are placed (PawnHipsOverSeatCm). */
	constexpr float PawnRestHipsCm = 10.0f;
	/** And over the ground in a deep squat (EggPose.h). */
	constexpr float PawnRestSquatCm = 30.0f;
	/** A tail shorter than this (cm) stays as it is: it has nothing to lay down. */
	constexpr float PawnRestShortestCm = 14.0f;

	const colony::RestPoseRules& PawnRestRules(const std::shared_ptr<const colony::DefDatabase>& Defs)
	{
		static std::weak_ptr<const colony::DefDatabase> From;
		static colony::RestPoseRules Rules;
		if (Defs && From.lock() != Defs)
		{
			From = Defs;
			Rules = colony::RestPoseRules::read(*Defs);
		}
		return Rules;
	}

	/** A tail as its skin has it, cm at height 1. */
	struct FPawnRestTail
	{
		float Core[colony::kTailPoints] = {};
		float Fur[colony::kTailPoints] = {};
		float LengthCm = 0.0f;
		FVector End = FVector::ZeroVector;  // in the last bone's space
		TArray<FTransform> Bones;           // as this mesh was bound to them, component space
	};

	/** How thick the tail in this mesh is at each of its joints, and how long it is; length 0 without one. Measured once a mesh. */
	const FPawnRestTail& PawnRestMeasure(const USkeletalMesh& Mesh)
	{
		static TMap<FObjectKey, FPawnRestTail> Known;
		if (const FPawnRestTail* Found = Known.Find(FObjectKey(&Mesh)))
		{
			return *Found;
		}
		FPawnRestTail& Made = Known.Add(FObjectKey(&Mesh));
		const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
		TArray<int32> Bones;
		TArray<FVector> Line;
		for (int32 I = 1; I <= colony::kTailBones; ++I)
		{
			const int32 Bone = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("tail_%02d"), I)));
			if (Bone == INDEX_NONE)
			{
				return Made;
			}
			Bones.Add(Bone);
			Line.Add(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone).GetLocation());
			Made.Bones.Add(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone));
		}
		const FSkeletalMeshRenderData* Data = Mesh.GetResourceForRendering();
		if (!Data || Data->LODRenderData.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return Made;
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		if (!Positions.GetVertexData() || Weights.GetNumVertices() != Positions.GetNumVertices())
		{
			return Made;
		}
		// The skin that hangs on the tail's bones, and whether it is fur.
		TArray<TPair<FVector, bool>> Skin;
		const FVector Last = (Line.Last() - Line[Line.Num() - 2]).GetSafeNormal();
		double Beyond = 0.0;
		const TArray<FSkeletalMaterial>& Slots = Mesh.GetMaterials();
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
		{
			const bool bFur = Slots.IsValidIndex(Section.MaterialIndex) && Slots[Section.MaterialIndex].MaterialSlotName.ToString().Contains(TEXT("Fur"));
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Positions.GetNumVertices(); ++V)
			{
				uint32 Most = 0;
				int32 On = INDEX_NONE;
				for (uint32 K = 0; K < Weights.GetMaxBoneInfluences(); ++K)
				{
					const uint32 Weight = Weights.GetBoneWeight(V, K);
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
					if (Weight > Most && Section.BoneMap.IsValidIndex(Local))
					{
						Most = Weight;
						On = Section.BoneMap[Local];
					}
				}
				if (Bones.Contains(On))
				{
					const FVector P(Positions.VertexPosition(V));
					Skin.Emplace(P, bFur);
					Beyond = FMath::Max(Beyond, FVector::DotProduct(P - Line.Last(), Last));
				}
			}
		}
		if (Skin.Num() < 24)
		{
			return Made;
		}
		Line.Add(Line.Last() + Last * FMath::Max(Beyond, 1.0));
		Made.End = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bones.Last()).InverseTransformPosition(Line.Last());
		TArray<float> Bare[colony::kTailPoints];
		TArray<float> Furry[colony::kTailPoints];
		for (const TPair<FVector, bool>& One : Skin)
		{
			double Least = TNumericLimits<double>::Max();
			int32 At = 0;
			for (int32 I = 0; I + 1 < Line.Num(); ++I)
			{
				const FVector On = FMath::ClosestPointOnSegment(One.Key, Line[I], Line[I + 1]);
				const double Far = FVector::Dist(One.Key, On);
				if (Far < Least)
				{
					Least = Far;
					At = FVector::DistSquared(On, Line[I]) <= FVector::DistSquared(On, Line[I + 1]) ? I : I + 1;
				}
			}
			(One.Value ? Furry : Bare)[At].Add(static_cast<float>(Least));
		}
		const auto Outer = [](TArray<float>& From)
		{
			From.Sort();
			return From.Num() < 4 ? 0.0f : From[FMath::Min(From.Num() - 1, From.Num() * 85 / 100)];
		};
		int32 Reaches = 0;
		for (int32 I = 0; I < colony::kTailPoints; ++I)
		{
			const float Core = Outer(Bare[I]);
			const float All = Outer(Furry[I]);
			Made.Core[I] = FMath::Clamp(Core, 0.4f, 8.0f);
			Made.Fur[I] = FMath::Clamp(All - Made.Core[I], 0.0f, 9.0f);
			Reaches = Core > 0.0f || All > 0.0f ? I : Reaches;
		}
		for (int32 I = 1; I <= Reaches; ++I)
		{
			Made.LengthCm += static_cast<float>(FVector::Dist(Line[I - 1], Line[I]));
		}
		UE_LOG(LogTemp, Display, TEXT("REST tail: %s, %.0f cm long, %.1f cm thick at the root, %.1f cm of fur"), *Mesh.GetName(), Made.LengthCm, 2.0f * Made.Core[1], Made.Fur[2]);
		return Made;
	}

	/** A seat's model from above, in the frame it is placed in (metres). Read once a def. */
	const colony::SeatShape& PawnRestSeatShape(UBuildingSubsystem& Buildings, const colony::ThingView& Seat)
	{
		static TMap<FObjectKey, colony::SeatShape> Known;
		static const colony::SeatShape Nothing;
		const UStaticMesh* Mesh = Buildings.GetDrawnMesh(Seat.def, Seat.stuff);
		const FStaticMeshRenderData* Data = Mesh ? Mesh->GetRenderData() : nullptr;
		if (!Data || Data->LODResources.Num() == 0 || FPlatformProperties::RequiresCookedData())
		{
			return Nothing;
		}
		if (const colony::SeatShape* Found = Known.Find(FObjectKey(Mesh)))
		{
			return *Found;
		}
		colony::SeatShape& Made = Known.Add(FObjectKey(Mesh));
		const FStaticMeshLODResources& Lod = Data->LODResources[0];
		const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
		if (!Positions.GetVertexData() || Positions.GetNumVertices() == 0)
		{
			return Made;
		}
		const FTransform Art = Buildings.GetArtOffset(Seat.def);
		const double Scale = Buildings.GetArtScale(Seat.def);
		const auto At = [&](uint32 V)
		{
			const FVector P = Art.TransformPosition(FVector(Positions.VertexPosition(V)) * Scale) * 0.01;
			return colony::PoseVec{static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z)};
		};
		FBox Bounds(ForceInit);
		for (uint32 V = 0; V < Positions.GetNumVertices(); ++V)
		{
			const colony::PoseVec P = At(V);
			Bounds += FVector(P.x, P.y, P.z);
		}
		Made.start(static_cast<float>(Bounds.Min.X), static_cast<float>(Bounds.Min.Y), static_cast<float>(Bounds.Max.X), static_cast<float>(Bounds.Max.Y));
		const FIndexArrayView Corners = Lod.IndexBuffer.GetArrayView();
		for (int32 I = 0; I + 2 < Corners.Num(); I += 3)
		{
			Made.triangle(At(Corners[I]), At(Corners[I + 1]), At(Corners[I + 2]));
		}
		return Made;
	}

	/** A sitter's or sleeper's frame: where they are over the floor, looking along Ahead. */
	FTransform PawnRestFrame(const FVector& At, const FVector& Ahead)
	{
		return FTransform(FRotator(0.0, Ahead.Rotation().Yaw, 0.0), At);
	}
}

bool ASimPawnActor::FindRestSeat(const USimSubsystem& Bridge, const colony::ThingView& Now)
{
	const colony::Sim* Sim = Bridge.GetSim();
	UBuildingSubsystem* Buildings = GetWorld() ? GetWorld()->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (!Sim || !Buildings || !Bridge.GetDefs())
	{
		return false;
	}
	// The chair or bed it uses, else a chair it stands in front of or goes through.
	const colony::Snapshot& Shot = Bridge.GetCurrentSnapshot();
	const colony::ThingView* Seat = Now.seat != colony::kNoEntity ? Shot.find(Now.seat) : nullptr;
	const colony::Map& Map = Sim->map();
	const FVector Ahead = GetActorForwardVector();
	for (int32 Try = 0; Try < 3 && !Seat && Now.posture != colony::PawnPosture::Lie; ++Try)
	{
		const float Reach = Try == 0 ? 0.0f : Try == 1 ? 0.6f : -0.6f;
		const colony::CellPos Cell{FMath::FloorToInt32(Now.x + Reach * static_cast<float>(Ahead.X)), FMath::FloorToInt32(Now.y + Reach * static_cast<float>(Ahead.Y)), Now.level};
		const colony::Entity There = Map.inBounds(Cell) ? Map.buildingAt(Cell) : colony::kNoEntity;
		const colony::ThingView* View = There != colony::kNoEntity ? Shot.find(There) : nullptr;
		Seat = View && View->def.valid() && Bridge.GetDefs()->get(View->def).flag("building.isSittable") ? View : nullptr;
	}
	const colony::Footprint* Foot = Seat ? Sim->things().registry().try_get<colony::Footprint>(Seat->id) : nullptr;
	FTransform Placed;
	if (!Foot || !Buildings->GetPlacedTransform(Seat->def, Foot->origin, Seat->rotation, Placed))
	{
		return false;
	}
	const colony::Def& Def = Bridge.GetDefs()->get(Seat->def);
	const std::vector<colony::MotionView>& Motions = Shot.motions;
	const colony::MotionView* Cue = Now.motion >= 0 && static_cast<size_t>(Now.motion) < Motions.size() ? &Motions[static_cast<size_t>(Now.motion)] : nullptr;
	Cue = Cue && Cue->placed && Now.seat == Seat->id ? Cue : nullptr;
	const colony::CellRect Rect = Foot->rect();
	if (Now.posture == colony::PawnPosture::Lie)
	{
		// A bed: its own rectangle, less the frame round the mattress.
		RestFrame = PawnRestFrame(Placed.GetLocation(), Placed.GetUnitAxis(EAxis::Y));
		const FVector Along = Placed.GetUnitAxis(EAxis::Y);
		const float Deep = 0.5f * static_cast<float>(FMath::Abs(Along.X) > 0.5 ? Rect.sizeX : Rect.sizeY) - 0.05f;
		const float Wide = 0.5f * static_cast<float>(FMath::Abs(Along.X) > 0.5 ? Rect.sizeY : Rect.sizeX) - 0.05f;
		RestSeat = colony::RestSeat();
		RestSeat.kind = colony::RestSeat::Kind::Bed;
		RestSeat.top = GetSleepLiftCm(Bridge, Now) * 0.01f;
		RestSeat.halfWide = Wide;
		RestSeat.front = -Deep;
		RestSeat.back = Deep;
		return true;
	}
	// Where its sitter's place is and which way they face, as the sim puts them there (Sim::placeMotions).
	float X = 0.0f;
	float Y = 0.0f;
	float FromX = 0.0f;
	float FromY = 0.0f;
	float ToX = 0.0f;
	float ToY = 0.0f;
	float Across = 0.0f;
	float Unused = 0.0f;
	const float InX = FMath::Clamp(Now.x, static_cast<float>(Rect.minX) + 0.02f, static_cast<float>(Rect.minX + Rect.sizeX) - 0.02f);
	const float InY = FMath::Clamp(Now.y, static_cast<float>(Rect.minY) + 0.02f, static_cast<float>(Rect.minY + Rect.sizeY) - 0.02f);
	colony::footprintLocal(Rect, Foot->sizeX, Foot->sizeY, Foot->rotation, InX, InY, Across, Unused);
	colony::footprintPoint(Rect, Foot->sizeX, Foot->sizeY, Foot->rotation, FMath::FloorToFloat(Across) + 0.5f, 0.5f * static_cast<float>(Foot->sizeY), X, Y);
	colony::footprintPoint(Rect, Foot->sizeX, Foot->sizeY, Foot->rotation, 0.0f, 0.0f, FromX, FromY);
	colony::footprintPoint(Rect, Foot->sizeX, Foot->sizeY, Foot->rotation, 0.0f, 1.0f, ToX, ToY);
	FVector Faces(ToX - FromX, ToY - FromY, 0.0);
	if (Cue)
	{
		X = Cue->x;
		Y = Cue->y;
		if (FMath::Abs(Cue->faceX) + FMath::Abs(Cue->faceY) > 0.1f)
		{
			Faces = FVector(Cue->faceX, Cue->faceY, 0.0);
		}
	}
	else if (Def.flag("visual.seatAnyWay"))
	{
		Faces = RestSeat.kind == colony::RestSeat::Kind::Seat && RestSeatId == Seat->id ? RestFrame.GetUnitAxis(EAxis::X) : Ahead;  // no front of its own
	}
	FVector Middle = Bridge.SimToWorld(X, Y, Now.level);
	Middle.Z = Placed.GetLocation().Z;
	const FTransform Frame = PawnRestFrame(Middle, Faces);
	if (RestSeatId != Seat->id || RestSeat.kind != colony::RestSeat::Kind::Seat || !Frame.Equals(RestFrame, 0.1))
	{
		const float Top = static_cast<float>(Def.number("visual.seatHeight", 0.45));
		const colony::SeatShape& Shape = PawnRestSeatShape(*Buildings, *Seat);
		const FVector Here = Placed.InverseTransformPositionNoScale(Middle) * 0.01;
		const FVector Behind = Placed.InverseTransformVectorNoScale(-Frame.GetUnitAxis(EAxis::X));
		RestSeat = colony::RestSeat();
		RestSeat.kind = colony::RestSeat::Kind::Seat;
		RestSeat.top = Top;
		if (!Shape.empty())
		{
			RestSeat = Shape.seatAt(static_cast<float>(Here.X), static_cast<float>(Here.Y),
				colony::PoseVec{static_cast<float>(Behind.X), static_cast<float>(Behind.Y), 0.0f}, Top);
		}
		RestFrame = Frame;
		RestSeatId = Seat->id;
	}
	return true;
}

void ASimPawnActor::UpdateRestPose(const USimSubsystem& Bridge, const colony::ThingView& Now, bool bSeated, bool bFlies, float DeltaTime)
{
	UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	// Whose tail it is: a kin's hangs with its fur in a mesh of its own, any other is part of the body.
	const USkeletalMesh* TailMesh = KinParts && KinParts->GetSkeletalMeshAsset() ? KinParts->GetSkeletalMeshAsset() : MakeHumanMesh->GetSkeletalMeshAsset();
	const FPawnRestTail* Tail = TailMesh && Anim->GetTailAmount() > 0.3f ? &PawnRestMeasure(*TailMesh) : nullptr;
	if (Tail && Tail->LengthCm * Anim->GetTailAmount() < PawnRestShortestCm)
	{
		Tail = nullptr;
	}
	if (TailMesh && (TailMesh != TailBindFrom.Get() || MakeHumanMesh->GetSkeletalMeshAsset() != TailBindBody.Get()))
	{
		// A kin's tail has its joints along its own length, further out than this body's (tools/kin/build_parts.py).
		TailBindFrom = TailMesh;
		TailBindBody = MakeHumanMesh->GetSkeletalMeshAsset();
		TailBind.Reset();
		const FReferenceSkeleton& Own = MakeHumanMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
		if (const int32 First = Own.FindBoneIndex(TEXT("tail_01")); First != INDEX_NONE && TailMesh != MakeHumanMesh->GetSkeletalMeshAsset())
		{
			const FTransform TailRoot = FAnimationRuntime::GetComponentSpaceTransformRefPose(Own, First);
			for (const FTransform& Bone : PawnRestMeasure(*TailMesh).Bones)
			{
				TailBind.Add(Bone.GetRelativeTransform(TailRoot));
			}
		}
	}
	Anim->SetTailBind(TailBind);
	bRestTail = Tail != nullptr;
	if (!Tail && !HarpyWings)
	{
		return;
	}
	const colony::RestPoseRules& Rules = PawnRestRules(Bridge.GetDefs());
	const bool bLimp = bRagdoll || Now.dead;
	const bool bLies = Now.posture == colony::PawnPosture::Lie;
	const bool bSquats = Now.eggPhase >= static_cast<uint8>(colony::EggPhase::Squat) && Now.eggPhase <= static_cast<uint8>(colony::EggPhase::Look);
	const bool bGround = !bSeated && !bFlies && !bLimp && !Now.swimming && Now.climbing == 0 && Now.carriedBy == colony::kNoEntity;
	bool bSeat = bGround && !Now.downed && FindRestSeat(Bridge, Now);
	if (!bSeat && bGround && RestSeat.kind == colony::RestSeat::Kind::Seat && RestSeatId != colony::kNoEntity)
	{
		bSeat = true;  // up from it, and not away yet
	}
	if (bSeat && RestSeat.kind == colony::RestSeat::Kind::Seat && FVector::DistSquared2D(RestFrame.GetLocation(), GetActorLocation()) > FMath::Square(PawnRestNearCm))
	{
		bSeat = false;
	}
	const float Height = GetBodyScale();
	bool bBacked = false;
	if (bSeat)
	{
		bBacked = RestSeat.backTop > RestSeat.top;
	}
	else
	{
		RestSeat = colony::RestSeat();
		RestSeatId = colony::kNoEntity;
		RestFrame = FTransform(GetActorRotation(), GetActorLocation());
		if (bSeated && LastSeat.bSet)
		{
			// On an animal, a machine or in a craft: a seat that moves. Only a machine's has a back.
			const FVector Up = LastSeat.Frame.GetUnitAxis(EAxis::Z);
			RestFrame = FTransform(LastSeat.Frame.GetRotation(), LastSeat.Hip - Up * 100.0);
			RestSeat.kind = colony::RestSeat::Kind::Seat;
			RestSeat.top = 1.0f - 0.01f * PawnRestHipsCm * Height;
			RestSeat.halfWide = 0.24f;
			RestSeat.front = -0.30f;
			RestSeat.back = 0.17f;
			bBacked = Now.mount == colony::kNoEntity;
			RestSeat.backTop = bBacked ? RestSeat.top + 0.6f : 0.0f;
		}
	}
	// Room before the chair's back, for a thick tail's root or for wings: the hips go that much further forward (UpdateMotionCue).
	colony::TailShape Shape;
	if (Tail)
	{
		const float Metres = 0.01f * Height;
		for (int32 I = 0; I < colony::kTailPoints; ++I)
		{
			Shape.core[static_cast<size_t>(I)] = Tail->Core[I] * Metres;
			Shape.fur[static_cast<size_t>(I)] = Tail->Fur[I] * Metres;
		}
	}
	RestForwardCm = !bSeat ? 0.0f : 100.0f * FMath::Max(Tail ? colony::TailRest::seatForward(Shape, RestSeat, Rules) : 0.0f, HarpyWings && bBacked ? Rules.wingForwardM : 0.0f);

	RestLookIn -= DeltaTime;
	if (RestLookIn <= 0.0f)
	{
		RestLookIn = PawnRestLookSeconds;
		RestWideM = RestNearM = 9.0f;
		RestRoomM[0] = RestRoomM[1] = 9.0f;
		const colony::Sim* Sim = Bridge.GetSim();
		if (Sim && HarpyWings && bGround)
		{
			const FVector2D Way(Now.vx, Now.vy);
			const FVector2D Going = Way.SizeSquared() > 1.0e-4 ? Way.GetSafeNormal() : FVector2D::ZeroVector;
			RestWideM = colony::restWayWide(Sim->map(), Now.x, Now.y, Now.level, static_cast<float>(Going.X), static_cast<float>(Going.Y));
		}
		if (const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>(); Pawns && bGround)
		{
			const FVector Here = GetActorLocation();
			const FVector Right = GetActorRightVector();
			for (const TPair<uint32, TObjectPtr<ASimPawnActor>>& One : Pawns->GetPawns())
			{
				const FVector To = One.Value && One.Value != this ? One.Value->GetActorLocation() - Here : FVector(1.0e5);
				const double Far = To.Size2D();
				if (Far > 200.0 || FMath::Abs(To.Z) > 150.0)
				{
					continue;
				}
				RestNearM = FMath::Min(RestNearM, static_cast<float>(Far * 0.01));
				const double Beside = FVector::DotProduct(To, Right);
				float& Room = RestRoomM[Beside < 0.0 ? 0 : 1];
				if (FMath::Abs(Beside) > 0.4 * Far)
				{
					Room = FMath::Min(Room, static_cast<float>(FMath::Abs(Beside) * 0.01));
				}
			}
		}
		if (Sim && bSeat)
		{
			// A table, a wall or another chair on one side: the tail goes to the other.
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector Spot = RestFrame.TransformPositionNoScale(FVector(0.0, Side == 0 ? -80.0 : 80.0, 0.0)) - Bridge.SimToWorld(Now.x, Now.y, Now.level);
				const colony::CellPos Cell{FMath::FloorToInt32(Now.x + static_cast<float>(Spot.X) * 0.01f), FMath::FloorToInt32(Now.y + static_cast<float>(Spot.Y) * 0.01f), Now.level};
				if (!Sim->map().walkable(Cell) || Sim->map().buildingAt(Cell) != colony::kNoEntity)
				{
					RestRoomM[Side] = FMath::Min(RestRoomM[Side], 0.35f);
				}
			}
		}
	}

	if (HarpyWings)
	{
		const USkeletalMesh* BodyMesh = MakeHumanMesh->GetSkeletalMeshAsset();
		const int32 HipBone = BodyMesh ? BodyMesh->GetRefSkeleton().FindBoneIndex(TEXT("pelvis")) : INDEX_NONE;
		const int32 BackBone = BodyMesh ? BodyMesh->GetRefSkeleton().FindBoneIndex(HarpyWingBone) : INDEX_NONE;
		colony::WingRoom Room;
		Room.lies = bLies || Now.downed || bLimp;
		// At a seat as well, on the way down to it and up from it: open wings reach through the chair behind her.
		const bool bAtSeat = bSeat && RestSeat.kind == colony::RestSeat::Kind::Seat;
		Room.packs = Room.lies || bSeated || bAtSeat || Now.eggPhase != 0 || Now.posture == colony::PawnPosture::Sit || Now.carriedBy != colony::kNoEntity;
		Room.backed = bBacked;
		Room.wide = RestWideM;
		Room.nearest = RestNearM;
		if (HipBone != INDEX_NONE && BackBone != INDEX_NONE)
		{
			// From the wings' root down to what she sits on: the same all the time she sits, so that breathing doesn't move them.
			const FReferenceSkeleton& Ref = BodyMesh->GetRefSkeleton();
			const FTransform Back = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, BackBone);
			const double WingRoot = (HarpyWings->GetRelativeTransform() * Back).GetLocation().Z - FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, HipBone).GetLocation().Z;
			Room.below = static_cast<float>(WingRoot + (Now.eggPhase != 0 ? PawnRestSquatCm : PawnRestHipsCm)) * 0.01f / FMath::Max(Harpy.WingSize, 0.1f);
		}
		if (bFlies)
		{
			Room = colony::WingRoom();  // out they come, whatever is under them
		}
		bool bMoved = false;
		if (!bRestWings)
		{
			WingsAtRest.start(Room, Rules);
			bRestWings = bMoved = true;
		}
		else
		{
			bMoved = WingsAtRest.step(Room, Rules, DeltaTime);
		}
		if (bMoved && FlightWeight <= 0.0f)
		{
			PoseHarpyWings();
		}
	}
	if (!Tail)
	{
		Anim->SetTailRest(FTailRestInput());
		return;
	}
	const colony::Sim* TailSim = bGround && Detail == ESimPawnDetail::Full ? Bridge.GetSim() : nullptr;
	if (!TailSim)
	{
		RestGround = colony::TailGround();
		bRestGround = false;
	}
	else if (!bRestGround || !RestGroundAt.Equals(RestFrame, 3.0) || RestGroundAt.GetRotation().AngularDistance(RestFrame.GetRotation()) > 0.06)
	{
		// The ground behind it, from the floor it stands on: what lies there follows every dip.
		bRestGround = true;
		RestGroundAt = RestFrame;
		const auto High = [&](float Left, float Behind)
		{
			const FVector At = (RestFrame.TransformPositionNoScale(FVector(-Behind, -Left, 0.0) * 100.0) - Bridge.GetWorldOrigin()) / 100.0;
			return TailSim->map().heightAt(static_cast<float>(At.X), static_cast<float>(At.Y), Now.level);
		};
		const float Under = High(0.0f, 0.0f);
		for (size_t J = 0; J < colony::TailGround::kBack; ++J)
		{
			for (size_t I = 0; I < colony::TailGround::kAcross; ++I)
			{
				const float X = colony::TailGround::kLeft + colony::TailGround::kApart * static_cast<float>(I);
				const float Y = colony::TailGround::kNear + colony::TailGround::kApart * static_cast<float>(J);
				RestGround.high[J * colony::TailGround::kAcross + I] = FMath::Clamp(High(X, Y) - Under, -1.2f, 0.5f);
			}
		}
	}
	FTailRestInput In;
	In.bOn = true;
	In.bFixed = bSeat;
	In.bRests = !bLimp && !bFlies && (bSquats || bSeat || bSeated || bLies || (Now.downed && !Now.crawling));
	In.bHangs = bGround && !bLimp && !bFlies && !bLies && !Now.downed && !Now.crawling && Now.stance != colony::Stance::Prone;
	In.bMay = bGround && !Now.crawling && GroundSpeed < 40.0f && Now.stance != colony::Stance::Prone;
	In.bAsleep = Now.asleep || Now.downed;
	In.Frame = RestFrame;
	In.Seat = RestSeat;
	In.Shape = Shape;
	In.End = Tail->End;
	In.Ground = RestGround;
	In.Room[0] = RestRoomM[0];
	In.Room[1] = RestRoomM[1];
	In.Seed = static_cast<uint32>(entt::to_integral(Thing));
	In.Rules = Rules;
	Anim->SetTailRest(In);
}

bool ASimPawnActor::GetTailAtRest(TArray<FVector>& OutJoints, float& OutIntoCm) const
{
	OutIntoCm = 0.0f;
	const UMakeHumanAnimInstance* Anim = MakeHumanMesh ? Cast<UMakeHumanAnimInstance>(MakeHumanMesh->GetAnimInstance()) : nullptr;
	if (!Anim || !bRestTail || !Anim->GetTailRest(OutJoints))
	{
		return false;
	}
	const FVector Hips = MakeHumanMesh->GetBoneLocation(TEXT("pelvis"), EBoneSpaces::WorldSpace);
	for (int32 I = 0; I < OutJoints.Num(); ++I)
	{
		if (I >= 2 && RestSeat.kind != colony::RestSeat::Kind::None)
		{
			const FVector P = RestFrame.InverseTransformPositionNoScale(OutJoints[I]) * 0.01;
			const float Left = static_cast<float>(-P.Y) - RestSeat.middleX;
			const float Behind = static_cast<float>(-P.X);
			const float Top = FMath::Abs(Left) < RestSeat.halfWide && Behind > RestSeat.front && Behind < RestSeat.back ? RestSeat.top : 0.0f;
			OutIntoCm = FMath::Max(OutIntoCm, 100.0f * (Top - static_cast<float>(P.Z)));
		}
		OutJoints[I] -= Hips;
	}
	return true;
}
