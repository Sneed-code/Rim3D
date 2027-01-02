#include "RestraintSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"

#include "BuildingSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/ArmPose.h"
#include "ColonySim/Defs.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <cmath>

namespace
{
	TAutoConsoleVariable<int32> GCaptivesDraw(TEXT("Captives.Draw"), 1, TEXT("1 draws cuffs, irons and chains on people who are held; 0 off."));
	TAutoConsoleVariable<float> GCaptivesFar(TEXT("Captives.Far"), 90.0f, TEXT("Metres: restraints further off than this aren't drawn."));

	constexpr double RestraintNearCm = 3000.0;     // chains this near swing, the others only hang
	constexpr float RestraintLieSeconds = 25.0f;   // a cuff that came off lies at least this long
	constexpr int32 RestraintLieMost = 60;
	// The models' own sizes, cm (tools/captives/props.py).
	constexpr double RestraintWristCm = 3.4;
	constexpr double RestraintAnkleCm = 5.0;
	constexpr double RestraintNeckCm = 7.0;
	constexpr double RestraintLinkCm = 2.85;
	constexpr double RestraintHeavyCm = 4.15;
	constexpr double RestraintRopeCm = 5.2;
	const TCHAR* const RestraintModels[] = {TEXT("Bound_Cuff"), TEXT("Bound_Iron"), TEXT("Bound_Collar"), TEXT("Bound_Wrap"), TEXT("Bound_Link"), TEXT("Bound_LinkHeavy"), TEXT("Bound_Rope")};

	struct FRestraintSeat
	{
		const TCHAR* Joint;
		const TCHAR* Limb;    // the way up the limb
		const TCHAR* Skin[3]; // bones whose skin may lie under it
		double UpCm;          // how far up it sits, on a body of 1.80 m
		double LeastCm;       // no limb is thinner
	};
	const FRestraintSeat RestraintSeats[] = {
		{TEXT("hand_l"), TEXT("lowerarm_l"), {TEXT("lowerarm"), TEXT("hand"), nullptr}, 3.0, 2.0},
		{TEXT("hand_r"), TEXT("lowerarm_r"), {TEXT("lowerarm"), TEXT("hand"), nullptr}, 3.0, 2.0},
		{TEXT("foot_l"), TEXT("calf_l"), {TEXT("calf"), TEXT("foot"), nullptr}, 5.5, 2.8},
		{TEXT("foot_r"), TEXT("calf_r"), {TEXT("calf"), TEXT("foot"), nullptr}, 5.5, 2.8},
		{TEXT("neck_01"), TEXT("head"), {TEXT("neck"), TEXT("spine"), nullptr}, 3.5, 4.0},
	};

	colony::arm::V3 RestraintV(const FVector& P) { return colony::arm::V3{P.X, P.Y, P.Z}; }
	FVector RestraintF(const colony::arm::V3& P) { return FVector(P.x, P.y, P.z); }
	colony::WirePoint RestraintWire(const FVector& P) { return colony::WirePoint{static_cast<float>(P.X / 100.0), static_cast<float>(P.Y / 100.0), static_cast<float>(P.Z / 100.0)}; }

	FTransform RestraintAt(const FVector& At, const FVector& X, const FVector& Z, double Scale) { return FTransform(FRotationMatrix::MakeFromXZ(X, Z).ToQuat(), At, FVector(Scale)); }

