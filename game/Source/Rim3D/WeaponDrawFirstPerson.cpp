// First person (docs/design/first-person.md): the gun of the person you play, held before their eyes by its own rule
// (colony::fp, data/defs/FirstPerson) and not where third person has it, with their own arms closed on it. The rule gives
// places in the view; the gun and the arms are put on the camera once it stands (OnHandsFinal, FMakeHumanViewNode). A part of
// UWeaponDrawSubsystem.

#include "WeaponDrawSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectGlobals.h"

#include "FreeHandSubsystem.h"
#include "GunRangeSubsystem.h"
#include "GunReloads.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "MeleePose.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SlowTime.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <string>
#include <utility>

namespace
{
	/** Times a second the arms go onto the gun and back to their animation. */
	constexpr float ViewGunArmsRate = 9.0f;
	/** How far ahead something may be and still push the gun back (metres). */
	constexpr double ViewGunRoomM = 1.6;
	/** A head's shadow: the middle of the head from the joint under the neck, and its size (cm at height 1). */
	const FVector ViewGunHeadAt(3.0, 0.0, 17.0);
	const FVector ViewGunHeadSize(19.0, 15.5, 23.0);
	const TCHAR* const ViewGunHeadMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	/** What was put on the head since it was hidden is looked for this often (seconds). */
	constexpr float ViewGunHeadEvery = 0.3f;

	colony::arm::V3 ViewGunV(const FVector& V) { return colony::arm::V3{V.X, V.Y, V.Z}; }
	FVector ViewGunF(const colony::arm::V3& V) { return FVector(V.x, V.y, V.z); }
	FQuat ViewGunQ(const colony::fp::Mat& M)
	{
		return FQuat(FMatrix(ViewGunF(M.x), ViewGunF(M.y), ViewGunF(M.z), FVector::ZeroVector)).GetNormalized();
	}
	FTransform ViewGunT(const colony::fp::Place& P) { return FTransform(ViewGunQ(P.turn), ViewGunF(P.at)); }

	/** A bow's model lies with its arrow along +z and its limbs along x: turned to lie like a gun, the shot along +x. */
	FQuat ViewGunBowTurn() { return FQuat(FMatrix(FVector::UpVector, -FVector::RightVector, FVector::ForwardVector, FVector::ZeroVector)); }

	/** The body standing in its rest pose, as colony::fp has it: x ahead, y right, z up, cm, with the arms' own lengths. */
	bool ViewGunRest(const USkeletalMeshComponent& Mesh, const AActor& Owner, const FFirstPersonBodyRead* Read, colony::fp::Rest& Out)
	{
		const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
		if (!Asset)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const FQuat Turn = Owner.GetActorQuat().Inverse() * Mesh.GetComponentQuat();
		const double Scale = Mesh.GetComponentScale().X;
		bool bWhole = true;
		const auto Joint = [&](const FString& Name, bool* bFound = nullptr) -> FVector
		{
			int32 Bone = Ref.FindBoneIndex(FName(*Name));
			if (bFound)
			{
				*bFound = Bone != INDEX_NONE;
			}
			else
			{
				bWhole = bWhole && Bone != INDEX_NONE;
			}
			FTransform T = FTransform::Identity;
			for (; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
			{
				T = T * Ref.GetRefBonePose()[Bone];
			}
			return Turn.RotateVector(T.GetLocation()) * Scale;
		};
		Out.neck = ViewGunV(Joint(TEXT("neck_01")));
		static const TCHAR* const Names[4] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* S = Side == 1 ? TEXT("r") : TEXT("l");
			const FVector C = Joint(FString::Printf(TEXT("clavicle_%s"), S));
			const FVector U = Joint(FString::Printf(TEXT("upperarm_%s"), S));
			const FVector L = Joint(FString::Printf(TEXT("lowerarm_%s"), S));
			const FVector H = Joint(FString::Printf(TEXT("hand_%s"), S));
			const FVector K = Joint(FString::Printf(TEXT("index_01_%s"), S));
			const auto Longer = [Read, Side, Scale](int32 Which, const FVector& A, const FVector& B)
			{
				const double Rest = FVector::Dist(A, B);
				return Read && Rest > 0.5 && Read->Length[Side][Which] > 0.0 ? FMath::Clamp(Read->Length[Side][Which] * Scale / Rest, 0.6, 1.7) : 1.0;
			};
			const FVector Shoulder = C + (U - C) * Longer(0, C, U);
			const FVector Elbow = Shoulder + (L - U) * Longer(1, U, L);
			const FVector Wrist = Elbow + (H - L) * Longer(2, L, H);
			const double Big = Longer(3, H, K);
			Out.clavicle[Side] = ViewGunV(C);
			Out.shoulder[Side] = ViewGunV(Shoulder);
			Out.elbow[Side] = ViewGunV(Elbow);
			Out.wrist[Side] = ViewGunV(Wrist);
			for (int32 F = 0; F < 5; ++F)
			{
				const TCHAR* Name = F < 4 ? Names[F] : TEXT("thumb");
				FVector P[4];
				for (int32 J = 0; J < 3; ++J)
				{
					P[J] = Joint(FString::Printf(TEXT("%s_%02d_%s"), Name, J + 1, S));
				}
				bool bTip = false;
				P[3] = Joint(FString::Printf(TEXT("%s_04_%s"), Name, S), &bTip);
				if (!bTip)
				{
					P[3] = P[2] + (P[2] - P[1]) * 0.9;
				}
				for (int32 J = 0; J < 4; ++J)
				{
					(F < 4 ? Out.finger[Side][F][J] : Out.thumb[Side][J]) = ViewGunV(Wrist + (P[J] - H) * Big);
				}
			}
		}
		return bWhole;
	}
}

