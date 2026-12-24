#include "ExecutionSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Executions.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include "BloodSubsystem.h"
#include "BodyTubes.h"
#include "FightSubsystem.h"
#include "GoreGibActor.h"
#include "KeyBindings.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SeveredPieceActor.h"
#include "ShooterFeelSubsystem.h"
#include "SimSubsystem.h"

#include <algorithm>

static TAutoConsoleVariable<int32> GExecutionCamera(TEXT("Execution.Camera"), 1,
	TEXT("1: the camera looks for a clear view of the player's own executions. 0: it stays where it is."), ECVF_Default);

namespace
{
	constexpr double ExecHoldSeconds = 0.30;      // X held this long: the long one
	constexpr float ExecCameraIn = 0.75f;         // seconds
	constexpr float ExecCameraOut = 0.45f;
	constexpr float ExecCameraFov = 60.0f;
	constexpr float ExecCameraDrift = 5.0f;       // degrees a second round the two, so that it isn't a still
	constexpr double ExecCameraRadius = 14.0;     // cm: room round the camera, so no wall is cut open
	constexpr float ExecBlockedSeconds = 0.35f;   // out of sight this long: another view is looked for
	constexpr int32 ExecViews = 16;
	constexpr double ExecLieMetres = 45.0;        // bodies this near the player tell the sim how they lie
	constexpr double ExecFistHalf = 16.0;         // cm of the weapon round a fist that the no-clipping rule leaves alone

	// The victim's joints in the order the sim's tracks count them (tools/executions/export.py), by the bodies' own names.
	FName ExecBone(const std::string& Clip)
	{
		static const TMap<FString, FName> Names = {{TEXT("Hips"), TEXT("pelvis")}, {TEXT("Spine1"), TEXT("spine_02")}, {TEXT("Spine2"), TEXT("spine_03")},
			{TEXT("Neck"), TEXT("neck_01")}, {TEXT("Head"), TEXT("head")}, {TEXT("LeftArm"), TEXT("upperarm_l")}, {TEXT("RightArm"), TEXT("upperarm_r")},
			{TEXT("LeftForeArm"), TEXT("lowerarm_l")}, {TEXT("RightForeArm"), TEXT("lowerarm_r")}, {TEXT("LeftUpLeg"), TEXT("thigh_l")},
			{TEXT("RightUpLeg"), TEXT("thigh_r")}, {TEXT("LeftHand"), TEXT("hand_l")}, {TEXT("RightHand"), TEXT("hand_r")}, {TEXT("LeftFoot"), TEXT("foot_l")},
			{TEXT("RightFoot"), TEXT("foot_r")}};
		const FName* Found = Names.Find(FString(UTF8_TO_TCHAR(Clip.c_str())));
		return Found ? *Found : FName(NAME_None);
	}

	colony::execfit::V3 ExecV(const FVector& P) { return colony::execfit::V3{P.X, P.Y, P.Z}; }
	FVector ExecF(const colony::execfit::V3& P) { return FVector(P.x, P.y, P.z); }

	const colony::MotionView* ExecMotion(const colony::Snapshot& Snapshot, const colony::ThingView& View)
	{
		return View.motion >= 0 && static_cast<size_t>(View.motion) < Snapshot.motions.size() ? &Snapshot.motions[static_cast<size_t>(View.motion)] : nullptr;
	}
}

bool UExecutionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UExecutionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UExecutionSubsystem, STATGROUP_Tickables);
}

void UExecutionSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	if (USimSubsystem* Source = InCollection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Source;
		EventHandle = Source->OnSimEvent.AddUObject(this, &UExecutionSubsystem::OnSimEvent);
	}
	InCollection.InitializeDependency<USimPawnSubsystem>();
}

void UExecutionSubsystem::Deinitialize()
{
	if (USimSubsystem* Source = BridgeSource.Get())
	{
		Source->OnSimEvent.Remove(EventHandle);
	}
	Super::Deinitialize();
}

UExecutionSubsystem* UExecutionSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UExecutionSubsystem>() : nullptr;
}

bool UExecutionSubsystem::IsPlaying(const colony::ThingView& View)
{
	return (View.executing != colony::kNoEntity || View.executedBy != colony::kNoEntity) && View.motion >= 0;
}

