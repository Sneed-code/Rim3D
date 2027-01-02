#include "HoldDraw.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "GameFramework/Actor.h"
#include "Misc/Paths.h"

#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "WeaponHolster.h"

#include "ColonySim/Defs.h"
#include "ColonySim/GearShown.h"
#include "ColonySim/SoftSwing.h"

#include <array>
#include <vector>

namespace
{
	bool HdHas(const USkeletalMeshComponent* Mesh, const TCHAR* Bone)
	{
		return Mesh && Mesh->GetBoneIndex(FName(Bone)) != INDEX_NONE;
	}

	FVector HdBone(const USkeletalMeshComponent* Mesh, const TCHAR* Bone)
	{
		return Mesh->GetBoneLocation(FName(Bone), EBoneSpaces::WorldSpace);
	}

	// A shape (the weapon's frame) placed at Weapon (with its size: radii times Size) as the arm solver's obstacles.
	void HdShapeToArm(const FMakeHumanShape& Shape, const FTransform& Weapon, double Size, TArray<colony::arm::Capsule>& Items,
					  TArray<colony::arm::ObstacleGroup>& Groups)
	{
		const auto To = [&Weapon, Size](const FMakeHumanCapsule& C)
		{
			const FVector A = Weapon.TransformPosition(C.A), B = Weapon.TransformPosition(C.B);
			return colony::arm::Capsule{colony::arm::V3{A.X, A.Y, A.Z}, colony::arm::V3{B.X, B.Y, B.Z}, C.Radius * Size};
		};
		Items.Reserve(Shape.Tubes.Num());
		for (const FMakeHumanCapsule& C : Shape.Tubes)
		{
			Items.Add(To(C));
		}
		for (const FMakeHumanShape::FGroup& G : Shape.Groups)
		{
			Groups.Add(colony::arm::ObstacleGroup{To(G.Bound), G.First, G.Count});
		}
	}

	FVector HdPoint(const colony::HoldPoint& P)
	{
		return FVector(P.x, P.y, P.z);
	}

	struct FHdClipEntry
	{
		TWeakObjectPtr<UAnimSequence> Clip;
		double MissingSince = -1.0;
	};
	TMap<FString, FHdClipEntry>& HdClipCache()
	{
		static TMap<FString, FHdClipEntry> Cache;
		return Cache;
	}
}

USkeletalMeshComponent* HoldDraw::VisibleMesh(const ASimPawnActor& Pawn)
{
	return Pawn.GetMakeHumanMesh() ? Pawn.GetMakeHumanMesh() : Pawn.GetBody();
}

bool HoldDraw::HasHand(const USkeletalMeshComponent* Mesh, bool bRight)
{
	return bRight ? (HdHas(Mesh, TEXT("hand_r")) && HdHas(Mesh, TEXT("index_01_r")) && HdHas(Mesh, TEXT("pinky_01_r")) && HdHas(Mesh, TEXT("middle_01_r")))
				  : (HdHas(Mesh, TEXT("hand_l")) && HdHas(Mesh, TEXT("index_01_l")) && HdHas(Mesh, TEXT("pinky_01_l")) && HdHas(Mesh, TEXT("middle_01_l")));
}

bool HoldDraw::BladeFrame(const USkeletalMeshComponent* Mesh, bool bRight, FTransform& Out)
{
	if (!HasHand(Mesh, bRight))
	{
		return false;
	}
	const FVector H = HdBone(Mesh, bRight ? TEXT("hand_r") : TEXT("hand_l"));
	const FVector I = HdBone(Mesh, bRight ? TEXT("index_01_r") : TEXT("index_01_l"));
	const FVector K = HdBone(Mesh, bRight ? TEXT("pinky_01_r") : TEXT("pinky_01_l"));
	const FVector M = HdBone(Mesh, bRight ? TEXT("middle_01_r") : TEXT("middle_01_l"));
	const TCHAR* IndexTip = bRight ? TEXT("index_03_r") : TEXT("index_03_l");
	FVector X = (I - K).GetSafeNormal();
	FVector Fingers = (M - H).GetSafeNormal();
	Fingers = (Fingers - X * FVector::DotProduct(Fingers, X)).GetSafeNormal();
	if (X.IsNearlyZero() || Fingers.IsNearlyZero())
	{
		return false;
	}
	FVector Palm = FVector::CrossProduct(Fingers, X).GetSafeNormal();
	// Which side is the palm: the curled index finger's tip lies there; else by the hand's side.
	float Side = bRight ? 1.0f : -1.0f;
	if (HdHas(Mesh, IndexTip))
	{
		const float Curl = FVector::DotProduct(HdBone(Mesh, IndexTip) - I, Palm);
		if (FMath::Abs(Curl) > 0.5f)
		{
			Side = FMath::Sign(Curl);
		}
	}
	Palm *= Side;
	const FVector Grip = (I + K) * 0.5f + Palm * 2.5f + Fingers * 0.5f;
	// A held blade leans a little the way the fingers point (about 15 degrees), and never runs back along the forearm.
	X = (X + Fingers * 0.27f).GetSafeNormal();
	const TCHAR* Elbow = bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l");
	if (HdHas(Mesh, Elbow))
	{
		const FVector Forearm = (H - HdBone(Mesh, Elbow)).GetSafeNormal();
		const double Back = FVector::DotProduct(X, Forearm);
		if (Back < -0.2)
		{
			X = (X - Forearm * (Back + 0.2)).GetSafeNormal();
		}
	}
	// Nor through its holder's own chest: if the line runs into the torso and the other way is clear, it goes the other way.
	if (HdHas(Mesh, TEXT("pelvis")) && HdHas(Mesh, TEXT("neck_01")))
	{
		const FVector Pelvis = HdBone(Mesh, TEXT("pelvis"));
		const FVector Neck = HdBone(Mesh, TEXT("neck_01"));
		const auto IntoBody = [&](const FVector& Dir)
		{
			FVector P1, P2;
			FMath::SegmentDistToSegmentSafe(Grip + Dir * 12.0, Grip + Dir * 55.0, Pelvis, Neck, P1, P2);
			return FVector::Dist(P1, P2) < 13.0;
		};
		if (IntoBody(X) && !IntoBody(-X))
		{
			X = -X;
		}
	}
	Fingers = (Fingers - X * FVector::DotProduct(Fingers, X)).GetSafeNormal();
	Out = FTransform(FRotationMatrix::MakeFromXZ(X, Fingers).ToQuat(), Grip);
	return true;
}

