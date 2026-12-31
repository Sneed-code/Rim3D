#include "MachineRig.h"

#include "Components/PoseableMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

DEFINE_LOG_CATEGORY_STATIC(LogSimMachineRig, Log, All);

namespace
{
	// The lead point is written to the trail each time it has moved this far (cm).
	constexpr float MachineRigTrailStepCm = 4.0f;
	// The trail is kept this many body lengths long.
	constexpr float MachineRigTrailBodies = 1.5f;
	// Steepest a segment ever tilts, degrees (a body on a slope steeper than this sags its segments onto it).
	constexpr float MachineRigMaxSlopeDeg = 35.0f;
	// Barrels spin this fast as a shot goes (degrees a second) and wind down over this many seconds.
	constexpr float MachineRigSpinPeakDeg = 2160.0f;
	constexpr float MachineRigSpinDecaySeconds = 0.7f;

	FName MachineRigName(const FJsonObject& Rig, const TCHAR* Field)
	{
		FString Value;
		return Rig.TryGetStringField(Field, Value) && !Value.IsEmpty() ? FName(*Value) : NAME_None;
	}

	float MachineRigNumber(const FJsonObject& Rig, const TCHAR* Field, float Default)
	{
		double Value = Default;
		Rig.TryGetNumberField(Field, Value);
		return static_cast<float>(Value);
	}

	/** Direction from a yaw and pitch, degrees. */
	FVector MachineRigDirection(float YawDeg, float PitchDeg)
	{
		const float Yaw = FMath::DegreesToRadians(YawDeg);
		const float Pitch = FMath::DegreesToRadians(PitchDeg);
		return FVector(FMath::Cos(Pitch) * FMath::Cos(Yaw), FMath::Cos(Pitch) * FMath::Sin(Yaw), FMath::Sin(Pitch));
	}

	float MachineRigPitchOf(const FVector& Dir)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.0, 1.0))));
	}

	/** Moves Value toward Wanted by at most Step. */
	float MachineRigStep(float Value, float Wanted, float Step)
	{
		return Value + FMath::Clamp(Wanted - Value, -Step, Step);
	}
}