bool UExecutionSubsystem::GetPlace(const USimSubsystem& Bridge, const colony::ThingView& View, FExecutionPlace& Out)
{
	const colony::MotionView* Now = IsPlaying(View) ? ExecMotion(Bridge.GetCurrentSnapshot(), View) : nullptr;
	if (!Now)
	{
		return false;
	}
	Out.bKiller = View.executing != colony::kNoEntity;
	Out.With = Now->with;
	Out.Motion = Now;
	Out.Seconds = Now->sync;
	const double To = FMath::RadiansToDegrees(FMath::Atan2(Now->faceY, Now->faceX));
	Out.Yaw = static_cast<float>(To);
	const colony::Snapshot& Last = Bridge.GetPreviousSnapshot();
	const colony::ThingView* Then = Last.find(View.id);
	const colony::MotionView* Before = Then && IsPlaying(*Then) ? ExecMotion(Last, *Then) : nullptr;
	if (Before && Before->def == Now->def && Before->sync <= Now->sync)
	{
		const float Alpha = FMath::Clamp(Bridge.GetBlendAlpha(), 0.0f, 1.0f);
		const double From = FMath::RadiansToDegrees(FMath::Atan2(Before->faceY, Before->faceX));
		Out.Seconds = FMath::Lerp(Before->sync, Now->sync, Alpha);
		Out.Yaw = static_cast<float>(From + FMath::FindDeltaAngleDegrees(From, To) * Alpha);
	}
	return true;
}

const colony::execfit::Book& UExecutionSubsystem::GetBook() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const std::shared_ptr<const colony::DefDatabase> Defs = Bridge ? Bridge->GetDefs() : nullptr;
	if (Defs && BookFor != Defs.get())
	{
		BookFor = Defs.get();
		Book = colony::execfit::Book::read(*Defs);
	}
	return Book;
}

bool UExecutionSubsystem::FrameOf(const ASimPawnActor& Killer, const colony::ThingView& View, FExecutionPlace& Place, const colony::execfit::Track*& Track,
	colony::execfit::Frame& Out, std::vector<colony::execfit::V3>& Joints) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Bridge->GetDefs() || !Pawns || View.executing == colony::kNoEntity || !GetPlace(*Bridge, View, Place) ||
		FMath::Abs(View.executionHeadX) + FMath::Abs(View.executionHeadY) < 0.1f)
	{
		return false;
	}
	const colony::execfit::Book& Moves = GetBook();
	Track = Moves.find(Bridge->GetDefs()->get(Place.Motion->def).defName());
	const ASimPawnActor* Victim = Pawns->FindPawn(View.executing);
	const USkeletalMeshComponent* Mesh = Victim ? Victim->GetDecalMesh() : nullptr;
	if (!Track || !Mesh)
	{
		return false;
	}
	const FVector Ahead = FVector(View.executionHeadX, View.executionHeadY, 0.0).GetSafeNormal();
	Out.origin = ExecV(Bridge->SimToWorld(View.executionX, View.executionY, View.level));
	Out.ahead = ExecV(Ahead);
	Out.right = ExecV(FVector(-Ahead.Y, Ahead.X, 0.0));
	Out.up = ExecV(FVector::UpVector);
	Out.unit = 100.0;
	Out.size = 0.5 * (Killer.GetBodyScale() + Victim->GetBodyScale());
	Joints.clear();
	for (const std::string& Bone : Moves.bones)
	{
		const FName Name = ExecBone(Bone);
		if (Name.IsNone() || Mesh->GetBoneIndex(Name) == INDEX_NONE)
		{
			return false;
		}
		Joints.push_back(ExecV(Mesh->GetBoneLocation(Name)));
	}
	return true;
}

bool UExecutionSubsystem::GetWeapon(const ASimPawnActor& Killer, const colony::ThingView& View, float ReachCm, float BehindCm, colony::execfit::Weapon& Out, float& OutSlid, float& OutWeight)
{
	FExecutionPlace Place;
	const colony::execfit::Track* Track = nullptr;
	colony::execfit::Frame Frame;
	std::vector<colony::execfit::V3> Joints;
	if (!FrameOf(Killer, View, Place, Track, Frame, Joints))
	{
		return false;
	}
	// A longer shaft is held further back, so that its point is as far from the fists as in the move.
	const double Slid = colony::execfit::slide(*Track, Frame, ReachCm, BehindCm);
	const double Reach = ReachCm + Slid;
	const double Behind = FMath::Max(0.0, BehindCm - Slid);
	Out = colony::execfit::weaponAt(*Track, Place.Seconds, Frame, Joints, Reach);
	if (!Out.on || Track->path.empty())
	{
		return false;
	}
	OutSlid = static_cast<float>(Slid);
	OutWeight = FMath::SmoothStep(0.0f, 1.0f, Place.Seconds / 0.3f) * FMath::SmoothStep(0.0f, 1.0f, (static_cast<float>(Track->path.back().t) - Place.Seconds) / 0.3f);
	// Out of its bearer's trunk, legs and head, and out of the victim wherever it isn't cutting: from the bodies as drawn last.
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Victim = Pawns->FindPawn(View.executing);
	std::vector<colony::unclip::Tube> Theirs;
	std::vector<unsigned char> TheirTrunk;
	if (Victim && Victim->GetBodyTubes(Theirs, TheirTrunk))
	{
		colony::execfit::clearOf(Out, Reach, Behind, 1.6, Theirs, 1.0 - FMath::Min(1.0, Out.touching * 1.6), Frame.unit);
	}
	std::vector<colony::unclip::Tube> Own;
	if (Killer.GetTubesWithoutArms(Own))
	{
		colony::execfit::clearOf(Out, Reach, Behind, 1.6, Own, 1.0, Frame.unit);
	}
	if (const USkeletalMeshComponent* Mesh = Killer.GetDecalMesh())
	{
		const FVector Shoulder = Mesh->GetBoneLocation(TEXT("upperarm_r"));
		const FVector Elbow = Mesh->GetBoneLocation(TEXT("lowerarm_r"));
		const double Arm = FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, Mesh->GetBoneLocation(TEXT("hand_r")));
		colony::execfit::withinReach(Out, colony::execfit::V3{Shoulder.X, Shoulder.Y, Shoulder.Z}, Arm * 1.08);  // (to the middle of the palm)
	}
	FWeaponShown& Drawn = Shown.FindOrAdd(entt::to_integral(View.id));
	Drawn.Grip = ExecF(Out.grip);
	Drawn.Way = ExecF(Out.way);
	Drawn.Reach = static_cast<float>(Reach);
	Drawn.Behind = static_cast<float>(Behind);
	Drawn.Touching = static_cast<float>(Out.touching);
	Drawn.Off = 0.0f;
	if (Out.two > 0.5)
	{
		const USkeletalMeshComponent* Mesh = Killer.GetDecalMesh();
		Drawn.Off = Mesh ? static_cast<float>(FVector::DotProduct(Mesh->GetBoneLocation(TEXT("hand_l")) - Drawn.Grip, Drawn.Way)) : 0.0f;
	}
	const std::string& Kind = Track->kind;
	Drawn.bHeavyHead = Kind == "Blunt" || Kind == "TwoBlunt" || Kind == "Axe" || Kind == "TwoAxe";
	Drawn.Step = BridgeSource->GetSteps();
	++WeaponFrames;
	return true;
}