	/** How thick a limb is where a cuff goes, in this mesh's reference pose, in its own units: the skin's or the cloth's. 0: nothing of this mesh is there. */
	double RestraintThick(const USkeletalMeshComponent& Mesh, const FRestraintSeat& Seat, double Up, double Band, double Most)
	{
		const USkeletalMesh* const Asset = Mesh.GetSkeletalMeshAsset();
		FSkeletalMeshRenderData* const Data = Asset && !FPlatformProperties::RequiresCookedData() ? Asset->GetResourceForRendering() : nullptr;
		if (!Data || Data->LODRenderData.Num() == 0)
		{
			return 0.0;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 JointBone = Ref.FindBoneIndex(FName(Seat.Joint));
		const int32 LimbBone = Ref.FindBoneIndex(FName(Seat.Limb));
		if (JointBone == INDEX_NONE || LimbBone == INDEX_NONE)
		{
			return 0.0;
		}
		const auto Rest = [&Ref](int32 Bone)
		{
			FTransform Out = Ref.GetRefBonePose()[Bone];
			for (int32 B = Ref.GetParentIndex(Bone); B != INDEX_NONE; B = Ref.GetParentIndex(B))
			{
				Out = Out * Ref.GetRefBonePose()[B];
			}
			return Out.GetLocation();
		};
		const FVector From = Rest(JointBone);
		const FVector Along = (Rest(LimbBone) - From).GetSafeNormal();
		const FString Side = FString(Seat.Joint).Right(2);
		const bool bSided = Side == TEXT("_l") || Side == TEXT("_r");
		TArray<bool> Counts;
		for (int32 B = 0; B < Ref.GetNum(); ++B)
		{
			const FString Name = Ref.GetBoneName(B).ToString();
			bool bOne = false;
			for (const TCHAR* Part : Seat.Skin)
			{
				bOne = bOne || (Part && Name.StartsWith(Part));
			}
			Counts.Add(bOne && (!bSided || Name.Contains(Side)));
		}
		const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
		const FPositionVertexBuffer& Positions = Lod.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& Weights = Lod.SkinWeightVertexBuffer;
		const uint32 Count = Positions.GetNumVertices();
		if (Count == 0 || !Positions.GetVertexData() || Weights.GetNumVertices() != Count)
		{
			return 0.0;
		}
		TArray<double> Far;
		for (int32 S = 0; S < Lod.RenderSections.Num(); ++S)
		{
			const FSkelMeshRenderSection& Section = Lod.RenderSections[S];
			if (!Mesh.IsMaterialSectionShown(Section.MaterialIndex, 0))
			{
				continue;
			}
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices && V < Count; ++V)
			{
				const FVector P = FVector(Positions.VertexPosition(V)) - From;
				const double High = P | Along;
				const double Out = (P - Along * High).Size();
				if (FMath::Abs(High - Up) > Band || Out > Most)
				{
					continue;
				}
				float Mine = 0.0f;
				float All = 0.0f;
				for (uint32 K = 0; K < Weights.GetMaxBoneInfluences(); ++K)
				{
					const float W = static_cast<float>(Weights.GetBoneWeight(V, K));
					const int32 Local = static_cast<int32>(Weights.GetBoneIndex(V, K));
					if (W > 0.0f && Section.BoneMap.IsValidIndex(Local))
					{
						const int32 Bone = Section.BoneMap[Local];
						All += W;
						Mine += Counts.IsValidIndex(Bone) && Counts[Bone] ? W : 0.0f;
					}
				}
				if (All > 0.0f && Mine > 0.5f * All)
				{
					Far.Add(Out);
				}
			}
		}
		if (Far.Num() < 6)
		{
			return 0.0;
		}
		Far.Sort();
		return Far[FMath::Clamp(Far.Num() * 9 / 10, 0, Far.Num() - 1)];
	}
}

TStatId URestraintSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URestraintSubsystem, STATGROUP_Tickables);
}

bool URestraintSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URestraintSubsystem::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

void URestraintSubsystem::Clear()
{
	for (TPair<uint32, TSharedPtr<FHeld>>& One : People)
	{
		Untie(*One.Value);
	}
	People.Reset();
	Fallen.Reset();
	if (Holder)
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Drawn.Reset();
}

bool URestraintSubsystem::LoadArt()
{
	static_assert(UE_ARRAY_COUNT(RestraintModels) == static_cast<int32>(EPiece::Count), "one model for each piece");
	static_assert(UE_ARRAY_COUNT(RestraintSeats) == static_cast<int32>(Places), "one seat for each place");
	if (!bArtTried)
	{
		bArtTried = true;
		Stats.bArt = true;
		for (const TCHAR* Name : RestraintModels)
		{
			UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Buildings/%s/SM_%s.SM_%s"), Name, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			Meshes.Add(Mesh);
			Stats.bArt = Stats.bArt && Mesh;
		}
	}
	return Stats.bArt;
}

colony::bound::Holds URestraintSubsystem::HoldsOf(const colony::ThingView& Now)
{
	colony::bound::Holds Out;
	Out.wrists = static_cast<colony::bound::Wrists>(Now.bound.wrists);
	Out.ankles = Now.bound.ankles;
	Out.hogtied = Now.bound.hogtied;
	Out.collar = Now.bound.collar;
	Out.rope = Now.bound.rope;
	return Out;
}