bool FSimMachineRig::Read(const FJsonObject& Json)
{
	*this = FSimMachineRig();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Json.TryGetArrayField(TEXT("segments"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			Segments.Add(FName(*Value->AsString()));
		}
	}
	YawBone = MachineRigName(Json, TEXT("yaw"));
	PitchBone = MachineRigName(Json, TEXT("pitch"));
	SpinBone = MachineRigName(Json, TEXT("spin"));
	MuzzleBone = MachineRigName(Json, TEXT("muzzle"));
	YawLimitDeg = FMath::Clamp(MachineRigNumber(Json, TEXT("yawLimit"), YawLimitDeg), 0.0f, 180.0f);
	YawRateDeg = FMath::Max(MachineRigNumber(Json, TEXT("yawRate"), YawRateDeg), 1.0f);
	PitchMinDeg = MachineRigNumber(Json, TEXT("pitchMin"), PitchMinDeg);
	PitchMaxDeg = FMath::Max(MachineRigNumber(Json, TEXT("pitchMax"), PitchMaxDeg), PitchMinDeg);
	PitchRateDeg = FMath::Max(MachineRigNumber(Json, TEXT("pitchRate"), PitchRateDeg), 1.0f);
	BendYawDeg = FMath::Clamp(MachineRigNumber(Json, TEXT("bendYaw"), BendYawDeg), 0.0f, 90.0f);
	BendPitchDeg = FMath::Clamp(MachineRigNumber(Json, TEXT("bendPitch"), BendPitchDeg), 0.0f, 90.0f);
	Json.TryGetBoolField(TEXT("shootClip"), bShootClip);
	const TArray<TSharedPtr<FJsonValue>>* Stages = nullptr;
	if (Json.TryGetArrayField(TEXT("shed"), Stages))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Stages)
		{
			const TSharedPtr<FJsonObject> Stage = Value->AsObject();
			if (!Stage.IsValid())
			{
				continue;
			}
			FShed One;
			One.Below = MachineRigNumber(*Stage, TEXT("below"), 0.0f);
			const TArray<TSharedPtr<FJsonValue>>* Bones = nullptr;
			if (Stage->TryGetArrayField(TEXT("bones"), Bones))
			{
				for (const TSharedPtr<FJsonValue>& Bone : *Bones)
				{
					One.Bones.Add(FName(*Bone->AsString()));
				}
			}
			Shed.Add(One);
		}
		Shed.Sort([](const FShed& A, const FShed& B) { return A.Below > B.Below; });
	}
	const TSharedPtr<FJsonObject>* CoreJson = nullptr;
	if (Json.TryGetObjectField(TEXT("core"), CoreJson) && CoreJson && CoreJson->IsValid())
	{
		const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
		if ((*CoreJson)->TryGetArrayField(TEXT("keep"), Names))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Names)
			{
				CoreKeep.Add(FName(*Value->AsString()));
			}
		}
		if ((*CoreJson)->TryGetArrayField(TEXT("drop"), Names))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Names)
			{
				CoreDrop.Add(FName(*Value->AsString()));
			}
		}
	}
	for (const bool bArms : {false, true})
	{
		const TArray<TSharedPtr<FJsonValue>>* LegList = nullptr;
		if (!Json.TryGetArrayField(bArms ? TEXT("arms") : TEXT("legs"), LegList))
		{
			continue;
		}
		for (const TSharedPtr<FJsonValue>& Value : *LegList)
		{
			const TSharedPtr<FJsonObject> LegJson = Value->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* Bones = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Tip = nullptr;
			if (!LegJson.IsValid() || !LegJson->TryGetArrayField(TEXT("bones"), Bones) || !LegJson->TryGetArrayField(TEXT("tip"), Tip) || (Tip->Num() != 2 && Tip->Num() != 3))
			{
				continue;
			}
			FSimLegChain One;
			for (const TSharedPtr<FJsonValue>& Bone : *Bones)
			{
				One.Bones.Add(FName(*Bone->AsString()));
			}
			One.bTipBody = Tip->Num() == 3;
			if (One.bTipBody)
			{
				One.TipBody = FVector((*Tip)[0]->AsNumber(), (*Tip)[1]->AsNumber(), (*Tip)[2]->AsNumber());
			}
			else
			{
				One.Tip = FVector2D((*Tip)[0]->AsNumber(), (*Tip)[1]->AsNumber());
			}
			const TArray<TSharedPtr<FJsonValue>>* Fingers = nullptr;
			if (LegJson->TryGetArrayField(TEXT("fingers"), Fingers))
			{
				for (const TSharedPtr<FJsonValue>& Finger : *Fingers)
				{
					const TArray<TSharedPtr<FJsonValue>>& Two = Finger->AsArray();
					if (Two.Num() == 2)
					{
						One.Fingers.Emplace(FName(*Two[0]->AsString()), FName(*Two[1]->AsString()));
					}
				}
			}
			(bArms ? Arms : Legs).Add(MoveTemp(One));
		}
	}
	const auto ReadNumbers = [](const FJsonObject& From, const TCHAR* Key, TArray<TPair<FName, float>>& Out)
	{
		const TSharedPtr<FJsonObject>* Numbers = nullptr;
		if (From.TryGetObjectField(Key, Numbers) && Numbers && Numbers->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Numbers)->Values)
			{
				Out.Emplace(FName(*Pair.Key), static_cast<float>(Pair.Value->AsNumber()));
			}
		}
	};
	ReadNumbers(Json, TEXT("gait"), LegCarry.Gait);
	const TSharedPtr<FJsonObject>* CarryJson = nullptr;
	if (Json.TryGetObjectField(TEXT("carry"), CarryJson) && CarryJson && CarryJson->IsValid())
	{
		ReadNumbers(**CarryJson, TEXT("bow"), LegCarry.Bow);
		ReadNumbers(**CarryJson, TEXT("throw"), LegCarry.Throw);
		FString Bone;
		double Number = 0.0;
		LegCarry.NeckFrom = (*CarryJson)->TryGetStringField(TEXT("neckFrom"), Bone) ? FName(*Bone) : NAME_None;
		LegCarry.NeckTo = (*CarryJson)->TryGetStringField(TEXT("neckTo"), Bone) ? FName(*Bone) : NAME_None;
		LegCarry.NeckRoom = (*CarryJson)->TryGetNumberField(TEXT("neckRoom"), Number) ? static_cast<float>(Number) : 0.0f;
		LegCarry.FingerDeg.X = (*CarryJson)->TryGetNumberField(TEXT("fingerNear"), Number) ? Number : 0.0;
		LegCarry.FingerDeg.Y = (*CarryJson)->TryGetNumberField(TEXT("fingerFar"), Number) ? Number : 0.0;
		LegCarry.BlendSeconds = (*CarryJson)->TryGetNumberField(TEXT("blendSeconds"), Number) ? static_cast<float>(Number) : 0.0f;
		LegCarry.TurnDeg = (*CarryJson)->TryGetNumberField(TEXT("turnDeg"), Number) ? static_cast<float>(Number) : 0.0f;
		LegCarry.LeavesAt = (*CarryJson)->TryGetNumberField(TEXT("leaves"), Number) ? static_cast<float>(Number) : 0.0f;
		LegCarry.TouchesAt = (*CarryJson)->TryGetNumberField(TEXT("touches"), Number) ? static_cast<float>(Number) : 0.0f;
		FString Steps;
		LegCarry.bOwnSteps = (*CarryJson)->TryGetStringField(TEXT("steps"), Steps) && Steps == TEXT("own");
		FString MadeOf;
		LegCarry.Stuff = (*CarryJson)->TryGetStringField(TEXT("madeOf"), MadeOf) ? HardBreak::FromName(MadeOf) : EHardStuff::None;
		LegCarry.bFlesh = (*CarryJson)->HasField(TEXT("flesh")) || LegCarry.Stuff != EHardStuff::None;
		const TArray<TSharedPtr<FJsonValue>>* Flesh = nullptr;
		if ((*CarryJson)->TryGetArrayField(TEXT("flesh"), Flesh) && Flesh && Flesh->Num() >= 3)
		{
			LegCarry.Skin = FLinearColor(static_cast<float>((*Flesh)[0]->AsNumber()), static_cast<float>((*Flesh)[1]->AsNumber()), static_cast<float>((*Flesh)[2]->AsNumber()));
		}
		LegCarry.bClimbs = (*CarryJson)->HasField(TEXT("climbs"));
		LegCarry.bMelts = (*CarryJson)->HasField(TEXT("melts"));
		const TArray<TSharedPtr<FJsonValue>>* LimpJson = nullptr;
		if ((*CarryJson)->TryGetArrayField(TEXT("limp"), LimpJson) && LimpJson)
		{
			for (const TSharedPtr<FJsonValue>& One : *LimpJson)
			{
				const TArray<TSharedPtr<FJsonValue>>* Words = nullptr;
				if (One.IsValid() && One->TryGetArray(Words) && Words && Words->Num() == 2)
				{
					LegCarry.Limp.Emplace((*Words)[0]->AsString(), (*Words)[1]->AsString());
				}
			}
		}
	}
	const TSharedPtr<FJsonObject>* SeverJson = nullptr;
	if (Json.TryGetObjectField(TEXT("sever"), SeverJson) && SeverJson && SeverJson->IsValid())
	{
		// Health.h's SeveredBits by name.
		struct FSeverName
		{
			const TCHAR* Key;
			uint16 Value;
		};
		static const FSeverName Names[] = {
			{TEXT("leftForearm"), 1u << 0}, {TEXT("leftArm"), 1u << 1}, {TEXT("rightForearm"), 1u << 2}, {TEXT("rightArm"), 1u << 3},
			{TEXT("leftLowerLeg"), 1u << 4}, {TEXT("leftLeg"), 1u << 5}, {TEXT("rightLowerLeg"), 1u << 6}, {TEXT("rightLeg"), 1u << 7},
			{TEXT("head"), 1u << 8}};
		for (const FSeverName& Name : Names)
		{
			const TArray<TSharedPtr<FJsonValue>>* Bones = nullptr;
			if (!(*SeverJson)->TryGetArrayField(Name.Key, Bones))
			{
				continue;
			}
			FSever One;
			One.Bit = Name.Value;
			for (const TSharedPtr<FJsonValue>& Bone : *Bones)
			{
				One.Bones.Add(FName(*Bone->AsString()));
			}
			Sever.Add(One);
		}
	}
	return IsSet();
}