bool UExecutionSubsystem::HandsFull(const colony::ThingView& View) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	FExecutionPlace Place;
	if (View.executing == colony::kNoEntity || !Bridge || !Bridge->GetDefs() || !GetPlace(*Bridge, View, Place))
	{
		return false;
	}
	const colony::execfit::Track* Track = GetBook().find(Bridge->GetDefs()->get(Place.Motion->def).defName());
	return !Track || Track->path.empty();
}

float UExecutionSubsystem::GetHand(const ASimPawnActor& Killer, const colony::ThingView& View, int32 Side, FVector& OutWrist) const
{
	FExecutionPlace Place;
	const colony::execfit::Track* Track = nullptr;
	colony::execfit::Frame Frame;
	std::vector<colony::execfit::V3> Joints;
	if (!FrameOf(Killer, View, Place, Track, Frame, Joints))
	{
		return 0.0f;
	}
	colony::execfit::V3 Wrist;
	const double Weight = colony::execfit::handAt(*Track, Side, Place.Seconds, Frame, Joints, Wrist);
	OutWrist = ExecF(Wrist);
	return static_cast<float>(Weight);
}

void UExecutionSubsystem::GetWeaponTubes(colony::Entity Killer, bool bKiller, std::vector<colony::unclip::Tube>& Out) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const FWeaponShown* Drawn = Shown.Find(entt::to_integral(Killer));
	if (!Drawn || !Bridge || Bridge->GetSteps() - Drawn->Step > 3 || (!bKiller && Drawn->Touching > 0.05f))
	{
		return;  // (what it cuts gives it no room)
	}
	const auto Add = [&](double From, double To, double Radius)
	{
		if (To - From > 4.0)
		{
			Out.push_back(colony::unclip::Tube{ExecV(Drawn->Grip + Drawn->Way * From), ExecV(Drawn->Grip + Drawn->Way * To), Radius, Radius});
		}
	};
	const double Low = FMath::Min(0.0, static_cast<double>(Drawn->Off));
	const double High = FMath::Max(0.0, static_cast<double>(Drawn->Off));
	Add(-Drawn->Behind, Low - ExecFistHalf, 1.4);
	Add(Low + ExecFistHalf, High - ExecFistHalf, 1.4);
	Add(High + ExecFistHalf, Drawn->Reach, 1.4);
	if (Drawn->bHeavyHead)
	{
		Add(Drawn->Reach - 10.0, Drawn->Reach - 2.0, 6.0);
	}
}

void UExecutionSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (Event.type == colony::EventType::Execution)
	{
		Beat(Event);
	}
}