bool HoldDraw::GunFrame(const USkeletalMeshComponent* Mesh, bool bRight, float RakeDegrees, FTransform& Out)
{
	if (!HasHand(Mesh, bRight))
	{
		return false;
	}
	const FVector Hand = HdBone(Mesh, bRight ? TEXT("hand_r") : TEXT("hand_l"));
	const FVector Index = HdBone(Mesh, bRight ? TEXT("index_01_r") : TEXT("index_01_l"));
	const FVector Pinky = HdBone(Mesh, bRight ? TEXT("pinky_01_r") : TEXT("pinky_01_l"));
	const FVector Middle = HdBone(Mesh, bRight ? TEXT("middle_01_r") : TEXT("middle_01_l"));
	const FVector GripAxis = (Index - Pinky).GetSafeNormal();
	const FVector Along = (Middle - Hand).GetSafeNormal();
	const FVector Forward = (Along - FVector::DotProduct(Along, GripAxis) * GripAxis).GetSafeNormal();
	if (GripAxis.IsNearlyZero() || Forward.IsNearlyZero())
	{
		return false;
	}
	const float Rake = FMath::DegreesToRadians(RakeDegrees);
	const FVector GunX = FMath::Sin(Rake) * GripAxis + FMath::Cos(Rake) * Forward;
	const FVector GunZ = FMath::Cos(Rake) * GripAxis - FMath::Sin(Rake) * Forward;
	const FVector Palm = (Index + Pinky) * 0.5f + (Hand - (Index + Pinky) * 0.5f) * 0.35f;
	Out = FTransform(FRotationMatrix::MakeFromXZ(GunX, GunZ).ToQuat(), Palm);
	return true;
}

bool HoldDraw::PoleFrame(const USkeletalMeshComponent* Mesh, bool bRight, FTransform& Out)
{
	FTransform Main, Other;
	if (!BladeFrame(Mesh, bRight, Main))
	{
		return false;
	}
	const FVector Grip = Main.GetLocation();
	// The shaft always points where the body faces (2026-11-19: with one hand on it, or both hands close together, it
	// used to follow the single fist and stood upright along the leg). The hands' line, when there are two hands apart
	// on the shaft, only tilts it: at most 10 degrees up (the rifle idle's raised front hand held it like a pike, 35 degrees
	// up, in the 2026-11-19 side picture: a low guard points at the chest) and 20 down.
	double Pitch = 0.0;
	if (BladeFrame(Mesh, !bRight, Other))
	{
		const FVector Line = Other.GetLocation() - Grip;
		if (Line.Size() >= 8.0)
		{
			Pitch = FMath::Clamp(FMath::Asin(FMath::Clamp(Line.GetSafeNormal().Z, -1.0, 1.0)), FMath::DegreesToRadians(-20.0), FMath::DegreesToRadians(10.0));
		}
	}
	FVector Ahead = FVector::ZeroVector;
	if (const AActor* Holder = Mesh->GetOwner())
	{
		Ahead = Holder->GetActorForwardVector().GetSafeNormal2D();
	}
	if (Ahead.IsNearlyZero())
	{
		Out = Main;
		return true;
	}
	const FVector X = (Ahead * FMath::Cos(Pitch) + FVector::UpVector * FMath::Sin(Pitch)).GetSafeNormal();
	// Up across the shaft is the world's up (the shaft is never steep).
	const FVector Z = (FVector::UpVector - X * FVector::DotProduct(FVector::UpVector, X)).GetSafeNormal();
	Out = FTransform(FRotationMatrix::MakeFromXZ(X, Z).ToQuat(), Grip);
	return true;
}

bool HoldDraw::ShaftFrame(const USkeletalMeshComponent* Mesh, bool bRight, FTransform& Out)
{
	FTransform Main, Other;
	if (!BladeFrame(Mesh, bRight, Main) || !BladeFrame(Mesh, !bRight, Other))
	{
		return false;
	}
	const FVector Along = Other.GetLocation() - Main.GetLocation();
	if (Along.Size() < 12.0)
	{
		return false;
	}
	Out = FTransform(FRotationMatrix::MakeFromXZ(Along.GetSafeNormal(), Main.GetUnitAxis(EAxis::Z)).ToQuat(), Main.GetLocation());
	return true;
}

bool HoldDraw::ShieldFrame(const USkeletalMeshComponent* Mesh, FTransform& Out)
{
	if (!HdHas(Mesh, TEXT("lowerarm_l")) || !HdHas(Mesh, TEXT("hand_l")))
	{
		return false;
	}
	const FVector A = HdBone(Mesh, TEXT("lowerarm_l"));
	const FVector B = HdBone(Mesh, TEXT("hand_l"));
	const FVector Along = (B - A).GetSafeNormal();
	// The back of the hand (away from the palm) is the way the shield faces.
	FVector Face = FVector::UpVector;
	FTransform Hand;
	const bool bHand = BladeFrame(Mesh, false, Hand);
	if (bHand)
	{
		const FVector Fingers = Hand.GetUnitAxis(EAxis::Z);
		const FVector Across = Hand.GetUnitAxis(EAxis::X);
		FVector Palm = FVector::CrossProduct(Fingers, Across).GetSafeNormal();
		if (FVector::DotProduct(Hand.GetLocation() - B, Palm) < 0.0f)
		{
			Palm = -Palm;
		}
		Face = -Palm;
	}
	Face = (Face - Along * FVector::DotProduct(Face, Along)).GetSafeNormal();
	if (Face.IsNearlyZero() || Along.IsNearlyZero())
	{
		return false;
	}
	// The shield's up: across the forearm, upright with the arm held across the body. Strapped on, it never turns over by
	// itself (it used to pick whichever way was more up in the world, and jumped round as a hanging arm swung).
	const FVector Up = FVector::CrossProduct(Face, Along).GetSafeNormal();
	const FVector Fist = bHand ? Hand.GetLocation() : B + Along * 8.0 - Face * 2.5;
	Out = FTransform(FRotationMatrix::MakeFromXZ(Face, Up).ToQuat(), Fist);
	return true;
}

const colony::ShieldFit& HoldDraw::ShieldFitFor(const UStaticMesh* Shield)
{
	static colony::ShieldFit None;
	static TMap<TWeakObjectPtr<const UStaticMesh>, colony::ShieldFit> Cache;
	if (!Shield)
	{
		return None;
	}
	if (const colony::ShieldFit* Found = Cache.Find(Shield))
	{
		return *Found;
	}
	std::vector<std::array<float, 3>> Points;
	const FStaticMeshRenderData* Data = Shield->GetRenderData();
	if (Data && Data->LODResources.Num() > 0 && !FPlatformProperties::RequiresCookedData())
	{
		const FPositionVertexBuffer& Positions = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
		const uint32 Count = Positions.GetVertexData() ? Positions.GetNumVertices() : 0;
		Points.reserve(Count);
		for (uint32 V = 0; V < Count; ++V)
		{
			const FVector3f P = Positions.VertexPosition(V);
			Points.push_back({P.X, P.Y, P.Z});
		}
	}
	colony::ShieldFit Fit = colony::shieldFitOf(Points);
	if (Points.empty())
	{
		// No copy of the vertices kept: from the box, straps taken as 8 cm of its depth.
		const FBox Box = Shield->GetBoundingBox();
		Fit.midY = static_cast<float>(Box.GetCenter().Y);
		Fit.midZ = static_cast<float>(Box.GetCenter().Z);
		Fit.frontX = static_cast<float>(Box.Max.X);
		Fit.gripX = static_cast<float>(Box.Min.X);
		Fit.plateX = static_cast<float>(FMath::Min(Box.Min.X + 8.0, Box.Max.X));
	}
	UE_LOG(LogTemp, Display, TEXT("SHIELD FIT %s: grip %.1f behind, %.1f along%s, plate %.1f, front %.1f (%s, %d points)"), *Shield->GetName(), Fit.gripX, Fit.gripY,
		Fit.mirror ? TEXT(" (mirrored)") : TEXT(""), Fit.plateX, Fit.frontX, Fit.hasGrip ? TEXT("bar found") : TEXT("no bar"), static_cast<int32>(Points.size()));
	return Cache.Add(Shield, Fit);
}