bool FSimMachineRigState::Init(const FSimMachineRig& InRig, const USkeletalMesh& Mesh)
{
	Rig = InRig;
	bReady = false;
	const FReferenceSkeleton& Ref = Mesh.GetRefSkeleton();
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	RestCS.SetNum(Local.Num());
	for (int32 Bone = 0; Bone < Local.Num(); ++Bone)
	{
		const int32 Parent = Ref.GetParentIndex(Bone);
		RestCS[Bone] = Parent == INDEX_NONE ? Local[Bone] : Local[Bone] * RestCS[Parent];
	}
	const auto Find = [&Ref, &Mesh](FName Name) -> int32
	{
		if (Name.IsNone())
		{
			return INDEX_NONE;
		}
		const int32 Index = Ref.FindBoneIndex(Name);
		if (Index == INDEX_NONE)
		{
			UE_LOG(LogSimMachineRig, Warning, TEXT("%s has no bone %s for its rig (assets/animal_art.json): the rig is off"), *Mesh.GetName(), *Name.ToString());
		}
		return Index;
	};
	SegmentBones.Reset();
	Spacing.Reset();
	for (const FName& Name : Rig.Segments)
	{
		const int32 Index = Find(Name);
		if (Index == INDEX_NONE)
		{
			return false;
		}
		Spacing.Add(SegmentBones.Num() == 0 ? 0.0f : static_cast<float>(FVector::Dist(RestCS[SegmentBones.Last()].GetLocation(), RestCS[Index].GetLocation())));
		SegmentBones.Add(Index);
	}
	YawIndex = Find(Rig.YawBone);
	PitchIndex = Find(Rig.PitchBone);
	SpinIndex = Find(Rig.SpinBone);
	MuzzleIndex = Find(Rig.MuzzleBone);
	if ((!Rig.YawBone.IsNone() && YawIndex == INDEX_NONE) || (!Rig.PitchBone.IsNone() && PitchIndex == INDEX_NONE) ||
		(!Rig.SpinBone.IsNone() && SpinIndex == INDEX_NONE))
	{
		return false;
	}
	// The gun's rest forward: pitch (or yaw) bone to muzzle; without a muzzle, the way the front segment faces
	// (opposite the segment chain).
	const int32 From = PitchIndex != INDEX_NONE ? PitchIndex : YawIndex;
	if (From != INDEX_NONE && MuzzleIndex != INDEX_NONE)
	{
		GunForwardRest = (RestCS[MuzzleIndex].GetLocation() - RestCS[From].GetLocation()).GetSafeNormal();
	}
	else if (SegmentBones.Num() >= 2)
	{
		GunForwardRest = (RestCS[SegmentBones[0]].GetLocation() - RestCS[SegmentBones.Last()].GetLocation()).GetSafeNormal2D();
	}
	if (GunForwardRest.IsNearlyZero())
	{
		GunForwardRest = FVector::ForwardVector;
	}
	Trail.Reset();
	bReady = true;
	return true;
}