void UExecutionSubsystem::Beat(const colony::Event& Event)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Bridge || !Bridge->GetDefs() || !Pawns)
	{
		return;
	}
	const FString Cue = UTF8_TO_TCHAR(Event.message.c_str());
	const uint32 KillerId = entt::to_integral(Event.thing);
	const uint32 VictimId = entt::to_integral(Event.target);
	++Beats;
	if (Cue == TEXT("toss") || Cue == TEXT("done") || Cue == TEXT("cut") || Cue == TEXT("broken"))
	{
		DropHead(Event.thing, Cue == TEXT("toss"));
		if (Cue != TEXT("toss"))
		{
			Shown.Remove(KillerId);
		}
		return;
	}
	const ASimPawnActor* Killer = Pawns->FindPawn(Event.thing);
	ASimPawnActor* Victim = Pawns->FindPawn(Event.target);
	USkeletalMeshComponent* Mesh = Victim ? Victim->GetDecalMesh() : nullptr;
	if (!Killer || !Mesh)
	{
		return;
	}
	FLast& Last = LastBeat.FindOrAdd(VictimId);
	Last.Cue = Cue;
	Last.Step = Bridge->GetSteps();
	Last.Killer = Event.thing;
	Last.Along = (Mesh->GetBoneLocation(TEXT("head")) - Killer->GetActorLocation()).GetSafeNormal2D();

	const bool bNeck = Cue == TEXT("throat") || Cue == TEXT("saw") || Cue == TEXT("sever") || Cue == TEXT("chop");
	const bool bThrust = Cue == TEXT("stab") || Cue == TEXT("push") || Cue == TEXT("deep") || Cue == TEXT("pull");
	const bool bHead = Cue == TEXT("crack") || Cue == TEXT("bash") || Cue == TEXT("crush") || Cue == TEXT("shot") || Cue == TEXT("punch") || Cue == TEXT("last_punch");
	if (!bNeck && !bThrust && !bHead)
	{
		// A knee in the back, a body turned over: dust and a jolt, no blood.
		return;
	}
	const FWeaponShown* Drawn = Shown.Find(KillerId);
	FVector At = Mesh->GetBoneLocation(bNeck ? TEXT("neck_01") : bThrust ? TEXT("spine_03") : TEXT("head"));
	if (bHead)
	{
		Victim->GetDrawnHeadCentre(At);
	}
	FVector Way = (At - Killer->GetActorLocation()).GetSafeNormal2D() * 0.6 - FVector::UpVector * 0.8;
	if (Drawn && bThrust)
	{
		Way = Cue == TEXT("pull") ? -Drawn->Way : Drawn->Way;
	}
	const bool bKills = (Event.count & 4) != 0;
	const colony::Def* Weapon = Event.def.valid() ? &Bridge->GetDefs()->get(Event.def) : nullptr;
	const std::string Fx = Weapon ? Weapon->text("visual.hitFx.kind") : std::string();
	const bool bBurns = Fx == "burn";
	UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
	if (Fight && (bBurns || Fx == "electric") && Cue != TEXT("pull"))
	{
		Fight->SpawnExecutionFx(Event.thing, Event.target, At, Way.GetSafeNormal(), bBurns);
	}
	if (Fight && Cue == TEXT("shot"))
	{
		const FVector Muzzle = Drawn ? Drawn->Grip + Drawn->Way * Drawn->Reach : At - Way * 40.0;
		Fight->SpawnExecutionShot(Muzzle, Drawn ? Drawn->Way : Way.GetSafeNormal());
	}
	if (UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>(); Blood && Blood->IsReady() && !bBurns)
	{
		FBloodHit Hit;
		Hit.At = At;
		Hit.Direction = Way;
		Hit.Victim = Event.target;
		Hit.Mesh = Mesh;
		Hit.Kind = Cue == TEXT("shot") ? EBloodWound::Gunshot : bNeck ? EBloodWound::Cut : bThrust ? EBloodWound::Stab : EBloodWound::Blunt;
		const bool bFist = Cue == TEXT("punch") || Cue == TEXT("last_punch");
		Hit.Damage = bFist ? 8.0f : bKills ? 45.0f : 22.0f;
		Hit.Force = Cue == TEXT("crush") ? 2.2f : Cue == TEXT("sever") ? 2.0f : Cue == TEXT("throat") ? 1.5f : bFist ? 0.5f : bKills ? 1.4f : 0.9f;
		Blood->AddHit(Hit);
		if (Cue == TEXT("sever") || Cue == TEXT("crush"))
		{
			Blood->AddBurstPool(At, Event.target, 45.0f * Victim->GetBodyScale(), Victim);
		}
	}
	if (Cue == TEXT("sever") || Cue == TEXT("crush") || Cue == TEXT("shot") || Cue == TEXT("crack"))
	{
		if (UShooterFeelSubsystem* Feel = GetWorld()->GetSubsystem<UShooterFeelSubsystem>())
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : At;
			const float Near = FMath::Clamp(1.0f - static_cast<float>(FVector::Dist(Eye, At)) / 900.0f, 0.0f, 1.0f);
			if (Near > 0.0f)
			{
				Feel->AddShake(0.5f * Near, 0.2f, 18.0f);
			}
		}
	}
}