bool HoldDraw::ShieldOnArm(const USkeletalMeshComponent* Mesh, const UStaticMesh* Shield, float Size, float SleeveCm, FTransform& Out)
{
	FTransform Frame;
	if (!Shield || !ShieldFrame(Mesh, Frame))
	{
		return false;
	}
	const colony::ShieldFit& Fit = ShieldFitFor(Shield);
	const FVector Face = Frame.GetUnitAxis(EAxis::X);
	const FVector Fist = Frame.GetLocation();
	// How far the forearm stands out past the grip on this body: the fist's own depth and a forearm's radius without a shape.
	double Reach = 0.0;
	double ArmOut = 7.0 * Size;
	if (WeaponHolster::ReachOf(*Mesh, TEXT("lowerarm_l"), Face, Reach))
	{
		ArmOut = Reach - FVector::DotProduct(Fist, Face);
	}
	const float Push = colony::shieldPushOut(Fit, static_cast<float>(ArmOut) + SleeveCm, Size);
	const double Side = Fit.mirror ? -1.0 : 1.0;
	const FVector Scale(Size, Side * Size, Size);
	const FVector Grip(Fit.gripX, Fit.midY + Side * Fit.gripY, Fit.midZ);
	Out = FTransform(Frame.GetRotation(), Fist + Face * Push - Frame.GetRotation().RotateVector(Grip * Scale), Scale);
	return true;
}

bool HoldDraw::HandFrame(const USkeletalMeshComponent* Mesh, const colony::WeaponHold& Hold, FTransform& Out)
{
	const bool bRight = Hold.hand == colony::HoldHand::Right;
	switch (Hold.grip)
	{
		case colony::HoldGrip::Gun: return GunFrame(Mesh, bRight, Hold.rake, Out);
		case colony::HoldGrip::Shield: return ShieldFrame(Mesh, Out);
		case colony::HoldGrip::Pole: return PoleFrame(Mesh, bRight, Out);
		case colony::HoldGrip::None: return false;
		case colony::HoldGrip::Bow:
		case colony::HoldGrip::Blade:
		default: return BladeFrame(Mesh, bRight, Out);
	}
}

FName HoldDraw::HandBone(const colony::WeaponHold& Hold)
{
	if (Hold.grip == colony::HoldGrip::Shield)
	{
		return FName(TEXT("lowerarm_l"));
	}
	return FName(Hold.hand == colony::HoldHand::Left ? TEXT("hand_l") : TEXT("hand_r"));
}

FTransform HoldDraw::WeaponWorld(const FTransform& Frame, const colony::WeaponHold& Hold, float Size)
{
	const FTransform Local(FQuat::Identity, -HdPoint(Hold.main) * Size, FVector(Size));
	FTransform World = Local * FTransform(Frame.GetRotation(), Frame.GetLocation());
	World.SetScale3D(FVector(Size));
	return World;
}

void HoldDraw::SetOffHand(USkeletalMeshComponent* Mesh, const FTransform& Weapon, const colony::WeaponHold& Hold, float Size, float Alpha,
						  const FVector& ElbowOut, const FMakeHumanShape* Shape)
{
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	const bool bWant = Alpha > 0.0f && Hold.hasOff && Hold.hand == colony::HoldHand::Right && HasHand(Mesh, false) && HdHas(Mesh, TEXT("upperarm_l")) &&
		HdHas(Mesh, TEXT("upperarm_r")) && HdHas(Mesh, TEXT("pelvis")) && HdHas(Mesh, TEXT("neck_01"));
	FTransform Left;
	const bool bGun = Hold.grip == colony::HoldGrip::Gun;
	if (!bWant || !(bGun ? GunFrame(Mesh, false, Hold.rake, Left) : BladeFrame(Mesh, false, Left)))
	{
		Anim->SetLeftHandGrip(0.0f, FVector::ZeroVector, FVector::ZeroVector);
		return;
	}
	// The weapon's off point in the world (Weapon already carries the size); the wrist goes where it puts the left
	// fist's grip point there, given in the right hand's space so it follows the right hand exactly in the next pose.
	const FVector OnWeapon = Weapon.TransformPosition(HdPoint(Hold.off));
	const FVector Wrist = OnWeapon + (HdBone(Mesh, TEXT("hand_l")) - Left.GetLocation());
	const FVector Offset = Mesh->GetSocketTransform(TEXT("hand_r"), RTS_World).InverseTransformPosition(Wrist);
	const FVector Shoulder = HdBone(Mesh, TEXT("upperarm_l"));
	FVector Out = ElbowOut;
	if (Out.IsNearlyZero())
	{
		const FVector Across = (Shoulder - HdBone(Mesh, TEXT("upperarm_r"))).GetSafeNormal();
		const FVector Up = (HdBone(Mesh, TEXT("neck_01")) - HdBone(Mesh, TEXT("pelvis"))).GetSafeNormal();
		Out = (Across - Up).GetSafeNormal();
	}
	const FVector Elbow = (Shoulder + Wrist) * 0.5 + Out.GetSafeNormal() * 30.0;
	Anim->SetLeftHandGrip(FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(Alpha, 0.0f, 1.0f)), Offset, Elbow);
	(void)Size;
	if (Shape && Shape->Num() > 0)
	{
		// The weapon's shape in the right hand bone's space (component units), so the elbow swings round it.
		const FTransform Comp = Mesh->GetComponentTransform();
		const double Scale = FMath::Max(static_cast<double>(Comp.GetScale3D().GetAbsMax()), 0.01);
		FTransform HandR = Mesh->GetSocketTransform(TEXT("hand_r"), RTS_World);
		HandR.SetScale3D(FVector::OneVector);
		const double WeaponSize = Weapon.GetScale3D().GetAbsMax();
		FTransform InHand = Weapon.GetRelativeTransform(HandR);
		InHand.SetTranslation(InHand.GetTranslation() / Scale);
		InHand.SetScale3D(FVector(WeaponSize / Scale));
		FMakeHumanHandGoal& Goal = Anim->HandGoals[0];
		const auto Move = [&InHand, WeaponSize, Scale](const FMakeHumanCapsule& C)
		{
			FMakeHumanCapsule T;
			T.A = InHand.TransformPosition(C.A);
			T.B = InHand.TransformPosition(C.B);
			T.Radius = static_cast<float>(C.Radius * WeaponSize / Scale);
			return T;
		};
		for (const FMakeHumanCapsule& C : Shape->Tubes)
		{
			Goal.Obstacles.Tubes.Add(Move(C));
		}
		for (const FMakeHumanShape::FGroup& G : Shape->Groups)
		{
			FMakeHumanShape::FGroup Moved = G;
			Moved.Bound = Move(G.Bound);
			Goal.Obstacles.Groups.Add(Moved);
		}
	}
}