bool URestraintSubsystem::GetRings(const UWorld& World, const USimSubsystem& Bridge, const colony::ThingView& Now, colony::bound::Rings& Out)
{
	const colony::ThingView* const Stands = Now.bound.shackles != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Now.bound.shackles) : nullptr;
	const UBuildingSubsystem* const Buildings = World.GetSubsystem<UBuildingSubsystem>();
	const colony::DefDatabase* const Defs = Bridge.GetDefs().get();
	FTransform At;
	if (!Stands || !Buildings || !Defs ||
		!Buildings->GetPlacedTransform(Stands->def, colony::CellPos{FMath::FloorToInt32(Stands->x), FMath::FloorToInt32(Stands->y), Stands->level}, Stands->rotation, At))
	{
		return false;
	}
	// The def has them in the building's own frame: out to each side, to the front, up.
	const colony::Def& Def = Defs->get(Stands->def);
	At.SetScale3D(FVector::OneVector);
	const auto Ring = [&Def, &At](const char* Key, double Side)
	{
		const std::string Name = std::string("building.rings.") + Key;
		const FVector Local(Def.number((Name + ".0").c_str(), 0.6) * Side, Def.number((Name + ".1").c_str(), 0.0), Def.number((Name + ".2").c_str(), 1.0));
		return At.TransformPosition(Local * 100.0);
	};
	FVector High[2] = {Ring("high", -1.0), Ring("high", 1.0)};
	FVector Low[2] = {Ring("low", -1.0), Ring("low", 1.0)};
	// Whoever hangs there looks out of it: their left hand is at the ring on their own left.
	const ASimPawnActor* Actor = nullptr;
	if (const USimPawnSubsystem* const Pawns = World.GetSubsystem<USimPawnSubsystem>())
	{
		Actor = Pawns->FindPawn(Now.id);
	}
	colony::pairfit::Body Body;
	const bool bSwap = Actor && Actor->GetFitBody(Body) && ((High[1] - High[0]) | (RestraintF(Body.shoulder[1]) - RestraintF(Body.shoulder[0]))) < 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Of = bSwap ? 1 - Side : Side;
		Out.wrist[Side] = RestraintV(High[Of]);
		Out.ankle[Side] = RestraintV(Low[Of]);
	}
	return true;
}

// Once for each body and outfit.
void URestraintSubsystem::Measure(const ASimPawnActor& Actor, FHeld& Held) const
{
	const USkeletalMeshComponent* const Lead = Actor.GetDecalMesh();
	if (!Lead || !Lead->GetSkeletalMeshAsset())
	{
		return;
	}
	TInlineComponentArray<USkeletalMeshComponent*> Worn(&Actor);
	uint64 Key = 14695981039346656037ull;
	const auto Mix = [&Key](uint64 More) { Key = (Key ^ More) * 1099511628211ull; };
	for (const USkeletalMeshComponent* const Mesh : Worn)
	{
		if (Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame && Mesh->GetSkeletalMeshAsset())
		{
			Mix(GetTypeHash(Mesh->GetSkeletalMeshAsset()));
		}
	}
	for (const TPair<FName, float>& One : Actor.GetShapeSliders())
	{
		Mix(GetTypeHash(One.Key) + static_cast<uint64>(FMath::RoundToInt(One.Value * 20.0f) + 4096));
	}
	if (Key == Held.Key)
	{
		return;
	}
	Held.Key = Key;
	// The body as it is made now, thick or thin, from its tubes; the cloth from its own points.
	std::vector<colony::unclip::Tube> Tubes;
	std::vector<unsigned char> Trunk;
	const bool bTubes = Actor.GetBodyTubes(Tubes, Trunk);
	const double Size = FMath::Max(0.05, static_cast<double>(Actor.GetBodyScale()));
	for (int32 I = 0; I < Places; ++I)
	{
		const FRestraintSeat& Seat = RestraintSeats[I];
		double Skin = 0.0;
		const FVector Joint = Lead->GetBoneLocation(FName(Seat.Joint));
		const FVector Spot = Joint + (Lead->GetBoneLocation(FName(Seat.Limb)) - Joint).GetSafeNormal() * Seat.UpCm * Size;
		if (bTubes)
		{
			for (const colony::unclip::Tube& Tube : Tubes)
			{
				const FVector A = RestraintF(Tube.a);
				const FVector B = RestraintF(Tube.b);
				const FVector On = FMath::ClosestPointOnSegment(Spot, A, B);
				const double Whole = FVector::Dist(A, B);
				const double R = FMath::Lerp(Tube.ra, Tube.rb, Whole > 0.1 ? FVector::Dist(A, On) / Whole : 0.0);
				if (FVector::Dist(On, Spot) < 0.5 * R)
				{
					Skin = Skin > 0.0 ? FMath::Min(Skin, R / Size) : R / Size;
				}
			}
		}
		double Cloth = 0.0;
		for (const USkeletalMeshComponent* const Mesh : Worn)
		{
			if (Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame)
			{
				Cloth = FMath::Max(Cloth, RestraintThick(*Mesh, Seat, Seat.UpCm, I == Neck ? 1.6 : 1.8, I == Neck ? 13.0 : 11.0));
			}
		}
		Skin = Skin > 0.0 ? Skin : Cloth;
		// Over a sleeve or a trouser leg that fits; a wide one hangs over the iron.
		Held.Radius[I] = FMath::Max(Seat.LeastCm, FMath::Clamp(Cloth, Skin, Skin * 1.45)) + 0.3;
	}
}