bool UExecutionSubsystem::GetFling(colony::Entity Victim, FVector& Out) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const FLast* Last = LastBeat.Find(entt::to_integral(Victim));
	if (!Last || !Bridge || Bridge->GetSteps() - Last->Step > 20)
	{
		return false;
	}
	// It drops and rolls off a little to the side the blade went: nobody hit it off like a ball.
	Out = FVector(-Last->Along.Y, Last->Along.X, 0.0) * 90.0 + FVector(0.0, 0.0, 60.0);
	return true;
}

bool UExecutionSubsystem::TakePiece(ASeveredPieceActor& Piece, ASimPawnActor& From, colony::Entity Victim, uint16 Bit)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const FLast* Last = LastBeat.Find(entt::to_integral(Victim));
	if (Bit != colony::kSeveredHead || !Last || !Bridge || !Bridge->GetSim() || Bridge->GetSteps() - Last->Step > 20)
	{
		return false;
	}
	FVector Centre = Piece.GetActorLocation();
	From.GetDrawnHeadCentre(Centre);
	if (Last->Cue == TEXT("crush"))
	{
		// Nothing whole is left of it: bone and flesh, and the body ends at the shoulders.
		AGoreGibActor::Burst(GetWorld(), Centre, 0.55f * From.GetBodyScale(), 0.7f, FLinearColor(0.55f, 0.36f, 0.28f), static_cast<int32>(entt::to_integral(Victim)), Victim, 9, false, false, 0.45f);
		Piece.Destroy();
		return true;
	}
	const colony::Executioner* By = Bridge->GetSim()->executions().of(Last->Killer);
	const std::vector<colony::ExecutionMove>& Moves = Bridge->GetSim()->executions().rules().moves;
	if (!By || By->move < 0 || static_cast<size_t>(By->move) >= Moves.size())
	{
		return false;
	}
	const std::vector<colony::ExecutionBeat>& Beating = Moves[static_cast<size_t>(By->move)].beats;
	if (std::none_of(Beating.begin(), Beating.end(), [](const colony::ExecutionBeat& One) { return One.cue == "toss"; }))
	{
		return false;
	}
	const USkeletalMeshComponent* Mesh = From.GetDecalMesh();
	colony::pairfit::Body Fit;
	if (!Mesh || !From.GetFitBody(Fit))
	{
		return false;
	}
	FHeldHead Held;
	Held.Piece = &Piece;
	Held.Scale = From.GetBodyScale();
	const FVector Up = (Centre - Mesh->GetBoneLocation(TEXT("neck_01"))).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Face = ExecF(Fit.front);
	Face = (Face - Up * FVector::DotProduct(Face, Up)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	Held.Up = Piece.GetActorQuat().UnrotateVector(Up);
	Held.Face = Piece.GetActorQuat().UnrotateVector(Face);
	Held.CrownCm = static_cast<float>(FVector::DotProduct(Centre - Piece.GetActorLocation(), Up)) + 12.0f * Held.Scale;
	Piece.Hold();
	Heads.Add(entt::to_integral(Last->Killer), Held);
	++HeadsHeld;
	return true;
}

void UExecutionSubsystem::UpdateHeads(float DeltaTime)
{
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const USimSubsystem* Bridge = BridgeSource.Get();
	for (auto It = Heads.CreateIterator(); It; ++It)
	{
		FHeldHead& Held = It.Value();
		ASeveredPieceActor* Piece = Held.Piece.Get();
		const colony::Entity Who = static_cast<colony::Entity>(It.Key());
		const ASimPawnActor* Killer = Pawns ? Pawns->FindPawn(Who) : nullptr;
		const USkeletalMeshComponent* Mesh = Killer ? Killer->GetDecalMesh() : nullptr;
		if (!Piece)
		{
			It.RemoveCurrent();
			continue;
		}
		const colony::ThingView* View = Bridge ? Bridge->GetCurrentSnapshot().find(Who) : nullptr;
		if (!Mesh || !View || View->executing == colony::kNoEntity || Mesh->GetBoneIndex(TEXT("middle_01_l")) == INDEX_NONE)
		{
			Piece->Throw(FVector::ZeroVector, FRotator::ZeroRotator, 10.0f);  // whoever held it is hit, gone or done: it falls
			It.RemoveCurrent();
			continue;
		}
		// By the hair in the left fist: it hangs under it, the face turned the way the killer looks.
		Held.Seconds += DeltaTime;
		const FVector Fist = FMath::Lerp(Mesh->GetBoneLocation(TEXT("hand_l")), Mesh->GetBoneLocation(TEXT("middle_01_l")), 0.85);
		const FQuat Upright = FQuat::FindBetweenNormals(Held.Up, FVector::UpVector);
		const FVector FaceNow = Upright.RotateVector(Held.Face).GetSafeNormal2D();
		const FVector FaceTo = Killer->GetActorForwardVector().GetSafeNormal2D();
		const FQuat Goal = FQuat(FVector::UpVector, FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(FaceNow.Rotation().Yaw, FaceTo.Rotation().Yaw))) * Upright;
		const float Share = 1.0f - FMath::Exp(-DeltaTime * 9.0f);
		const FQuat Turned = FQuat::Slerp(Piece->GetActorQuat(), Goal, Share).GetNormalized();
		// At its crown whichever way it is turned meanwhile, so that it never leaves the fist.
		const FVector Place = Fist - Turned.RotateVector(Held.Up) * Held.CrownCm;
		const float Grip = FMath::Clamp(Held.Seconds / 0.12f, 0.0f, 1.0f);
		Piece->SetActorLocationAndRotation(FMath::Lerp(Piece->GetActorLocation(), Place, static_cast<double>(Grip)), Turned);
	}
}