UAnimSequence* HoldDraw::LoadClip(const FString& Rel)
{
	if (Rel.IsEmpty())
	{
		return nullptr;
	}
	FHdClipEntry& Entry = HdClipCache().FindOrAdd(Rel);
	if (Entry.Clip.IsValid())
	{
		return Entry.Clip.Get();
	}
	const double Now = FPlatformTime::Seconds();
	if (Entry.MissingSince >= 0.0 && Now - Entry.MissingSince < 30.0)
	{
		return nullptr;
	}
	const FString Path = FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/%s.%s"), *Rel, *FPaths::GetBaseFilename(Rel));
	UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Entry.Clip = Clip;
	Entry.MissingSince = Clip ? -1.0 : Now;
	if (!Clip)
	{
		UE_LOG(LogTemp, Warning, TEXT("Hold: no clip %s"), *Path);
	}
	return Clip;
}

UAnimSequence* HoldDraw::StyleClip(const colony::DefDatabase& Defs, const colony::WeaponHold& Hold, const char* Key, const char* Fallback)
{
	if (!Hold.style.valid() || Hold.style.value >= Defs.size())
	{
		return nullptr;
	}
	const colony::Def& Style = Defs.get(Hold.style);
	std::string Rel = Style.text(Key);
	UAnimSequence* Clip = Rel.empty() ? nullptr : LoadClip(UTF8_TO_TCHAR(Rel.c_str()));
	// The fallback when the key is empty, or names a clip not imported yet (a new download still to come in).
	if (!Clip && Fallback != nullptr)
	{
		Rel = Style.text(Fallback);
		Clip = Rel.empty() ? nullptr : LoadClip(UTF8_TO_TCHAR(Rel.c_str()));
	}
	return Clip;
}

// ---- Weapon first, then the hands -------------------------------------------------------------------------------------

HoldDraw::FPoints HoldDraw::PointsOf(const colony::WeaponHold& Hold, bool bShieldOnArm)
{
	FPoints P;
	P.Main = HdPoint(Hold.main);
	if (Hold.hasOff)
	{
		P.Off = HdPoint(Hold.off);
		P.bOff = true;
	}
	else if (Hold.hasSupport && !bShieldOnArm && Hold.hand == colony::HoldHand::Right)
	{
		// Given from the main grip (a pistol's grip point may sit anywhere on its model): the support hand cups the grip hand.
		P.Off = P.Main + HdPoint(Hold.support);
		P.bOff = true;
	}
	// No model: the sight a little above the grip's line, the butt a forearm behind it.
	P.Sight = P.Main + FVector(Hold.hands >= 2 ? -4.0 : 4.0, 0.0, 8.0);
	P.Stock = P.Main + FVector(-24.0, 0.0, 3.0);
	return P;
}

FVector HoldDraw::StockFromBounds(const FBox& BoxInGunFrame, const FVector& Sight)
{
	if (!BoxInGunFrame.IsValid)
	{
		return FVector(-25.0, 0.0, Sight.Z - 6.0);
	}
	const double Z = FMath::Clamp(Sight.Z - 6.0, BoxInGunFrame.Min.Z + 2.0, BoxInGunFrame.Max.Z - 2.0);
	return FVector(BoxInGunFrame.Min.X + 1.5, 0.0, Z);
}

FTransform HoldDraw::PlaceInAnchor(const colony::HoldPlace& Place, const FPoints& Points, float Size, float BodyPlace)
{
	const FQuat Turn = FRotator(Place.pitch, Place.yaw, Place.roll).Quaternion();
	FVector Point = Points.Main;
	if (Place.point == colony::HoldPlacePoint::Sight)
	{
		Point = Points.Sight;
	}
	else if (Place.point == colony::HoldPlacePoint::Stock)
	{
		Point = Points.Stock;
	}
	const FVector At = HdPoint(Place.at) * BodyPlace;
	return FTransform(Turn, At - Turn.RotateVector(Point * Size));
}

FTransform HoldDraw::PlaceUnderarm(const colony::HoldPlace& Place, const FPoints& Points, float Size, const FVector& Grip, const FVector& Armpit, const FVector& Up)
{
	// The gun's own stock-to-grip line (a pistol grip under the stock line tilts it a little, so the butt, not the barrel,
	// is what passes under the arm), turned onto the armpit-to-grip line with the gun's top kept up.
	FVector Line = Points.Main - Points.Stock;
	if (Line.SizeSquared() < 1.0)
	{
		Line = FVector::ForwardVector;
	}
	FVector Want = Grip - Armpit;
	if (Want.SizeSquared() < 1.0)
	{
		Want = FVector::CrossProduct(Up, FVector::RightVector);
	}
	const FQuat GunFrame = FRotationMatrix::MakeFromXZ(Line.GetSafeNormal(), FVector::UpVector).ToQuat();
	const FQuat BodyFrame = FRotationMatrix::MakeFromXZ(Want.GetSafeNormal(), Up.GetSafeNormal()).ToQuat();
	const FQuat Turn = (FQuat(Want.GetSafeNormal(), FMath::DegreesToRadians(Place.roll)) * BodyFrame * GunFrame.Inverse()).GetNormalized();
	// A stock shorter than the armpit-to-grip reach (the assault rifle, PC round 1: its butt ended at the elbow, the gun
	// low at the hip) keeps its butt in the armpit and its grip comes back along the same line; a long one keeps its grip
	// at the place and its stock runs back under the arm.
	const double Stock = Line.Size() * Size;
	const FVector GripAt = Stock < Want.Size() ? Armpit + Want.GetSafeNormal() * Stock : Grip;
	return FTransform(Turn, GripAt - Turn.RotateVector(Points.Main * Size));
}