bool UWeaponDrawSubsystem::IsFirstPersonBody(const ASimPawnActor& Actor, const colony::ThingView& View) const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Body = Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() == View.id ? Protagonist->GetBody() : nullptr;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	return Body && Body->IsFirstPerson() && Pawns && Pawns->FindPawn(View.id) == &Actor;
}

bool UWeaponDrawSubsystem::UpdateViewGun(ASimPawnActor& Actor, const colony::ThingView& View, FPawnWeapons& Pawn, FDisplayed& Shown, const FGunRangeGun* Art,
										 const colony::WeaponHold& Hold, float Size, float InHand, FTransform& OutWorld)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::DefDatabase* Defs = Bridge ? Bridge->GetDefs().get() : nullptr;
	const AProtagonistPawn* Player = GetWorld()->GetSubsystem<UProtagonistSubsystem>()->GetBody();
	const UCameraComponent* Camera = Player ? Player->GetCamera() : nullptr;
	const USkeletalMeshComponent* Mesh = Actor.GetMakeHumanMesh();
	const UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	const uint16 Severed = Actor.GetSeveredShown();
	if (!Defs || !Camera || !Anim || !Shown.Component.IsValid() || (Severed & (colony::kSeveredRightArm | colony::kSeveredRightForearm)) != 0 ||
		View.rollPhase != 0 || (Shown.bPila && IsThrowClip(View)))
	{
		return false;
	}
	FViewGun& Gun = ViewGun;
	const colony::Def& Def = Defs->get(Shown.Def);
	if (!Gun.bFound || Gun.Def != Shown.Def)
	{
		Gun.Hold = colony::fp::GunHold();
		Gun.Def = Shown.Def;
		Gun.bFound = colony::fp::gunHoldFor(*Defs, Def.defName(), Def.text("reloadFamily"), Def.flag("twoHanded") || Hold.hands == 2, Gun.Hold);
		Gun.State = colony::fp::State();
		if (!Gun.bFound)
		{
			return false;
		}
	}
	FFirstPersonBodyRead Read;
	const bool bRead = Anim->GetFirstPersonRead(Read);
	colony::fp::Rest Rest;
	if (!ViewGunRest(*Mesh, Actor, bRead ? &Read : nullptr, Rest))
	{
		return false;
	}
	Rest.size = Actor.GetBodyScale();

	// Its marked points, as it lies in the rule's frame.
	const bool bBow = Shown.bBow && Gun.Hold.draw > 0.0;
	const FQuat Lie = bBow ? ViewGunBowTurn() : FQuat::Identity;
	const auto Point = [&Lie, Size](const FVector& P) { return ViewGunV(Lie.RotateVector(P) * Size); };
	const FBox Bounds = Shown.Component->GetStaticMesh() ? Shown.Component->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-20.0), FVector(20.0));
	const FVector Main = Art ? Art->Grip : FVector(Hold.main.x, Hold.main.y, Hold.main.z);
	const FVector Sight = Art ? Art->Sight : FVector(Bounds.Min.X + 0.3 * (Bounds.Max.X - Bounds.Min.X), Bounds.GetCenter().Y, Bounds.Max.Z);
	FVector Off = Hold.hasOff ? FVector(Hold.off.x, Hold.off.y, Hold.off.z) : Main;
	if (bBow)
	{
		Off = BowNockRest(Shown);
	}
	colony::fp::Input In;
	const float Own = Rim3DSlowTime::OwnSeconds(GetWorld(), FrameDelta);
	In.seconds = Own;
	In.grip = Point(Main);
	In.offAt = Point(Off);
	In.sight = Point(Sight);
	In.muzzle = Point(Art ? Art->Muzzle : FVector(Bounds.Max.X, Bounds.GetCenter().Y, Bounds.GetCenter().Z));
	const GunReloads::FGun* Moving = GunReloads::Find(UTF8_TO_TCHAR(Def.defName().c_str()));
	const FVector* Butt = Moving ? Moving->Points.Find(TEXT("S_Stock")) : nullptr;
	// As tools/first_person/fp.py has it: the butt, or about where a pistol's or a rifle's wrist gives.
	In.stock = Butt ? Point(*Butt) : ViewGunV(FVector(In.muzzle.x > 35.0 ? -28.0 : -8.0, 0.0, 2.0) * Size);

	// The look, the feet and the trigger.
	In.aim = Player->GetAimBlend();
	In.pitch = FMath::Clamp(static_cast<double>(Player->GetPitch()), -89.0, 89.0);
	if (Gun.bLook && Own > 1.0e-4f)
	{
		In.yawRate = FMath::Clamp(FMath::FindDeltaAngleDegrees(static_cast<double>(Gun.LastYaw), static_cast<double>(Player->GetYaw())) / Own, -900.0, 900.0);
		In.pitchRate = FMath::Clamp((Player->GetPitch() - Gun.LastPitch) / Own, -900.0f, 900.0f);
	}
	Gun.LastYaw = Player->GetYaw();
	Gun.LastPitch = Player->GetPitch();
	const bool bRunning = Bridge->GetSpeed() > 0;
	const FVector2D Walk = bRunning ? Player->GetLocalVelocity() : FVector2D::ZeroVector;
	In.speed = Walk.Size();
	if (In.speed > 0.1)
	{
		const double Facing = FMath::DegreesToRadians(static_cast<double>(Player->GetYaw()));
		In.strafe = (Walk.Y * FMath::Cos(Facing) - Walk.X * FMath::Sin(Facing)) / In.speed;
	}
	In.sprint = Player->IsSprinting();
	const double Height = Actor.GetActorLocation().Z + Actor.GetJumpHeight();
	if (Gun.bLook && FrameDelta > 1.0e-4f)
	{
		// Falling (a jump, a ledge), and how hard it ends; stairs and slopes are slower than this.
		const double Down = (Gun.LastHeight - Height) / 100.0 / FrameDelta;
		const double Fell = Gun.Fall;
		Gun.Fall = FMath::Abs(Down) > 30.0 ? 0.0 : Down > 1.8 && (Actor.IsJumping() || Down > 3.2) ? Down : 0.0;
		In.fall = Gun.Fall;
		In.landed = Fell > 1.8 && Gun.Fall <= 0.0 ? Fell : 0.0;
	}
	Gun.LastHeight = Height;
	Gun.bLook = true;
	In.drawn = InHand;
	In.motion = AProtagonistPawn::GetFirstPersonMotion();
	In.shots = Pawn.RecoilShots;
	RecoilKicksDrawn += Pawn.RecoilShots;
	Pawn.RecoilShots = 0;
	Pawn.RecoilSteppedAt = -1.0f;
	In.kick = GetRecoilShare();
	In.seed = static_cast<uint32>(entt::to_integral(View.id)) * 2654435761u ^ View.weapon.value;

	// How much room there is ahead: a wall, a door, a person.
	{
		const FVector Origin = Bridge->GetWorldOrigin();
		const FVector A = (Player->GetViewLocation() - Origin) / 100.0;
		const FVector B = A + Player->GetViewDirection() * ViewGunRoomM;
		const colony::TraceHit Hit = Bridge->GetSim()->combat().trace(static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(A.Z),
			static_cast<float>(B.X), static_cast<float>(B.Y), static_cast<float>(B.Z), View.level, View.id,
			colony::CellPos{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), View.level});
		In.room = Hit.kind == colony::ProjectileHitKind::None ? 1000.0 : FVector::Dist(FVector(Hit.x, Hit.y, Hit.z), A) * 100.0;
	}

	// A reload: the gun's own steps, or the ones its hold says when it has no moving parts.
	const FReloadDraw& Draw = Pawn.Reload;
	Gun.Steps.clear();
	if (bBow)
	{
		In.pull = MeleePose::EaseInOut(Shown.BowPull);
		if (Shown.BowWait < 1.0f && !Gun.Hold.steps.empty())
		{
			Gun.Steps = Gun.Hold.steps;
			ViewGunOwnSteps(Gun, Shown.BowWait, In);
		}
	}
	else if (Draw.bOn && Draw.Gun && !Draw.Steps.IsEmpty() && Draw.Time >= 0.0f)
	{
		for (const GunReloads::FStep& Step : Draw.Steps)
		{
			colony::fp::ReloadStep& One = Gun.Steps.emplace_back();
			One.hand = Step.Hand == GunReloads::EHand::Away ? "away" : Step.Hand == GunReloads::EHand::Grip ? "grip" : TCHAR_TO_UTF8(*Step.Point);
			One.seconds = Step.Seconds;
			One.moves = Draw.Gun->Clips.IsValidIndex(Step.Clip);
			One.source = Step.Source;
			One.bolt = GunReloads::IsBoltStep(*Draw.Gun, Step);
		}
		In.reload.plan = Draw.bCycle ? 2 : Draw.bRanDry ? 1 : 0;
		In.reload.steps = &Gun.Steps;
		In.reload.step = FMath::Max(Draw.Pose.Step, 0);
		In.reload.share = Draw.Pose.StepShare;
		In.reload.handAt = Point(Draw.Pose.HandAt);
		In.reload.boltAt = Point(Draw.Pose.BoltHand > 0.0f ? Draw.Pose.BoltAt : Draw.Gun->Points.FindRef(TEXT("G_BoltHandle")));
	}
	else if (Draw.bOn && !Draw.Gun && !Draw.bCycle && !Gun.Hold.steps.empty())
	{
		Gun.Steps = Gun.Hold.steps;
		In.reload.plan = Draw.bRanDry && !Gun.Hold.keys[1].empty() ? 1 : 0;
		ViewGunOwnSteps(Gun, Draw.Share, In);
	}

	colony::fp::Drawn Now;
	colony::fp::step(Gun.Hold, Rest, In, Gun.State, Now);

	Gun.GunInView = FTransform(Lie) * ViewGunT(Now.gun);
	const FTransform OffIn = ViewGunT(Now.offInGun);
	const FTransform OffSpot = ViewGunT(Now.offSpotInGun);
	Gun.Carry = OffSpot.Inverse() * OffIn;
	Gun.Carry.SetTranslation(Gun.Carry.GetTranslation() / FMath::Max(Size, 0.1f));
	Gun.bSights = Gun.Hold.aims;
	Gun.Frame = GFrameCounter;
	Gun.WristShort = FMath::Max(static_cast<float>(Now.arm[0].shortBy) * (Now.offOn > 0.99 ? 1.0f : 0.0f), static_cast<float>(Now.arm[1].shortBy));

	FFirstPersonArms& Arms = Gun.Arms;
	Arms.Chest = ViewGunQ(Now.chest);
	Arms.Neck = ViewGunF(Now.neck);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::fp::Arm& From = Now.arm[Side];
		FFirstPersonArms::FArm& To = Arms.Arm[Side];
		To.Clavicle = ViewGunQ(From.clavicle);
		To.Upper = ViewGunQ(From.upper);
		To.Lower = ViewGunQ(From.lower);
		To.Hand = ViewGunQ(From.hand);
		for (int32 J = 0; J < 3; ++J)
		{
			for (int32 F = 0; F < 4; ++F)
			{
				To.Finger[F][J] = ViewGunQ(From.finger[F][J]);
			}
			To.Thumb[J] = ViewGunQ(From.thumb[J]);
		}
		To.Shoulder = ViewGunF(From.shoulder);
		To.Elbow = ViewGunF(From.elbow);
		To.Wrist = ViewGunF(From.wrist);
		To.Alpha = 1.0f;
	}
	// A shield keeps its arm, and an arm that is gone has nothing to hold.
	if (HasShieldOnArm(View) || (Severed & (colony::kSeveredLeftArm | colony::kSeveredLeftForearm)) != 0)
	{
		Arms.Arm[0].Alpha = 0.0f;
	}
	FTransform Eye = Camera->GetComponentTransform();
	Eye.SetScale3D(FVector::OneVector);
	OutWorld = Gun.GunInView * Eye;
	++ViewGunFrames;
	return true;
}