void UExecutionSubsystem::DropHead(colony::Entity Killer, bool bToss)
{
	FHeldHead Held;
	if (!Heads.RemoveAndCopyValue(entt::to_integral(Killer), Held) || !Held.Piece.IsValid())
	{
		return;
	}
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const ASimPawnActor* Who = Pawns ? Pawns->FindPawn(Killer) : nullptr;
	const FVector Ahead = Who ? Who->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
	const FVector Left(Ahead.Y, -Ahead.X, 0.0);
	Held.Piece->Throw(bToss ? (Ahead * 0.55 + Left * 0.85) * 230.0 + FVector(0.0, 0.0, 130.0) : FVector::ZeroVector,
		bToss ? FRotator(-220.0, 60.0, 90.0) : FRotator::ZeroRotator, 10.0f);
	HeadsTossed += bToss ? 1 : 0;
}

void UExecutionSubsystem::TellHowBodiesLie(const USimSubsystem& Bridge)
{
	// The sim lays the downed where they fell; the drawn body fell by Unreal's physics. Once it lies still the sim is told, so that
	// whoever kneels on it comes to the back that is really there.
	USimSubsystem* Source = BridgeSource.Get();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Source || !Pawns || !PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	TSet<uint32> Down;
	for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn || !View.downed || View.dead || View.executedBy != colony::kNoEntity || View.carriedBy != colony::kNoEntity)
		{
			continue;
		}
		Down.Add(entt::to_integral(View.id));
		const ASimPawnActor* Actor = Pawns->FindPawn(View.id);
		colony::pairfit::Body Fit;
		if (!Actor || !Actor->IsRagdollAsleep() || FVector::DistSquared(Actor->GetActorLocation(), Eye) > FMath::Square(ExecLieMetres * 100.0) || !Actor->GetFitBody(Fit))
		{
			continue;
		}
		const FVector Head = (ExecF(Fit.neck) - ExecF(Fit.pelvis)).GetSafeNormal2D();
		if (Head.IsNearlyZero())
		{
			continue;
		}
		const FVector Lies(Head.X, Head.Y, Fit.front.z > 0.0 ? 1.0 : 0.0);
		const FVector* Before = Told.Find(entt::to_integral(View.id));
		if (Before && Before->Z == Lies.Z && Before->X * Lies.X + Before->Y * Lies.Y > 0.985)
		{
			continue;
		}
		Told.Add(entt::to_integral(View.id), Lies);
		Source->Submit(colony::BodyLiesCommand{View.id, static_cast<float>(Lies.X), static_cast<float>(Lies.Y), Lies.Z > 0.5});
	}
	for (auto It = Told.CreateIterator(); It; ++It)
	{
		if (!Down.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

bool UExecutionSubsystem::HandleKey(APlayerController& PC)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge || !Bridge->GetSim() || !Protagonist || !Protagonist->IsDirectMode())
	{
		KeyDownAt = -1.0;
		return false;
	}
	const colony::Entity Me = Protagonist->GetControlled();
	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Me);
	if (!View)
	{
		KeyDownAt = -1.0;
		return false;
	}
	const bool bPressed = Rim3DKeys::WasPressed(&PC, ERim3DAction::PutDown);
	const bool bDown = Rim3DKeys::IsDown(&PC, ERim3DAction::PutDown);
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (View->executing != colony::kNoEntity)
	{
		// At it: another press ends it. Before the kill the victim is let be, after it the rest is cut short.
		if (bPressed && !bKeyTaken)
		{
			Bridge->Submit(colony::ExecuteCommand{Me, View->executing, colony::ExecuteMode::Stop});
			bCameraSkipped = true;
		}
		KeyDownAt = -1.0;
		bKeyTaken = bKeyTaken && bDown;
		return true;
	}
	bKeyTaken = bKeyTaken && bDown;
	if (bPressed && View->executable != colony::kNoEntity && View->carryingPawn == colony::kNoEntity)
	{
		KeyDownAt = Now;
		KeyOver = View->executable;
	}
	if (KeyDownAt < 0.0)
	{
		return bKeyTaken;
	}
	const bool bLong = Now - KeyDownAt >= ExecHoldSeconds;
	if (bLong || !bDown)
	{
		Bridge->Submit(colony::ExecuteCommand{Me, KeyOver, bLong ? colony::ExecuteMode::Long : colony::ExecuteMode::Quick});
		KeyDownAt = -1.0;
		bKeyTaken = bDown;
	}
	return true;
}