double HoldDraw::BodyClearance(const USkeletalMeshComponent* Mesh, const FTransform& Weapon, const FMakeHumanShape& Shape, float Size, const FVector& Out,
							   double Margin, double* OutDeepest)
{
	if (OutDeepest)
	{
		*OutDeepest = 0.0;
	}
	// Not on the creator bodies (no spine_05): their holds were fitted with the gun left at its place. Pushed out of the ribcage
	// it went 3 to 30 cm aside and the forearm through it (gun range, PC 2027-01-01).
	if (!Mesh || Shape.Num() == 0 || !HdHas(Mesh, TEXT("spine_01")) || !HdHas(Mesh, TEXT("spine_05")) || !HdHas(Mesh, TEXT("upperarm_l")) ||
		!HdHas(Mesh, TEXT("upperarm_r")))
	{
		return 0.0;
	}
	const FVector Dir = Out.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return 0.0;
	}
	// The body as round capsules: the ribcage (waist to the top of the chest, its radius 0.42 of the shoulder joints'
	// spread: a little wider than the arm solver's 0.36, which leaves the chest's sides to the arms) and the breasts.
	const FVector ShoulderL = HdBone(Mesh, TEXT("upperarm_l")), ShoulderR = HdBone(Mesh, TEXT("upperarm_r"));
	const double Spread = FVector::Dist(ShoulderL, ShoulderR);
	if (Spread < 5.0)
	{
		return 0.0;
	}
	TArray<colony::arm::Capsule> Body;
	const FVector Bottom = HdBone(Mesh, TEXT("spine_01"));
	const FVector Top = HdBone(Mesh, TEXT("spine_05"));
	Body.Add(colony::arm::Capsule{colony::arm::V3{Bottom.X, Bottom.Y, Bottom.Z}, colony::arm::V3{Top.X, Top.Y, Top.Z}, 0.42 * Spread});
	const UMakeHumanAnimInstance* Anim = Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance());
	const double Mass = Anim ? static_cast<double>(Anim->GetBreastMass()) : 1.0;
	const FVector Ahead = FVector::CrossProduct(ShoulderR - ShoulderL, Top - Bottom).GetSafeNormal();  // the body's front
	for (const TCHAR* Breast : {TEXT("breast_l"), TEXT("breast_r")})
	{
		if (HdHas(Mesh, Breast))
		{
			const FVector Start = HdBone(Mesh, Breast);
			const colony::soft::Ball Ball = colony::soft::breastBall({ShoulderL.X, ShoulderL.Y, ShoulderL.Z}, {ShoulderR.X, ShoulderR.Y, ShoulderR.Z},
				{Ahead.X, Ahead.Y, Ahead.Z}, Mass, FCString::Strcmp(Breast, TEXT("breast_r")) == 0);
			const colony::arm::V3 At = colony::arm::add({Start.X, Start.Y, Start.Z}, Ball.middle);
			Body.Add(colony::arm::Capsule{At, At, Ball.radius});
		}
	}
	TArray<colony::arm::Capsule> Gun;
	TArray<colony::arm::ObstacleGroup> Groups;
	FTransform Scaled = Weapon;
	Scaled.SetScale3D(FVector(Size));
	HdShapeToArm(Shape, Scaled, Size, Gun, Groups);
	// Out along Dir in small steps until no tube of the gun is in the body (with the margin), at most 30 cm.
	double Moved = 0.0;
	for (int32 Step = 0; Step < 60; ++Step)
	{
		const colony::arm::V3 Shift{Dir.X * Moved, Dir.Y * Moved, Dir.Z * Moved};
		double Deepest = 0.0;
		for (const colony::arm::Capsule& G : Gun)
		{
			const colony::arm::Capsule Here{colony::arm::add(G.a, Shift), colony::arm::add(G.b, Shift), G.radius + Margin};
			for (const colony::arm::Capsule& B : Body)
			{
				Deepest = FMath::Max(Deepest, colony::arm::capsuleOverlap(Here, B));
			}
		}
		if (Step == 0 && OutDeepest)
		{
			*OutDeepest = FMath::Max(0.0, Deepest - Margin);
		}
		if (Deepest <= 0.0)
		{
			return Moved;
		}
		Moved += FMath::Clamp(Deepest * 0.6, 0.25, 3.0);
		if (Moved > 30.0)
		{
			return 30.0;
		}
	}
	return Moved;
}

bool HoldDraw::FistFrame(const USkeletalMeshComponent* Mesh, bool bRight, FTransform& Out)
{
	if (!HasHand(Mesh, bRight))
	{
		return false;
	}
	const FVector H = HdBone(Mesh, bRight ? TEXT("hand_r") : TEXT("hand_l"));
	const FVector I = HdBone(Mesh, bRight ? TEXT("index_01_r") : TEXT("index_01_l"));
	const FVector K = HdBone(Mesh, bRight ? TEXT("pinky_01_r") : TEXT("pinky_01_l"));
	const FVector M = HdBone(Mesh, bRight ? TEXT("middle_01_r") : TEXT("middle_01_l"));
	FVector X = (I - K).GetSafeNormal();
	FVector Fingers = (M - H).GetSafeNormal();
	Fingers = (Fingers - X * FVector::DotProduct(Fingers, X)).GetSafeNormal();
	if (X.IsNearlyZero() || Fingers.IsNearlyZero())
	{
		return false;
	}
	FVector Palm = FVector::CrossProduct(Fingers, X).GetSafeNormal();
	// The palm's side from the knuckles alone (fingers x across, index side to pinky side): the same for every pose.
	// It used to follow the index finger's curl, which an open or overextended hand turned inside out (PC 2026-11-19:
	// the pistol's hand read as turned round, so the wrist limits spun it, fingers up, and the pistol hid behind it).
	const float Side = bRight ? 1.0f : -1.0f;
	Palm *= Side;
	const FVector Grip = (I + K) * 0.5f + Palm * 2.5f + Fingers * 0.5f;
	// A hilt sits across the fist leaning a little the way the fingers point (about 15 degrees).
	X = (X + Fingers * 0.27f).GetSafeNormal();
	Fingers = (Fingers - X * FVector::DotProduct(Fingers, X)).GetSafeNormal();
	Out = FTransform(FRotationMatrix::MakeFromXZ(X, Fingers).ToQuat(), Grip);
	return true;
}

bool HoldDraw::HandInGrip(const USkeletalMeshComponent* Mesh, bool bRight, bool bPistolGrip, float RakeDegrees, FTransform& Out)
{
	FTransform Grip;
	if (!(bPistolGrip ? GunFrame(Mesh, bRight, RakeDegrees, Grip) : FistFrame(Mesh, bRight, Grip)))
	{
		return false;
	}
	FTransform Hand = Mesh->GetSocketTransform(bRight ? TEXT("hand_r") : TEXT("hand_l"), RTS_World);
	Hand.SetScale3D(FVector::OneVector);
	Grip.SetScale3D(FVector::OneVector);
	Out = Hand.GetRelativeTransform(Grip);
	return true;
}

