// Smoke test `carry` (sneed 2026-12-10: "their back is glued to your back (or jetpack), no gaps. their limbs don't clip
// anything and they never change their orientation facing. the arms legs head can move a bit but not much under
// gravity"): the protagonist lifts a downed colonist with X and carries it standing, walking, running, sprinting and
// turning, then again wearing a jump pack. Every frame the carried chest is measured in the carrier's spine bone's
// space (it must not move at all), and the two backs are measured from the drawn meshes (no overlap, no gap). Pictures
// from the side, behind and above, several per phase like a film strip: Saved/Smoke/carry/<phase>_<view>_<n>.png.
#include "SmokeTest.h"

#include "Camera/CameraActor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "BodyCarrySubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "WeaponDrawSubsystem.h"
#include "WeaponHolster.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector CarrySmokeOrigin(-1650000.0, 0.0, 0.0);

	struct FCarrySmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Friend = colony::kNoEntity;
		float Age = 0.0f;
		float NextHit = 0.0f;
		int32 Hits = 0;
		int32 Shots = 0;
		/** The carried chest in the seat (cm) and its turn: the first glued frame of the phase, and the furthest from it. */
		bool bHaveRest = false;
		FVector RestChest = FVector::ZeroVector;
		FRotator RestTurn = FRotator::ZeroRotator;
		float MaxDrift = 0.0f;
		float MaxTurn = 0.0f;
		int32 GluedFrames = 0;
		int32 GearOnBack = 0;  // frames the carrier's shield or long weapon was drawn under the body
		int32 Frames = 0;
		float Overlap = -99.0f;
		float MeanGap = -99.0f;
		float Deepest = -99.0f;
		float GapSum = 0.0f;
		float PressSum = 0.0f;
		int32 GapCount = 0;
		int32 LastMeasure = -1;
		int32 Cells = 0;
		float Pack = 0.0f;
		bool bPackOn = false;
		float SettledAt = -1.0f;
		bool bMeasured = false;
		/** The least room between the carried legs and head and the carrier's legs, arms and head (cm; below 0 they meet). */
		float LegRoom = 1.0e6f;
		float HeadRoom = 1.0e6f;
		float ArmRoom = 1.0e6f;
		FString LegWho;
		float KneePosed = -1.0f;
		float HandsOff = 0.0f;
		float ArmShort = 0.0f;
		int32 ArmUnsolved = 0;
		float KneeDrawn = -1.0f;
		float ThighOffDown = -1.0f;
		FString HeadWho;
		FString ArmWho;

		void ResetPhase()
		{
			LegRoom = HeadRoom = ArmRoom = 1.0e6f;
			Age = 0.0f;
			Shots = 0;
			bHaveRest = false;
			MaxDrift = 0.0f;
			MaxTurn = 0.0f;
			GluedFrames = 0;
			GearOnBack = 0;
			Frames = 0;
			SettledAt = -1.0f;
			Overlap = Deepest = MeanGap = -99.0f;
			GapSum = 0.0f;
			PressSum = 0.0f;
			HandsOff = 0.0f;
			ArmShort = 0.0f;
			ArmUnsolved = 0;
			GapCount = 0;
			bMeasured = false;
		}
	};
}

namespace
{
	struct FCarrySmokeLimb
	{
		const TCHAR* From;
		const TCHAR* To;
		float Radius;  // cm at a 1.0 body
	};