// The steps a hold gives a gun with no moving parts (Gun.Steps), `Share` of the way through all of them.
void UWeaponDrawSubsystem::ViewGunOwnSteps(FViewGun& Gun, float Share, colony::fp::Input& In)
{
	double Total = 0.0;
	for (const colony::fp::ReloadStep& Step : Gun.Steps)
	{
		Total += Step.seconds;
	}
	const auto Spot = [&Gun, &In](int32 Index) -> colony::arm::V3
	{
		if (Index < 0 || Index >= static_cast<int32>(Gun.Steps.size()))
		{
			return In.offAt;
		}
		const auto Mark = Gun.Hold.marks.find(Gun.Steps[static_cast<size_t>(Index)].hand);
		return Mark == Gun.Hold.marks.end() ? In.offAt : Mark->second;
	};
	double At = FMath::Clamp(static_cast<double>(Share), 0.0, 1.0) * Total;
	int32 Index = 0;
	while (Index + 1 < static_cast<int32>(Gun.Steps.size()) && At > Gun.Steps[static_cast<size_t>(Index)].seconds)
	{
		At -= Gun.Steps[static_cast<size_t>(Index)].seconds;
		++Index;
	}
	const colony::fp::ReloadStep& Step = Gun.Steps[static_cast<size_t>(Index)];
	const double Part = FMath::Clamp(At / FMath::Max(Step.seconds, 0.01), 0.0, 1.0);
	In.reload.plan = FMath::Max(In.reload.plan, 0);
	In.reload.steps = &Gun.Steps;
	In.reload.step = Index;
	In.reload.share = Part;
	const auto Away = [&Gun](int32 I) { return I >= 0 && I < static_cast<int32>(Gun.Steps.size()) && Gun.Steps[static_cast<size_t>(I)].hand == "away"; };
	if (Away(Index))
	{
		In.reload.handAt = Spot(Part > 0.5 ? Index + 1 : Index - 1);
	}
	else if (Away(Index - 1))
	{
		In.reload.handAt = Spot(Index);
	}
	else
	{
		const FVector From = ViewGunF(Spot(Index - 1));
		In.reload.handAt = ViewGunV(FMath::Lerp(From, ViewGunF(Spot(Index)), FMath::SmoothStep(0.0, 1.0, Part)));
	}
}