bool HoldDraw::PinHands(const USkeletalMeshComponent* Mesh, const colony::WeaponHold& Hold, const FPoints& Points, float Size, const FTransform& Weapon,
						FPinned& Out)
{
	const bool bRight = Hold.hand != colony::HoldHand::Left;
	FTransform MainInGrip;
	if (!HandInGrip(Mesh, bRight, Hold.grip == colony::HoldGrip::Gun, Hold.rake, MainInGrip))
	{
		return false;
	}
	FTransform W = Weapon;
	W.SetScale3D(FVector::OneVector);
	const FTransform MainGrip = FTransform(FQuat::Identity, Points.Main * Size) * W;
	Out.MainHand = MainInGrip * MainGrip;
	FTransform WeaponScaled = W;
	WeaponScaled.SetScale3D(FVector(Size));
	Out.WeaponInHand = WeaponScaled.GetRelativeTransform(Out.MainHand);
	Out.bOff = false;
	FTransform OffInGrip;
	// The two gauntlets are a mirrored pair. Both palms face forward in the sleeves.
	const bool bSleeves = Hold.styleName == "Hold_Magnet";
	if (Points.bOff && HandInGrip(Mesh, !bRight, bSleeves, 0.0f, OffInGrip))
	{
		const FQuat Turn = FRotator(Hold.offPitch, Hold.offYaw, Hold.offRoll).Quaternion();
		const FTransform OffGrip = FTransform(Turn, Points.Off * Size) * W;
		Out.OffInMain = (OffInGrip * OffGrip).GetRelativeTransform(Out.MainHand);
		Out.bOff = true;
		// The weapon's long axis through the off grip, in the off hand's own space: the hand may turn round it.
		const FTransform GripInHand = OffInGrip.Inverse();
		Out.OffRollPoint = GripInHand.GetLocation();
		Out.OffRollAxis = GripInHand.TransformVectorNoScale(Turn.UnrotateVector(FVector::ForwardVector)).GetSafeNormal();
		// A support hand cupping a pistol's grip hand has no round shaft to turn about.
		Out.OffRollFree = !Hold.hasOff ? 0.0f : (Hold.grip == colony::HoldGrip::Pole ? 180.0f : (Hold.grip == colony::HoldGrip::Gun ? 90.0f : 45.0f));
		// A weapon's own limit (the minigun's side handle, sneed 2026-12-10): the fist stays closed on it as set, rolling
		// round its own grip line (the handle), not the barrel.
		if (Hold.hasOff && Hold.offRollFree >= 0.0f)
		{
			Out.OffRollFree = Hold.offRollFree;
			Out.OffRollAxis = GripInHand.TransformVectorNoScale(FVector::ForwardVector).GetSafeNormal();
		}
	}
	return true;
}

void HoldDraw::ShapeFromPoints(const TArray<FVector3f>& Points, FMakeHumanShape& Out)
{
	Out.Tubes.Reset();
	Out.Groups.Reset();
	if (Points.Num() == 0)
	{
		return;
	}
	// The model's surface in cubes (2.5 cm, coarser for a big model so it stays under about 500 tubes); each row of cubes
	// along the barrel at one height and side becomes one thin tube. A box round each slice (the first try, PC run
	// 2026-11-30) filled the empty space under a barrel and round a grip, where the hands and forearms really are.
	FBox3f All(ForceInit);
	for (const FVector3f& P : Points)
	{
		All += P;
	}
	for (float Cube = 2.5f; Cube <= 8.0f; Cube *= 1.25f)
	{
		TMap<FIntVector, uint8> Cells;
		for (const FVector3f& P : Points)
		{
			const FVector3f Rel = (P - All.Min) / Cube;
			Cells.Add(FIntVector(FMath::FloorToInt(Rel.X), FMath::FloorToInt(Rel.Y), FMath::FloorToInt(Rel.Z)), 1);
		}
		// Rows along x per (y, z), split where a gap is wider than one cube.
		TMap<FIntPoint, TArray<int32>> Rows;
		for (const TPair<FIntVector, uint8>& Cell : Cells)
		{
			Rows.FindOrAdd(FIntPoint(Cell.Key.Y, Cell.Key.Z)).Add(Cell.Key.X);
		}
		// Grouped by where along the barrel a run starts: 4 cubes to a group.
		TMap<int32, TArray<FMakeHumanCapsule>> BySlice;
		int32 Total = 0;
		const float Radius = Cube * 0.75f;  // the cube's half-diagonal across the barrel, nearly
		for (TPair<FIntPoint, TArray<int32>>& Row : Rows)
		{
			Row.Value.Sort();
			int32 Start = Row.Value[0], Prev = Row.Value[0];
			const auto Emit = [&](int32 From, int32 To)
			{
				// Long runs are cut at group edges, so each group's bound stays short.
				for (int32 A = From; A <= To;)
				{
					const int32 Group = A / 4;
					const int32 B = FMath::Min(To, Group * 4 + 3);
					FMakeHumanCapsule Tube;
					const float Y = All.Min.Y + (Row.Key.X + 0.5f) * Cube;
					const float Z = All.Min.Z + (Row.Key.Y + 0.5f) * Cube;
					Tube.A = FVector(All.Min.X + (A + 0.5f) * Cube, Y, Z);
					Tube.B = FVector(All.Min.X + (B + 0.5f) * Cube, Y, Z);
					Tube.Radius = Radius;
					BySlice.FindOrAdd(Group).Add(Tube);
					++Total;
					A = B + 1;
				}
			};
			for (int32 K = 1; K < Row.Value.Num(); ++K)
			{
				if (Row.Value[K] > Prev + 2)
				{
					Emit(Start, Prev);
					Start = Row.Value[K];
				}
				Prev = Row.Value[K];
			}
			Emit(Start, Prev);
		}
		if (Total > 500 && Cube * 1.25f <= 8.0f)
		{
			continue;
		}
		TArray<int32> Keys;
		BySlice.GetKeys(Keys);
		Keys.Sort();
		for (const int32 Key : Keys)
		{
			const TArray<FMakeHumanCapsule>& Tubes = BySlice[Key];
			FBox3f Box(ForceInit);
			for (const FMakeHumanCapsule& T : Tubes)
			{
				Box += FVector3f(T.A);
				Box += FVector3f(T.B);
			}
			FMakeHumanShape::FGroup G;
			G.First = Out.Tubes.Num();
			G.Count = Tubes.Num();
			const FVector3f Mid = Box.GetCenter();
			const FVector3f Half = Box.GetExtent();
			G.Bound.A = FVector(Box.Min.X, Mid.Y, Mid.Z);
			G.Bound.B = FVector(Box.Max.X, Mid.Y, Mid.Z);
			G.Bound.Radius = FMath::Sqrt(Half.Y * Half.Y + Half.Z * Half.Z) + Radius;
			Out.Tubes.Append(Tubes);
			Out.Groups.Add(G);
		}
		return;
	}
}

bool HoldDraw::SeatOffOnShape(const FMakeHumanShape& Shape, FVector& Off)
{
	if (Shape.Tubes.Num() == 0)
	{
		return false;
	}
	double Nearest = TNumericLimits<double>::Max();
	for (const FMakeHumanCapsule& T : Shape.Tubes)
	{
		Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(Off, T.A, T.B) - T.Radius);
	}
	if (Nearest <= 2.0)
	{
		return false;
	}
	// The lowest surface under (or over) the point: tubes spanning its place along the barrel, close to its side;
	// a little wider along the barrel if none does.
	for (const double Along : {0.0, 4.0})
	{
		double Lowest = TNumericLimits<double>::Max();
		for (const FMakeHumanCapsule& T : Shape.Tubes)
		{
			if (Off.X >= FMath::Min(T.A.X, T.B.X) - T.Radius - Along && Off.X <= FMath::Max(T.A.X, T.B.X) + T.Radius + Along &&
				FMath::Abs(T.A.Y - Off.Y) <= 6.0)
			{
				Lowest = FMath::Min(Lowest, FMath::Min(T.A.Z, T.B.Z) - T.Radius);
			}
		}
		if (Lowest < TNumericLimits<double>::Max())
		{
			const double Seat = Lowest + 3.0;
			if (FMath::Abs(Seat - Off.Z) > 30.0)
			{
				return false;
			}
			Off.Z = Seat;
			return true;
		}
	}
	return false;
}