FString UExecutionSubsystem::GetPrompt() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const colony::ThingView* View = Bridge && Protagonist && Protagonist->IsDirectMode() ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	if (!View || View->executable == colony::kNoEntity || View->executing != colony::kNoEntity)
	{
		return FString();
	}
	const FString Key = Rim3DKeys::GetKeyLabel(ERim3DAction::PutDown);
	return FString::Printf(TEXT("%s   Execute    hold %s   slowly"), *Key, *Key);
}

float UExecutionSubsystem::GetHoldShare() const
{
	return KeyDownAt < 0.0 ? 0.0f : FMath::Clamp(static_cast<float>((GetWorld()->GetRealTimeSeconds() - KeyDownAt) / ExecHoldSeconds), 0.0f, 1.0f);
}

float UExecutionSubsystem::ViewClear(const FVector& Eye, const ASimPawnActor& Killer, const ASimPawnActor& Victim) const
{
	// What of the two can be seen from here: heads and middles, nothing between; and room for the camera itself.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ExecutionView), false);
	Params.AddIgnoredActor(&Killer);
	Params.AddIgnoredActor(&Victim);
	if (GetWorld()->OverlapBlockingTestByChannel(Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(ExecCameraRadius), Params))
	{
		return 0.0f;
	}
	FVector Points[4] = {Killer.GetActorLocation(), Killer.GetActorLocation() + FVector(0.0, 0.0, 110.0), Victim.GetActorLocation(), Victim.GetActorLocation() + FVector(0.0, 0.0, 30.0)};
	Killer.GetDrawnHeadCentre(Points[1]);
	Victim.GetDrawnHeadCentre(Points[3]);
	Points[0].Z += 60.0;
	Points[2].Z += 25.0;
	float Seen = 0.0f;
	for (const FVector& Point : Points)
	{
		FHitResult Hit;
		const bool bSight = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params);
		const bool bRoom = GetWorld()->LineTraceTestByChannel(Eye, Point, ECC_Camera, Params);
		Seen += !bRoom && (!bSight || FVector::DistSquared(Hit.ImpactPoint, Point) < FMath::Square(20.0)) ? 0.25f : 0.0f;
	}
	return Seen;
}

bool UExecutionSubsystem::PickView(const ASimPawnActor& Killer, const ASimPawnActor& Victim, const FVector& Usual, const FVector& Middle)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge)
	{
		return false;
	}
	// A low three-quarter view that shows both faces best, not far from where the player looks from now. The first distance has all of one
	// who stands and one who lies in the picture; the others are for small rooms.
	const FVector Line = (Killer.GetActorLocation() - Victim.GetActorLocation()).GetSafeNormal2D();
	const double Now = (Usual - Middle).GetSafeNormal2D().Rotation().Yaw;
	double Best = 0.0;
	bool bFound = false;
	for (int32 Turn = 0; Turn < ExecViews; ++Turn)
	{
		for (const FVector2D Way : {FVector2D(420.0, 40.0), FVector2D(330.0, 85.0), FVector2D(240.0, 150.0)})
		{
			const double Yaw = Now + 360.0 * Turn / ExecViews;
			const FVector Out = FRotator(0.0, Yaw, 0.0).Vector();
			FVector Eye = Middle + Out * Way.X + FVector(0.0, 0.0, Way.Y);
			const FVector Local = (Eye - Bridge->GetWorldOrigin()) / 100.0;
			Eye.Z = FMath::Max(Eye.Z, Bridge->SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), 0).Z + 30.0);
			const float Clear = ViewClear(Eye, Killer, Victim);
			if (Clear < 0.7f)
			{
				continue;
			}
			// Square on to the line between them, and the killer's front rather than the back.
			const double Side = 1.0 - FMath::Abs(FVector::DotProduct(Out, Line));
			const double Front = FVector::DotProduct(Out, Killer.GetActorForwardVector().GetSafeNormal2D());
			const double Far = FMath::Abs(FMath::FindDeltaAngleDegrees(Now, Yaw)) / 180.0;
			const double Score = 1.0 + Clear + 0.6 * Side + 0.35 * Front - 0.7 * Far + (Way.X > 400.0 ? 0.25 : Way.X > 300.0 ? 0.1 : 0.0);
			if (Score > Best)
			{
				Best = Score;
				bFound = true;
				ViewYaw = Yaw;
				ViewDistance = Way.X;
				ViewLift = Way.Y;
			}
		}
	}
	return bFound;
}