void URestraintSubsystem::DrawChain(FChain& Chain, EPiece Piece, const FVector& A, const FVector& B, double LengthCm, double PitchCm, float Seconds, bool bNear, double FloorZ)
{
	const double Apart = FVector::Dist(A, B);
	const double Length = FMath::Max(LengthCm, Apart * 1.002);
	std::vector<colony::arm::V3> Line;
	if (bNear && LengthCm > 12.0)
	{
		const colony::WirePoint Top = RestraintWire(A);
		const colony::WirePoint End = RestraintWire(B);
		const float Metres = static_cast<float>(Length / 100.0);
		const bool bLost = Chain.bLaid && !Chain.Rope.points().empty() && FMath::Abs(Chain.Rope.points().front().x - Top.x) + FMath::Abs(Chain.Rope.points().front().y - Top.y) > 1.5f;
		if (!Chain.bLaid || bLost)
		{
			// It begins as it would hang at rest.
			std::vector<colony::arm::V3> Hangs;
			colony::bound::sagLine(RestraintV(A), RestraintV(B), Length, colony::arm::V3{0.0, 0.0, 1.0}, 12, Hangs);
			std::vector<colony::WirePoint> Laid;
			for (const colony::arm::V3& P : Hangs)
			{
				Laid.push_back(RestraintWire(RestraintF(P)));
			}
			Chain.Rope.lay(Laid, 12, Metres);
			Chain.Rope.holdEnd(true);
			Chain.bLaid = true;
			Chain.Length = Metres;
		}
		else if (FMath::Abs(Metres - Chain.Length) > 0.002f)
		{
			Chain.Rope.setLength(Metres);
			Chain.Length = Metres;
		}
		const float Floor = static_cast<float>(FloorZ / 100.0);
		if (Seconds > 0.0f)
		{
			Chain.Rope.wake();
			Chain.Rope.step(colony::bound::chainRope(), FMath::Min(Seconds, 0.1f), Top, End, colony::WirePoint{}, [Floor](float, float) { return Floor; });
		}
		for (const colony::WirePoint& P : Chain.Rope.points())
		{
			Line.push_back(colony::arm::V3{P.x * 100.0, P.y * 100.0, P.z * 100.0});
		}
	}
	else
	{
		Chain.bLaid = false;
		colony::bound::sagLine(RestraintV(A), RestraintV(B), Length, colony::arm::V3{0.0, 0.0, 1.0}, LengthCm > 12.0 ? 10 : 4, Line);
	}
	std::vector<colony::bound::Link> Links;
	colony::bound::linksAlong(Line, PitchCm, Piece != EPiece::Rope, Links);
	for (const colony::bound::Link& Link : Links)
	{
		Put(Piece, RestraintAt(RestraintF(Link.at), RestraintF(Link.along), RestraintF(Link.flat), 1.0));
	}
	Stats.Links += static_cast<int32>(Links.size());
}