FString HoldDraw::DescribeShape(const FMakeHumanShape& Shape)
{
	FBox Box(ForceInit);
	for (const FMakeHumanCapsule& T : Shape.Tubes)
	{
		Box += T.A;
		Box += T.B;
	}
	return FString::Printf(TEXT("%d tubes (%.1f cm) in %d groups, from x %.0f to %.0f, y %.0f to %.0f, z %.0f to %.0f"), Shape.Tubes.Num(),
		Shape.Tubes.Num() > 0 ? Shape.Tubes[0].Radius : 0.0f, Shape.Groups.Num(), Box.Min.X, Box.Max.X, Box.Min.Y, Box.Max.Y, Box.Min.Z, Box.Max.Z);
}

const FMakeHumanShape& HoldDraw::WeaponShape(const UStaticMeshComponent* Body)
{
	static FMakeHumanShape None;
	static TMap<TWeakObjectPtr<const UStaticMesh>, FMakeHumanShape> Cache;
	const UStaticMesh* Asset = Body ? Body->GetStaticMesh() : nullptr;
	if (!Asset)
	{
		return None;
	}
	// Keyed by the main model; its parts (a magazine, a pump, barrels) are attached under it at fixed places.
	if (const FMakeHumanShape* Found = Cache.Find(Asset))
	{
		return *Found;
	}
	TArray<FVector3f> Points;
	const auto AddMesh = [&Points](const UStaticMesh* Mesh, const FTransform& InWeapon)
	{
		const FStaticMeshRenderData* Data = Mesh ? Mesh->GetRenderData() : nullptr;
		bool bRead = false;
		if (Data && Data->LODResources.Num() > 0 && !FPlatformProperties::RequiresCookedData())
		{
			const FPositionVertexBuffer& Positions = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
			const uint32 Count = Positions.GetNumVertices();
			if (Count > 0 && Positions.GetVertexData())
			{
				// At most about 20,000 points: enough for each slice's box.
				const uint32 Every = FMath::Max<uint32>(1, Count / 20000);
				for (uint32 V = 0; V < Count; V += Every)
				{
					Points.Add(FVector3f(InWeapon.TransformPosition(FVector(Positions.VertexPosition(V)))));
				}
				bRead = true;
			}
		}
		if (!bRead && Mesh)
		{
			// No copy of the vertices kept: the box of the bounds, as points along it.
			const FBox Box = Mesh->GetBoundingBox();
			for (int32 X = 0; X <= 16; ++X)
			{
				for (int32 Corner = 0; Corner < 4; ++Corner)
				{
					const FVector P(FMath::Lerp(Box.Min.X, Box.Max.X, X / 16.0), (Corner & 1) ? Box.Max.Y : Box.Min.Y, (Corner & 2) ? Box.Max.Z : Box.Min.Z);
					Points.Add(FVector3f(InWeapon.TransformPosition(P)));
				}
			}
		}
	};
	AddMesh(Asset, FTransform::Identity);
	TArray<USceneComponent*> Children;
	// A gun in its pieces for a reload (RL_Core): its loose parts move, in the hand or thrown open, so where they happen to
	// be now is no shape to keep (PR 737: a doomsday launcher's rocket on its way in made the gun 2 m long for good).
	if (!Asset->GetName().Contains(TEXT("RL_Core")))
	{
		Body->GetChildrenComponents(false, Children);
	}
	for (const USceneComponent* Child : Children)
	{
		if (const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child))
		{
			AddMesh(Part->GetStaticMesh(), Part->GetRelativeTransform());
		}
	}
	FMakeHumanShape& Shape = Cache.Add(Asset);
	ShapeFromPoints(Points, Shape);
	return Shape;
}

float HoldDraw::DrawnArmClip(const USkeletalMeshComponent* Mesh, bool bRight, const FTransform& Weapon, const FMakeHumanShape& Shape)
{
	const TCHAR* UpperName = bRight ? TEXT("upperarm_r") : TEXT("upperarm_l");
	const TCHAR* LowerName = bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l");
	const TCHAR* HandName = bRight ? TEXT("hand_r") : TEXT("hand_l");
	if (Shape.Num() == 0 || !HdHas(Mesh, UpperName) || !HdHas(Mesh, LowerName) || !HdHas(Mesh, HandName))
	{
		return 0.0f;
	}
	const FVector S = HdBone(Mesh, UpperName), E = HdBone(Mesh, LowerName), W = HdBone(Mesh, HandName);
	const double Size = Weapon.GetScale3D().GetAbsMax();
	TArray<colony::arm::Capsule> Items;
	TArray<colony::arm::ObstacleGroup> Groups;
	HdShapeToArm(Shape, Weapon, Size, Items, Groups);
	// The same flesh as the arm solver's (MakeHumanAnimInstance.cpp, MhArm...).
	const double Upper = FVector::Dist(S, E), Lower = FVector::Dist(E, W);
	colony::arm::ArmObstacles O;
	O.items = Items.GetData();
	O.count = Items.Num();
	O.groups = Groups.GetData();
	O.groupCount = Groups.Num();
	O.upperRadius = Upper * 0.16;
	O.lowerRadius = Lower * 0.14;
	O.handFree = Lower * 0.3;
	O.shoulderFree = Upper * 0.2;
	O.skin = 1.0;
	return static_cast<float>(colony::arm::armClip(colony::arm::V3{S.X, S.Y, S.Z}, colony::arm::V3{E.X, E.Y, E.Z}, colony::arm::V3{W.X, W.Y, W.Z}, O));
}