bool UExecutionSubsystem::BlendCamera(FVector& Location, FRotator& Rotation, float& Fov, float DeltaTime)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	const colony::ThingView* Me = Bridge && Protagonist ? Bridge->GetCurrentSnapshot().find(Protagonist->GetControlled()) : nullptr;
	const bool bOn = Me && Me->executing != colony::kNoEntity && Me->motion >= 0;
	const ASimPawnActor* Killer = bOn && Pawns ? Pawns->FindPawn(Me->id) : nullptr;
	const ASimPawnActor* Victim = bOn && Pawns ? Pawns->FindPawn(Me->executing) : nullptr;
	if (!bOn)
	{
		bCameraSkipped = false;
		CameraFor = colony::kNoEntity;
	}
	else if (CameraFor != Me->executing)
	{
		CameraFor = Me->executing;
		bCameraSkipped = false;
		bViewPicked = false;
		CameraSeconds = 0.0f;
		BlockedSeconds = 0.0f;
	}
	bCameraWanted = Killer && Victim && !bCameraSkipped && GExecutionCamera.GetValueOnGameThread() != 0;
	if (bCameraWanted)
	{
		const FVector Goal = 0.5 * (Killer->GetActorLocation() + Victim->GetActorLocation()) + FVector(0.0, 0.0, 86.0 * Killer->GetBodyScale());
		CameraMiddle = bViewPicked ? FMath::VInterpTo(CameraMiddle, Goal, DeltaTime, 3.0f) : Goal;
		if (!bViewPicked)
		{
			bViewPicked = PickView(*Killer, *Victim, Location, CameraMiddle);
			bCameraWanted = bViewPicked;  // walled in on every side: the usual camera stays
			bCameraSkipped = !bViewPicked;
		}
	}
	if (bCameraWanted)
	{
		CameraSeconds += DeltaTime;
		const double Turned = ViewYaw + ExecCameraDrift * CameraSeconds;
		const double Near = ViewDistance - (Me->executionLong ? FMath::Min(25.0, 5.0 * CameraSeconds) : 0.0);  // a slow push in on a long one
		const FVector Want = CameraMiddle + FRotator(0.0, Turned, 0.0).Vector() * Near + FVector(0.0, 0.0, ViewLift);
		const bool bClear = ViewClear(Want, *Killer, *Victim) >= 0.5f;
		BlockedFrames += bClear ? 0 : 1;
		BlockedSeconds = bClear ? 0.0f : BlockedSeconds + DeltaTime;
		if (bClear || CameraBlend <= 0.0f)
		{
			CameraAt = Want;
		}
		else if (BlockedSeconds > ExecBlockedSeconds)
		{
			// Cut to another view, as a film would, instead of swinging through whatever is in the way.
			CameraSeconds = 0.0f;
			BlockedSeconds = 0.0f;
			if (!PickView(*Killer, *Victim, CameraAt, CameraMiddle))
			{
				bCameraSkipped = true;
			}
		}
		++CameraFrames;
	}
	CameraBlend = FMath::Clamp(CameraBlend + DeltaTime * (bCameraWanted ? 1.0f / ExecCameraIn : -1.0f / ExecCameraOut), 0.0f, 1.0f);
	if (CameraBlend <= 0.0f)
	{
		return false;
	}
	const double Share = FMath::SmoothStep(0.0f, 1.0f, CameraBlend);
	// Round the two of them, never through them.
	const FVector FromMiddle = Location - CameraMiddle;
	const FVector ToMiddle = CameraAt - CameraMiddle;
	const double FromYaw = FromMiddle.GetSafeNormal2D().Rotation().Yaw;
	const double Round = FromYaw + Share * FMath::FindDeltaAngleDegrees(FromYaw, ToMiddle.GetSafeNormal2D().Rotation().Yaw);
	const FVector Swung = CameraMiddle + FRotator(0.0, Round, 0.0).Vector() * FMath::Lerp(FromMiddle.Size2D(), ToMiddle.Size2D(), Share) + FVector(0.0, 0.0, FMath::Lerp(FromMiddle.Z, ToMiddle.Z, Share));
	// The look leaves its own line quickly for the two in the middle, so that they stay in the picture on the way round.
	const FVector Look = Location + Rotation.Vector() * FromMiddle.Size();
	Location = Swung;
	Rotation = (FMath::Lerp(Look, CameraMiddle, FMath::Min(1.0, 2.0 * Share)) - Swung).Rotation();
	Rotation.Roll = 0.0;
	Fov = FMath::Lerp(Fov, ExecCameraFov, static_cast<float>(Share));
	return true;
}

void UExecutionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		Shown.Reset();
		Heads.Reset();
		LastBeat.Reset();
		Told.Reset();
		return;
	}
	const float Game = DeltaTime * static_cast<float>(Bridge->GetSpeed());
	UpdateHeads(Game);
	LieSeconds += DeltaTime;
	if (LieSeconds > 0.25f)
	{
		LieSeconds = 0.0f;
		TellHowBodiesLie(*Bridge);
		const int64 Steps = Bridge->GetSteps();
		for (auto It = LastBeat.CreateIterator(); It; ++It)
		{
			if (Steps - It.Value().Step > 600 || It.Value().Step > Steps)
			{
				It.RemoveCurrent();
			}
		}
	}
}