// The physics' own tie for a limp body: no further apart than the chain is long, whatever else pulls.
void URestraintSubsystem::Tie(ASimPawnActor& Actor, FHeld& Held, double Size)
{
	USkeletalMeshComponent* const Body = Actor.GetBody();
	if (Held.Ties.Num() > 0 || !Body || !Body->IsAnySimulatingPhysics())
	{
		return;
	}
	const colony::bound::Lengths Lengths;
	const auto Join = [&](const TCHAR* A, const TCHAR* B, double Metres)
	{
		if (!Body->GetBodyInstance(FName(A)) || !Body->GetBodyInstance(FName(B)))
		{
			return;
		}
		UPhysicsConstraintComponent* const Joint = NewObject<UPhysicsConstraintComponent>(&Actor);
		Joint->SetMobility(EComponentMobility::Movable);
		Joint->RegisterComponent();
		Joint->SetWorldLocation(Body->GetBoneLocation(FName(A)));
		const float Most = static_cast<float>(FMath::Max(Metres * 100.0 * Size, FVector::Dist(Body->GetBoneLocation(FName(A)), Body->GetBoneLocation(FName(B))) * 0.5));
		Joint->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, Most);
		Joint->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, Most);
		Joint->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, Most);
		Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Joint->SetConstrainedComponents(Body, FName(A), Body, FName(B));
		// Both ends at their own joint: what is limited is how far those are apart.
		Joint->SetConstraintReferencePosition(EConstraintFrame::Frame1, FVector::ZeroVector);
		Joint->SetConstraintReferencePosition(EConstraintFrame::Frame2, FVector::ZeroVector);
		Held.Ties.Add(Joint);
	};
	const bool bRope = Held.Holds.rope || Held.Holds.hogtied;
	if (Held.Holds.wrists == colony::bound::Wrists::Front || Held.Holds.wrists == colony::bound::Wrists::Behind || Held.Holds.hogtied)
	{
		Join(TEXT("hand_l"), TEXT("hand_r"), bRope ? Lengths.wristsTied : Lengths.wrists);
	}
	if (Held.Holds.ankles || Held.Holds.hogtied)
	{
		Join(TEXT("foot_l"), TEXT("foot_r"), bRope ? Lengths.anklesTied : Lengths.ankles);
	}
	if (Held.Holds.hogtied)
	{
		Join(TEXT("hand_r"), TEXT("foot_r"), Lengths.hogtie);
	}
}

void URestraintSubsystem::Untie(FHeld& Held)
{
	for (const TWeakObjectPtr<UPhysicsConstraintComponent>& Joint : Held.Ties)
	{
		if (Joint.IsValid())
		{
			Joint->BreakConstraint();
			Joint->DestroyComponent();
		}
	}
	Held.Ties.Reset();
}