// The body the player looks out of: its head folded away (its shadow stays), its arms on the gun or as animated.
void UWeaponDrawSubsystem::UpdateViewBody()
{
	FViewGun& Gun = ViewGun;
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Player = Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	ASimPawnActor* Actor = Player && Player->IsFirstPerson() && Pawns ? Pawns->FindPawn(Protagonist->GetControlled()) : nullptr;
	USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
	UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	const float Own = Rim3DSlowTime::OwnSeconds(GetWorld(), FrameDelta);
	if (USkeletalMeshComponent* Old = Gun.Mesh.Get(); Old && Old != Mesh)
	{
		if (UMakeHumanAnimInstance* OldAnim = Cast<UMakeHumanAnimInstance>(Old->GetAnimInstance()))
		{
			OldAnim->SetFirstPerson(false);
		}
		// The free hand looks out of the same head: it lets it go itself.
		const UFreeHandSubsystem* FreeHand = GetWorld()->GetSubsystem<UFreeHandSubsystem>();
		if (FreeHand && FreeHand->IsOnFor(Old->GetOwner()))
		{
			return;  // asked again next frame
		}
		UFreeHandSubsystem::HideHead(Old, false, Gun.OnHead);
	}
	if (!Anim)
	{
		if (UStaticMeshComponent* Head = Gun.HeadShadow.Get())
		{
			Head->DestroyComponent();
		}
		Gun.HeadShadow.Reset();
		Gun.Mesh.Reset();
		Gun.bLook = false;
		Gun.Arms.Alpha = 0.0f;
		return;
	}
	const bool bNew = Gun.Mesh.Get() != Mesh;
	Gun.Mesh = Mesh;
	Gun.HeadAge += FrameDelta;
	if (bNew || Gun.HeadAge > ViewGunHeadEvery || !Anim->IsHeadHidden())
	{
		Gun.HeadAge = 0.0f;
		UFreeHandSubsystem::HideHead(Mesh, true, Gun.OnHead);
	}
	if (UStaticMeshComponent* Head = Gun.HeadShadow.Get(); !Head || Head->GetOwner() != Actor)
	{
		if (Head)
		{
			Head->DestroyComponent();
		}
		if (UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, ViewGunHeadMesh))
		{
			Head = MakeComponent(*Actor, Ball);
			Head->SetCastShadow(true);
			Head->SetCastHiddenShadow(true);
			Head->SetHiddenInGame(true);
			Gun.HeadShadow = Head;
		}
	}
	const bool bHolds = Gun.Frame == GFrameCounter;
	Gun.Arms.Alpha = bNew ? (bHolds ? 1.0f : 0.0f) : FMath::FInterpConstantTo(Gun.Arms.Alpha, bHolds ? 1.0f : 0.0f, Own, ViewGunArmsRate);
	Gun.Arms.View = Player->GetCamera();
	Anim->SetFirstPerson(true, Gun.Arms);
	HookFinalBones(Mesh, Protagonist->GetControlled());
	++ViewBodyFrames;
}