	/** The left knee's bend (degrees, 0 straight) on a mesh. */
	float CarrySmokeKnee(const USkeletalMeshComponent* Mesh)
	{
		if (!Mesh || Mesh->GetBoneIndex(TEXT("thigh_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("calf_l")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("foot_l")) == INDEX_NONE)
		{
			return -1.0f;
		}
		const FVector Hip = Mesh->GetSocketLocation(TEXT("thigh_l"));
		const FVector Knee = Mesh->GetSocketLocation(TEXT("calf_l"));
		const FVector Ankle = Mesh->GetSocketLocation(TEXT("foot_l"));
		const FVector A = (Knee - Hip).GetSafeNormal();
		const FVector B = (Ankle - Knee).GetSafeNormal();
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(A, B)), -1.0f, 1.0f)));
	}

	/** The least room (cm) between any of one pawn's limbs and any of another's, as capsules round the drawn bones. */
	float CarrySmokeRoom(const ASimPawnActor& A, const TArray<FCarrySmokeLimb>& LimbsA, const ASimPawnActor& B, const TArray<FCarrySmokeLimb>& LimbsB,
		FString* OutWorst = nullptr)
	{
		const USkeletalMeshComponent* MeshA = HoldDraw::VisibleMesh(A);
		const USkeletalMeshComponent* MeshB = HoldDraw::VisibleMesh(B);
		if (!MeshA || !MeshB)
		{
			return 1.0e6f;
		}
		float Least = 1.0e6f;
		for (const FCarrySmokeLimb& La : LimbsA)
		{
			if (MeshA->GetBoneIndex(La.From) == INDEX_NONE || MeshA->GetBoneIndex(La.To) == INDEX_NONE)
			{
				continue;
			}
			const FVector A1 = MeshA->GetSocketLocation(La.From);
			const FVector A2 = MeshA->GetSocketLocation(La.To);
			for (const FCarrySmokeLimb& Lb : LimbsB)
			{
				if (MeshB->GetBoneIndex(Lb.From) == INDEX_NONE || MeshB->GetBoneIndex(Lb.To) == INDEX_NONE)
				{
					continue;
				}
				FVector Pa;
				FVector Pb;
				FMath::SegmentDistToSegmentSafe(A1, A2, MeshB->GetSocketLocation(Lb.From), MeshB->GetSocketLocation(Lb.To), Pa, Pb);
				const float Room = static_cast<float>(FVector::Dist(Pa, Pb)) - La.Radius * A.GetBodyScale() - Lb.Radius * B.GetBodyScale();
				if (Room < Least)
				{
					Least = Room;
					if (OutWorst)
					{
						// Where they meet, in the carrier's frame (x ahead, y right, z up; cm from its feet).
						const FVector At = B.GetActorTransform().InverseTransformPosition((Pa + Pb) * 0.5);
						*OutWorst = FString::Printf(TEXT("%s-%s vs %s-%s at %.0f,%.0f,%.0f"), La.From, La.To, Lb.From, Lb.To, At.X, At.Y, At.Z);
					}
				}
			}
		}
		return Least;
	}
}