void URestraintSubsystem::Dress(const USimSubsystem& Bridge, const colony::ThingView& Now, ASimPawnActor& Actor, FHeld& Held, float Seconds, bool bNear)
{
	const USkeletalMeshComponent* const Lead = Actor.GetDecalMesh();
	if (!Lead)
	{
		return;
	}
	const double Clock = GetWorld()->GetTimeSeconds();
	if (Clock >= Held.NextCheck)
	{
		Held.NextCheck = Clock + 0.5;
		Measure(Actor, Held);
	}
	const double Size = FMath::Max(0.05, static_cast<double>(Actor.GetBodyScale()));
	const colony::bound::Holds Was = Held.Holds;
	Held.Holds = HoldsOf(Now);
	if (!(Was == Held.Holds))
	{
		Untie(Held);
	}
	const bool bTied = Held.Holds.rope || Held.Holds.hogtied;
	const bool bSpread = Held.Holds.wrists == colony::bound::Wrists::Spread;
	const uint16 Gone = Actor.GetSeveredShown();
	colony::bound::Rings Rings;
	const bool bRings = bSpread && GetRings(*GetWorld(), Bridge, Now, Rings);
	const double FloorZ = Bridge.SimToWorld(Now.x, Now.y, Now.level).Z + 0.6;

	const bool bWants[Places] = {Held.Holds.wrists != colony::bound::Wrists::Free || Held.Holds.hogtied, Held.Holds.wrists != colony::bound::Wrists::Free || Held.Holds.hogtied,
		Held.Holds.ankles || Held.Holds.hogtied, Held.Holds.ankles || Held.Holds.hogtied, Held.Holds.collar};
	for (int32 I = 0; I < Places; ++I)
	{
		const FRestraintSeat& Seat = RestraintSeats[I];
		// A limb that was cut off has nothing to hold: its bones are folded away.
		const bool bLimb = Lead->GetBoneIndex(FName(Seat.Joint)) != INDEX_NONE && (Gone == 0 || Lead->GetBoneTransform(FName(Seat.Joint)).GetScale3D().GetAbsMax() > 0.05);
		Held.bCuff[I] = bWants[I] && bLimb && Held.Radius[I] > 0.0;
		if (!Held.bCuff[I])
		{
			continue;
		}
		const FVector Joint = Lead->GetBoneLocation(FName(Seat.Joint));
		const FVector Along = (Lead->GetBoneLocation(FName(Seat.Limb)) - Joint).GetSafeNormal();
		const FVector Mid = Joint + Along * Seat.UpCm * Size;
		FVector Towards;
		if (I == Neck)
		{
			colony::pairfit::Body Body;
			Towards = Mid + (Actor.GetFitBody(Body) ? RestraintF(Body.front) : Actor.GetActorForwardVector()) * 100.0;
		}
		else if (bRings)
		{
			Towards = RestraintF(I < AnkleL ? Rings.wrist[I] : Rings.ankle[I - AnkleL]);
		}
		else
		{
			Towards = Lead->GetBoneLocation(FName(RestraintSeats[I ^ 1].Joint));
		}
		const double R = Held.Radius[I] * Size;
		const EPiece Piece = I == Neck ? EPiece::Collar : bTied ? EPiece::Wrap : I < AnkleL ? EPiece::Cuff : EPiece::Iron;
		const double Model = Piece == EPiece::Collar ? RestraintNeckCm : Piece == EPiece::Iron ? RestraintAnkleCm : RestraintWristCm;
		const double Scale = R / Model;
		FVector Out = Towards - Mid;
		Out = (Out - Along * (Out | Along)).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(Along, FVector::ForwardVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector));
		Held.Cuff[I] = RestraintAt(Mid, Out, Along, Scale);
		const double RingCm = Piece == EPiece::Collar ? 12.2 : Piece == EPiece::Iron ? 8.3 : Piece == EPiece::Cuff ? 6.2 : 5.0;
		Held.Ring[I] = Mid + Out * RingCm * Scale;
		if (I == Neck)
		{
			Held.RingFront = Held.Ring[I];
			Held.RingBack = Mid - Out * RingCm * Scale;
		}
		Put(Piece, Held.Cuff[I]);
		++Stats.Cuffs;
	}
	const colony::bound::Lengths Lengths;
	const bool bWrists = Held.bCuff[WristL] && Held.bCuff[WristR];
	const bool bAnkles = Held.bCuff[AnkleL] && Held.bCuff[AnkleR];
	if (bRings)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			if (Held.bCuff[I])
			{
				DrawChain(Held.ToRing[I], EPiece::LinkHeavy, Held.Ring[I], RestraintF(I < AnkleL ? Rings.wrist[I] : Rings.ankle[I - AnkleL]), I < AnkleL ? 0.0 : 22.0, RestraintHeavyCm, Seconds, bNear, FloorZ);
			}
		}
	}
	else if (bTied)
	{
		if (bWrists)
		{
			DrawChain(Held.Between[0], EPiece::Rope, Held.Ring[WristL], Held.Ring[WristR], 0.0, RestraintRopeCm, Seconds, bNear, FloorZ);
		}
		if (bAnkles)
		{
			DrawChain(Held.Between[1], EPiece::Rope, Held.Ring[AnkleL], Held.Ring[AnkleR], 0.0, RestraintRopeCm, Seconds, bNear, FloorZ);
		}
		if (Held.Holds.hogtied && bWrists && bAnkles)
		{
			DrawChain(Held.Between[2], EPiece::Rope, (Held.Ring[WristL] + Held.Ring[WristR]) * 0.5, (Held.Ring[AnkleL] + Held.Ring[AnkleR]) * 0.5, 0.0, RestraintRopeCm, Seconds, bNear, FloorZ);
		}
	}
	else
	{
		if (bWrists)
		{
			DrawChain(Held.Between[0], EPiece::Link, Held.Ring[WristL], Held.Ring[WristR], 7.5, RestraintLinkCm, Seconds, bNear, FloorZ);
			Stats.Widest = FMath::Max(Stats.Widest, FVector::Dist(Held.Ring[WristL], Held.Ring[WristR]) - Lengths.wrists * 100.0 * Size);
		}
		if (bAnkles)
		{
			DrawChain(Held.Between[1], EPiece::Link, Held.Ring[AnkleL], Held.Ring[AnkleR], 36.0 * Size, RestraintLinkCm, Seconds, bNear, FloorZ);
			Stats.Widest = FMath::Max(Stats.Widest, FVector::Dist(Held.Ring[AnkleL], Held.Ring[AnkleR]) - Lengths.ankles * 100.0 * Size);
		}
	}
	if (Actor.IsRagdoll() && !bRings)
	{
		Tie(Actor, Held, Size);
	}
	else if (!Actor.IsRagdoll())
	{
		Untie(Held);
	}
	++Stats.Held;
}