// The camera stands and the bones are made: the head's shadow over the neck.
void UWeaponDrawSubsystem::PlaceViewHead(const USkeletalMeshComponent& Mesh)
{
	UStaticMeshComponent* Head = ViewGun.HeadShadow.Get();
	const ASimPawnActor* Owner = Cast<ASimPawnActor>(Mesh.GetOwner());
	if (!Head || !Owner || Head->GetOwner() != Owner)
	{
		return;
	}
	const double Tall = Owner->GetBodyScale();
	const FVector Neck = Mesh.GetSocketLocation(TEXT("neck_01"));
	const FQuat Facing = Owner->GetActorQuat();
	Head->SetWorldTransform(FTransform(Facing, Neck + Facing.RotateVector(ViewGunHeadAt * Tall), ViewGunHeadSize * Tall / 100.0));
}

bool UWeaponDrawSubsystem::HidesCrosshair() const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Player = Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
	return Player && Player->IsFirstPerson() && Player->GetAimBlend() > 0.55f && ViewGun.bSights && ViewGun.Frame + 1 >= GFrameCounter;
}

bool UWeaponDrawSubsystem::GetSightDot(FLinearColor& Out) const
{
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const AProtagonistPawn* Player = Protagonist && Protagonist->IsDirectMode() ? Protagonist->GetBody() : nullptr;
	const colony::arm::V3& Dot = ViewGun.Hold.dot;
	if (!HidesCrosshair() || !Player || Player->GetAimBlend() < 0.97f || Player->IsScopeView() || ViewGun.State.reloading > 0.2 || ViewGun.State.wall > 0.05 ||
		Dot.x + Dot.y + Dot.z <= 0.0)
	{
		return false;
	}
	Out = FLinearColor(static_cast<float>(Dot.x), static_cast<float>(Dot.y), static_cast<float>(Dot.z));
	return true;
}

float UWeaponDrawSubsystem::GetViewScopeFov() const
{
	return ViewGun.Frame + 1 >= GFrameCounter ? static_cast<float>(ViewGun.Hold.scopeFov) : 0.0f;
}

float UWeaponDrawSubsystem::GetViewAimZoom() const
{
	return ViewGun.Frame + 1 >= GFrameCounter ? static_cast<float>(ViewGun.Hold.zoom) : 1.0f;
}