void FSimMachineRigState::ResetTrail(const FVector& Lead, const FVector& BackDir, float Length)
{
	Trail.Reset();
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Length / 25.0f), 2, 400);
	for (int32 Step = Steps; Step >= 1; --Step)
	{
		Trail.Add(Lead + BackDir * (Length * Step / Steps));
	}
	Trail.Add(Lead);
}

FVector FSimMachineRigState::TrailPoint(const FVector& Lead, float Back) const
{
	FVector From = Lead;
	float Left = Back;
	FVector LastDir = FVector::ZeroVector;
	for (int32 Index = Trail.Num() - 1; Index >= 0; --Index)
	{
		const FVector To = Trail[Index];
		const float Length = static_cast<float>(FVector::Dist(From, To));
		if (Length > KINDA_SMALL_NUMBER)
		{
			LastDir = (To - From) / Length;
			if (Length >= Left)
			{
				return From + LastDir * Left;
			}
			Left -= Length;
		}
		From = To;
	}
	return From + LastDir * Left;
}

void FSimMachineRigState::Apply(UPoseableMeshComponent& Posed, const FVector& ActorLocation, bool bTeleported, const FVector* AimAt,
	bool bFired, bool bAlive, float GameDelta)
{
	if (!bReady || Posed.GetNumBones() != RestCS.Num())
	{
		return;
	}
	const FTransform CompT = Posed.GetComponentTransform();
	const float Scale = static_cast<float>(CompT.GetMaximumAxisScale());
	// The clip's pose of every bone we move, before we move any (moving a bone moves its children).
	const auto ClipCS = [&Posed](int32 Bone) { return Posed.GetBoneTransformByName(Posed.GetBoneName(Bone), EBoneSpaces::ComponentSpace); };

	// --- Segments: follow the leader along the trail.
	MaxBendDeg = 0.0f;
	if (SegmentBones.Num() >= 2)
	{
		const int32 Count = SegmentBones.Num();
		TArray<FTransform> Clip;
		Clip.Reserve(Count);
		for (int32 Bone : SegmentBones)
		{
			Clip.Add(ClipCS(Bone));
		}
		const FVector LeadRest = RestCS[SegmentBones[0]].GetLocation();
		FVector Lead = CompT.TransformPosition(FVector(LeadRest.X, LeadRest.Y, 0.0));
		Lead.Z = ActorLocation.Z;
		const FVector BackRestCS = (RestCS[SegmentBones.Last()].GetLocation() - LeadRest).GetSafeNormal2D();
		const FVector BackWorld = CompT.TransformVectorNoScale(BackRestCS).GetSafeNormal2D();
		float BodyLength = 0.0f;
		for (float Gap : Spacing)
		{
			BodyLength += Gap * Scale;
		}
		if (bTeleported || Trail.Num() < 2)
		{
			ResetTrail(Lead, BackWorld, BodyLength * MachineRigTrailBodies);
		}
		else if (FVector::Dist(Trail.Last(), Lead) >= MachineRigTrailStepCm)
		{
			Trail.Add(Lead);
			// Drop what is longer ago than the body needs.
			float Kept = 0.0f;
			for (int32 Index = Trail.Num() - 1; Index > 0; --Index)
			{
				Kept += static_cast<float>(FVector::Dist(Trail[Index], Trail[Index - 1]));
				if (Kept > BodyLength * MachineRigTrailBodies)
				{
					Trail.RemoveAt(0, Index - 1);
					break;
				}
			}
		}

		// Ground points under each joint and the direction each segment lies in (toward the next one back), world.
		TArray<FVector> Ground;
		TArray<FVector> Dirs;
		Ground.Add(Lead);
		float PrevYaw = static_cast<float>(BackWorld.Rotation().Yaw);
		float PrevPitch = 0.0f;
		float Back = 0.0f;
		for (int32 Index = 1; Index < Count; ++Index)
		{
			const float Gap = Spacing[Index] * Scale;
			Back += Gap;
			const FVector Toward = TrailPoint(Lead, Back) - Ground.Last();
			float Yaw = Toward.SizeSquared2D() > 1.0 ? static_cast<float>(Toward.Rotation().Yaw) : PrevYaw;
			const float Turn = FMath::Clamp(FMath::FindDeltaAngleDegrees(PrevYaw, Yaw), -Rig.BendYawDeg, Rig.BendYawDeg);
			Yaw = PrevYaw + Turn;
			float Pitch = MachineRigPitchOf(Toward.GetSafeNormal());
			Pitch = FMath::Clamp(Pitch, PrevPitch - Rig.BendPitchDeg, PrevPitch + Rig.BendPitchDeg);
			Pitch = FMath::Clamp(Pitch, -MachineRigMaxSlopeDeg, MachineRigMaxSlopeDeg);
			const FVector Dir = MachineRigDirection(Yaw, Pitch);
			MaxBendDeg = FMath::Max(MaxBendDeg, FMath::Abs(Turn));
			Ground.Add(Ground.Last() + Dir * Gap);
			Dirs.Add(Dir);
			PrevYaw = Yaw;
			PrevPitch = Pitch;
		}
		// Copy first: TArray::Add of its own element asserts (it may reallocate under the reference).
		const FVector LastDir = Dirs.Num() > 0 ? Dirs.Last() : BackWorld;
		Dirs.Add(LastDir);

		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Bone = SegmentBones[Index];
			const FVector Next = Index + 1 < Count ? RestCS[SegmentBones[Index + 1]].GetLocation() : RestCS[Bone].GetLocation() + (RestCS[Bone].GetLocation() - RestCS[SegmentBones[Index - 1]].GetLocation());
			const FVector RestDir = (Next - RestCS[Bone].GetLocation()).GetSafeNormal();
			const FVector DirCS = CompT.InverseTransformVectorNoScale(Dirs[Index]).GetSafeNormal();
			const FQuat Delta = FQuat::FindBetweenNormals(RestDir, DirCS);
			const FVector GroundCS = CompT.InverseTransformPosition(Ground[Index]);
			const FVector RestLoc = RestCS[Bone].GetLocation();
			// The clip's own rise and sway (the caterpillar wave, the death sag) on top of where the path puts it.
			const FVector ClipOffset = Clip[Index].GetLocation() - RestLoc;
			const FVector Location = FVector(GroundCS.X, GroundCS.Y, GroundCS.Z + RestLoc.Z) + Delta.RotateVector(ClipOffset);
			const FTransform Pose(Delta * Clip[Index].GetRotation(), Location, Clip[Index].GetScale3D());
			Posed.SetBoneTransformByName(Posed.GetBoneName(Bone), Pose, EBoneSpaces::ComponentSpace);
		}
	}

	// --- Turret / waist: yaw toward the target.
	const FVector Up = FVector::UpVector;
	const float YawStep = Rig.YawRateDeg * GameDelta;
	if (YawIndex != INDEX_NONE)
	{
		const FTransform Now = ClipCS(YawIndex);
		const FQuat Carried = Now.GetRotation() * RestCS[YawIndex].GetRotation().Inverse();
		const FVector Forward = Carried.RotateVector(GunForwardRest).GetSafeNormal2D();
		float Wanted = 0.0f;
		if (AimAt && bAlive)
		{
			const FVector To = CompT.InverseTransformPosition(*AimAt) - Now.GetLocation();
			if (To.SizeSquared2D() > 1.0)
			{
				const FVector Flat = To.GetSafeNormal2D();
				Wanted = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Forward, Flat).Z, FVector::DotProduct(Forward, Flat))));
			}
		}
		if (bAlive)
		{
			if (Rig.YawLimitDeg >= 179.0f)
			{
				// All the way round: the short way.
				TurretRelDeg = static_cast<float>(FRotator::NormalizeAxis(static_cast<double>(TurretRelDeg + FMath::Clamp(FMath::FindDeltaAngleDegrees(TurretRelDeg, Wanted), -YawStep, YawStep))));
			}
			else
			{
				TurretRelDeg = MachineRigStep(TurretRelDeg, FMath::Clamp(Wanted, -Rig.YawLimitDeg, Rig.YawLimitDeg), YawStep);
			}
		}
		const FVector Axis = Carried.RotateVector(Up).GetSafeNormal();
		const FQuat Turn(Axis, FMath::DegreesToRadians(TurretRelDeg));
		Posed.SetBoneTransformByName(Posed.GetBoneName(YawIndex), FTransform(Turn * Now.GetRotation(), Now.GetLocation(), Now.GetScale3D()), EBoneSpaces::ComponentSpace);
	}

	// --- Gun: pitch toward the target within its limits.
	if (PitchIndex != INDEX_NONE)
	{
		const FTransform Now = ClipCS(PitchIndex);
		const FQuat Carried = Now.GetRotation() * RestCS[PitchIndex].GetRotation().Inverse();
		const FVector Forward = Carried.RotateVector(GunForwardRest).GetSafeNormal();
		float Wanted = 0.0f;
		if (AimAt && bAlive)
		{
			const FVector To = CompT.InverseTransformPosition(*AimAt) - Now.GetLocation();
			const float Elevation = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(To.Z, To.Size2D())));
			Wanted = Elevation - MachineRigPitchOf(Forward);
		}
		if (bAlive)
		{
			PitchRelDeg = MachineRigStep(PitchRelDeg, FMath::Clamp(Wanted, Rig.PitchMinDeg, Rig.PitchMaxDeg), Rig.PitchRateDeg * GameDelta);
		}
		const FVector Axis = FVector::CrossProduct(Forward, Carried.RotateVector(Up)).GetSafeNormal();
		if (!Axis.IsNearlyZero())
		{
			const FQuat Tilt(Axis, FMath::DegreesToRadians(PitchRelDeg));
			Posed.SetBoneTransformByName(Posed.GetBoneName(PitchIndex), FTransform(Tilt * Now.GetRotation(), Now.GetLocation(), Now.GetScale3D()), EBoneSpaces::ComponentSpace);
		}
	}

	// --- Barrels: spin up on a shot, wind down after.
	if (SpinIndex != INDEX_NONE)
	{
		if (bFired && bAlive)
		{
			SpinRateDeg = MachineRigSpinPeakDeg;
		}
		SpinRateDeg *= FMath::Exp(-GameDelta / MachineRigSpinDecaySeconds);
		SpinDeg = FMath::Fmod(SpinDeg + SpinRateDeg * GameDelta, 360.0f);
		const FTransform Now = ClipCS(SpinIndex);
		const FQuat Carried = Now.GetRotation() * RestCS[SpinIndex].GetRotation().Inverse();
		const FVector Axis = Carried.RotateVector(GunForwardRest).GetSafeNormal();
		const FQuat Spin(Axis, FMath::DegreesToRadians(SpinDeg));
		Posed.SetBoneTransformByName(Posed.GetBoneName(SpinIndex), FTransform(Spin * Now.GetRotation(), Now.GetLocation(), Now.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
}

void FSimMachineRigState::ApplyShed(UPoseableMeshComponent& Posed, float WholeHealth, TArray<FVector>& OutNewlyLost, TArray<FName>* OutNewBones)
{
	if (!bReady || Posed.GetNumBones() != RestCS.Num())
	{
		return;
	}
	for (int32 Stage = 0; Stage < Rig.Shed.Num(); ++Stage)
	{
		const bool bGone = Stage < ShedStages || WholeHealth < Rig.Shed[Stage].Below;
		if (!bGone)
		{
			break;
		}
		const bool bNew = Stage >= ShedStages;
		for (const FName& Bone : Rig.Shed[Stage].Bones)
		{
			if (Posed.GetBoneIndex(Bone) == INDEX_NONE)
			{
				continue;
			}
			if (bNew)
			{
				OutNewlyLost.Add(Posed.GetBoneLocationByName(Bone, EBoneSpaces::WorldSpace));
				if (OutNewBones)
				{
					OutNewBones->Add(Bone);
				}
				++PartsLost;
			}
			// Gone: the bone and everything on it shrunk to nothing (rigid plates, so they simply vanish).
			Posed.SetBoneScaleByName(Bone, FVector(0.001), EBoneSpaces::ComponentSpace);
		}
		ShedStages = FMath::Max(ShedStages, Stage + 1);
	}
}

void FSimMachineRigState::ApplySever(UPoseableMeshComponent& Posed, uint16 Severed, TArray<FVector>& OutNewlyLost, TArray<FName>* OutNewBones)
{
	if (!bReady || Posed.GetNumBones() != RestCS.Num())
	{
		return;
	}
	for (const FSimMachineRig::FSever& One : Rig.Sever)
	{
		if ((Severed & One.Bit) == 0)
		{
			continue;
		}
		const bool bNew = (SeveredShown & One.Bit) == 0;
		for (const FName& Bone : One.Bones)
		{
			if (Posed.GetBoneIndex(Bone) == INDEX_NONE)
			{
				continue;
			}
			if (bNew)
			{
				OutNewlyLost.Add(Posed.GetBoneLocationByName(Bone, EBoneSpaces::WorldSpace));
				if (OutNewBones)
				{
					OutNewBones->Add(Bone);
				}
				++PartsLost;
			}
			Posed.SetBoneScaleByName(Bone, FVector(0.001), EBoneSpaces::ComponentSpace);
		}
		SeveredShown |= One.Bit;
	}
}

bool FSimMachineRigState::GetMuzzle(UPoseableMeshComponent& Posed, FVector& Out) const
{
	if (!bReady || MuzzleIndex == INDEX_NONE)
	{
		return false;
	}
	Out = Posed.GetBoneLocationByName(Posed.GetBoneName(MuzzleIndex), EBoneSpaces::WorldSpace);
	return true;
}