// Set free, gone or out of sight: in sight, the iron falls and lies there.
void URestraintSubsystem::TakeOff(FHeld& Held)
{
	Untie(Held);
	const ASimPawnActor* const Actor = Held.Actor.Get();
	const USimSubsystem* const Bridge = GetWorld() ? GetWorld()->GetSubsystem<USimSubsystem>() : nullptr;
	const colony::ThingView* const Now = Actor && Bridge ? Bridge->GetCurrentSnapshot().find(Actor->GetThing()) : nullptr;
	if (!Now || Actor->IsHidden() || Fallen.Num() > RestraintLieMost)
	{
		return;
	}
	const bool bTied = Held.Holds.rope || Held.Holds.hogtied;
	for (int32 I = 0; I < Places; ++I)
	{
		if (!Held.bCuff[I])
		{
			continue;
		}
		FFallen& One = Fallen.AddDefaulted_GetRef();
		One.Piece = I == Neck ? EPiece::Collar : bTied ? EPiece::Wrap : I < AnkleL ? EPiece::Cuff : EPiece::Iron;
		One.At = Held.Cuff[I];
		// It opens and drops clear of the limb it was on.
		One.Speed = Held.Cuff[I].GetUnitAxis(EAxis::X) * (I < AnkleL || I == Neck ? 45.0 : 20.0);
		One.Floor = Bridge->SimToWorld(Now->x, Now->y, Now->level).Z;
		One.Flat = FQuat(FVector::UpVector, 2.1 * I + 0.4 * static_cast<double>(entt::to_integral(Now->id) % 7));
	}
}

void URestraintSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	const USimSubsystem* const Bridge = World ? World->GetSubsystem<USimSubsystem>() : nullptr;
	const USimPawnSubsystem* const Pawns = World ? World->GetSubsystem<USimPawnSubsystem>() : nullptr;
	const bool bArtOk = Stats.bArt;
	Stats = FStats();
	Stats.bArt = bArtOk;
	if (!Bridge || !Bridge->GetSim() || !Pawns)
	{
		if (People.Num() > 0 || Fallen.Num() > 0)
		{
			Clear();
		}
		return;
	}
	for (TArray<FTransform>& Batch : Batches)
	{
		Batch.Reset();
	}
	for (TPair<uint32, TSharedPtr<FHeld>>& One : People)
	{
		One.Value->bSeen = false;
	}
	const float Seconds = DeltaTime * static_cast<float>(FMath::Clamp(Bridge->GetSpeed(), 0, 3));
	const APlayerCameraManager* const Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	const double Far = static_cast<double>(GCaptivesFar.GetValueOnGameThread()) * 100.0;
	TArray<const colony::ThingView*> Led;
	if (GCaptivesDraw.GetValueOnGameThread() != 0)
	{
		for (const colony::ThingView& Now : Bridge->GetCurrentSnapshot().things)
		{
			if (!Now.bound.any() || Now.category != colony::ThingCategory::Pawn)
			{
				continue;
			}
			ASimPawnActor* const Actor = Pawns->FindPawn(Now.id);
			const double Away = Actor ? FVector::Dist(Actor->GetActorLocation(), Eye) : 0.0;
			if (!Actor || Actor->IsHidden() || Actor->IsGibbed() || Away > Far || !LoadArt())
			{
				continue;
			}
			const uint32 Id = static_cast<uint32>(entt::to_integral(Now.id));
			TSharedPtr<FHeld>& Held = People.FindOrAdd(Id);
			if (!Held || Held->Actor != Actor)
			{
				Held = MakeShared<FHeld>();
				Held->Actor = Actor;
			}
			Held->bSeen = true;
			Dress(*Bridge, Now, *Actor, *Held, Seconds, Away < RestraintNearCm);
			if (Now.bound.ahead != colony::kNoEntity)
			{
				Led.Add(&Now);
			}
		}
		// Neck to neck, once everybody has their collar on.
		for (const colony::ThingView* const Now : Led)
		{
			const TSharedPtr<FHeld>* const Mine = People.Find(static_cast<uint32>(entt::to_integral(Now->id)));
			const TSharedPtr<FHeld>* const Theirs = People.Find(static_cast<uint32>(entt::to_integral(Now->bound.ahead)));
			if (Mine && Theirs && (*Mine)->bCuff[Neck] && (*Theirs)->bCuff[Neck] && (*Theirs)->bSeen && FVector::Dist((*Mine)->RingFront, (*Theirs)->RingBack) < 320.0)
			{
				DrawChain((*Mine)->ToNext, EPiece::LinkHeavy, (*Mine)->RingFront, (*Theirs)->RingBack, 130.0, RestraintHeavyCm, Seconds,
					FVector::Dist((*Mine)->RingFront, Eye) < RestraintNearCm, Bridge->SimToWorld(Now->x, Now->y, Now->level).Z + 1.0);
				++Stats.Lines;
			}
		}
	}
	for (auto It = People.CreateIterator(); It; ++It)
	{
		if (!It->Value->bSeen)
		{
			TakeOff(*It->Value);
			It.RemoveCurrent();
		}
	}
	for (int32 I = Fallen.Num() - 1; I >= 0; --I)
	{
		FFallen& One = Fallen[I];
		if (!One.bDown && Seconds > 0.0f)
		{
			const double Step = FMath::Min(static_cast<double>(Seconds), 0.1);
			One.Speed.Z -= 980.0 * Step;
			FVector At = One.At.GetLocation() + One.Speed * Step;
			const double Lies = One.Floor + 1.4 * One.At.GetScale3D().X;
			const double Left = FMath::Max(0.0, At.Z - Lies);
			One.At.SetRotation(FQuat::Slerp(One.At.GetRotation(), One.Flat, FMath::Clamp(Step * 220.0 / (Left + 12.0), 0.0, 1.0)));
			if (At.Z <= Lies)
			{
				At.Z = Lies;
				One.At.SetRotation(FQuat::Slerp(One.At.GetRotation(), One.Flat, 0.5));
				One.bDown = One.At.GetRotation().AngularDistance(One.Flat) < 0.03;
				One.Speed = FVector(One.Speed.X * 0.5, One.Speed.Y * 0.5, 0.0);
			}
			One.At.SetLocation(At);
		}
		One.Lay += Seconds;
		const FVector To = One.At.GetLocation() - Eye;
		const bool bUnseen = To.Size() > Far || (Camera && (To.GetSafeNormal() | Camera->GetCameraRotation().Vector()) < 0.3);
		if ((One.Lay > RestraintLieSeconds && bUnseen) || Fallen.Num() > RestraintLieMost + 10)
		{
			Fallen.RemoveAt(I);
			continue;
		}
		Put(One.Piece, One.At);
	}
	Stats.Lying = Fallen.Num();

	// Few and always moving: each model's instances are put down again every frame.
	bool bAny = false;
	for (const TArray<FTransform>& Batch : Batches)
	{
		bAny = bAny || Batch.Num() > 0;
	}
	if (!Holder && bAny)
	{
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
		USceneComponent* const Root = Holder ? NewObject<USceneComponent>(Holder) : nullptr;
		if (!Root)
		{
			return;
		}
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		for (int32 I = 0; I < static_cast<int32>(EPiece::Count); ++I)
		{
			UInstancedStaticMeshComponent* const Made = NewObject<UInstancedStaticMeshComponent>(Holder);
			Made->SetStaticMesh(Meshes[I]);
			Made->SetMobility(EComponentMobility::Movable);
			Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Made->SetCanEverAffectNavigation(false);
			Made->bAffectDistanceFieldLighting = false;
			Made->SetupAttachment(Root);
			Made->RegisterComponent();
			Drawn.Add(Made);
		}
	}
	for (int32 I = 0; I < Drawn.Num(); ++I)
	{
		UInstancedStaticMeshComponent* const Component = Drawn[I];
		const TArray<FTransform>& Batch = Batches[I];
		if (!Component || (Batch.Num() == 0 && Component->GetInstanceCount() == 0))
		{
			continue;
		}
		if (Batch.Num() == Component->GetInstanceCount())
		{
			Component->BatchUpdateInstancesTransforms(0, Batch, true, true, false);
			continue;
		}
		Component->ClearInstances();
		if (Batch.Num() > 0)
		{
			Component->AddInstances(Batch, false, true);
		}
	}
}