void USmokeTestSubsystem::BuildCarryPhases()
{
	const TSharedRef<FCarrySmokeState> State = MakeShared<FCarrySmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Carry = [this]() { return GetWorld()->GetSubsystem<UBodyCarrySubsystem>(); };
	const auto MeActor = [=, this]() -> ASimPawnActor* { return Pawns() ? Pawns()->FindPawn(State->Me) : nullptr; };
	const auto FriendActor = [=, this]() -> ASimPawnActor* { return Pawns() ? Pawns()->FindPawn(State->Friend) : nullptr; };
	const auto SimOf = [=, this]() -> colony::Sim* { return Bridge() ? const_cast<colony::Sim*>(Bridge()->GetSim()) : nullptr; };
	const auto Teleport = [=, this](colony::Entity Who, float X, float Y)
	{
		colony::Sim* Sim = SimOf();
		if (Sim && Sim->things().spawned(Who) && Sim->things().registry().all_of<colony::Position>(Who))
		{
			colony::Position& Pos = Sim->things().registry().get<colony::Position>(Who);
			Pos.x = X;
			Pos.y = Y;
		}
	};

	// The camera for a picture: beside, behind or over the carrier, framed on its back.
	const auto Frame = [=, this](const TCHAR* View)
	{
		const ASimPawnActor* A = MeActor();
		if (!A)
		{
			return;
		}
		const FVector Mid = A->GetActorLocation() + FVector(0.0, 0.0, 115.0);
		const FVector Fwd = A->GetActorForwardVector().GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
		FVector Eye;
		if (FCString::Strcmp(View, TEXT("side")) == 0)
		{
			Eye = Mid + Side * 330.0 + FVector(0.0, 0.0, 15.0);
		}
		else if (FCString::Strcmp(View, TEXT("otherside")) == 0)
		{
			Eye = Mid - Side * 330.0 + FVector(0.0, 0.0, 15.0);
		}
		else if (FCString::Strcmp(View, TEXT("back")) == 0)
		{
			Eye = Mid - Fwd * 300.0 + Side * 160.0 + FVector(0.0, 0.0, 70.0);
		}
		else if (FCString::Strcmp(View, TEXT("top")) == 0)
		{
			Eye = Mid - Fwd * 60.0 + Side * 40.0 + FVector(0.0, 0.0, 320.0);
		}
		else
		{
			Eye = Mid + Fwd * 280.0 + Side * 150.0 + FVector(0.0, 0.0, 40.0);  // front quarter
		}
		ViewFrom(Eye, (Mid - Eye).Rotation());
	};
	const auto Shot = [=, this](const FString& Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke") / TEXT("carry") / (Name + TEXT(".png")), false, false);
		++State->Shots;
	};

	// Every frame while carried: the chest's place and turn on the carrier's spine bone (glued: they never change, apart
	// from the measured fit easing in at the start), and the backs' measure.
	const auto Watch = [=, this]()
	{
		++State->Frames;
		State->Age += GetWorld()->GetDeltaSeconds();
		UBodyCarrySubsystem* C = Carry();
		UBodyCarrySubsystem::FGlueStats Stats;
		if (!C || !C->GetGlueStats(entt::to_integral(State->Friend), Stats) || !Stats.bGlued)
		{
			return;
		}
		++State->GluedFrames;
		// Nothing of the carrier's where the body lies: no shield, no long weapon (docs/design/shields.md "Where it is drawn").
		if (const UWeaponDrawSubsystem* Weapons = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>(); Weapons && State->Age > 0.5f)
		{
			const UStaticMeshComponent* Shield = Weapons->GetShieldComponent(State->Me);
			bool bSeen = Shield && Shield->IsVisible();
			for (int32 Slot = 0; Slot < colony::kWeaponSlotCount; ++Slot)
			{
				const UStaticMeshComponent* Weapon = Weapons->GetSlotComponent(State->Me, Slot);
				FTransform Holster;
				int32 Place = -1;
				bSeen = bSeen || (Weapon && Weapon->IsVisible() && Weapons->GetHolster(State->Me, Slot, Holster, Place) &&
					(Place == static_cast<int32>(WeaponHolster::EPlace::Back) || Place == static_cast<int32>(WeaponHolster::EPlace::BackCross)));
			}
			State->GearOnBack += bSeen ? 1 : 0;
		}
		if (Stats.bMeasured)
		{
			// Each measure once (after the fit has settled): the gap and press averaged over the phase, the deepest at its worst.
			if (Stats.Measures != State->LastMeasure && Stats.bSettled)
			{
				State->LastMeasure = Stats.Measures;
				State->bMeasured = true;
				State->PressSum += Stats.Overlap;
				State->Overlap = State->PressSum / (State->GapCount + 1);
				State->Deepest = FMath::Max(State->Deepest, Stats.Deepest);
				State->GapSum += Stats.MeanGap;
				++State->GapCount;
				State->MeanGap = State->GapSum / State->GapCount;
			}
			State->Cells = Stats.Cells;
		}
		State->Pack = Stats.PackDepth;
		// No limb through the carrier: its legs clear of the carrier's legs and arms, its head of the carrier's head.
		if (const ASimPawnActor* Me = MeActor(); Me && FriendActor())
		{
			static const TArray<FCarrySmokeLimb> Legs = {{TEXT("thigh_l"), TEXT("calf_l"), 7.0f}, {TEXT("calf_l"), TEXT("foot_l"), 5.0f},
				{TEXT("thigh_r"), TEXT("calf_r"), 7.0f}, {TEXT("calf_r"), TEXT("foot_r"), 5.0f}};
			static const TArray<FCarrySmokeLimb> Arms = {{TEXT("upperarm_l"), TEXT("lowerarm_l"), 4.5f}, {TEXT("lowerarm_l"), TEXT("hand_l"), 3.5f},
				{TEXT("upperarm_r"), TEXT("lowerarm_r"), 4.5f}, {TEXT("lowerarm_r"), TEXT("hand_r"), 3.5f}};
			static const TArray<FCarrySmokeLimb> Head = {{TEXT("neck_01"), TEXT("head"), 9.0f}};
			const ASimPawnActor& Them = *FriendActor();
			const auto Least = [&](float& Keep, FString& KeepWho, const TArray<FCarrySmokeLimb>& Mine, const TArray<FCarrySmokeLimb>& Theirs)
			{
				FString Who;
				const float Room = CarrySmokeRoom(Them, Mine, *Me, Theirs, &Who);
				if (Room < Keep)
				{
					Keep = Room;
					KeepWho = Who;
				}
			};
			Least(State->LegRoom, State->LegWho, Legs, Legs);
			Least(State->LegRoom, State->LegWho, Legs, Arms);
			Least(State->HeadRoom, State->HeadWho, Head, Head);
			Least(State->ArmRoom, State->ArmWho, Arms, Head);
			// The knee as posed on the hidden mannequin and as drawn on the visible body (to see the pose reach the drawing).
			State->KneePosed = CarrySmokeKnee(Them.GetBody());
			State->KneeDrawn = CarrySmokeKnee(HoldDraw::VisibleMesh(Them));
			// The carrier's hands on the carried wrists: the further hand's distance to the nearest carried hand (cm).
			if (const USkeletalMeshComponent* MyMesh = HoldDraw::VisibleMesh(*Me), *TheirMesh = HoldDraw::VisibleMesh(Them); MyMesh && TheirMesh &&
				MyMesh->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE && TheirMesh->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE)
			{
				float Worst = 0.0f;
				for (const TCHAR* Mine : {TEXT("hand_l"), TEXT("hand_r")})
				{
					const FVector At = MyMesh->GetSocketLocation(Mine);
					const float Near = static_cast<float>(FMath::Min(FVector::Dist(At, TheirMesh->GetSocketLocation(TEXT("hand_l"))), FVector::Dist(At, TheirMesh->GetSocketLocation(TEXT("hand_r")))));
					Worst = FMath::Max(Worst, Near);
				}
				State->HandsOff = FMath::Max(State->HandsOff, Worst);
				if (const UMakeHumanAnimInstance* MyAnim = Cast<UMakeHumanAnimInstance>(MyMesh->GetAnimInstance()))
				{
					colony::arm::ArmAngles Angles;
					float Short = 0.0f;
					if (MyAnim->GetSolvedArm(true, Angles, Short))
					{
						State->ArmShort = FMath::Max(State->ArmShort, Short);
					}
					else
					{
						++State->ArmUnsolved;
					}
				}
			}
			// Where the thigh points, against straight down (degrees).
			if (const USkeletalMeshComponent* Seen = HoldDraw::VisibleMesh(Them); Seen && Seen->GetBoneIndex(TEXT("thigh_l")) != INDEX_NONE)
			{
				const FVector Thigh = (Seen->GetSocketLocation(TEXT("calf_l")) - Seen->GetSocketLocation(TEXT("thigh_l"))).GetSafeNormal();
				State->ThighOffDown = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(-Thigh.Z), -1.0f, 1.0f)));
			}
		}
		// Once the fit has settled and eased in (after a pack goes on it fits again first).
		if (!Stats.bSettled)
		{
			State->SettledAt = -1.0f;
			return;
		}
		if (State->SettledAt < 0.0f)
		{
			State->SettledAt = State->Age;
		}
		if (State->Age < State->SettledAt + 0.5f)
		{
			return;
		}
		if (!State->bHaveRest)
		{
			State->RestChest = Stats.ChestInSeat;
			State->RestTurn = Stats.TurnInSeat;
			State->bHaveRest = true;
			return;
		}
		State->MaxDrift = FMath::Max(State->MaxDrift, static_cast<float>(FVector::Dist(Stats.ChestInSeat, State->RestChest)));
		const FQuat Rest = State->RestTurn.Quaternion();
		const FQuat Now = Stats.TurnInSeat.Quaternion();
		State->MaxTurn = FMath::Max(State->MaxTurn, static_cast<float>(FMath::RadiansToDegrees(Rest.AngularDistance(Now))));
	};
	const auto Report = [=, this](const FString& Name)
	{
		Notes.Add(FString::Printf(TEXT("%s: glued %d of %d frames; chest moved on the carrier's spine %.2f cm, turned %.2f deg; backs: press %.1f cm, mean gap %.1f cm over %d cells; pack %.1f cm; room: legs %.1f, head %.1f, arms by head %.1f cm"),
			*Name, State->GluedFrames, State->Frames, State->MaxDrift, State->MaxTurn, State->Overlap, State->MeanGap, State->Cells, State->Pack,
			State->LegRoom, State->HeadRoom, State->ArmRoom));
		Notes.Add(FString::Printf(TEXT("%s: left knee bent %.0f deg posed, %.0f deg drawn; left thigh %.0f deg off straight down; carrier's hands up to %.0f cm off the carried hands (right arm short by up to %.0f cm, unsolved %d frames)"), *Name, State->KneePosed, State->KneeDrawn, State->ThighOffDown, State->HandsOff, State->ArmShort, State->ArmUnsolved));
		PhaseNumbers.Add(Name + TEXT("_leg_room_cm"), State->LegRoom);
		PhaseNumbers.Add(Name + TEXT("_head_room_cm"), State->HeadRoom);
		if (State->LegRoom < 0.0f || State->HeadRoom < 0.0f || State->ArmRoom < 0.0f)
		{
			Fail(FString::Printf(TEXT("%s: a carried limb went into the carrier (legs %.1f [%s], head %.1f [%s], arms by head %.1f [%s] cm)"), *Name,
				State->LegRoom, *State->LegWho, State->HeadRoom, *State->HeadWho, State->ArmRoom, *State->ArmWho));
		}
		PhaseNumbers.Add(Name + TEXT("_drift_cm"), State->MaxDrift);
		PhaseNumbers.Add(Name + TEXT("_turn_deg"), State->MaxTurn);
		PhaseNumbers.Add(Name + TEXT("_overlap_cm"), State->Overlap);
		PhaseNumbers.Add(Name + TEXT("_gap_cm"), State->MeanGap);
		PhaseNumbers.Add(Name + TEXT("_deepest_cm"), State->Deepest);
		if (State->GearOnBack > 0)
		{
			Fail(FString::Printf(TEXT("%s: the carrier's shield or rifle was drawn on its back under the carried body on %d frames"), *Name, State->GearOnBack));
		}
		if (State->GluedFrames < State->Frames * 9 / 10)
		{
			Fail(FString::Printf(TEXT("%s: the carried body was glued on only %d of %d frames"), *Name, State->GluedFrames, State->Frames));
		}
		if (State->MaxDrift > 0.5f || State->MaxTurn > 0.5f)
		{
			Fail(FString::Printf(TEXT("%s: the carried body moved on the carrier's back (%.2f cm, %.2f deg)"), *Name, State->MaxDrift, State->MaxTurn));
		}
		if (!State->bMeasured)
		{
			Fail(FString::Printf(TEXT("%s: the backs were never measured with the body held (it never came to rest, or no mesh data to read)"), *Name));
		}
		else if (State->Pack > 0.0f && State->Deepest > 4.0f && State->Deepest <= 5.5f && State->Overlap <= 2.0f && State->MeanGap <= 8.0f)
		{
			// KNOWN FAULT, open (docs/status/mks6fz-playtest.md): running with a jump pack, one look in five or six shows one spot 4.3 to
			// 4.9 cm deep while the rest of the back lies right. Written down, not failed, until the next pack mends it (sneed's
			// choice, 12-27): the limit stays 4 cm, and this branch goes away with the fault. Deeper than 5.5 cm isn't that fault any more and fails.
			Notes.Add(FString::Printf(TEXT("%s: KNOWN FAULT: a spot %.1f cm deep on the jump pack (limit 4.0); press %.1f cm, mean gap %.1f cm"), *Name, State->Deepest, State->Overlap, State->MeanGap));
			UE_LOG(LogTemp, Warning, TEXT("SmokeTest carry: KNOWN FAULT in %s: a spot %.1f cm deep on the jump pack (limit 4.0)"), *Name, State->Deepest);
		}
		else if (State->Overlap > 2.0f || State->Deepest > 4.0f || State->MeanGap > (State->Pack > 0.0f ? 8.0f : 4.5f))
		{
			// Flush: pressed together no more than flesh gives (on average 2 cm over 95% of the back, 4 cm at the deepest spot ever), and
			// on average under 4.5 cm apart down the middle, the spine's groove and the small of the back included (they are
			// hollows; the random bodies differ: 2 to 4.5 cm measured, no daylight seen in the pictures at the edges); on a jump
			// pack, under 8 cm over the pack's face (its two tanks are round: the back lies on them, with their hollows between).
			Fail(FString::Printf(TEXT("%s: the backs are not flush: press %.1f cm, deepest %.1f cm, mean gap %.1f cm"), *Name, State->Overlap, State->Deepest, State->MeanGap));
		}
	};

	// 1. A flat map; the protagonist in direct control; a second colonist put down beside it.
	FPhase Setup;
	Setup.Name = TEXT("carry_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = Prot();
		if (!B || !P || !Pawns() || !Carry())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, USimPawnSubsystem or UBodyCarrySubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(11.0f, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(CarrySmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		State->Me = P->FindProtagonist();
		B->StepOnce();
		if (State->Me == colony::kNoEntity || !P->EnterDirectMode(State->Me))
		{
			Fail(TEXT("could not take control of the protagonist"));
			return;
		}
		P->GetBody()->SetFirstPerson(false);
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.id != State->Me && View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && !View.downed)
			{
				State->Friend = View.id;
				break;
			}
		}
		if (State->Friend == colony::kNoEntity)
		{
			Fail(TEXT("no second colonist to carry"));
			return;
		}
		// A clear yard for the pictures: no trees or bushes anywhere, no other colonists, nothing lying about near the middle.
		colony::Sim* Sim = SimOf();
		for (int32 x = 0; x < Options.MapSize; ++x)
		{
			for (int32 y = 0; y < Options.MapSize; ++y)
			{
				Sim->plants().remove(colony::CellPos{x, y, 0});
			}
		}
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			const bool bOtherPawn = View.category == colony::ThingCategory::Pawn && View.id != State->Me && View.id != State->Friend;
			const bool bNear = View.category != colony::ThingCategory::Pawn && FMath::Abs(View.x - 64.0f) < 30.0f && FMath::Abs(View.y - 64.0f) < 30.0f;
			if (bOtherPawn || bNear)
			{
				B->Submit(colony::DestroyThingCommand{View.id});
			}
		}
		Teleport(State->Me, 64.0f, 64.0f);
	};
	Phases.Add(MoveTemp(Setup));

	// 2. Knock the friend down (blows until it is down; a corpse would do too).
	FPhase Down;
	Down.Name = TEXT("carry_down");
	Down.WarmupSeconds = 0.1f;
	Down.MeasureSeconds = 8.0f;
	Down.Setup = [=, this]()
	{
		const colony::ThingView* MeView = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Me) : nullptr;
		if (MeView)
		{
			Teleport(State->Friend, MeView->x + 2.5f, MeView->y);
			// A rifle and a shield on the carrier (sneed 2026-12-25: both stood through the body it carried).
			if (colony::Sim* Sim = SimOf())
			{
				const colony::CellPos At{FMath::FloorToInt32(MeView->x), FMath::FloorToInt32(MeView->y), 0};
				std::string Why;
				const colony::Entity Rifle = Sim->things().spawn(std::string("Gun_BoltActionRifle"), At);
				const colony::Entity Shield = Sim->apparel().make(Sim->defs().idOf("Things", "Apparel_ShieldMedium"), Sim->defs().idOf("Things", "Steel"), -1, At, &Why);
				if (Rifle == colony::kNoEntity || !Sim->combat().equip(State->Me, Rifle, &Why) || Shield == colony::kNoEntity ||
					!Sim->apparel().putOn(State->Me, Shield, Why))
				{
					Fail(FString::Printf(TEXT("carry_down: could not give the carrier a rifle and a shield: %s"), UTF8_TO_TCHAR(Why.c_str())));
				}
			}
		}
		State->ResetPhase();
		State->NextHit = 0.3f;
	};
	Down.OnFrame = [=, this]()
	{
		State->Age += GetWorld()->GetDeltaSeconds();
		const colony::ThingView* View = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Friend) : nullptr;
		if (!View || View->downed || View->dead || State->Age < State->NextHit)
		{
			return;
		}
		Bridge()->Submit(colony::DamagePawnCommand{State->Friend, "Blunt", 7.0f, -1});
		++State->Hits;
		State->NextHit = State->Age + 0.2f;
	};
	Down.Verify = [=, this]()
	{
		const colony::ThingView* View = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Friend) : nullptr;
		Notes.Add(FString::Printf(TEXT("carry_down: %d blows, %s"), State->Hits, View ? (View->dead ? TEXT("dead") : (View->downed ? TEXT("downed") : TEXT("standing"))) : TEXT("gone")));
		if (!View || !(View->downed || View->dead))
		{
			Fail(TEXT("carry_down: the friend never went down"));
		}
	};
	Phases.Add(MoveTemp(Down));

	// 3. X: lift it onto the back (pictures through the lift).
	FPhase Lift;
	Lift.Name = TEXT("carry_lift");
	Lift.WarmupSeconds = 0.1f;
	Lift.MeasureSeconds = 3.5f;
	Lift.Setup = [=, this]()
	{
		const colony::ThingView* View = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Friend) : nullptr;
		if (View)
		{
			Teleport(State->Me, View->x - 0.9f, View->y);
		}
		Bridge()->Submit(colony::CarryPawnCommand{State->Me, State->Friend, false});
		State->ResetPhase();
	};
	Lift.OnFrame = [=, this]()
	{
		State->Age += GetWorld()->GetDeltaSeconds();
		Frame(TEXT("side"));
		for (int32 N = 0; N < 6; ++N)
		{
			const float At = 0.4f + N * 0.5f;
			if (State->Age >= At && State->Shots == N)
			{
				Shot(FString::Printf(TEXT("carry_lift_side_%d"), N));
			}
		}
	};
	Lift.Verify = [=, this]()
	{
		const colony::ThingView* View = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Friend) : nullptr;
		UBodyCarrySubsystem::FGlueStats Stats;
		const bool bGlued = Carry() && Carry()->GetGlueStats(entt::to_integral(State->Friend), Stats) && Stats.bGlued;
		Notes.Add(FString::Printf(TEXT("carry_lift: carried by me %s, glued %s"), View && View->carriedBy == State->Me ? TEXT("yes") : TEXT("no"), bGlued ? TEXT("yes") : TEXT("no")));
		if (!View || View->carriedBy != State->Me)
		{
			Fail(TEXT("carry_lift: X did not lift the friend"));
		}
		else if (!bGlued)
		{
			Fail(TEXT("carry_lift: the lifted body was not glued to the back"));
		}
	};
	Phases.Add(MoveTemp(Lift));

	// 4. Carrying: standing, walking, running, sprinting, turning; then the same with a jump pack on.
	struct FCarryKind
	{
		const TCHAR* Name;
		double Forward;
		double Right;
		bool bWalk;
		bool bSprint;
		float TurnRate;  // degrees a second
		bool bPack;
	};
	const FCarryKind Kinds[] = {
		{TEXT("carry_stand"), 0.0, 0.0, false, false, 0.0f, false},
		{TEXT("carry_walk"), 1.0, 0.0, true, false, 0.0f, false},
		{TEXT("carry_run"), 1.0, 0.0, false, false, 0.0f, false},
		{TEXT("carry_sprint"), 1.0, 0.0, false, true, 0.0f, false},
		{TEXT("carry_turn"), 1.0, 0.0, false, false, 110.0f, false},
		{TEXT("carry_strafe"), 0.0, 1.0, true, false, 0.0f, false},
		{TEXT("pack_stand"), 0.0, 0.0, false, false, 0.0f, true},
		{TEXT("pack_run"), 1.0, 0.0, false, false, 0.0f, true},
		{TEXT("pack_sprint_turn"), 1.0, 0.0, false, true, 90.0f, true},
	};
	const TCHAR* const Views[] = {TEXT("side"), TEXT("back"), TEXT("otherside"), TEXT("top"), TEXT("front")};
	for (const FCarryKind& Kind : Kinds)
	{
		FPhase Phase;
		Phase.Name = Kind.Name;
		Phase.WarmupSeconds = 0.1f;
		Phase.MeasureSeconds = 5.0f;
		const FCarryKind K = Kind;
		if (K.Forward == 0.0 && K.Right == 0.0)
		{
			// Standing, the body is fitted first (again once the pack is on): what counts is how it lies once it is held.
			Phase.Ready = [=, this]()
			{
				UBodyCarrySubsystem::FGlueStats Stats;
				return Carry() && Carry()->GetGlueStats(entt::to_integral(State->Friend), Stats) && Stats.bGlued && Stats.bSettled && (!K.bPack || Stats.PackDepth > 0.0f);
			};
		}
		Phase.Setup = [=, this]()
		{
			State->ResetPhase();
			// Back near the middle of the map, so a sprint never reaches its edge.
			if (const colony::ThingView* MeView = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Me) : nullptr)
			{
				const float Half = 64.0f;
				if (FMath::Abs(MeView->x - Half) > 25.0f || FMath::Abs(MeView->y - Half) > 25.0f)
				{
					Teleport(State->Me, Half, Half);
				}
			}
			if (K.bPack && Bridge() && SimOf() && !State->bPackOn)
			{
				// A jump pack put straight on (the bag would refuse it: the carried body is heavy enough already).
				colony::Sim* Sim = SimOf();
				const colony::ThingView* MeView = Bridge()->GetCurrentSnapshot().find(State->Me);
				if (MeView)
				{
					const colony::Entity Pack = Sim->things().spawn(std::string("Apparel_PackJump"),
						colony::CellPos{FMath::FloorToInt32(MeView->x), FMath::FloorToInt32(MeView->y), 0});
					std::string Why;
					if (Pack == colony::kNoEntity || !Sim->combat().equip(State->Me, Pack, &Why))
					{
						Fail(FString::Printf(TEXT("%s: could not put the jump pack on: %s"), K.Name, UTF8_TO_TCHAR(Why.c_str())));
					}
					else
					{
						State->bPackOn = true;
					}
				}
			}
			if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
			{
				if (K.Forward != 0.0 || K.Right != 0.0)
				{
					Body->SetScriptedInput(K.Right, K.Forward, K.bWalk, K.bSprint);
				}
				else
				{
					Body->ClearScriptedInput();
				}
			}
		};
		Phase.OnFrame = [=, this]()
		{
			if (K.TurnRate != 0.0f)
			{
				if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
				{
					Body->Look(K.TurnRate * GetWorld()->GetDeltaSeconds(), 0.0f);
				}
			}
			Watch();
			// A film strip: a view a second, two frames each 0.15 s apart, from 0.8 s in.
			const int32 Slot = State->Shots;
			const int32 ViewIndex = Slot / 2;
			if (ViewIndex < static_cast<int32>(UE_ARRAY_COUNT(Views)))
			{
				Frame(Views[ViewIndex]);
				const float At = 0.8f + ViewIndex * 0.85f + (Slot % 2) * 0.15f;
				if (State->Age >= At)
				{
					Shot(FString::Printf(TEXT("%s_%s_%d"), K.Name, Views[ViewIndex], Slot % 2));
				}
			}
		};
		Phase.Verify = [=, this]()
		{
			Report(K.Name);
			if (AProtagonistPawn* Body = Prot() ? Prot()->GetBody() : nullptr)
			{
				Body->ClearScriptedInput();
			}
			if (K.bPack && State->Pack <= 0.0f)
			{
				Fail(FString::Printf(TEXT("%s: the jump pack was not worn (no pack depth measured)"), K.Name));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}

	// 5. X again: set down behind (pictures through the lay).
	FPhase Lay;
	Lay.Name = TEXT("carry_lay");
	Lay.WarmupSeconds = 0.1f;
	Lay.MeasureSeconds = 3.5f;
	Lay.Setup = [=, this]()
	{
		Bridge()->Submit(colony::CarryPawnCommand{State->Me, colony::kNoEntity, true});
		State->ResetPhase();
	};
	Lay.OnFrame = [=, this]()
	{
		State->Age += GetWorld()->GetDeltaSeconds();
		Frame(TEXT("side"));
		for (int32 N = 0; N < 5; ++N)
		{
			if (State->Age >= 0.3f + N * 0.6f && State->Shots == N)
			{
				Shot(FString::Printf(TEXT("carry_lay_side_%d"), N));
			}
		}
	};
	Lay.Verify = [=, this]()
	{
		const colony::ThingView* View = Bridge() ? Bridge()->GetCurrentSnapshot().find(State->Friend) : nullptr;
		const ASimPawnActor* F = FriendActor();
		if (!View || View->carriedBy != colony::kNoEntity)
		{
			Fail(TEXT("carry_lay: X did not set the friend down"));
		}
		if (F && F->IsRagdollGlued())
		{
			Fail(TEXT("carry_lay: the body set down is still glued"));
		}
	};
	Phases.Add(MoveTemp(Lay));
}