void HoldDraw::ApplyPinned(USkeletalMeshComponent* Mesh, const colony::WeaponHold& Hold, const FPinned& Pinned, uint8 Space, FName Anchor, float MainAlpha,
						   float OffAlpha, const FMakeHumanShape* Shape, const FVector* OffElbowWorld, float TuckWeight)
{
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	// The goals in the mesh's component space (a body's height scales its mesh: component units are world cm over it).
	const FTransform Comp = Mesh->GetComponentTransform();
	const double Scale = FMath::Max(static_cast<double>(Comp.GetScale3D().GetAbsMax()), 0.01);
	FTransform MainCS = Pinned.MainHand.GetRelativeTransform(Comp);
	MainCS.SetScale3D(FVector::OneVector);
	// AnchorFull: in the anchor bone's whole component-space transform (unit scale), so the goal turns with it.
	const bool bAnchorFull = static_cast<EMakeHumanGoalSpace>(Space) == EMakeHumanGoalSpace::AnchorFull && HdHas(Mesh, *Anchor.ToString());
	FTransform AnchorCS = FTransform::Identity;
	if (bAnchorFull)
	{
		AnchorCS = Mesh->GetSocketTransform(Anchor, RTS_Component);
		AnchorCS.SetScale3D(FVector::OneVector);
		MainCS = MainCS.GetRelativeTransform(AnchorCS);
	}
	else if (static_cast<EMakeHumanGoalSpace>(Space) == EMakeHumanGoalSpace::Anchor && HdHas(Mesh, *Anchor.ToString()))
	{
		MainCS.AddToTranslation(-Comp.InverseTransformPosition(Mesh->GetSocketLocation(Anchor)));
	}
	FTransform OffCS = Pinned.OffInMain;
	OffCS.SetTranslation(OffCS.GetTranslation() / Scale);
	OffCS.SetScale3D(FVector::OneVector);
	const bool bRight = Hold.hand != colony::HoldHand::Left;
	FMakeHumanHandGoal Main;
	Main.Alpha = FMath::Clamp(MainAlpha, 0.0f, 1.0f);
	Main.Space = static_cast<EMakeHumanGoalSpace>(Space);
	Main.Anchor = Anchor;
	Main.Target = MainCS;
	Main.bRotation = true;
	Main.bWeaponGrip = true;
	Main.bGun = Hold.grip == colony::HoldGrip::Gun;
	Main.bCurl = true;
	if (Shape && Shape->Num() > 0)
	{
		// The weapon's tubes in the main hand goal's own frame (component units: world cm over the body's scale).
		const double Size = Pinned.WeaponInHand.GetScale3D().GetAbsMax();
		FTransform InHand = Pinned.WeaponInHand;
		InHand.SetTranslation(InHand.GetTranslation() / Scale);
		InHand.SetScale3D(FVector(Size / Scale));
		const auto Move = [&InHand, Size, Scale](const FMakeHumanCapsule& C)
		{
			FMakeHumanCapsule T;
			T.A = InHand.TransformPosition(C.A);
			T.B = InHand.TransformPosition(C.B);
			T.Radius = static_cast<float>(C.Radius * Size / Scale);
			return T;
		};
		Main.Obstacles.Tubes.Reserve(Shape->Tubes.Num());
		for (const FMakeHumanCapsule& C : Shape->Tubes)
		{
			Main.Obstacles.Tubes.Add(Move(C));
		}
		for (const FMakeHumanShape::FGroup& G : Shape->Groups)
		{
			FMakeHumanShape::FGroup Moved = G;
			Moved.Bound = Move(G.Bound);
			Main.Obstacles.Groups.Add(Moved);
		}
	}
	Anim->SetHandGoal(bRight, Main);
	FMakeHumanHandGoal Off;
	Off.Alpha = Pinned.bOff ? FMath::Clamp(OffAlpha, 0.0f, 1.0f) : 0.0f;
	Off.bRotation = true;
	Off.bWeaponGrip = true;
	Off.bCurl = true;
	// Wrapped round the fore-end or shaft (a front hand left open under it read as resting on an open palm, PC 2026-11-20).
	Off.CurlWrap = 1.3f;
	Off.bFixedGrip = Hold.hasSupport || Hold.offRollFree >= 0.0f;
	if (OffElbowWorld)
	{
		// The other elbow tucked in where it is asked (a long gun carried under the arm: sneed 2026-12-03, "the left arm,
		// elbow in"), still swung round the gun if that line would put the forearm through it.
		Off.TuckWeight = FMath::Clamp(TuckWeight, 0.0f, 1.0f);
		Off.ElbowPoint = Mesh->GetComponentTransform().InverseTransformPosition(*OffElbowWorld);
	}
	if (Main.Alpha >= 0.5f || (Main.Alpha > 0.0f && Main.Alpha >= Off.Alpha))
	{
		// The weapon is at its place: the other hand goes to its own grip there, not after the main hand (whose turn
		// the wrist limits may have held back), so it stays on the fore-end.
		FTransform OffWorldCS = (Pinned.OffInMain * Pinned.MainHand).GetRelativeTransform(Comp);
		OffWorldCS.SetScale3D(FVector::OneVector);
		if (bAnchorFull)
		{
			OffWorldCS = OffWorldCS.GetRelativeTransform(AnchorCS);
		}
		else if (Main.Space == EMakeHumanGoalSpace::Anchor && HdHas(Mesh, *Anchor.ToString()))
		{
			OffWorldCS.AddToTranslation(-Comp.InverseTransformPosition(Mesh->GetSocketLocation(Anchor)));
		}
		Off.Space = Main.Space;
		Off.Anchor = Anchor;
		Off.Target = OffWorldCS;
		Off.RollFree = Pinned.OffRollFree;
		Off.RollAxis = Pinned.OffRollAxis;
		Off.RollPoint = Pinned.OffRollPoint / Scale;
	}
	else
	{
		// The main hand follows a clip (a swing): the other hand stays on the weapon in it.
		Off.Space = EMakeHumanGoalSpace::OtherHand;
		Off.Target = OffCS;
		if (Main.Alpha <= 0.0f)
		{
			// No place of the main hand carries the weapon's shape: it goes with this goal, in the main hand's own frame.
			Off.Obstacles = Main.Obstacles;
		}
	}
	Anim->SetHandGoal(!bRight, Off);
}

void HoldDraw::ReleaseHands(USkeletalMeshComponent* Mesh)
{
	if (UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		Anim->SetHandGoal(true, FMakeHumanHandGoal());
		Anim->SetHandGoal(false, FMakeHumanHandGoal());
	}
}

bool HoldDraw::MeasureDrawnArm(const USkeletalMeshComponent* Mesh, bool bRight, const FVector& Up, const FVector& Forward, const FVector& Right,
							   colony::arm::ArmAngles& Out)
{
	if (!HasHand(Mesh, bRight) || !HdHas(Mesh, bRight ? TEXT("upperarm_r") : TEXT("upperarm_l")) || !HdHas(Mesh, bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l")))
	{
		return false;
	}
	const auto V = [](const FVector& F) { return colony::arm::V3{F.X, F.Y, F.Z}; };
	const FVector S = HdBone(Mesh, bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
	const FVector E = HdBone(Mesh, bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l"));
	const FVector W = HdBone(Mesh, bRight ? TEXT("hand_r") : TEXT("hand_l"));
	const FVector M = HdBone(Mesh, bRight ? TEXT("middle_01_r") : TEXT("middle_01_l"));
	FTransform Fist;
	if (!FistFrame(Mesh, bRight, Fist))
	{
		return false;
	}
	// The palm's normal: from the fist's frame (x across the knuckles, z the fingers' way), out of the palm towards
	// the grip point it sets inside the curled fingers.
	const FVector Fingers = (M - W).GetSafeNormal();
	FVector Palm = FVector::CrossProduct(Fist.GetUnitAxis(EAxis::Z), Fist.GetUnitAxis(EAxis::X)).GetSafeNormal();
	const FVector Knuckles = (HdBone(Mesh, bRight ? TEXT("index_01_r") : TEXT("index_01_l")) + HdBone(Mesh, bRight ? TEXT("pinky_01_r") : TEXT("pinky_01_l"))) * 0.5;
	if (FVector::DotProduct(Fist.GetLocation() - Knuckles, Palm) < 0.0)
	{
		Palm = -Palm;
	}
	Palm = (Palm - Fingers * FVector::DotProduct(Palm, Fingers)).GetSafeNormal();
	const colony::arm::V3 Hinge = colony::arm::medialHinge(V(E - S), V(W - E), V(Up), V(Forward), V(Right), bRight);
	Out = colony::arm::measureArm(V(S), V(E), V(W), V(Fingers), V(Palm), Hinge);
	return true;
}
