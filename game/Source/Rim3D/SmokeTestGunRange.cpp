// The gun range (docs/design/gun-range.md): a first-person scene to play, not a check. The player's colonist (a random
// creator woman) stands at one end of a cleared flat field with the guns of assets/guns.json in a rack; random creator
// women stand and walk at 8 to 30 m. The sim does all the shooting, wounds, downing and dying; UGunRangeSubsystem draws
// the arms and guns. Home (or downing them all) brings a new group. -GunRangeScript runs a short tour by itself and saves
// pictures to game/Saved/GunRange/ (each gun from the hip, aimed, firing and cooling down, then a downed target).

#include "SmokeTest.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "BloodSubsystem.h"
#include "CreatorPeople.h"
#include "FightSubsystem.h"
#include "GunRangeSubsystem.h"
#include "HoldDraw.h"
#include "MakeHumanAnimInstance.h"
#include "KeyBindings.h"
#include "KillFeedSubsystem.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SoundSubsystem.h"
#include "WeaponDrawSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector GunRangeOrigin(-1695000.0, 1300000.0, 0.0);
	constexpr int32 GunRangeTargets = 8;

	/** How a target behaves (sneed, 2026-11-17): some stand, some flee on sight, some flee when attacked, some fight back
	 *  with their fists when attacked. Driven by the scene with ordinary commands, as a player would drive them, until the
	 *  sim's own sight and flee settings come (the stealth thread). */
	enum class EGunRangeBehaviour : uint8
	{
		Stand,
		FleeOnSight,
		FleeWhenHit,
		Fists,
		FightBack,  // a remnant machine (M): shot at, it turns hostile and fights with its own gun (the sim's AI)
	};

	const TCHAR* GunRangeBehaviourName(EGunRangeBehaviour B)
	{
		switch (B)
		{
			case EGunRangeBehaviour::FleeOnSight: return TEXT("flees on sight");
			case EGunRangeBehaviour::FleeWhenHit: return TEXT("flees when hit");
			case EGunRangeBehaviour::Fists: return TEXT("fights back");
			case EGunRangeBehaviour::FightBack: return TEXT("machine, shoots back when shot");
			default: return TEXT("stands");
		}
	}

	/** She sees the player this close (the field is open; the sim's sight will replace this). */
	constexpr float GunRangeSightMetres = 20.0f;

	struct FGunRangeTarget
	{
		colony::Entity Thing = colony::kNoEntity;
		EGunRangeBehaviour Behaviour = EGunRangeBehaviour::Stand;
		bool bFleeing = false;
		bool bAngry = false;
		bool bTurned = false;   // struck and handed to the sim's fight response
		bool bSprinted = false;
		bool bCharged = false;
		float TurnedDist = 0.0f;
		float NextOrder = 0.0f;
		int32 Seed = 0;
		TWeakObjectPtr<USkeletalMeshComponent> AppliedTo;
		bool bWalker = false;
		colony::CellPos A;
		colony::CellPos B;
		bool bToB = true;
		float NextMove = 0.0f;
		// A guard group (U, docs/design/stealth.md): she walks a few steps away from you, then at `GuardAt` goes over to a
		// hostile side, unaware, her back to you. From then on the sim's own sight, hearing and fighting drive her.
		float GuardAt = 0.0f;
		bool bGuard = false;
	};

	struct FGunRangeState
	{
		colony::Entity Player = colony::kNoEntity;
		int32 PlayerSeed = 0;
		bool bRandomPlayer = false;
		FString PlayerLook;  // -GunRangePlayerLook=<file>: a creator look text (the title's Character.txt) for the player
		TWeakObjectPtr<USkeletalMeshComponent> PlayerAppliedTo;
		bool bControlled = false;
		bool bArmed = false;
		colony::CellPos Middle{64, 64, 0};
		colony::CellPos Stand{50, 64, 0};
		colony::CellPos RackCell{49, 62, 0};
		TArray<colony::Entity> Rack;
		TArray<FGunRangeTarget> Targets;
		TSet<colony::Entity> Known;   // pawns that existed before a spawn (to find the new ones)
		TSet<colony::Entity> Attacked; // pawns a shot or a blow has struck (from the sim's events)
		bool bListening = false;
		int32 Fled = 0;
		int32 FistSwings = 0;
		int32 Sprinted = 0;
		int32 Charged = 0;
		int32 PendingSpawn = 0;       // frames until the spawned pawns are looked for
		int32 MachinesTurned = 0;     // machines shot at that turned to fight
		int32 Group = 0;
		bool bGuards = false;         // this group are unaware hostile guards to sneak up on (U)
		bool bMachines = false;       // this group are remnant machines (M): two troopers, a reaper, a dragoon, a centroid
		int32 GuardsSet = 0;
		bool bStopAlarm = false;      // the colony alarm went off at the guards: the range switches it off again
		float AllDownFor = 0.0f;
		float Clock = 0.0f;
		float GrenadesNextCheck = 0.0f; // the belt is topped up when empty (sneed 2026-11-19)
		float AmmoNextCheck = 0.0f;
		bool bGrenadesSpawned = false;
		// The scripted tour.
		int32 Step = 0;
		float StepTime = 0.0f;
		int32 Gun = 0;
		int32 Shots = 0;
		// A fixed view of the empty ground beside the range. Pair shots with impacts by projectile ID.
		bool bOnlySpray = false;
		int32 SprayGun = INDEX_NONE;
		FVector SprayAim = FVector::ZeroVector;
		TMap<colony::Entity, FVector> SprayPending;
		int32 SprayFired = 0;
		int32 SprayLanded = 0;
		int32 SprayNear = 0;
		double SprayWorst = 0.0;
		float SprayLift = 0.0f;
		bool bSawLowering = false;
		bool bBackAtReady = false;
		int32 FixedGripFrames = 0;
		int32 ElbowGun[2] = {INDEX_NONE, INDEX_NONE};
		FVector LastElbow[2] = {FVector::ZeroVector, FVector::ZeroVector};
		double WorstElbowStep = 0.0;
		bool bExpectFixedGrip = false;
		int32 FixedGripMisses = 0;
		double FixedGripWorst = 0.0;
		bool bFiringPicture = false;
		int32 Pictures = 0;
		// A picture a moment after the first react clip of each gun (the flinch and the blood).
		int32 HitClipsAtStep = 0;
		float HitSeenAt = -1.0f;
		bool bHitPicture = false;
		bool bSwingPicture = false;
		int32 MeleeTour = 0;  // step 15: every rack melee weapon in the hand, first and third person
		int32 GunTour = 0;    // step 16: every rack gun held ready and aimed, first and third person
		// Arms that can't bend wrong (docs/design/weapon-hold.md): every frame a hand is on a weapon, both views, each arm
		// measured (the solver's own reading and the drawn bones'); any angle outside human limits is a failure.
		int32 ArmFrames = 0;
		int32 ArmFails = 0;
		int32 ArmShort = 0;
		float ArmWorstGap = 0.0f;
		// Arms clear of the gun (sneed 2026-11-30): hand-frames on a gun, how many had an arm drawn into it, the worst.
		int32 ClipFrames = 0;
		int32 Heals = 0;
		int32 ClipBad = 0;
		float ClipWorst = 0.0f;
		float ClipNaturalWorst = 0.0f;
		TMap<FString, float> ClipWorstBy;
		TMap<FString, int32> ClipBadBy;  // hand-frames with an arm in the gun, by the same keys
		TSet<FString> ShapeNoted;
		TMap<FString, int32> ShortBy;  // hand-frames off the grip per gun, view and arm
		float ArmWorstTwist = 0.0f;
		float ArmWorstWrist = 0.0f;
		float ArmWorstElbow = 0.0f;
		float ArmWorstShort = 0.0f;
		TMap<FString, int32> ArmFailsBy;
		bool bKillFeedLines = false;
		colony::Entity FlickFrom = colony::kNoEntity;  // step 14: the lock before the flick
		bool bFlickLeftTried = false;
		bool bFlickTried = false;
		// -GunRangeIdleRecord=<seconds>: frames of a standing target close up (gunrange_idle/rec_0000.png ...).
		int32 IdleRecorded = 0;
		TWeakObjectPtr<ACameraActor> IdleCamera;
		// Close-up pictures from a camera of their own (sneed's 2026-11-22 list: the stock from the side, the parting,
		// the groin after torso shots): the view goes back to what it was right after.
		TWeakObjectPtr<ACameraActor> ShotCamera;
		TWeakObjectPtr<AActor> ShotCameraFrom;
		// -GunRangeOnly=hit,bows: only these parts of the tour. "hit": a standing target shot three times, each hit filmed
		// close at 30 frames a second with its arms measured (sneed 2026-12-02: the right arm twisted into the body);
		// "bows": each bow drawn, loosed and nocked again, close up (docs/design/bows.md).
		bool bOnlyHit = false;
		bool bOnlyBows = false;
		/** -GunRangeOnly=pila: the pila thrown twice and the next drawn off the back, filmed (docs/design/bows.md "The pila"). */
		bool bOnlyPila = false;
		int32 PilaGun = -1;
		int32 PilaThrows = 0;
		colony::Entity HitTarget = colony::kNoEntity;
		int32 HitShot = 0;
		int32 HitFrame = 0;
		float HitFiredAt = -1.0f;
		FVector HitEye = FVector::ZeroVector;
		FVector HitAt = FVector::ZeroVector;
		FVector HitHandRest = FVector::ZeroVector;
		float HitWorstInCm = 0.0f;
		FVector HitHandRestL = FVector::ZeroVector;
		float HitWorstOutCm = 0.0f;
		int32 HitRifle = 0;
		TArray<int32> BowGuns;
		int32 BowTour = 0;
		// -GunRangeOnly=wreck (or after the bows): a centroid killed beside you and lifted with X (monsters.md "Wrecks").
		bool bOnlyWreck = false;
		// -GunRangeOnly=holds: only the third-person hold tour (with -GunRangeTour=<def text>), then the wreck.
		bool bOnlyHolds = false;
		colony::Entity WreckThing = colony::kNoEntity;
		int32 BowHitsBefore = 0;
		int32 BowAimShots = 0;
		bool bBowFired = false;
		// Shift/Ctrl+P: the gunship just spawned gets its patrol order this many ticks on, over this spot.
		int32 AirPatrolWait = 0;
		uint32 AirPatrolAfter = 0;
		float AirPatrolX = 0.0f;
		float AirPatrolY = 0.0f;
	};

	void GunRangeStrip(colony::Sim& Sim, USimSubsystem& B, colony::Entity Pawn)
	{
		for (const colony::Entity Item : Sim.apparel().worn(Pawn))
		{
			std::string Error;
			Sim.apparel().takeOff(Pawn, Item, Error);
			B.Submit(colony::DestroyThingCommand{Item});
		}
	}

	/** Two of each group of targets come dressed (sneed 2026-12-04): the nearest in marine armour and helmet over a shirt
	 *  and trousers, the next in everyday clothes. The rest stay bare, for the hit and gore checks. */
	void GunRangeDress(colony::Sim& Sim, colony::Entity Pawn, int32 Index, colony::CellPos At)
	{
		static const std::vector<const char*> Outfits[2] = {
			{"Apparel_Pants", "Apparel_TShirt", "Apparel_MarineArmor", "Apparel_MarineHelmet"},
			{"Apparel_Pants", "Apparel_ButtonShirt", "Apparel_Jacket"},
		};
		if (Index < 0 || Index >= 2)
		{
			return;
		}
		for (const char* Name : Outfits[Index])
		{
			const colony::DefId Def = Sim.defs().idOf("Things", Name);
			if (!Def.valid())
			{
				continue;
			}
			const bool bStuffed = Sim.defs().get(Def).has("stuffCategories");
			const char* Stuff = std::string(Name) == "Apparel_Jacket" ? "Leather_Plain" : "Cloth";
			const colony::DefId StuffId = bStuffed ? Sim.defs().idOf("Things", Stuff) : colony::DefId{};
			std::string Why;
			const colony::Entity Item = Sim.apparel().make(Def, StuffId, -1, At, &Why);
			std::string Error;
			if (Item == colony::kNoEntity || !Sim.apparel().putOn(Pawn, Item, Error))
			{
				UE_LOG(LogTemp, Warning, TEXT("Gun range: %s would not go on a target (%s%s)"), UTF8_TO_TCHAR(Name), UTF8_TO_TCHAR(Why.c_str()), UTF8_TO_TCHAR(Error.c_str()));
			}
		}
	}
}

void USmokeTestSubsystem::BuildGunRangePhases()
{
	const TSharedRef<FGunRangeState> State = MakeShared<FGunRangeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto PawnsOf = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	const auto Range = [this]() { return GetWorld()->GetSubsystem<UGunRangeSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const bool bScript = FParse::Param(FCommandLine::Get(), TEXT("GunRangeScript"));
	int32 BaseSeed = 1;
	FParse::Value(FCommandLine::Get(), TEXT("GunRangeSeed="), BaseSeed);

	// A new group of targets: the old ones go, eight new random women come (seeded by the group number).
	const auto SpawnGroup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim())
		{
			return;
		}
		for (const FGunRangeTarget& T : State->Targets)
		{
			if (B->GetCurrentSnapshot().find(T.Thing))
			{
				B->Submit(colony::DestroyThingCommand{T.Thing});
			}
		}
		State->Targets.Reset();
		State->Known.Reset();
		State->Attacked.Reset();
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn)
			{
				State->Known.Add(View.id);
			}
		}
		if (State->bMachines)
		{
			// M: the remnant machines (sneed 2026-11-30, 2026-12-01): two troopers in front, a reaper (blades, pounces) and a
			// dragoon (needle rifle on a turret) on the flanks, a centroid behind them, a scorcher and a drone out wide, a borer far back and a breacher on the right. They stand until shot at, then fight
			// back: the guns with the raid AI, the reaper charging in. Parts come off as they are hurt (a blade arm or leg
			// the sim takes off, plates and legs as their health falls).
			B->Submit(colony::SpawnThingCommand{"Mech_Militor", colony::CellPos{State->Stand.x + 16, State->Stand.y - 4, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Militor", colony::CellPos{State->Stand.x + 18, State->Stand.y + 4, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Scyther", colony::CellPos{State->Stand.x + 22, State->Stand.y - 9, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Pikeman", colony::CellPos{State->Stand.x + 24, State->Stand.y + 9, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Centipede", colony::CellPos{State->Stand.x + 28, State->Stand.y, 0}});
			// Batch 16 (sneed 2026-12-01): a scorcher (flamethrower) and a hunter-killer drone (flies in and blows up).
			B->Submit(colony::SpawnThingCommand{"Mech_Scorcher", colony::CellPos{State->Stand.x + 20, State->Stand.y + 12, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_HunterDrone", colony::CellPos{State->Stand.x + 26, State->Stand.y - 13, 0}});
			// Batch 17 (sneed 2026-12-02): a remnant borer (thump cannon that smashes walls) far back and a remnant breacher
			// (huge power claws, slow, very tough) out on the right.
			B->Submit(colony::SpawnThingCommand{"Mech_Termite", colony::CellPos{State->Stand.x + 32, State->Stand.y - 6, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Tunneler", colony::CellPos{State->Stand.x + 24, State->Stand.y + 16, 0}});
			// sneed 2026-12-10: the remnant juggernaut (clawed brute) on the left, a sentinel (long needle rifle) out wide right
			// and a bastion (four-legged gun platform) far back in the middle.
			B->Submit(colony::SpawnThingCommand{"Mech_Juggernaut", colony::CellPos{State->Stand.x + 26, State->Stand.y - 18, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Legionary", colony::CellPos{State->Stand.x + 30, State->Stand.y + 20, 0}});
			B->Submit(colony::SpawnThingCommand{"Mech_Centurion", colony::CellPos{State->Stand.x + 36, State->Stand.y + 4, 0}});
			State->PendingSpawn = 2;
			++State->Group;
			State->AllDownFor = 0.0f;
			return;
		}
		// Two rows: near ones standing, far ones walking across.
		static const int32 Ahead[GunRangeTargets] = {10, 12, 14, 17, 20, 23, 26, 30};
		static const int32 Side[GunRangeTargets] = {-3, 3, -6, 1, 6, -2, 4, -5};
		for (int32 i = 0; i < GunRangeTargets; ++i)
		{
			B->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{State->Stand.x + Ahead[i], State->Stand.y + Side[i], 0}});
		}
		State->PendingSpawn = 2;
		++State->Group;
		State->AllDownFor = 0.0f;
	};

	// The spawned pawns found a step later: seeds, the player's side, drafted (they stand where told), no clothes.
	const auto AdoptGroup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
		if (!Sim || !Pawns)
		{
			return;
		}
		const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
		const colony::DefDatabase* Defs = B->GetDefs().get();
		TArray<const colony::ThingView*> New;
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category == colony::ThingCategory::Pawn && !State->Known.Contains(View.id) && View.id != State->Player && !View.dead)
			{
				New.Add(&View);
			}
		}
		New.Sort([](const colony::ThingView& L, const colony::ThingView& R) { return L.x < R.x; });
		for (int32 i = 0; i < New.Num(); ++i)
		{
			const colony::ThingView& View = *New[i];
			FGunRangeTarget T;
			T.Thing = View.id;
			if (View.def.valid() && Defs->get(View.def).text("race.intelligence") == "Mechanoid")
			{
				// A machine: no looks or clothes, on the player's side and standing still until it is shot at.
				B->Submit(colony::SetFactionCommand{View.id, 1});
				T.Behaviour = EGunRangeBehaviour::FightBack;
				State->Targets.Add(T);
				continue;
			}
			T.Seed = (BaseSeed * 7919 + State->Group * 1000 + i) * 104729 + 17;
			const FSimPawnLooks From = View.looks >= 0 ? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(View.looks)], Defs) : FSimPawnLooks();
			Pawns->SetLooksOverride(View.id, CreatorPeople::RandomLooks(T.Seed, true, From));
			GunRangeStrip(*Sim, *B, View.id);
			GunRangeDress(*Sim, View.id, i, colony::CellPos{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), 0});
			B->Submit(colony::SetFactionCommand{View.id, 1});
			// The far half walk across the field and back; the near half stand. In each half: one stands, one flees when
			// hit, one fights back with her fists, one flees as soon as she sees you.
			T.bWalker = i >= GunRangeTargets / 2;
			static const EGunRangeBehaviour Kinds[4] = {EGunRangeBehaviour::Stand, EGunRangeBehaviour::FleeWhenHit, EGunRangeBehaviour::Fists,
				EGunRangeBehaviour::FleeOnSight};
			T.Behaviour = Kinds[i % 4];
			const colony::CellPos Here{FMath::FloorToInt32(View.x), FMath::FloorToInt32(View.y), 0};
			T.A = colony::CellPos{Here.x, State->Stand.y - 9, 0};
			T.B = colony::CellPos{Here.x, State->Stand.y + 9, 0};
			T.NextMove = State->Clock + 1.0f + i * 0.7f;
			if (State->bGuards)
			{
				// Guards: nobody walks or follows the scene's own behaviours; each turns her back by walking 3 m away.
				T.bWalker = false;
				// Three of four come at you with their fists once alerted; the fourth runs as soon as she sees you.
				T.Behaviour = i % 4 == 3 ? EGunRangeBehaviour::FleeOnSight : EGunRangeBehaviour::Fists;
				T.GuardAt = State->Clock + 6.0f;
				T.A = colony::CellPos{Here.x + 3, Here.y, 0};
			}
			State->Targets.Add(T);
		}
		B->StepOnce();
		for (const FGunRangeTarget& T : State->Targets)
		{
			if (T.Behaviour == EGunRangeBehaviour::FightBack)
			{
				continue;  // machines aren't drafted: they stand where they are
			}
			B->Submit(colony::DraftCommand{T.Thing, true});
			if (State->bGuards)
			{
				B->Submit(colony::MoveOrderCommand{T.Thing, T.A});
			}
		}
		Notes.Add(FString::Printf(TEXT("gunrange: group %d, %d targets%s"), State->Group, State->Targets.Num(), State->bGuards ? TEXT(", unaware guards") : TEXT("")));
		for (const FGunRangeTarget& T : State->Targets)
		{
			Notes.Add(FString::Printf(TEXT("gunrange:   target %u %s%s"), entt::to_integral(T.Thing), GunRangeBehaviourName(T.Behaviour), T.bWalker ? TEXT(", walking") : TEXT("")));
		}
	};

	FPhase Play;
	Play.Name = TEXT("gunrange");
	Play.WarmupSeconds = 6.0f;
	float Minutes = bScript ? 3.5f : 240.0f;  // the melee line-up (step 15) adds about 25 s, the gun hold tour (16) about 30 s
	FParse::Value(FCommandLine::Get(), TEXT("GunRangeMinutes="), Minutes);
	Play.MeasureSeconds = Minutes * 60.0f;
	Play.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		UGunRangeSubsystem* G = Range();
		if (!B || !Pawns || !G)
		{
			Fail(TEXT("USimSubsystem, USimPawnSubsystem or UGunRangeSubsystem did not start"));
			return;
		}
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			for (const TCHAR* Command : {TEXT("sg.ShadowQuality 4"), TEXT("sg.GlobalIlluminationQuality 4"), TEXT("sg.ReflectionQuality 4"),
				TEXT("sg.PostProcessQuality 4"), TEXT("sg.TextureQuality 4"), TEXT("sg.EffectsQuality 4"), TEXT("sg.FoliageQuality 4"),
				TEXT("sg.ShadingQuality 4"), TEXT("sg.ViewDistanceQuality 4"), TEXT("sg.AntiAliasingQuality 4"), TEXT("r.ScreenPercentage 100"),
				TEXT("r.AntiAliasingMethod 4"), TEXT("r.DynamicGlobalIlluminationMethod 1"), TEXT("r.ReflectionMethod 1"),
				TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor 8"), TEXT("r.Shadow.Virtual.Enable 1"), TEXT("r.SSS.Quality 1"),
				TEXT("r.SSS.HalfRes 0"), TEXT("r.ContactShadows 1"), TEXT("Pawns.FullDetail 20"), TEXT("r.SetNearClipPlane 2"),
				TEXT("Overseer.UI 0"), TEXT("DisableAllScreenMessages")})
			{
				PC->ConsoleCommand(Command);
			}
		}
		float Hour = 10.0f;
		FParse::Value(FCommandLine::Get(), TEXT("GunRangeHour="), Hour);
		for (const TPair<const TCHAR*, float>& Var : {TPair<const TCHAR*, float>(TEXT("Pawns.MetaHumans"), 1.0f), TPair<const TCHAR*, float>(TEXT("Sky.Hour"), Hour),
			TPair<const TCHAR*, float>(TEXT("Sky.DayOfYear"), 22.5f)})
		{
			if (IConsoleVariable* Found = IConsoleManager::Get().FindConsoleVariable(Var.Key))
			{
				Found->Set(Var.Value, ECVF_SetByCode);
			}
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(GunRangeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		B->StepOnce();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		State->Middle = Sim->stockpileCell().value_or(colony::CellPos{64, 64, 0});
		// A clear field: everything but pawns and every plant within 40 m goes.
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category != colony::ThingCategory::Pawn && FMath::Abs(View.x - State->Middle.x) < 40.0f && FMath::Abs(View.y - State->Middle.y) < 40.0f)
			{
				B->Submit(colony::DestroyThingCommand{View.id});
			}
		}
		for (int32 x = -40; x <= 40; ++x)
		{
			for (int32 y = -40; y <= 40; ++y)
			{
				Sim->plants().remove(colony::CellPos{State->Middle.x + x, State->Middle.y + y, 0});
			}
		}
		B->StepOnce();
		// The first colonist is the player (a random creator woman, so the arms are hers); the others leave.
		const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
		TArray<const colony::ThingView*> Colonists;
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category == colony::ThingCategory::Pawn && Sim->colonistOf(View.id))
			{
				Colonists.Add(&View);
			}
		}
		Colonists.Sort([](const colony::ThingView& L, const colony::ThingView& R) { return L.id < R.id; });
		if (Colonists.IsEmpty())
		{
			Fail(TEXT("the Crashlanded start has no colonists"));
			return;
		}
		for (int32 i = 1; i < Colonists.Num(); ++i)
		{
			B->Submit(colony::DestroyThingCommand{Colonists[i]->id});
		}
		State->Player = Colonists[0]->id;
		// The targets stand out along +X from where the player is (the view starts looking that way).
		State->Stand = colony::CellPos{FMath::FloorToInt32(Colonists[0]->x), FMath::FloorToInt32(Colonists[0]->y), 0};
		State->RackCell = colony::CellPos{State->Stand.x - 1, State->Stand.y - 2, 0};
		State->PlayerSeed = BaseSeed * 31337 + 5;
		State->bRandomPlayer = FParse::Param(FCommandLine::Get(), TEXT("GunRangeRandomPlayer"));
		{
			const colony::DefDatabase* Defs = B->GetDefs().get();
			const FSimPawnLooks From = Colonists[0]->looks >= 0 ? USimPawnSubsystem::MakeLooks(Snapshot.looks[static_cast<size_t>(Colonists[0]->looks)], Defs) : FSimPawnLooks();
			// You are the creator's generic woman (sneed); -GunRangeRandomPlayer gives a random one instead, and
			// -GunRangePlayerLook=<file> a saved character (the title screen's Character.txt: sneed's own, 2026-12-02).
			FString LookFile, LookText;
			CreatorPeople::FLook Look;
			if (FParse::Value(FCommandLine::Get(), TEXT("GunRangePlayerLook="), LookFile) && FFileHelper::LoadFileToString(LookText, *LookFile) &&
				CreatorPeople::Decode(LookText.TrimStartAndEnd(), Look))
			{
				State->PlayerLook = LookText.TrimStartAndEnd();
				Pawns->SetLooksOverride(State->Player, CreatorPeople::LooksFor(Look, From));
			}
			else
			{
				Pawns->SetLooksOverride(State->Player, State->bRandomPlayer ? CreatorPeople::RandomLooks(State->PlayerSeed, true, From) : CreatorPeople::DefaultLooks(true, From));
			}
		}
		GunRangeStrip(*Sim, *B, State->Player);
		// A jump pack on your back and 300 chemfuel in your pack (sneed 2026-12-03, docs/design/aircraft.md): T, then T again
		// in the air, bursts to the crosshair; it refills from the chemfuel as you stand.
		{
			const colony::DefId PackDef = B->GetDefs()->idOf("Things", "Apparel_PackJump");
			if (PackDef.valid())
			{
				const colony::Entity Pack = Sim->apparel().make(PackDef, colony::DefId{}, -1, State->Stand);
				std::string PackError;
				if (Pack == colony::kNoEntity || !Sim->apparel().putOn(State->Player, Pack, PackError))
				{
					Notes.Add(FString::Printf(TEXT("gunrange: no jump pack on (%s)"), UTF8_TO_TCHAR(PackError.c_str())));
				}
			}
			const colony::Entity Fuel = Sim->things().spawn("Chemfuel", State->Stand);
			entt::registry& Reg = Sim->things().registry();
			if (Fuel != colony::kNoEntity && Reg.all_of<colony::Gear>(State->Player))
			{
				if (colony::StackCount* Stack = Reg.try_get<colony::StackCount>(Fuel))
				{
					Stack->count = 300;
				}
				Sim->things().despawn(Fuel);  // into the bag, as a pick-up does
				Reg.get<colony::Gear>(State->Player).inventory.push_back(Fuel);
				Reg.emplace_or_replace<colony::EquippedBy>(Fuel, colony::EquippedBy{State->Player});
			}
		}
		// The rack: one of each gun, then each melee weapon, at the player's feet.
		G->SetEnabled(true);
		TArray<FString> RackDefs;
		for (const FGunRangeGun& Gun : G->GetGuns())
		{
			RackDefs.Add(Gun.Def);
		}
		for (const FGunRangeMelee& Weapon : G->GetMelee())
		{
			RackDefs.Add(Weapon.Def);
		}
		for (const FString& Def : RackDefs)
		{
			B->Submit(colony::SpawnThingCommand{TCHAR_TO_UTF8(*Def), State->RackCell, 1});
		}
		B->StepOnce();
		{
			FString Only;
			FParse::Value(FCommandLine::Get(), TEXT("GunRangeOnly="), Only);
			State->bOnlyHit = Only.Contains(TEXT("hit"));
			State->bOnlyBows = Only.Contains(TEXT("bow"));
			State->bOnlyPila = Only.Contains(TEXT("pila"));
			State->bOnlyWreck = Only.Contains(TEXT("wreck"));
			State->bOnlyHolds = Only.Contains(TEXT("holds"));
			State->bOnlySpray = Only.Contains(TEXT("spray"));
		}
		State->bGuards = FParse::Param(FCommandLine::Get(), TEXT("GunRangeGuards"));
		State->bMachines = FParse::Param(FCommandLine::Get(), TEXT("GunRangeMachines"));
		SpawnGroup();
		B->StepOnce();
		B->StepOnce();
		AdoptGroup();
		State->PendingSpawn = 0;
		// The rack's items by def, in the order of the list (guns, then melee).
		TArray<colony::Entity> Rack;
		for (const FString& Def : RackDefs)
		{
			colony::Entity Found = colony::kNoEntity;
			for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Item && View.def.valid() && B->GetDefs()->get(View.def).defName() == TCHAR_TO_UTF8(*Def) &&
					FMath::Abs(View.x - (State->RackCell.x + 0.5f)) < 3.0f && FMath::Abs(View.y - (State->RackCell.y + 0.5f)) < 3.0f && !Rack.Contains(View.id))
				{
					Found = View.id;
				}
			}
			if (Found == colony::kNoEntity)
			{
				Notes.Add(FString::Printf(TEXT("gunrange: no %s in the rack"), *Def));
			}
			Rack.Add(Found);
		}
		State->Rack = Rack;
		G->SetRack(Rack);
		B->SetSpeed(1);
	};

	Play.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		USimPawnSubsystem* Pawns = PawnsOf();
		UGunRangeSubsystem* G = Range();
		UProtagonistSubsystem* P = Prot();
		if (!B || !B->GetSim() || !Pawns || !G || !P)
		{
			return;
		}
		const float Dt = GetWorld()->GetDeltaSeconds();
		State->Clock += Dt;
		const colony::Snapshot& Snapshot = B->GetCurrentSnapshot();
		if (!State->bListening)
		{
			// Who was struck: a bullet (on the body or its armour) or a blow that landed.
			State->bListening = true;
			TWeakPtr<FGunRangeState> Weak = State;
			B->OnSimEvent.AddLambda([Weak](const colony::Event& Event)
			{
				const TSharedPtr<FGunRangeState> Shared = Weak.Pin();
				if (Shared && Shared->Step == 34)
				{
					if (Event.type == colony::EventType::ShotFired && Event.thing == Shared->Player)
					{
						Shared->SprayPending.Add(Event.target, Shared->SprayAim);
						++Shared->SprayFired;
					}
					if (Event.type == colony::EventType::ProjectileHit)
					{
						FVector Expected;
						if (Shared->SprayPending.RemoveAndCopyValue(Event.thing, Expected))
						{
							const double Miss = FVector::Dist(Expected, FVector(Event.x, Event.y, Event.z));
							Shared->SprayWorst = FMath::Max(Shared->SprayWorst, Miss);
							++Shared->SprayLanded;
							Shared->SprayNear += Miss < 0.75 ? 1 : 0;
						}
					}
				}
				const bool bStruck = Event.hit == colony::ProjectileHitKind::Pawn || Event.hit == colony::ProjectileHitKind::Armor;
				if (Shared && bStruck && (Event.type == colony::EventType::ProjectileHit || Event.type == colony::EventType::MeleeHit))
				{
					Shared->Attacked.Add(Event.target);
				}
				if (Shared && Event.type == colony::EventType::AlarmChanged && Event.message.rfind("on", 0) == 0)
				{
					Shared->bStopAlarm = true;
				}
			});
		}
		const colony::ThingView* PlayerView = Snapshot.find(State->Player);
		if (State->bStopAlarm)
		{
			// No klaxon in the range: stopped by hand, it stays off while the guards are about.
			State->bStopAlarm = false;
			B->Submit(colony::SoundAlarmCommand{false});
		}

		// Grenades (sneed 2026-11-19): five frag grenades and five molotovs on the belt, topped up when it is empty. They are
		// laid at your feet and put on the belt, the sim's way (EquipCommand), so the throw is the game's own.
		if (State->bControlled && PlayerView && !PlayerView->dead && State->Clock >= State->GrenadesNextCheck)
		{
			const colony::CellPos Feet{FMath::FloorToInt32(PlayerView->x), FMath::FloorToInt32(PlayerView->y), 0};
			if (PlayerView->grenades > 0)
			{
				State->bGrenadesSpawned = false;
				State->GrenadesNextCheck = State->Clock + 1.0f;
			}
			else if (!State->bGrenadesSpawned)
			{
				B->Submit(colony::SpawnThingCommand{"Grenade_Frag", Feet, 5});
				B->Submit(colony::SpawnThingCommand{"Grenade_Molotov", Feet, 5});
				State->bGrenadesSpawned = true;
				State->GrenadesNextCheck = State->Clock + 0.3f;
			}
			else
			{
				for (const colony::ThingView& View : Snapshot.things)
				{
					if (View.category != colony::ThingCategory::Item || !View.def.valid() || FMath::Abs(View.x - PlayerView->x) > 3.0f || FMath::Abs(View.y - PlayerView->y) > 3.0f)
					{
						continue;
					}
					const std::string Name = B->GetDefs()->get(View.def).defName();
					if (Name == "Grenade_Frag" || Name == "Grenade_Molotov")
					{
						B->Submit(colony::EquipCommand{State->Player, View.id});
					}
				}
				State->bGrenadesSpawned = false;
				State->GrenadesNextCheck = State->Clock + 2.0f;
			}
		}

		// A launcher shot empty (docs/design/launcher-ammo.md): a crate of its ammo is laid at your feet and loaded from.
		if (State->bControlled && PlayerView && !PlayerView->dead && PlayerView->ammoHolds > 0 && PlayerView->ammoLeft <= 0 && State->Clock >= State->AmmoNextCheck)
		{
			State->AmmoNextCheck = State->Clock + 0.5f;
			const colony::DefId Crate = B->GetSim()->combat().ammoOf(PlayerView->weapon);
			const colony::ThingView* Near = nullptr;
			for (const colony::ThingView& View : Snapshot.things)
			{
				if (Crate.valid() && View.def == Crate && FMath::Abs(View.x - PlayerView->x) <= 3.0f && FMath::Abs(View.y - PlayerView->y) <= 3.0f)
				{
					Near = &View;
				}
			}
			if (Near)
			{
				B->Submit(colony::EquipCommand{State->Player, Near->id});
			}
			else if (Crate.valid())
			{
				B->Submit(colony::SpawnThingCommand{B->GetDefs()->get(Crate).defName(), colony::CellPos{FMath::FloorToInt32(PlayerView->x), FMath::FloorToInt32(PlayerView->y), 0}, PlayerView->ammoHolds});
			}
		}

		// Take control once the body is drawn (third person), facing the field.
		if (!State->bControlled && PhaseTime > 1.0f)
		{
			if (P->EnterDirectMode(State->Player))
			{
				State->bControlled = true;
				P->GetBody()->SetFirstPerson(false);  // third person only
				P->GetBody()->Look(FRotator::NormalizeAxis(-P->GetBody()->GetYaw()), -2.0f - P->GetBody()->GetPitch());
				P->GetBody()->SnapCamera();
			}
		}
		if (State->bControlled && !State->bArmed && PhaseTime > 1.5f && G->SelectGun(0))
		{
			State->bArmed = true;
		}

		// The random looks go on once each body's creator base is there (again if it is rebuilt).
		if (ASimPawnActor* Actor = Pawns->FindPawn(State->Player); Actor && Actor->GetMakeHumanMesh() && State->PlayerAppliedTo.Get() != Actor->GetMakeHumanMesh())
		{
			if (!State->PlayerLook.IsEmpty())
			{
				Actor->ApplyCreatorLook(State->PlayerLook);
				State->PlayerAppliedTo = Actor->GetMakeHumanMesh();
			}
			else if (State->bRandomPlayer ? CreatorPeople::ApplyRandom(State->PlayerSeed, true, *Actor) : CreatorPeople::ApplyDefault(true, *Actor))
			{
				State->PlayerAppliedTo = Actor->GetMakeHumanMesh();
			}
		}
		int32 Standing = 0, Downed = 0, Dead = 0;
		for (FGunRangeTarget& T : State->Targets)
		{
			const colony::ThingView* View = Snapshot.find(T.Thing);
			if (!View)
			{
				continue;
			}
			Standing += !View->downed && !View->dead;
			Downed += View->downed && !View->dead;
			Dead += View->dead;
			if (ASimPawnActor* Actor = Pawns->FindPawn(T.Thing); Actor && Actor->GetMakeHumanMesh() && T.AppliedTo.Get() != Actor->GetMakeHumanMesh())
			{
				if (CreatorPeople::ApplyRandom(T.Seed, true, *Actor))
				{
					T.AppliedTo = Actor->GetMakeHumanMesh();
				}
			}
			// A guard: once she has walked off, a hostile side and unaware; the sim does the rest (stealth.md).
			if (T.GuardAt > 0.0f)
			{
				if (!T.bGuard && State->Clock >= T.GuardAt && !View->downed && !View->dead)
				{
					B->Submit(colony::SetFactionCommand{T.Thing, 2});
					B->Submit(colony::SetAlertCommand{T.Thing, 0});
					// Unarmed, she would only stand there once alerted: the sim's fight response sends her at you or away.
					B->Submit(colony::SetFightResponseCommand{T.Thing, T.Behaviour == EGunRangeBehaviour::FleeOnSight ? colony::FightResponse::FleeOnSight : colony::FightResponse::Fists});
					T.bGuard = true;
					++State->GuardsSet;
				}
				continue;
			}
			// Each one's own way, by the sim's own fight responses (docs/design/focus.md) so the sim runs and sprints her:
			// struck, she turns hostile (faction 2) and flees (FleeOnSight, so she keeps running while she sees you) or comes
			// at you with her fists (Fists); the on-sight runner turns and flees once you are within 20 m (or she is struck).
			const bool bUp = !View->downed && !View->dead;
			const bool bStruck = State->Attacked.Contains(T.Thing);
			const float ToPlayer = PlayerView ? FVector2D::Distance(FVector2D(View->x, View->y), FVector2D(PlayerView->x, PlayerView->y)) : 1e9f;
			const bool bSpotted = T.Behaviour == EGunRangeBehaviour::FleeOnSight && ToPlayer <= GunRangeSightMetres;
			if (bUp && !T.bTurned && bStruck && T.Behaviour == EGunRangeBehaviour::FightBack)
			{
				// A machine shot at: hostile, fighting as its side does (its gun, the sim's ranged AI and cover).
				T.bTurned = true;
				T.TurnedDist = ToPlayer;
				B->Submit(colony::SetFactionCommand{T.Thing, 2});
				B->Submit(colony::SetFightResponseCommand{T.Thing, colony::FightResponse::Attack});
				++State->MachinesTurned;
				continue;
			}
			if (bUp && T.bTurned && T.Behaviour == EGunRangeBehaviour::FightBack)
			{
				continue;
			}
			if (bUp && !T.bTurned && (bSpotted || (bStruck && T.Behaviour != EGunRangeBehaviour::Stand)))
			{
				T.bTurned = true;
				T.TurnedDist = ToPlayer;
				B->Submit(colony::SetFactionCommand{T.Thing, 2});
				B->Submit(colony::SetFightResponseCommand{T.Thing,
					T.Behaviour == EGunRangeBehaviour::Fists ? colony::FightResponse::Fists : colony::FightResponse::FleeOnSight});
			}
			if (bUp && T.bTurned)
			{
				if (View->sprinting && !T.bSprinted)
				{
					T.bSprinted = true;
					++State->Sprinted;
				}
				// "Ran": a runner moving away from you (the sim's flee response puts her in a fall-back, not the map-leaving
				// `fleeing`); "charged": the brawler sprinting in.
				if (!T.bFleeing && T.Behaviour != EGunRangeBehaviour::Fists && PlayerView &&
					(View->fleeing || View->sprinting || ToPlayer > T.TurnedDist + 3.0f))
				{
					T.bFleeing = true;
					++State->Fled;
				}
				if (!T.bCharged && T.Behaviour == EGunRangeBehaviour::Fists && View->sprinting)
				{
					T.bCharged = true;
					++State->Charged;
				}
				if (View->meleeTarget == State->Player && View->meleePhase != colony::MeleePhase::Ready && !T.bAngry)
				{
					T.bAngry = true;
				}
				if (T.bAngry && View->meleeTarget == State->Player && View->meleePhase == colony::MeleePhase::Windup && State->Clock >= T.NextOrder)
				{
					++State->FistSwings;
					T.NextOrder = State->Clock + 0.5f;
				}
				continue;
			}
			// Walkers cross the field and back, a pause at each end.
			if (T.bWalker && !View->downed && !View->dead && State->Clock >= T.NextMove)
			{
				B->Submit(colony::MoveOrderCommand{T.Thing, T.bToB ? T.B : T.A});
				T.bToB = !T.bToB;
				T.NextMove = State->Clock + 8.0f + FMath::Frac(T.Seed * 0.0137f) * 4.0f;
			}
		}
		if (State->bGuards)
		{
			G->SetSceneLine(FString::Printf(TEXT("Guards: %d standing, %d down, %d dead   (group %d)\nUnaware, backs turned: crouch to creep up, walking is heard at 3 m.\nAlerted, most come at you with their fists, some run\nN: ordinary targets   U: new guards"), Standing, Downed, Dead, State->Group));
		}
		else
		{
			G->SetSceneLine(FString::Printf(TEXT("Targets: %d standing, %d down, %d dead   (group %d)\nEach pair: one stands, one flees on sight,\none flees when hit, one fights back with fists\nU: unaware guards to sneak up on"), Standing, Downed, Dead, State->Group));
		}

		// -GunRangeIdleRecord=<seconds>: a camera 3 m in front of a standing (not walking) target, every frame at a fixed
		// 30 a second, to check that a standing pawn stands still and breathes (docs/design/pawns.md "Standing still").
		// `ffmpeg -framerate 30 -i rec_%04d.png -pix_fmt yuv420p idle.mp4`
		float IdleRecordSeconds = 0.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("GunRangeIdleRecord="), IdleRecordSeconds) && State->Clock > 5.0f
			&& State->IdleRecorded < FMath::RoundToInt32(IdleRecordSeconds * 30.0f))
		{
			if (!State->IdleCamera.IsValid())
			{
				for (const FGunRangeTarget& T : State->Targets)
				{
					const ASimPawnActor* Actor = T.bWalker ? nullptr : Pawns->FindPawn(T.Thing);
					APlayerController* Viewer = UGameplayStatics::GetPlayerController(GetWorld(), 0);
					if (Actor && Viewer)
					{
						const FVector Feet = Actor->GetActorLocation();
						const FVector Ahead = Actor->GetActorForwardVector();
						const FVector Eye = Feet + Ahead * 300.0f + Actor->GetActorRightVector() * 60.0f + FVector(0.0, 0.0, 110.0);
						const FRotator Look = (Feet + FVector(0.0, 0.0, 85.0) - Eye).Rotation();
						State->IdleCamera = GetWorld()->SpawnActor<ACameraActor>(Eye, Look);
						Viewer->SetViewTarget(State->IdleCamera.Get());
						FApp::SetUseFixedTimeStep(true);
						FApp::SetFixedDeltaTime(1.0 / 30.0);
						Notes.Add(FString::Printf(TEXT("gunrange: idle record of %s, playing %s"), *Actor->GetName(),
							Actor->GetAnim() ? *Actor->GetAnim()->GetStats().PlayingAsset.ToString() : TEXT("?")));
						break;
					}
				}
			}
			if (State->IdleCamera.IsValid())
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/gunrange_idle") / FString::Printf(TEXT("rec_%04d.png"), State->IdleRecorded++), false, false);
			}
		}

		// Home (K is the jump pack now, sneed 2026-12-03; N is sleep): a new group now. By itself only after everyone has been down a full minute (or dead for 20 seconds), so the
		// downed can still be shot and the bodies looked at (sneed: downed is not dead).
		APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
		const bool bAllDown = !State->Targets.IsEmpty() && Standing == 0;
		State->AllDownFor = bAllDown ? State->AllDownFor + Dt : 0.0f;
		const float NewGroupAfter = Downed == 0 ? 20.0f : 60.0f;
		const bool bWantGuards = PC && PC->WasInputKeyJustPressed(EKeys::U);
		// P: a skyrider drone beside you (F to get on); Shift+P: our kestrel gunship takes off behind you and patrols the field;
		// Ctrl+P: a hostile one comes for you (docs/design/aircraft.md). Shift+K (K is the jump pack) brings our kestrel too
		// (sneed 2026-12-03: "shift + k spawns a kestrel just in the gun range for demo").
		const bool bShiftK = PC && PC->WasInputKeyJustPressed(EKeys::K) && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
		if (PC && (PC->WasInputKeyJustPressed(EKeys::P) || bShiftK) && !Rim3DKeys::AreGameKeysBlocked())
		{
			USimSubsystem* AirBridge = Bridge();
			const colony::ThingView* Me = AirBridge ? AirBridge->GetCurrentSnapshot().find(State->Player) : nullptr;
			if (Me)
			{
				const bool bShift = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
				const bool bCtrl = PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl);
				const AProtagonistPawn* AirBody = P->GetBody();
				const float Rad = FMath::DegreesToRadians(AirBody ? AirBody->GetYaw() : 0.0f);
				const FVector2D Ahead(FMath::Cos(Rad), FMath::Sin(Rad));
				colony::AircraftCommand Spawn;
				Spawn.action = colony::AircraftAction::Spawn;
				if (!bShift && !bCtrl)
				{
					Spawn.def = "Drone_Skyrider";
					Spawn.x = Me->x + static_cast<float>(Ahead.X) * 3.0f - static_cast<float>(Ahead.Y) * 2.0f;
					Spawn.y = Me->y + static_cast<float>(Ahead.Y) * 3.0f + static_cast<float>(Ahead.X) * 2.0f;
					Spawn.yaw = Rad;
				}
				else
				{
					// The pad 35 m behind you (hostile: 120 m ahead, off past the targets).
					const float Back = bCtrl ? -120.0f : 35.0f;
					Spawn.def = "Gunship_Kestrel";
					Spawn.x = Me->x - static_cast<float>(Ahead.X) * Back;
					Spawn.y = Me->y - static_cast<float>(Ahead.Y) * Back;
					Spawn.yaw = Rad;
					Spawn.faction = bCtrl ? 2u : 1u;
					State->AirPatrolX = Me->x + static_cast<float>(Ahead.X) * 25.0f;
					State->AirPatrolY = Me->y + static_cast<float>(Ahead.Y) * 25.0f;
					State->AirPatrolWait = 3;
					State->AirPatrolAfter = AirBridge->GetSim() ? static_cast<uint32>(AirBridge->GetSim()->aircraft().all().size()) : 0u;
				}
				AirBridge->Submit(Spawn);
				Notes.Add(FString::Printf(TEXT("gunrange: %s spawned"), UTF8_TO_TCHAR(Spawn.def.c_str())));
			}
		}
		if (State->AirPatrolWait > 0 && --State->AirPatrolWait == 0)
		{
			// The new gunship (the newest machine) starts up and patrols over the field.
			USimSubsystem* AirBridge = Bridge();
			if (AirBridge && AirBridge->GetSim() && !AirBridge->GetSim()->aircraft().all().empty())
			{
				colony::AircraftCommand Patrol;
				Patrol.action = colony::AircraftAction::Patrol;
				Patrol.id = AirBridge->GetSim()->aircraft().all().back().id;
				Patrol.x = State->AirPatrolX;
				Patrol.y = State->AirPatrolY;
				AirBridge->Submit(Patrol);
			}
		}
		// M (not Ctrl+M, the music mute): the remnant machines.
		const bool bWantMachines = PC && PC->WasInputKeyJustPressed(EKeys::M) && !PC->IsInputKeyDown(EKeys::LeftControl) && !PC->IsInputKeyDown(EKeys::RightControl);
		if (State->PendingSpawn == 0 && (bWantGuards || bWantMachines || (PC && PC->WasInputKeyJustPressed(EKeys::Home)) || State->AllDownFor > NewGroupAfter))
		{
			// U: unaware guards; M: machines; Home: ordinary targets (N is the sleep key); by itself: the same kind again.
			const bool bWantPlain = PC && PC->WasInputKeyJustPressed(EKeys::Home);
			State->bMachines = bWantMachines || (State->bMachines && !bWantPlain && !bWantGuards);
			State->bGuards = !State->bMachines && (bWantGuards || (State->bGuards && !bWantPlain));
			SpawnGroup();
		}
		else if (State->PendingSpawn > 0)
		{
			// Wait for the spawn commands to be applied by a step.
			if (--State->PendingSpawn == 0)
			{
				AdoptGroup();
			}
		}

		// Tab, middle mouse and flicks (lock-on): the ordinary targets are the player's own side, which the sim's Next skips,
		// so the range lets them be picked (FocusCommand anySide; it used to pick them itself, Tab only).
		P->SetFocusAnySide(true);

		if (!bScript || !State->bArmed)
		{
			return;
		}
		// The tour: each gun from the hip, aimed, firing at the nearest standing woman, its cooldown bar; then down one.
		UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>();
		AProtagonistPawn* Body = P->GetBody();
		if (!Fight || !Body)
		{
			return;
		}
		const auto GunCountNow = [G]() { return G->GetGuns().Num(); };
		// --- Arms that can't bend wrong: both views, every frame a hand holds a weapon. ---
		{
			const auto Label = [&]() -> FString
			{
				const int32 Held = G->GetHeldRackIndex();
				if (Held >= 0 && Held < GunCountNow())
				{
					return G->GetGuns()[Held].Label;
				}
				if (Held >= GunCountNow() && Held - GunCountNow() < G->GetMelee().Num())
				{
					return G->GetMelee()[Held - GunCountNow()].Label;
				}
				return TEXT("other");
			};
			const auto CheckArms = [&](const USkeletalMeshComponent* Mesh, const FVector& Up, const FVector& Forward, const FVector& Right, const TCHAR* View)
			{
				const UMakeHumanAnimInstance* Anim = Mesh ? Cast<UMakeHumanAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
				if (!Anim)
				{
					return;
				}
				for (const bool bRight : {true, false})
				{
					// On its goal in the pose now drawn: a goal set this frame is only solved with the next pose, so an arm on its
					// way to or from a grip is read once it is there.
					if (FMath::Min(Anim->GetHandGoal(bRight).Alpha, Anim->GetSolvedAlpha(bRight)) < 0.99f)
					{
						continue;
					}
					colony::arm::ArmAngles Solved, Drawn;
					float Short = 0.0f;
					const bool bSolved = Anim->GetSolvedArm(bRight, Solved, Short);
					const bool bDrawn = HoldDraw::MeasureDrawnArm(Mesh, bRight, Up, Forward, Right, Drawn);
					if (!bSolved || !bDrawn)
					{
						continue;
					}
					++State->ArmFrames;
					// The solver's own reading must be inside the limits; the drawn bones' too, with room for the
					// skeleton's rest offsets and the fingers' curl (the palm read from the knuckles).
					const bool bBad = !colony::arm::withinLimits(Solved, colony::arm::Limits{}, 0.5) || !colony::arm::withinLimits(Drawn, colony::arm::Limits{}, 15.0);
					State->ArmWorstTwist = FMath::Max(State->ArmWorstTwist, static_cast<float>(FMath::Max(FMath::Abs(Solved.forearmTwist), FMath::Abs(Drawn.forearmTwist))));
					State->ArmWorstWrist = FMath::Max(State->ArmWorstWrist, static_cast<float>(FMath::Max(FMath::Abs(Drawn.wristFlex), FMath::Abs(Drawn.wristDeviation))));
					State->ArmWorstElbow = FMath::Max(State->ArmWorstElbow, static_cast<float>(Drawn.elbowFlex));
					State->ArmWorstShort = FMath::Max(State->ArmWorstShort, Short);
					const FString Key = FString::Printf(TEXT("%s %s %s"), *Label(), View, bRight ? TEXT("right") : TEXT("left"));
					if (bBad)
					{
						++State->ArmFails;
						int32& N = State->ArmFailsBy.FindOrAdd(Key);
						if (N++ < 2)
						{
							Notes.Add(FString::Printf(TEXT("gunrange: ARM OUT OF RANGE %s: solved elbow %.0f twist %.0f wrist %.0f/%.0f; drawn elbow %.0f twist %.0f wrist %.0f/%.0f"),
								*Key, Solved.elbowFlex, Solved.forearmTwist, Solved.wristFlex, Solved.wristDeviation, Drawn.elbowFlex, Drawn.forearmTwist, Drawn.wristFlex,
								Drawn.wristDeviation));
						}
					}
					// The hand must be drawn on its goal: the solver's reach (after the shoulder came forward) and the
					// drawn hand bone against the goal it was given (catches a goal in the wrong frame or a later node
					// moving the hand). Either off by more than 3 cm fails the test.
					FTransform GoalWorld;
					float ShoulderReach = 0.0f;
					float Gap = 0.0f;
					FVector GoalFromShoulder = FVector::ZeroVector;
					if (Anim->GetSolvedGoal(bRight, GoalWorld, ShoulderReach))
					{
						const FVector HandAt = Mesh->GetSocketLocation(bRight ? TEXT("hand_r") : TEXT("hand_l"));
						Gap = static_cast<float>(FVector::Dist(HandAt, GoalWorld.GetLocation()));
						const FVector FromShoulder = GoalWorld.GetLocation() - Mesh->GetSocketLocation(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
						GoalFromShoulder = FVector(FVector::DotProduct(FromShoulder, Forward), FVector::DotProduct(FromShoulder, Right), FVector::DotProduct(FromShoulder, Up));
						// How far the drawn hand is turned from its grip's turn (the wrist limits held it back): not a
						// failure, a note for tuning the places and grips.
						const FQuat HandQ = Mesh->GetSocketQuaternion(bRight ? TEXT("hand_r") : TEXT("hand_l"));
						const float HandTurn = static_cast<float>(FMath::RadiansToDegrees(HandQ.AngularDistance(GoalWorld.GetRotation())));
						if (HandTurn > 25.0f)
						{
							int32& TurnNotes = State->ArmFailsBy.FindOrAdd(Key + TEXT(" turn"));
							if (TurnNotes++ < 1)
							{
								colony::arm::ArmAngles Asked;
								float CurlAdded = 0.0f;
								float ElbowSwing = 0.0f;
								Anim->GetWantedArm(bRight, Asked, CurlAdded, ElbowSwing);
								Notes.Add(FString::Printf(TEXT("gunrange: HAND TURNED FROM ITS GRIP %s: %.0f degrees (the wrist's limits held it back); the grip asked twist %.0f wrist %.0f/%.0f, got twist %.0f wrist %.0f/%.0f, elbow %.0f swung %.0f; fingers curled %.0f more"),
									*Key, HandTurn, Asked.forearmTwist, Asked.wristFlex, Asked.wristDeviation, Solved.forearmTwist, Solved.wristFlex, Solved.wristDeviation, Solved.elbowFlex, ElbowSwing, CurlAdded));
							}
						}
					}
					State->ArmWorstGap = FMath::Max(State->ArmWorstGap, Gap);
					// Arms clear of the gun (sneed 2026-11-30: "review all ranged weapons and ensure there's none of this
					// going on at rest or when aiming"): the drawn arm's flesh against the drawn gun's shape, every frame a
					// hand holds a rack gun in third person, both as the last pose drew them (this frame's isn't made yet, and the
					// gun component may already be on its way to it). Over 2.5 cm in counts (a cm or so is an arm resting on it).
					const int32 HeldNow = G->GetHeldRackIndex();
					const UWeaponDrawSubsystem* Draw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
					const UStaticMeshComponent* GunNow = nullptr;
					FTransform GunT;
					const bool bGunDrawn = Draw && Draw->GetDrawnGun(State->Player, GunNow, GunT);
					const bool bRackGun = FCString::Strcmp(View, TEXT("third person")) == 0 && HeldNow >= 0 && HeldNow < GunCountNow() && bGunDrawn && GunNow->IsVisible();
					if (bRackGun)
					{
						const FGunRangeGun& HeldArt = G->GetGuns()[HeldNow];
						const bool bSleeves = HeldArt.Def == TEXT("Gun_MagnetGauntlets");
						// Check the palm against the actual model. A reachable wrist alone misses a hand that has
						// turned away or slid along a fixed grip. Gauntlets enclose both forearms by design.
						if (State->Step == 16 && HeldNow == State->GunTour && State->StepTime > 1.6f && State->StepTime < 5.4f)
						{
							const int32 ArmIndex = bRight ? 1 : 0;
							const FVector ElbowLocal = Mesh->GetComponentTransform().InverseTransformPosition(
								Mesh->GetSocketLocation(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l")));
							if (State->ElbowGun[ArmIndex] == HeldNow && Dt > 0.0f)
							{
								const double StepCm = FVector::Dist(ElbowLocal, State->LastElbow[ArmIndex]);
								State->WorstElbowStep = FMath::Max(State->WorstElbowStep, StepCm);
								if (StepCm > 12.0 + 300.0 * Dt)
								{
									Notes.Add(FString::Printf(TEXT("gunrange: ELBOW JUMP %s %.1f cm in %.3f s"), *Key, StepCm, Dt));
								}
							}
							State->ElbowGun[ArmIndex] = HeldNow;
							State->LastElbow[ArmIndex] = ElbowLocal;
							const bool bSettled = State->StepTime < 2.2f || (State->StepTime > 3.2f && State->StepTime < 4.8f);
							colony::WeaponHold HeldStyle;
							if (bSettled && PlayerView && PlayerView->weapon.valid() && B->GetDefs() &&
								colony::holdFor(*B->GetDefs(), PlayerView->weapon, HeldStyle) && (HeldStyle.hasSupport || HeldStyle.offRollFree >= 0.0f))
							{
								FTransform PalmFrame;
								const bool bFrame = (bRight || bSleeves) ? HoldDraw::GunFrame(Mesh, bRight, HeldArt.Rake, PalmFrame) : HoldDraw::FistFrame(Mesh, false, PalmFrame);
								FVector LocalGrip = bRight ? HeldArt.Grip : HeldArt.OffHand;
								if (!bRight && HeldStyle.hasSupport)
								{
									LocalGrip = HeldArt.Grip + FVector(HeldStyle.support.x, HeldStyle.support.y, HeldStyle.support.z);
								}
								if (!bFrame)
								{
									Notes.Add(FString::Printf(TEXT("ASTRA CHECK (advisory): gunrange: no palm frame on %s"), *Key));
								}
								else
								{
									const double PalmMiss = FVector::Dist(PalmFrame.GetLocation(), GunT.TransformPosition(LocalGrip));
									++State->FixedGripFrames;
									State->FixedGripWorst = FMath::Max(State->FixedGripWorst, PalmMiss);
									if (PalmMiss > 4.0 && ++State->FixedGripMisses <= 4)
									{
										Notes.Add(FString::Printf(TEXT("gunrange: PALM OFF FIXED GRIP %s %.1f cm"), *Key, PalmMiss));
									}
								}
							}
						}
					}
					if (bRackGun && G->GetGuns()[HeldNow].Def != TEXT("Gun_MagnetGauntlets"))
					{
						const FMakeHumanShape& GunShape = HoldDraw::WeaponShape(GunNow);
						const float DrawnClip = HoldDraw::DrawnArmClip(Mesh, bRight, GunT, GunShape);
						float SolvedClip = 0.0f, NaturalClip = 0.0f;
						int32 SolvedTubes = 0;
						FVector SolvedShoulder = FVector::ZeroVector, SolvedFirstTube = FVector::ZeroVector;
						Anim->GetArmClip(bRight, SolvedClip, NaturalClip, SolvedTubes, SolvedShoulder, SolvedFirstTube);
						++State->ClipFrames;
						State->ClipWorst = FMath::Max(State->ClipWorst, DrawnClip);
						State->ClipNaturalWorst = FMath::Max(State->ClipNaturalWorst, NaturalClip);
						const FString ClipKey = FString::Printf(TEXT("%s %s %s"), *Label(), Body->GetAimBlend() > 0.5f ? TEXT("aimed") : TEXT("ready"), bRight ? TEXT("right") : TEXT("left"));
						float& WorstClip = State->ClipWorstBy.FindOrAdd(ClipKey);
						if (DrawnClip > 2.5f)
						{
							++State->ClipBad;
							++State->ClipBadBy.FindOrAdd(ClipKey);
							if (DrawnClip > WorstClip + 1.0f)
							{
								colony::arm::ArmAngles AskedNow;
								float CurlNow = 0.0f, SwingNow = 0.0f;
								Anim->GetWantedArm(bRight, AskedNow, CurlNow, SwingNow);
								// Where the arm is in the gun's own frame (x out of the muzzle, y right, z up, cm from the grip),
								// so a note says which part of the gun the arm goes through.
								const auto InGun = [&GunT, Mesh](const TCHAR* ArmBone)
								{
									const FVector InGunAt = GunT.InverseTransformPosition(Mesh->GetSocketLocation(ArmBone));
									return FString::Printf(TEXT("(%.0f, %.0f, %.0f)"), InGunAt.X, InGunAt.Y, InGunAt.Z);
								};
								FString GoalInGun = TEXT("(none)");
								FTransform GoalNow;
								float ReachNow = 0.0f;
								if (Anim->GetSolvedGoal(bRight, GoalNow, ReachNow))
								{
									const FVector G0 = GunT.InverseTransformPosition(GoalNow.GetLocation());
									GoalInGun = FString::Printf(TEXT("(%.0f, %.0f, %.0f)"), G0.X, G0.Y, G0.Z);
								}
								const FVector S0 = GunT.InverseTransformPosition(Mesh->GetComponentTransform().TransformPosition(SolvedShoulder));
								// Where the solver had the gun against where it is drawn: its first tube's end, both in world cm.
								const FVector TubeSolved = Mesh->GetComponentTransform().TransformPosition(SolvedFirstTube);
								const FVector TubeDrawn = GunShape.Tubes.Num() > 0 ? GunT.TransformPosition(GunShape.Tubes[0].A) : TubeSolved;
								const FString ShoulderInGun = FString::Printf(TEXT("(%.0f, %.0f, %.0f); the solver's gun %.1f cm from the drawn one"), S0.X, S0.Y, S0.Z,
									FVector::Dist(TubeSolved, TubeDrawn));
								Notes.Add(FString::Printf(TEXT("gunrange: ARM IN GUN %s: drawn %.1f cm into it (solver %.1f against %d tubes, natural elbow would be %.1f; elbow swung %.0f deg); in the gun's frame shoulder %s elbow %s wrist %s, the solver's goal for it %s and shoulder %s"),
									*ClipKey, DrawnClip, SolvedClip, SolvedTubes, NaturalClip, SwingNow, *InGun(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l")),
									*InGun(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l")), *InGun(bRight ? TEXT("hand_r") : TEXT("hand_l")), *GoalInGun, *ShoulderInGun));
								if (!State->ShapeNoted.Contains(Label()))
								{
									State->ShapeNoted.Add(Label());
									Notes.Add(FString::Printf(TEXT("gunrange: SHAPE %s: %s"), *Label(), *HoldDraw::DescribeShape(GunShape)));
								}
							}
						}
						WorstClip = FMath::Max(WorstClip, DrawnClip);
					}
					if (Short > 3.0f || Gap > 3.0f)
					{
						++State->ArmShort;
						++State->ShortBy.FindOrAdd(FString::Printf(TEXT("%s %s"), *Key, Body->GetAimBlend() > 0.5f ? TEXT("aimed") : TEXT("ready")));
						int32& N = State->ArmFailsBy.FindOrAdd(Key + TEXT(" short"));
						if (N++ < 2)
						{
							Notes.Add(FString::Printf(TEXT("gunrange: HAND OFF ITS GRIP %s: out of reach by %.1f cm, drawn %.1f cm from the goal, shoulder forward %.1f cm, goal from shoulder (ahead %.0f, right %.0f, up %.0f)"),
								*Key, Short, Gap, ShoulderReach, GoalFromShoulder.X, GoalFromShoulder.Y, GoalFromShoulder.Z));
						}
					}
				}
			};
			if (G->IsViewShown() && Body->IsFirstPerson())
			{
				if (const UCameraComponent* Cam = Body->GetCamera())
				{
					CheckArms(G->GetArmsMesh(), Cam->GetUpVector(), Cam->GetForwardVector(), Cam->GetRightVector(), TEXT("first person"));
				}
			}
			const USimPawnSubsystem* PawnsNow = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			if (const ASimPawnActor* Me = PawnsNow ? PawnsNow->FindPawn(State->Player) : nullptr; Me && !Body->IsFirstPerson())
			{
				CheckArms(HoldDraw::VisibleMesh(*Me), Me->GetActorUpVector(), Me->GetActorForwardVector(), Me->GetActorRightVector(), TEXT("third person"));
			}
		}
		const auto Picture = [=, this](const TCHAR* What, bool bUi = true)
		{
			const FString Path = FPaths::ProjectSavedDir() / TEXT("GunRange") / FString::Printf(TEXT("%02d_%s.png"), State->Pictures++, What);
			FScreenshotRequest::RequestScreenshot(Path, bUi, false);  // with the UI: the scope view is drawn by it
			Notes.Add(FString::Printf(TEXT("gunrange: picture %s (gun %d, barrel off %.1f deg, sight off %.1f cm, shots %d, reloads %d)"),
				*FPaths::GetCleanFilename(Path), G->GetCurrentGun(), G->GetBarrelOffDegrees(), G->GetSightOffCm(), G->GetShotsSeen(), G->GetReloadsSeen()));
			Notes.Add(FString::Printf(TEXT("gunrange:   bones %s"), *G->GetBoneLine()));
			if (Body->IsFirstPerson() && !G->IsHeldViewShown())
			{
				Notes.Add(FString::Printf(TEXT("gunrange:   parts %s"), *G->DescribeGunParts()));
			}
		};
		// A close-up from its own camera: Look() puts it there (the picture is taken a frame later), Done() puts the view back.
		const auto ShotLook = [=, this](const FVector& Eye, const FVector& Target)
		{
			APlayerController* Viewer = UGameplayStatics::GetPlayerController(GetWorld(), 0);
			if (!Viewer)
			{
				return;
			}
			if (!State->ShotCamera.IsValid())
			{
				State->ShotCameraFrom = Viewer->GetViewTarget();
				State->ShotCamera = GetWorld()->SpawnActor<ACameraActor>(Eye, (Target - Eye).Rotation());
			}
			if (ACameraActor* Cam = State->ShotCamera.Get())
			{
				Cam->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
				Viewer->SetViewTarget(Cam);
			}
		};
		const auto ShotDone = [=, this]()
		{
			APlayerController* Viewer = UGameplayStatics::GetPlayerController(GetWorld(), 0);
			if (Viewer && State->ShotCameraFrom.IsValid())
			{
				Viewer->SetViewTarget(State->ShotCameraFrom.Get());
			}
			if (ACameraActor* Cam = State->ShotCamera.Get())
			{
				Cam->Destroy();
			}
			State->ShotCamera.Reset();
			State->ShotCameraFrom.Reset();
		};
		const auto PlayerActor = [=, this]() -> const ASimPawnActor*
		{
			const USimPawnSubsystem* PawnsNow = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			return PawnsNow ? PawnsNow->FindPawn(State->Player) : nullptr;
		};
		const auto AimAtNearest = [=]() -> bool
		{
			float Best = 1e9f;
			FVector Where = FVector::ZeroVector;
			for (const FGunRangeTarget& T : State->Targets)
			{
				const colony::ThingView* View = B->GetCurrentSnapshot().find(T.Thing);
				FVector At;
				if (View && !View->downed && !View->dead && B->GetBlendedLocation(T.Thing, At))
				{
					const float D = FVector::Dist(At, Body->GetViewLocation());
					if (D < Best)
					{
						Best = D;
						Where = At;
					}
				}
			}
			if (Best > 1e8f)
			{
				return false;
			}
			const FRotator Wanted = (Where + FVector(0.0, 0.0, 120.0) - Body->GetViewLocation()).Rotation();
			Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
			return true;
		};
		// The scripted run keeps you on your feet (PC run 6, 2026-11-30: a target that fights back killed you in the melee
		// line-up, and every hold picture after it was an empty field): healed whole whenever hurt, as the duel's watch does.
		if (const colony::ThingView* MeNow = B->GetCurrentSnapshot().find(State->Player);
			bScript && MeNow && !MeNow->dead && (MeNow->downed || MeNow->lowestPart < 0.6f || MeNow->bloodLoss > 0.2f))
		{
			colony::Sim* HealSim = const_cast<colony::Sim*>(B->GetSim());
			if (HealSim && HealSim->things().spawned(State->Player))
			{
				HealSim->things().registry().replace<colony::Health>(State->Player, colony::Health{});
				HealSim->health().refresh(State->Player);
				++State->Heals;
			}
		}
		State->StepTime += Dt;
		const int32 GunCount = G->GetGuns().Num();
		const auto Next = [=](int32 Step) { State->Step = Step; State->StepTime = 0.0f; State->bFiringPicture = false; };
		switch (State->Step)
		{
			case 0:  // pick the gun, look at the field
				if (State->bOnlySpray)
				{
					State->SprayGun = G->GetGuns().IndexOfByPredicate([](const FGunRangeGun& Item) { return Item.Def == TEXT("Gun_Minigun"); });
					if (State->SprayGun == INDEX_NONE)
					{
						Fail(TEXT("gunrange: missing minigun for spray test"));
						Next(99);
						break;
					}
					G->SelectGun(State->SprayGun);
					Next(34);
					break;
				}
				if (State->Gun == 0 && State->bOnlyPila && !State->bOnlyHit && !State->bOnlyBows)
				{
					for (int32 i = 0; i < GunCount; ++i)
					{
						if (G->GetGuns()[i].Def == TEXT("Gun_Pila"))
						{
							State->PilaGun = i;
						}
					}
					Next(40);
					break;
				}
				if (State->Gun == 0 && State->bOnlyHolds && !State->bOnlyHit && !State->bOnlyBows)
				{
					State->GunTour = 0;
					Next(16);
					break;
				}
				if (State->Gun == 0 && State->bOnlyWreck && !State->bOnlyHit && !State->bOnlyBows)
				{
					Next(33);
					break;
				}
				if (State->Gun == 0 && (State->bOnlyHit || State->bOnlyBows))
				{
					for (int32 i = 0; i < GunCount; ++i)
					{
						if (G->GetGuns()[i].Def.Contains(TEXT("Bow")))
						{
							State->BowGuns.Add(i);
						}
					}
					Next(State->bOnlyHit ? 30 : 31);
					break;
				}
				G->SelectGun(State->Gun);
				AimAtNearest();
				if (State->StepTime > 2.5f)
				{
					Picture(*FString::Printf(TEXT("gun%d_hip"), State->Gun + 1));
					Next(1);
				}
				break;
			case 1:  // aim down the sights
				Body->SetScriptedAim(true);
				AimAtNearest();
				// Half way up (a scope coming to the eye) and then fully aimed.
				if (!State->bFiringPicture && Body->GetAimBlend() > 0.5f)
				{
					Picture(*FString::Printf(TEXT("gun%d_raising"), State->Gun + 1));
					State->bFiringPicture = true;
				}
				if (State->StepTime > 1.2f)
				{
					State->bFiringPicture = false;
					Picture(*FString::Printf(TEXT("gun%d_aimed"), State->Gun + 1));
					State->Shots = G->GetShotsSeen();
					State->HitClipsAtStep = Fight->GetHitClips();
					State->HitSeenAt = -1.0f;
					State->bHitPicture = false;
					Next(2);
				}
				break;
			case 2:  // fire a few
				AimAtNearest();
				Fight->Fire();
				// The first shot seen: a picture right away (the kick and the flash).
				if (!State->bFiringPicture && G->GetShotsSeen() > State->Shots)
				{
					Picture(*FString::Printf(TEXT("gun%d_firing"), State->Gun + 1));
					State->bFiringPicture = true;
				}
				if (State->HitSeenAt < 0.0f && Fight->GetHitClips() > State->HitClipsAtStep)
				{
					State->HitSeenAt = State->StepTime;
				}
				if (!State->bHitPicture && State->HitSeenAt >= 0.0f && State->StepTime > State->HitSeenAt + 0.25f)
				{
					Picture(*FString::Printf(TEXT("gun%d_hit_react"), State->Gun + 1));
					State->bHitPicture = true;
				}
				if (State->StepTime > 2.0f)
				{
					Body->SetScriptedAim(false);
					Notes.Add(FString::Printf(TEXT("gunrange: gun %d fired %d shots in 2 s"), State->Gun + 1,
						G->GetShotsSeen() - State->Shots));
					Next(3);
				}
				break;
			case 3:  // the reload: its parts and hands moving, the count and the bar under the gun's name (reloading.md)
				Fight->Reload();
				if (State->StepTime > 1.2f && State->Shots >= 0)
				{
					Picture(*FString::Printf(TEXT("gun%d_reload"), State->Gun + 1));
					State->Shots = -1;
				}
				if (State->StepTime > 2.0f)
				{
					++State->Gun;
					Next(State->Gun < GunCount ? 0 : 4);
				}
				break;
			case 4:  // shoot until someone is down, then a picture of her
				G->SelectGun(1 % FMath::Max(GunCount, 1));
				Body->SetScriptedAim(true);
				if (!AimAtNearest() || State->StepTime > 12.0f)
				{
					Body->SetScriptedAim(false);
					Picture(TEXT("downed"));
					Next(5);
					break;
				}
				Fight->Fire();
				if (Downed + Dead > 0 && State->StepTime > 1.0f)
				{
					Body->SetScriptedAim(false);
					Next(6);
				}
				break;
			case 6:  // look at the fallen one
				if (State->StepTime > 1.5f)
				{
					for (const FGunRangeTarget& T : State->Targets)
					{
						const colony::ThingView* View = B->GetCurrentSnapshot().find(T.Thing);
						FVector At;
						if (View && (View->downed || View->dead) && B->GetBlendedLocation(T.Thing, At))
						{
							const FRotator Wanted = (At + FVector(0.0, 0.0, 20.0) - Body->GetViewLocation()).Rotation();
							Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
							break;
						}
					}
				}
				if (State->StepTime > 2.5f)
				{
					Picture(TEXT("downed"));
					Next(8);
				}
				break;
			case 8:  // shoot the one lying down: blood and a wound through the body trace (SpawnBodyThroughHit)
				for (const FGunRangeTarget& T : State->Targets)
				{
					const colony::ThingView* View = B->GetCurrentSnapshot().find(T.Thing);
					FVector At;
					if (View && (View->downed || View->dead) && B->GetBlendedLocation(T.Thing, At))
					{
						const FRotator Wanted = (At + FVector(0.0, 0.0, 15.0) - Body->GetViewLocation()).Rotation();
						Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
						break;
					}
				}
				Body->SetScriptedAim(true);
				if (State->StepTime > 0.8f && State->StepTime < 1.4f)
				{
					Fight->Fire();
				}
				if (State->StepTime > 1.7f)
				{
					Picture(TEXT("downed_shot"));
					Body->SetScriptedAim(false);
					Next(12);
				}
				break;
			case 12:  // a close look at her wounds through the rifle's scope (the far pictures are too small to show them):
				      // at the place the last bullet met her drawn body
				G->SelectGun(0);
				for (const FGunRangeTarget& T : State->Targets)
				{
					const colony::ThingView* View = B->GetCurrentSnapshot().find(T.Thing);
					FVector At;
					if (View && (View->downed || View->dead) && Fight->GetLastBodyHit(T.Thing, At))
					{
						if (!State->bFiringPicture)
						{
							State->bFiringPicture = true;
							Notes.Add(FString::Printf(TEXT("gunrange: close look at %u's last wound, %.0f m away"), entt::to_integral(T.Thing),
								FVector::Distance(At, Body->GetViewLocation()) / 100.0f));
						}
						const FRotator Wanted = (At - Body->GetViewLocation()).Rotation();
						Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
						break;
					}
				}
				// The blood seen from where the shooter stands, without the scope (sneed: it must read from afar too).
				if (State->StepTime > 1.2f && State->StepTime - Dt <= 1.2f)
				{
					Picture(TEXT("downed_far"));
				}
				Body->SetScriptedAim(State->StepTime > 1.5f);
				if (State->StepTime > 3.5f)
				{
					Picture(TEXT("downed_scope"));
					Body->SetScriptedAim(false);
					Next(5);
				}
				break;
			case 5:  // third person: the body holding the gun, then aimed over the shoulder
				AimAtNearest();
				if (State->StepTime > 2.0f && !State->bFiringPicture)
				{
					Picture(TEXT("third_person"));
					State->bFiringPicture = true;
				}
				Body->SetScriptedAim(State->StepTime > 2.0f);
				if (State->StepTime > 3.5f && State->StepTime - Dt <= 3.5f)
				{
					Picture(TEXT("third_person_aimed"));
				}
				if (const ASimPawnActor* Me = PlayerActor(); Me && State->StepTime > 3.6f)
				{
					// The hair: from behind and close while aimed (any strands through the back or arms?), then the parting
					// from above.
					const FVector Head = Me->GetActorLocation() + Me->GetActorUpVector() * (165.0 * Me->GetBodyScale());
					if (State->StepTime < 3.8f)
					{
						ShotLook(Head - Me->GetActorForwardVector() * 90.0 + Me->GetActorUpVector() * 5.0, Head - Me->GetActorUpVector() * 25.0);
					}
					else if (State->StepTime - Dt <= 3.8f)
					{
						Picture(TEXT("hair_back_aimed"));
					}
					else if (State->StepTime < 4.1f)
					{
						ShotLook(Head + Me->GetActorUpVector() * 55.0 - Me->GetActorForwardVector() * 12.0, Head);
					}
					else if (State->StepTime - Dt <= 4.1f)
					{
						Picture(TEXT("hair_parting_above"));
					}
				}
				if (State->StepTime > 4.3f)
				{
					ShotDone();
					Body->SetScriptedAim(false);
					Next(G->GetMelee().Num() > 0 ? 7 : 10);
				}
				break;
			case 7:  // the combat range: a gun, then a melee weapon from the rack
				G->SelectGun(0);
				if (State->StepTime > 1.0f)
				{
					Next(9);
				}
				break;
			case 9:  // a melee weapon from the rack, held and swung (third person only)
				G->SelectGun(GunCount + FMath::Min(4, G->GetMelee().Num() - 1));
				AimAtNearest();
				if (State->StepTime > 1.5f && !State->bFiringPicture)
				{
					Notes.Add(FString::Printf(TEXT("gunrange: melee rack %d in hand, view %s"), G->GetHeldRackIndex(),
						Body->IsFirstPerson() ? TEXT("FIRST PERSON (should be third)") : TEXT("third person")));
					if (Body->IsFirstPerson() || G->IsViewShown())
					{
						Fail(TEXT("gunrange: first-person view or arms shown; the game is third person only"));
					}
					Picture(TEXT("melee_held"));
					State->bFiringPicture = true;
					if (UWeaponDrawSubsystem* W = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>())
					{
						W->Swing();
					}
				}
				if (State->StepTime > 2.0f && !State->bSwingPicture)
				{
					State->bSwingPicture = true;
					Picture(TEXT("melee_swing"));
				}
				if (State->StepTime > 3.5f)
				{
					Notes.Add(TEXT("gunrange: melee swing done"));
					State->MeleeTour = 0;
					State->bSwingPicture = false;
					Next(15);
				}
				break;
			case 15:  // each melee weapon in the hand: from behind and close from the side (is it in the palm, pointing right?)
			{
				const TArray<FGunRangeMelee>& Rack = G->GetMelee();
				if (State->StepTime < Dt * 1.5f)
				{
					G->SelectGun(GunCount + State->MeleeTour);
				}
				AimAtNearest();
				if (State->StepTime > 2.2f && !State->bFiringPicture)
				{
					State->bFiringPicture = true;
					Picture(*FString::Printf(TEXT("melee_%s_3p"), *Rack[State->MeleeTour].Label));
				}
				if (const ASimPawnActor* Me = PlayerActor(); Me && State->StepTime > 2.4f && State->StepTime < 4.0f)
				{
					const FVector Chest = Me->GetActorLocation() + Me->GetActorUpVector() * (120.0 * Me->GetBodyScale());
					ShotLook(Chest + Me->GetActorRightVector() * 160.0 + Me->GetActorForwardVector() * 40.0, Chest + Me->GetActorForwardVector() * 20.0);
				}
				if (State->StepTime > 3.8f && !State->bSwingPicture)
				{
					State->bSwingPicture = true;
					Picture(*FString::Printf(TEXT("melee_%s_3p_side"), *Rack[State->MeleeTour].Label));
				}
				if (State->StepTime > 4.0f)
				{
					ShotDone();
					State->bSwingPicture = false;
					if (++State->MeleeTour < Rack.Num())
					{
						Next(15);
					}
					else
					{
						State->GunTour = 0;
						Next(16);
					}
				}
				break;
			}
			case 16:  // each gun held in third person: ready, aimed (a scoped gun: its scope), then close from the side and the front
			{
				// -GunRangeTour=<text>: only the guns whose def contains it (e.g. MagnetGauntlets), the rest skipped.
				FString TourOnly;
				if (FParse::Value(FCommandLine::Get(), TEXT("GunRangeTour="), TourOnly) && !TourOnly.IsEmpty())
				{
					while (G->GetGuns().IsValidIndex(State->GunTour) && !G->GetGuns()[State->GunTour].Def.Contains(TourOnly))
					{
						++State->GunTour;
					}
					if (!G->GetGuns().IsValidIndex(State->GunTour))
					{
						G->SelectGun(0);
						Next(State->bOnlyHolds ? 33 : 11);
						break;
					}
				}
				if (State->StepTime < Dt * 1.5f)
				{
					G->SelectGun(State->GunTour);
				}
				AimAtNearest();
				const FGunRangeGun* TourGun = G->GetGuns().IsValidIndex(State->GunTour) ? &G->GetGuns()[State->GunTour] : nullptr;
				const FString Name = TourGun ? TourGun->Label.Replace(TEXT(" "), TEXT("")) : TEXT("gun");
				const bool bScopedGun = TourGun && TourGun->ScopeFov > 0.0f && G->HasModel(State->GunTour);
				if (TourGun && (TourGun->Def == TEXT("Gun_Minigun") || TourGun->Def == TEXT("Gun_MagnetGauntlets") ||
					TourGun->Def.Contains(TEXT("Pistol")) || TourGun->Def == TEXT("Gun_Revolver")))
				{
					State->bExpectFixedGrip = true;
				}
				const float T = State->StepTime;
				const auto At = [T, Dt](float When) { return T >= When && T - Dt < When; };
				// Aimed from 2.2 s to 4.8 s; then at the ready again for the ready close-ups (sneed 2026-11-30: the arm went
				// through the gun at rest, which only the far ready picture showed).
				Body->SetScriptedAim(T > 2.2f && T < 4.8f);
				// The close-ups need the body seen: no scope view while the outside camera looks at it.
				Body->SetScopeAllowed(T < 3.5f);
				if (At(2.0f))
				{
					Picture(*FString::Printf(TEXT("hold_%s_3p_ready"), *Name));
				}
				if (At(3.4f))
				{
					Picture(*FString::Printf(TEXT("hold_%s_3p_aimed"), *Name));
					Notes.Add(FString::Printf(TEXT("gunrange: %s aimed: scope view %d, scope drawn %d, body hidden %d, camera %.0f cm back"), *Name,
						Body->IsScopeView(), G->IsScoped(), Body->IsBodyHiddenInView(), Body->GetEffectiveArmLength()));
					if (bScopedGun && (!Body->IsScopeView() || !G->IsScoped()))
					{
						Fail(FString::Printf(TEXT("gunrange: %s has a scope but aiming did not show it"), *Name));
					}
					if (!bScopedGun && (Body->IsScopeView() || Body->IsBodyHiddenInView()))
					{
						Fail(FString::Printf(TEXT("gunrange: %s has no scope but aiming went to the eyes"), *Name));
					}
					if (G->IsViewShown())
					{
						Fail(FString::Printf(TEXT("gunrange: %s drew first-person arms; the game is third person only"), *Name));
					}
				}
				if (const ASimPawnActor* Me = PlayerActor(); Me && T > 3.5f && T < 4.8f)
				{
					// From the side, close: is the stock clear of the head, the cheek on it? Then from the front left: the
					// barrel ahead of the face, both hands on the gun.
					const FVector Head = Me->GetActorLocation() + Me->GetActorUpVector() * (155.0 * Me->GetBodyScale());
					if (T < 4.1f)
					{
						ShotLook(Head + Me->GetActorRightVector() * 130.0 + Me->GetActorForwardVector() * 20.0, Head + Me->GetActorForwardVector() * 20.0);
					}
					else
					{
						ShotLook(Head + Me->GetActorForwardVector() * 150.0 - Me->GetActorRightVector() * 70.0 + Me->GetActorUpVector() * 10.0,
							Head + Me->GetActorForwardVector() * 15.0 - Me->GetActorUpVector() * 10.0);
					}
				}
				if (At(4.0f))
				{
					Picture(*FString::Printf(TEXT("hold_%s_3p_side"), *Name), false);
				}
				if (At(4.6f))
				{
					Picture(*FString::Printf(TEXT("hold_%s_3p_front"), *Name), false);
				}
				if (const ASimPawnActor* Me = PlayerActor(); Me && T >= 4.8f)
				{
					// At the ready, close: the right side (the stock against the arm), then the front left (the support arm
					// under the gun), as in sneed's pictures.
					// Framed on the gun itself (its bounds' centre), so a low-carried launcher stays in the picture.
					const UWeaponDrawSubsystem* ShotDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
					const UStaticMeshComponent* ShotGun = ShotDraw ? ShotDraw->GetHandsComponent(State->Player) : nullptr;
					const FVector ShotUp = FVector::UpVector;
					const FVector ShotFwd = Me->GetActorForwardVector().GetSafeNormal2D();
					FVector ShotAt = Me->GetActorLocation() + ShotUp * (110.0 * Me->GetBodyScale());
					if (ShotGun && ShotGun->IsVisible())
					{
						ShotAt = ShotGun->Bounds.Origin;
					}
					const FVector ShotSide = FVector::CrossProduct(ShotUp, ShotFwd).GetSafeNormal();
					if (T < 5.9f)
					{
						ShotLook(ShotAt + ShotSide * 115.0 + ShotFwd * 20.0 + ShotUp * 15.0, ShotAt);
					}
					else
					{
						ShotLook(ShotAt + ShotFwd * 125.0 - ShotSide * 45.0 + ShotUp * 20.0, ShotAt);
					}
				}
				if (At(5.8f))
				{
					Picture(*FString::Printf(TEXT("hold_%s_3p_ready_side"), *Name), false);
				}
				if (At(6.5f))
				{
					Picture(*FString::Printf(TEXT("hold_%s_3p_ready_front"), *Name), false);
				}
				if (T > 6.7f)
				{
					ShotDone();
					Body->SetScriptedAim(false);
					Body->SetScopeAllowed(true);
					if (++State->GunTour < G->GetGuns().Num())
					{
						Next(16);
					}
					else
					{
						G->SelectGun(0);
						Next(State->bOnlyHolds ? 33 : 11);
					}
				}
				break;
			}
			case 11:  // a gun again: its model in the hands; first the groin of the nearest shot target (sneed: blood on the groin)
				if (State->StepTime < 0.6f)
				{
					float Best = 1e9f;
					FVector Where = FVector::ZeroVector;
					for (const FGunRangeTarget& Tg : State->Targets)
					{
						const colony::ThingView* View = B->GetCurrentSnapshot().find(Tg.Thing);
						FVector At2;
						if (View && (View->downed || View->dead) && B->GetBlendedLocation(Tg.Thing, At2) && FVector::Dist(At2, Body->GetViewLocation()) < Best)
						{
							Best = static_cast<float>(FVector::Dist(At2, Body->GetViewLocation()));
							Where = At2;
						}
					}
					if (Best < 1e8f)
					{
						if (State->StepTime < 0.3f)
						{
							ShotLook(Where + FVector(60.0, 40.0, 80.0), Where + FVector(0.0, 0.0, 15.0));
						}
						else if (State->StepTime - Dt <= 0.3f)
						{
							Picture(TEXT("groin_after_shots"));
						}
					}
					break;
				}
				ShotDone();
				if (State->StepTime > 2.0f)
				{
					Notes.Add(FString::Printf(TEXT("gunrange: gun back in hand, view %s, gun model %s"), Body->IsFirstPerson() ? TEXT("first person") : TEXT("third person"),
						G->IsViewShown() && !G->IsHeldViewShown() ? TEXT("shown") : TEXT("NOT shown")));
					Picture(TEXT("gun_again"));
					Next(13);
				}
				break;
			case 13:  // the kill feed at the top left: sample lines (one of them yours, with its sound), then a picture
				if (UKillFeedSubsystem* Feed = GetWorld()->GetSubsystem<UKillFeedSubsystem>(); Feed && !State->bKillFeedLines)
				{
					State->bKillFeedLines = true;
					Feed->AddLine(TEXT("You"), 0, TEXT("Raider"), 1, true);
					Feed->AddLine(TEXT("Raider"), 1, TEXT("Bo"), 0, false);
					Feed->AddLine(FString(), 0, TEXT("Deer"), 2, false);
				}
				if (State->StepTime > 1.0f)
				{
					Picture(TEXT("kill_feed"));
					Next(14);
				}
				break;
			case 14:  // Tab: lock on to the nearest woman; the HP bar top middle and the marker on her
				if (State->StepTime < Dt * 1.5f)
				{
					AimAtNearest();
					P->FocusNext();
				}
				if (State->StepTime > 1.5f && !State->bFlickTried)
				{
					Notes.Add(FString::Printf(TEXT("gunrange: Tab focus on %u (%s), HP bar frames %d"), entt::to_integral(P->GetFocusTarget()),
						P->GetFocusTarget() != colony::kNoEntity ? TEXT("locked on") : TEXT("NOTHING FOCUSED"), P->GetFocusBarFramesDrawn()));
					Picture(TEXT("focus_hpbar"));
					// A mouse flick (lock-on.md): to the right, else (nobody there) to the left.
					State->bFlickTried = true;
					State->FlickFrom = P->GetFocusTarget();
					P->FlickFocus(true);
				}
				if (State->StepTime > 2.0f && State->FlickFrom != colony::kNoEntity && !State->bFlickLeftTried && P->GetFocusTarget() == State->FlickFrom)
				{
					State->bFlickLeftTried = true;
					P->FlickFocus(false);
				}
				if (State->StepTime > 2.6f)
				{
					const bool bSwitched = State->FlickFrom != colony::kNoEntity && P->GetFocusTarget() != State->FlickFrom;
					// Who a flick could have gone to: the range's living women within Tab's 20 m, other than the one held
					// (by this point of the tour most may be dead; then there is nothing to test).
					int32 Beside = 0;
					const colony::Snapshot& Now = B->GetCurrentSnapshot();
					const colony::ThingView* MeNow = Now.find(State->Player);
					for (const FGunRangeTarget& T : State->Targets)
					{
						const colony::ThingView* View = Now.find(T.Thing);
						if (MeNow && View && !View->dead && T.Thing != State->FlickFrom &&
							FVector2D::Distance(FVector2D(View->x, View->y), FVector2D(MeNow->x, MeNow->y)) < 19.5f)
						{
							++Beside;
						}
					}
					Notes.Add(FString::Printf(TEXT("gunrange: flick from %u to %u (%s), %d flicks, %d living targets within 20 m besides the one held"),
						entt::to_integral(State->FlickFrom), entt::to_integral(P->GetFocusTarget()), bSwitched ? TEXT("switched") : TEXT("DID NOT SWITCH"),
						P->GetFlicksSent(), Beside));
					if (State->FlickFrom == colony::kNoEntity && Beside == 0)
					{
						Notes.Add(TEXT("gunrange: Tab and flick not tested: nobody alive within 20 m"));
					}
					else if (State->FlickFrom == colony::kNoEntity)
					{
						Fail(TEXT("gunrange: Tab locked on to nobody, so the mouse flick could not be tried"));
					}
					else if (!bSwitched && Beside > 0)
					{
						Fail(TEXT("gunrange: a mouse flick did not switch the lock-on target"));
					}
					else if (!bSwitched)
					{
						Notes.Add(TEXT("gunrange: flick not tested: nobody alive near enough beside the lock"));
					}
					Picture(TEXT("focus_flick"));
					State->FlickFrom = colony::kNoEntity;
					P->EndFocus();
					Next(10);
				}
				break;
			case 30:  // -GunRangeOnly=hit: a standing target shot three times, each hit filmed close and its arms measured
			{
				USimPawnSubsystem* HitPawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
				if (State->StepTime < Dt * 1.5f)
				{
					int32 Rifle = 0;
					for (int32 i = 0; i < GunCount; ++i)
					{
						Rifle = G->GetGuns()[i].Def == TEXT("Gun_BoltActionRifle") ? i : Rifle;
					}
					G->SelectGun(Rifle);
					State->HitRifle = Rifle;
					// The nearest standing target that only stands (no running off or fists).
					float Best = 1e9f;
					for (const FGunRangeTarget& T : State->Targets)
					{
						const colony::ThingView* View = B->GetCurrentSnapshot().find(T.Thing);
						FVector At;
						if (T.Behaviour == EGunRangeBehaviour::Stand && !T.bWalker && View && !View->downed && !View->dead && B->GetBlendedLocation(T.Thing, At) &&
							FVector::Dist(At, Body->GetActorLocation()) < Best)
						{
							Best = FVector::Dist(At, Body->GetActorLocation());
							State->HitTarget = T.Thing;
						}
					}
					State->HitShot = 0;
					State->HitFiredAt = -1.0f;
				}
				ASimPawnActor* Target = HitPawns ? HitPawns->FindPawn(State->HitTarget) : nullptr;
				const colony::ThingView* TargetView = B->GetCurrentSnapshot().find(State->HitTarget);
				if (!Target || !TargetView || TargetView->downed || TargetView->dead || State->HitShot >= 3)
				{
					FApp::SetUseFixedTimeStep(false);
					ShotDone();
					Body->SetScriptedAim(false);
					Notes.Add(FString::Printf(TEXT("gunrange: hit record: %d shots filmed, the right hand went at most %.1f cm toward the body's middle, a hand at most %.1f cm out to the side"),
						State->HitShot, State->HitWorstInCm, State->HitWorstOutCm));
					PhaseNumbers.Add(TEXT("hit_hand_in_cm"), State->HitWorstInCm);
					PhaseNumbers.Add(TEXT("hit_hand_out_cm"), State->HitWorstOutCm);
					if (State->HitWorstOutCm > 20.0f)
					{
						Fail(FString::Printf(TEXT("gunrange: a shot pawn's hand went %.1f cm out to the side (an arm flung out)"), State->HitWorstOutCm));
					}
					Next(State->bOnlyBows ? 31 : 99);
					break;
				}
				// Aim at her chest and fire once a second after each film; each film 1.3 s at 30 frames a second.
				Body->SetScriptedAim(true);
				// The third shot at her head (sneed 2026-12-03: a head shot left one arm flung out to the side while she patched).
				const FVector Chest = Target->GetActorLocation() + FVector(0.0, 0.0, (State->HitShot == 2 ? 162.0 : 120.0) * Target->GetBodyScale());
				const FRotator Wanted = (Chest - Body->GetViewLocation()).Rotation();
				Body->Look(FRotator::NormalizeAxis(Wanted.Yaw - Body->GetYaw()), Wanted.Pitch - Body->GetPitch());
				const USkeletalMeshComponent* TargetMesh = HoldDraw::VisibleMesh(*Target);
				const auto InActor = [Target](const FVector& World) { return Target->GetActorTransform().InverseTransformPositionNoScale(World); };
				if (State->HitFiredAt < 0.0f)
				{
					// The rifle can still be on its way to the hands (the first pick can come before the rack is set):
					// pick it again until it is held, and give up on a shot that never fires instead of waiting for ever.
					if (G->GetHeldRackIndex() != State->HitRifle)
					{
						G->SelectGun(State->HitRifle);
					}
					if (State->StepTime > 30.0f)
					{
						const colony::ThingView* MeView = B->GetCurrentSnapshot().find(State->Player);
						Fail(FString::Printf(TEXT("gunrange: hit record: shot %d never fired in 30 s (direct %d, held rack %d of rifle %d, weapon %s, speed %d)"),
							State->HitShot, P->IsDirectMode() ? 1 : 0, G->GetHeldRackIndex(), State->HitRifle,
							MeView && MeView->weapon.valid() ? UTF8_TO_TCHAR(B->GetDefs()->get(MeView->weapon).defName().c_str()) : TEXT("none"), B->GetSpeed()));
						State->HitShot = 3;
						break;
					}
					if (State->StepTime > 1.5f && TargetMesh && G->GetHeldRackIndex() == State->HitRifle && Fight->Fire())
					{
						State->HitFiredAt = State->StepTime;
						State->HitFrame = 0;
						State->HitHandRest = InActor(TargetMesh->GetSocketLocation(TEXT("hand_r")));
						State->HitHandRestL = InActor(TargetMesh->GetSocketLocation(TEXT("hand_l")));
						// From her front right, 2.4 m off, chest high; a second film from her front left.
						const FVector Ahead = Target->GetActorForwardVector();
						const FVector Side = Target->GetActorRightVector() * (State->HitShot == 1 ? -1.0 : 1.0);
						State->HitAt = Target->GetActorLocation() + FVector(0.0, 0.0, 105.0 * Target->GetBodyScale());
						State->HitEye = State->HitAt + Ahead * 200.0 + Side * 130.0 + FVector(0.0, 0.0, 15.0);
						FApp::SetUseFixedTimeStep(true);
						FApp::SetFixedDeltaTime(1.0 / 30.0);
					}
					break;
				}
				ShotLook(State->HitEye, State->HitAt);
				if (TargetMesh)
				{
					const FVector Hand = InActor(TargetMesh->GetSocketLocation(TEXT("hand_r")));
					const FVector Elbow = InActor(TargetMesh->GetSocketLocation(TEXT("lowerarm_r")));
					const FVector Chest3 = InActor(TargetMesh->GetSocketLocation(TEXT("spine_03")));
					// Toward the middle: the right hand's sideways distance from the chest, less than it was before the hit.
					const double InCm = FMath::Abs(State->HitHandRest.Y - Chest3.Y) - FMath::Abs(Hand.Y - Chest3.Y);
					State->HitWorstInCm = FMath::Max(State->HitWorstInCm, static_cast<float>(InCm));
					// Out from the side: the hand's sideways distance from the chest past where it hung before the hit
					// (either hand: the left one patches a right arm), and how far the hand is from its own shoulder sideways.
					const FVector HandL = InActor(TargetMesh->GetSocketLocation(TEXT("hand_l")));
					const double OutCm = FMath::Max(FMath::Abs(Hand.Y - Chest3.Y) - FMath::Abs(State->HitHandRest.Y - Chest3.Y),
						FMath::Abs(HandL.Y - Chest3.Y) - FMath::Abs(State->HitHandRestL.Y - Chest3.Y));
					State->HitWorstOutCm = FMath::Max(State->HitWorstOutCm, static_cast<float>(OutCm));
					FString Montages;
					if (const UAnimInstance* MannequinAnim = Target->GetAnim())
					{
						for (const FAnimMontageInstance* Each : MannequinAnim->MontageInstances)
						{
							if (Each && Each->Montage)
							{
								Montages += FString::Printf(TEXT(" %s %.2f"), *Each->Montage->GetName(), Each->GetWeight());
							}
						}
					}
					const FSimPawnAnimStats Stats = Target->GetAnim() ? Target->GetAnim()->GetStats() : FSimPawnAnimStats();
					Notes.Add(FString::Printf(TEXT("gunrange: hit %d frame %02d: right hand %s elbow %s (in %.1f cm, out %.1f cm, patch reaches %d), zone %d kicks %d (arm stopped %d, held %d) wobble %.1f deg, lean %.1f, reacting %d, clip %d%s, playing %s, montages:%s"),
						State->HitShot, State->HitFrame, *Hand.ToCompactString(), *Elbow.ToCompactString(), InCm, OutCm, Stats.PatchReaches, static_cast<int32>(Target->GetLastKickZone()), Target->GetZoneKicks(),
						Stats.ArmKicksStopped, Stats.UpperArmsHeld, Stats.WobbleDegrees, Target->GetLeanDegrees(), Target->IsReacting() ? 1 : 0, Target->IsInMotionClip() ? 1 : 0, Target->IsMotionClipUpper() ? TEXT(" upper") : TEXT(""),
						*Stats.PlayingAsset.ToString(), *Montages));
				}
				// Every frame of the react, then every tenth while she stands patching (it starts a few seconds on).
				if (State->HitFrame < 40 || State->HitFrame % 10 == 0)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GunRange/hit") / FString::Printf(TEXT("hit%d_%03d.png"), State->HitShot, State->HitFrame), false, false);
				}
				++State->HitFrame;
				if (State->HitFrame >= 240)
				{
					++State->HitShot;
					State->HitFiredAt = -1.0f;
					State->StepTime = 0.6f;
					FApp::SetUseFixedTimeStep(false);
					ShotDone();
				}
				break;
			}
			case 31:  // -GunRangeOnly=bows: each bow drawn, loosed and nocked again, close up (docs/design/bows.md)
			{
				if (!State->BowGuns.IsValidIndex(State->BowTour))
				{
					ShotDone();
					Body->SetScriptedAim(false);
					const UWeaponDrawSubsystem* BowDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
					PhaseNumbers.Add(TEXT("bows_made"), BowDraw ? BowDraw->GetBowsMade() : 0);
					PhaseNumbers.Add(TEXT("bows_loosed"), BowDraw ? BowDraw->GetBowsLoosed() : 0);
					PhaseNumbers.Add(TEXT("bow_draw_frames"), BowDraw ? BowDraw->GetBowDrawFrames() : 0);
					PhaseNumbers.Add(TEXT("bow_most_draw_cm"), BowDraw ? BowDraw->GetBowMostDrawCm() : 0.0f);
					PhaseNumbers.Add(TEXT("arrows_from_bow"), Fight->GetArrowsFromBow());
					if (!BowDraw || BowDraw->GetBowsMade() == 0)
					{
						Fail(TEXT("gunrange: no bow had a string and an arrow of its own (re-run codex-models and gun-art)"));
					}
					else if (BowDraw->GetBowDrawFrames() == 0)
					{
						Fail(TEXT("gunrange: no bow was ever drawn (the string hand never took the string)"));
					}
					if (Fight->GetArrowsFromBow() == 0)
					{
						Fail(TEXT("gunrange: no arrow left from a nocked arrow"));
					}
					Next(State->bOnlyPila ? 40 : State->BowGuns.IsEmpty() ? 99 : 32);
					break;
				}
				const int32 BowIndex = State->BowGuns[State->BowTour];
				const float T = State->StepTime;
				const auto At = [T, Dt](float When) { return T >= When && T - Dt < When; };
				if (T < Dt * 1.5f)
				{
					G->SelectGun(BowIndex);
					State->bBowFired = false;
				}
				AimAtNearest();
				const FString Name = G->GetGuns()[BowIndex].Label.Replace(TEXT(" "), TEXT(""));
				const UWeaponDrawSubsystem* BowDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
				const auto BowNote = [&](const TCHAR* What)
				{
					float DrawCm = 0.0f, Hook = 0.0f;
					int32 ArrowShown = -1;
					const bool bBow = BowDraw && BowDraw->GetBowState(State->Player, DrawCm, Hook, ArrowShown);
					Notes.Add(FString::Printf(TEXT("gunrange: bow %s %s: bow %d, drawn %.1f cm, string hand %.2f, arrow %d (0 none, 1 nocked, 2 in hand), string: %s, %s"), *Name, What,
						bBow ? 1 : 0, DrawCm, Hook, ArrowShown, BowDraw ? *BowDraw->DescribeBowString(State->Player) : TEXT(""), BowDraw ? *BowDraw->DescribePawn(State->Player) : TEXT("")));
					// Every model shown on the archer (a stray arrow at the hip in the 2026-12-02 pictures).
					if (const ASimPawnActor* Archer = PlayerActor())
					{
						TArray<UStaticMeshComponent*> ArcherModels;
						Archer->GetComponents<UStaticMeshComponent>(ArcherModels);
						FString Worn;
						for (const UStaticMeshComponent* ArcherModel : ArcherModels)
						{
							if (ArcherModel && ArcherModel->IsVisible() && ArcherModel->GetStaticMesh())
							{
								Worn += FString::Printf(TEXT(" %s@%s"), *ArcherModel->GetStaticMesh()->GetName(), ArcherModel->GetAttachParent() ? *ArcherModel->GetAttachSocketName().ToString() : TEXT("-"));
							}
						}
						Notes.Add(FString::Printf(TEXT("gunrange: bow %s %s: models on the archer:%s"), *Name, What, *Worn));
					}
				};
				// Ready, then aimed (up and set, not drawn) from 2.2 s, drawn (the button held) from 2.7 s; loosed at 4.6 s; the
				// next arrow nocked after (sneed 2026-12-04: undrawn until the button is held).
				Body->SetScriptedAim(T > 2.2f && T < 4.6f);
				Fight->SetScriptedBowDraw(T > 2.7f && T < 4.6f);
				if (At(2.6f))
				{
					Picture(*FString::Printf(TEXT("bow_%s_set"), *Name));
					BowNote(TEXT("set (aimed, not drawn)"));
					float SetDrawCm = 0.0f, SetHook = 0.0f;
					int32 SetArrow = -1;
					if (BowDraw && BowDraw->GetBowState(State->Player, SetDrawCm, SetHook, SetArrow))
					{
						PhaseNumbers.Add(FString::Printf(TEXT("bow_%s_set_draw_cm"), *Name), SetDrawCm);
						if (SetDrawCm > 15.0f)
						{
							Fail(FString::Printf(TEXT("gunrange: bow %s drawn %.1f cm just by aiming (it must stay undrawn until the button is held)"), *Name, SetDrawCm));
						}
					}
				}
				const ASimPawnActor* Me = PlayerActor();
				const UStaticMeshComponent* BowMesh = BowDraw ? BowDraw->GetHandsComponent(State->Player) : nullptr;
				const FVector BowAt = BowMesh && BowMesh->IsVisible() ? BowMesh->Bounds.Origin : (Me ? Me->GetActorLocation() + FVector(0.0, 0.0, 120.0) : FVector::ZeroVector);
				const FVector Fwd = Me ? Me->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
				const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
				if (At(2.0f))
				{
					Picture(*FString::Printf(TEXT("bow_%s_ready"), *Name));
					BowNote(TEXT("ready"));
				}
				if (At(3.3f))
				{
					Picture(*FString::Printf(TEXT("bow_%s_drawn"), *Name));
					BowNote(TEXT("drawn"));
				}
				if (T > 3.4f && T < 4.5f && Me)
				{
					// The right side (the string hand at the face), then the front left (the bow arm out, the arrow on the shelf).
					if (T < 3.95f)
					{
						ShotLook(BowAt + Side * 150.0 + Fwd * 10.0 + FVector(0.0, 0.0, 15.0), BowAt - Fwd * 20.0);
					}
					else
					{
						ShotLook(BowAt + Fwd * 150.0 - Side * 70.0 + FVector(0.0, 0.0, 10.0), BowAt - Fwd * 20.0);
					}
				}
				if (At(3.9f))
				{
					Picture(*FString::Printf(TEXT("bow_%s_drawn_side"), *Name), false);
					BowNote(TEXT("drawn side"));
				}
				if (At(4.4f))
				{
					Picture(*FString::Printf(TEXT("bow_%s_drawn_front"), *Name), false);
					BowNote(TEXT("drawn front"));
				}
				if (T >= 4.5f && !State->bBowFired && T < 5.5f)
				{
					ShotDone();
					Body->SetScriptedAim(true);
					if (Fight->Fire(1.0f))
					{
						State->bBowFired = true;
						State->StepTime = 4.6f;
					}
				}
				if (At(4.7f))
				{
					Picture(*FString::Printf(TEXT("bow_%s_loosed"), *Name));
					BowNote(TEXT("loosed"));
				}
				if (T > 4.85f && T < 6.6f && Me)
				{
					ShotLook(BowAt + Side * 150.0 + Fwd * 40.0 + FVector(0.0, 0.0, 20.0), BowAt - Fwd * 10.0);
				}
				for (const float When : {4.9f, 5.2f, 5.5f, 5.8f, 6.1f, 6.5f})
				{
					if (At(When))
					{
						Picture(*FString::Printf(TEXT("bow_%s_nock_%.1f"), *Name, When), false);
						BowNote(*FString::Printf(TEXT("nock %.1f"), When));
					}
				}
				if (T > 6.7f)
				{
					ShotDone();
					++State->BowTour;
					Next(31);
				}
				break;
			}
			case 40:  // -GunRangeOnly=pila: thrown overhand twice, the next drawn off the back each time (sneed 2026-12-04)
			{
				const UWeaponDrawSubsystem* PilaDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
				if (State->PilaGun < 0)
				{
					Fail(TEXT("gunrange: no pila on the rack"));
					Next(99);
					break;
				}
				const float T = State->StepTime;
				const auto At = [T, Dt](float When) { return T >= When && T - Dt < When; };
				if (T < Dt * 1.5f)
				{
					G->SelectGun(State->PilaGun);
				}
				AimAtNearest();
				const ASimPawnActor* Me = PlayerActor();
				const FVector Fwd = Me ? Me->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
				const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
				const FVector Chest = Me ? Me->GetActorLocation() + FVector(0.0, 0.0, 60.0 * Me->GetBodyScale()) : FVector::ZeroVector;
				const auto PilaNote = [&](const TCHAR* What)
				{
					const colony::ThingView* MeView = B->GetCurrentSnapshot().find(State->Player);
					const colony::MotionClip* Clip = MeView && MeView->motionClip.valid() ? B->GetSim()->combat().motion().clip(MeView->motionClip) : nullptr;
					Notes.Add(FString::Printf(TEXT("gunrange: pila %s: clip %s at %.2f s, back stock shown %d, hand pila %s, %s"), What,
						Clip ? UTF8_TO_TCHAR(Clip->name.c_str()) : TEXT("-"), MeView ? MeView->motionTime : 0.0f, PilaDraw ? PilaDraw->GetPilaBackShown() : -1,
						PilaDraw && PilaDraw->GetHandsComponent(State->Player) && PilaDraw->GetHandsComponent(State->Player)->IsVisible() ? TEXT("shown") : TEXT("hidden"),
						PilaDraw ? *PilaDraw->DescribePawn(State->Player) : TEXT("")));
				};
				// Each throw: fired at 3.0 s (and 9.0 s); the throw clip lets go about 0.55 s later, then the draw off the back.
				const float Throw = State->PilaThrows == 0 ? 3.0f : 9.0f;
				Body->SetScriptedAim(T > Throw - 0.8f && T < Throw + 0.2f);
				if (At(2.4f))
				{
					Picture(TEXT("pila_ready"));
					PilaNote(TEXT("ready"));
				}
				if (T > 2.45f && T < 2.95f && Me)
				{
					ShotLook(Chest - Fwd * 170.0 + Side * 60.0 + FVector(0.0, 0.0, 40.0), Chest);
				}
				if (At(2.8f))
				{
					Picture(TEXT("pila_back_stock"), false);
					PilaNote(TEXT("back stock"));
				}
				if (T >= Throw && State->PilaThrows < 2 && T < Throw + 0.5f)
				{
					ShotDone();
					Body->SetScriptedAim(true);
					if (Fight->Fire())
					{
						++State->PilaThrows;
						State->StepTime = Throw;
					}
				}
				// The throw from the right side, then the draw from behind and the side.
				const float Since = T - (State->PilaThrows == 2 ? 9.0f : 3.0f);
				if (State->PilaThrows > 0 && Since > 0.0f && Since < 3.2f && Me)
				{
					if (Since < 1.0f)
					{
						ShotLook(Chest + Side * 260.0 + Fwd * 40.0 + FVector(0.0, 0.0, 30.0), Chest + Fwd * 40.0);
					}
					else
					{
						ShotLook(Chest - Fwd * 160.0 + Side * 120.0 + FVector(0.0, 0.0, 50.0), Chest + FVector(0.0, 0.0, 20.0));
					}
				}
				for (const float When : {0.15f, 0.3f, 0.45f, 0.55f, 0.7f, 0.9f, 1.15f, 1.4f, 1.65f, 1.9f, 2.15f, 2.4f, 2.8f})
				{
					if (State->PilaThrows > 0 && At((State->PilaThrows == 2 ? 9.0f : 3.0f) + When))
					{
						const FString Label = FString::Printf(TEXT("pila%d_%.2f"), State->PilaThrows, When);
						Picture(*Label, false);
						PilaNote(*Label);
					}
				}
				if (T > 12.5f)
				{
					ShotDone();
					Body->SetScriptedAim(false);
					PhaseNumbers.Add(TEXT("pila_throws"), State->PilaThrows);
					PhaseNumbers.Add(TEXT("pila_grabs"), PilaDraw ? PilaDraw->GetPilaGrabs() : 0);
					PhaseNumbers.Add(TEXT("pila_aim_frames"), PilaDraw ? PilaDraw->GetPilaAimFrames() : 0);
					PhaseNumbers.Add(TEXT("pila_hidden_frames"), PilaDraw ? PilaDraw->GetPilaHiddenFrames() : 0);
					PhaseNumbers.Add(TEXT("pilas_from_hand"), Fight->GetPilasFromHand());
					PhaseNumbers.Add(TEXT("pilas_lodged_or_arrows"), Fight->GetArrowsLodged());
					PhaseNumbers.Add(TEXT("pilas_glanced"), Fight->GetArrowsGlanced());
					if (State->PilaThrows < 2)
					{
						Fail(FString::Printf(TEXT("gunrange: only %d pila throws went off"), State->PilaThrows));
					}
					if (!PilaDraw || PilaDraw->GetPilaGrabs() < State->PilaThrows)
					{
						Fail(TEXT("gunrange: a pila was thrown but the next was never taken off the back"));
					}
					if (Fight->GetPilasFromHand() == 0)
					{
						Fail(TEXT("gunrange: no flying pila started from the one in the hand"));
					}
					if (PilaDraw && PilaDraw->GetPilaAimFrames() == 0)
					{
						Fail(TEXT("gunrange: the pila was never turned to its aim in the wind-up"));
					}
					Next(99);
				}
				break;
			}
			case 32:  // a bow aimed: three full draws at the nearest target, then looking up and down (bows.md "Aiming")
			{
				const float T = State->StepTime;
				const auto At = [T, Dt](float When) { return T >= When && T - Dt < When; };
				const UWeaponDrawSubsystem* BowDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
				if (T < Dt * 1.5f)
				{
					G->SelectGun(State->BowGuns[0]);
					State->BowHitsBefore = Fight->GetPawnHitsSeen();
					State->BowAimShots = 0;
				}
				Body->SetScriptedAim(true);
				if (T < 6.0f)
				{
					// At the chest: AimAtNearest's point (120 cm up) passes over a shoulder from the camera's height.
					if (AimAtNearest())
					{
						Body->Look(0.0f, -1.5f);
					}
					// Each shot: held 1.1 s, loosed at full draw.
					bool bDrawing = false;
					for (const float Shot : {2.0f, 3.6f, 5.2f})
					{
						bDrawing |= T > Shot - 1.1f && T < Shot;
						if (At(Shot))
						{
							FVector AimNow = FVector::ZeroVector;
							const bool bAimed = Fight->ComputeAimPoint(AimNow);
							const bool bFired = Fight->Fire(1.0f);
							State->BowAimShots += bFired ? 1 : 0;
							const ASimPawnActor* Archer = PlayerActor();
							const colony::ThingView* ArcherView = B->GetCurrentSnapshot().find(State->Player);
							Notes.Add(FString::Printf(TEXT("gunrange: bow aimed shot at %.1f s: fired %d, ready in %d, crosshair %d at %.1f m (%.0f %.0f %.0f), hits so far %d (any %d)"), Shot,
								bFired ? 1 : 0, ArcherView ? B->GetSim()->combat().shotReadyIn(State->Player) : -1, bAimed ? 1 : 0,
								Archer ? FVector::Dist(AimNow, Archer->GetActorLocation()) / 100.0 : -1.0, AimNow.X, AimNow.Y, AimNow.Z,
								Fight->GetPawnHitsSeen() - State->BowHitsBefore, Fight->GetHitsSeen()));
						}
					}
					Fight->SetScriptedBowDraw(bDrawing);
				}
				else
				{
					// Up 35 degrees, then down 25: the bow and the upper body follow (held drawn).
					const float WantPitch = T < 7.6f ? 35.0f : -25.0f;
					Body->Look(0.0f, FMath::Clamp(WantPitch - Body->GetPitch(), -90.0f * Dt, 90.0f * Dt));
					Fight->SetScriptedBowDraw(true);
					const ASimPawnActor* Me = PlayerActor();
					if (Me && T > 6.8f)
					{
						const FVector Mid = Me->GetActorLocation() + FVector(0.0, 0.0, 120.0);
						const FVector Side = FVector::CrossProduct(FVector::UpVector, Me->GetActorForwardVector().GetSafeNormal2D()).GetSafeNormal();
						ShotLook(Mid + Side * 320.0 + FVector(0.0, 0.0, 20.0), Mid);
					}
				}
				for (const TPair<float, const TCHAR*> Look : {TPair<float, const TCHAR*>(7.4f, TEXT("up")), TPair<float, const TCHAR*>(9.2f, TEXT("down"))})
				{
					if (At(Look.Key))
					{
						const float Lean = BowDraw ? BowDraw->GetBowLean(State->Player) : 0.0f;
						Picture(*FString::Printf(TEXT("bow_aim_%s"), Look.Value), false);
						Notes.Add(FString::Printf(TEXT("gunrange: bow aimed %s: view pitch %.1f, the archer leans %.1f deg"), Look.Value, Body->GetPitch(), Lean));
						PhaseNumbers.Add(FString::Printf(TEXT("bow_lean_%s"), Look.Value), Lean);
						const bool bUp = FCString::Strcmp(Look.Value, TEXT("up")) == 0;
						if (bUp ? Lean < 15.0f : Lean > -10.0f)
						{
							Fail(FString::Printf(TEXT("gunrange: the bow aimed %s leaned only %.1f deg (it must follow the aim)"), Look.Value, Lean));
						}
					}
				}
				if (At(6.0f))
				{
					const int32 Hits = Fight->GetPawnHitsSeen() - State->BowHitsBefore;
					Notes.Add(FString::Printf(TEXT("gunrange: bow aimed at the nearest target: %d arrows loosed, %d hit a body"), State->BowAimShots, Hits));
					PhaseNumbers.Add(TEXT("bow_aimed_hits"), Hits);
					if (State->BowAimShots >= 2 && Hits == 0)
					{
						Fail(FString::Printf(TEXT("gunrange: %d of %d full-draw arrows at the target in the crosshair hit it"), Hits, State->BowAimShots));
					}
				}
				if (T > 9.5f)
				{
					ShotDone();
					Fight->SetScriptedBowDraw(false);
					Body->SetScriptedAim(false);
					Next(33);
				}
				break;
			}
			case 34:  // -GunRangeOnly=spray. Aim down at the flat ground, clear of the targets along +X.
			{
				Body->SetScriptedAim(true);
				Body->Look(FRotator::NormalizeAxis(90.0f - Body->GetYaw()), -14.0f - Body->GetPitch());
				if (State->StepTime > 2.0f && G->GetHeldRackIndex() == State->SprayGun && PlayerView)
				{
					State->SprayLift = FMath::Max(State->SprayLift, FMath::Abs(PlayerView->kickUp));
					FVector AimWorld;
					if (State->SprayFired < 12 && Fight->ComputeAimPoint(AimWorld) && Fight->Fire())
					{
						State->SprayAim = (AimWorld - B->GetWorldOrigin()) / 100.0;
					}
				}
				if (State->SprayLanded >= 12 || State->StepTime > 9.0f)
				{
					Picture(TEXT("spray_minigun"));
					Body->SetScriptedAim(false);
					Next(35);
				}
				break;
			}
			case 35:  // The camera is down well before the store refills. The gun must still lower over several frames.
			{
				const UWeaponDrawSubsystem* SprayDraw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>();
				if (SprayDraw && PlayerView && PlayerView->refillLeft == 0 && G->GetHeldRackIndex() == State->SprayGun)
				{
					const float Raise = SprayDraw->GetWeaponAim(State->Player);
					if (Raise > 0.01f && Raise < 0.99f && !State->bSawLowering)
					{
						State->bSawLowering = true;
						Picture(TEXT("spray_lowering"));
					}
					if (Raise <= 0.01f)
					{
						State->bBackAtReady = true;
						Next(99);
					}
				}
				break;
			}
			case 33:  // a centroid killed beside you, then lifted with X: only its head piece rides on your back
			{
				const float T = State->StepTime;
				const auto At = [T, Dt](float When) { return T >= When && T - Dt < When; };
				const ASimPawnActor* Me = PlayerActor();
				colony::Sim* WreckSim = const_cast<colony::Sim*>(B->GetSim());
				const colony::ThingView* MeView = B->GetCurrentSnapshot().find(State->Player);
				if (At(Dt) && MeView)
				{
					B->Submit(colony::SpawnThingCommand{"Mech_Centipede", colony::CellPos{FMath::FloorToInt32(MeView->x) + 4, FMath::FloorToInt32(MeView->y), 0}});
				}
				if (State->WreckThing == colony::kNoEntity && T > 0.3f)
				{
					for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
					{
						if (View.def.valid() && B->GetDefs()->get(View.def).defName() == "Mech_Centipede")
						{
							State->WreckThing = View.id;
							break;
						}
					}
				}
				const colony::ThingView* WreckView = State->WreckThing != colony::kNoEntity ? B->GetCurrentSnapshot().find(State->WreckThing) : nullptr;
				if (WreckView && !WreckView->dead && T > 0.6f && T < 3.0f)
				{
					B->Submit(colony::DamagePawnCommand{State->WreckThing, "Bullet", 400.0f, 0});
				}
				const USimAnimalSubsystem* Machines = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
				const ASimAnimalActor* Wreck = Machines && State->WreckThing != colony::kNoEntity ? Machines->FindAnimal(State->WreckThing) : nullptr;
				if (Wreck && T > 3.0f && T < 4.0f)
				{
					const FVector Mid = Wreck->GetActorLocation() + FVector(0.0, 0.0, 80.0);
					ShotLook(Mid + FVector(500.0, 350.0, 300.0), Mid);
				}
				if (At(3.6f))
				{
					if (Wreck)
					{
						Notes.Add(FString::Printf(TEXT("gunrange: wreck lying: %s, %d pieces off"), *Wreck->GetWreckDebug(), Wreck->GetLimbsThrown()));
					}
					Picture(TEXT("wreck_lying"), false);
				}
				if (At(4.2f) && WreckView && WreckSim && WreckSim->things().spawned(State->Player))
				{
					// Beside its middle, then X.
					colony::Position& Pos = WreckSim->things().registry().get<colony::Position>(State->Player);
					Pos.x = WreckView->x - 1.2f;
					Pos.y = WreckView->y;
					B->Submit(colony::CarryPawnCommand{State->Player, State->WreckThing, false});
				}
				if (Me && T > 5.0f && T < 8.4f && WreckView)
				{
					// The wreck stays where it fell once its core is out (sneed 2026-12-10: machines aren't carried any more).
					const FVector Mid = Me->GetActorLocation() + FVector(0.0, 0.0, 80.0);
					ShotLook(Mid + FVector(-350.0, 300.0, 250.0), Mid + FVector(150.0, 0.0, -40.0));
				}
				if (At(7.0f))
				{
					Picture(TEXT("wreck_core_taken"), false);
				}
				if (At(8.2f))
				{
					const colony::ThingView* CarrierNow = B->GetCurrentSnapshot().find(State->Player);
					const bool bCarried = (Wreck && Wreck->IsWreckCarried()) || (CarrierNow && CarrierNow->carryingPawn != colony::kNoEntity);
					const bool bCoreTaken = WreckSim && WreckSim->things().registry().valid(State->WreckThing) &&
						WreckSim->things().registry().all_of<colony::CoreTaken>(State->WreckThing);
					bool bCoreInBag = false;
					if (WreckSim && WreckSim->things().registry().valid(State->Player))
					{
						if (const colony::Gear* Gear = WreckSim->things().registry().try_get<colony::Gear>(State->Player))
						{
							for (const colony::Entity Item : Gear->inventory)
							{
								bCoreInBag |= WreckSim->defs().get(WreckSim->things().registry().get<colony::Thing>(Item).def).defName().rfind("MechCore", 0) == 0;
							}
						}
					}
					const bool bStill = WreckSim && WreckSim->things().spawned(State->WreckThing);
					Notes.Add(FString::Printf(TEXT("gunrange: wreck: centroid %s, dead %d, carried %d, core taken %d, core in bag %d, wreck still lying %d, %d pieces came off"),
						Wreck ? TEXT("drawn") : TEXT("not drawn"), WreckView && WreckView->dead ? 1 : 0, bCarried ? 1 : 0, bCoreTaken ? 1 : 0, bCoreInBag ? 1 : 0,
						bStill ? 1 : 0, Wreck ? Wreck->GetLimbsThrown() : 0));
					if (bCarried)
					{
						Fail(TEXT("gunrange: the dead centroid was lifted onto the back (machines aren't carried now, their core is taken)"));
					}
					else if (!bCoreTaken || !bCoreInBag)
					{
						Fail(TEXT("gunrange: the dead centroid's core did not go into the bag"));
					}
					else if (!bStill)
					{
						Fail(TEXT("gunrange: the dead centroid's wreck went away when its core was taken"));
					}
				}
				if (T > 8.5f)
				{
					ShotDone();
					Next(99);
				}
				break;
			}
			default:
				break;
		}
	};
	Play.Verify = [=, this]()
	{
		if (UGunRangeSubsystem* G = Range())
		{
			PhaseNumbers.Add(TEXT("shots"), G->GetShotsSeen());
			if (const UWeaponDrawSubsystem* Drawn = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>())
			{
				PhaseNumbers.Add(TEXT("reloads"), Drawn->GetReloadsDrawn());
				PhaseNumbers.Add(TEXT("reloads_in_parts"), Drawn->GetReloadsInParts());
				PhaseNumbers.Add(TEXT("reload_sounds"), Drawn->GetReloadSoundsPlayed());
				PhaseNumbers.Add(TEXT("magazines_dropped"), Drawn->GetMagazinesDropped());
				if (Drawn->GetReloadsDrawn() <= 0)
				{
					Fail(TEXT("gunrange: no reload was drawn"));
				}
			}
			for (int32 i = 0; i < G->GetGuns().Num(); ++i)
			{
				Notes.Add(FString::Printf(TEXT("gunrange: %s: %s"), *G->GetGuns()[i].Label, G->HasModel(i) ? TEXT("model") : TEXT("no model (box)")));
			}
			for (const FGunRangeMelee& M : G->GetMelee())
			{
				Notes.Add(FString::Printf(TEXT("gunrange: %s (melee): %s"), *M.Label, G->FindMeleeMesh(M.Def) ? TEXT("model") : TEXT("no model (placeholder)")));
			}
		}
		if (UFightSubsystem* Fight = GetWorld()->GetSubsystem<UFightSubsystem>())
		{
			PhaseNumbers.Add(TEXT("hit_clips"), Fight->GetHitClips());
			PhaseNumbers.Add(TEXT("pawn_hits"), Fight->GetPawnHitsSeen());
			PhaseNumbers.Add(TEXT("hits_on_drawn_body"), Fight->GetSnappedHits());
			PhaseNumbers.Add(TEXT("old_body_decals"), Fight->GetBodyDecals());
		}
		if (UBloodSubsystem* Blood = GetWorld()->GetSubsystem<UBloodSubsystem>())
		{
			Notes.Add(FString::Printf(TEXT("gunrange: blood %s: %d hits, %d drops, %d mist, %d wound marks, %d body stains, %d ground splats, %d painted into skin (%d bodies now)"),
				Blood->IsReady() ? TEXT("assets in") : TEXT("ASSETS MISSING (old simple blood)"), Blood->GetHits(), Blood->GetDropsSpawned(),
				Blood->GetMistSpawned(), Blood->GetWoundMarks(), Blood->GetBodyStainsMade(), Blood->GetSplatsMade(), Blood->GetSkinPaints(), Blood->GetSkinMasks()));
		}
		PhaseNumbers.Add(TEXT("arm_frames_checked"), State->ArmFrames);
		if (State->bMachines)
		{
			// -GunRangeMachines: the machines turn and fight when shot, and are never downed (sneed 2026-11-30).
			PhaseNumbers.Add(TEXT("machines_turned"), State->MachinesTurned);
			// sneed 2026-12-03: sparks by what struck them (no blood), plates thrown as parts go.
			if (UFightSubsystem* MachineFight = GetWorld()->GetSubsystem<UFightSubsystem>())
			{
				PhaseNumbers.Add(TEXT("machine_hits_drawn"), MachineFight->GetMachineHits());
				PhaseNumbers.Add(TEXT("machine_plates_thrown"), MachineFight->GetMachinePlates());
			}
			if (USimSubsystem* MB = Bridge())
			{
				for (const FGunRangeTarget& T : State->Targets)
				{
					if (const colony::ThingView* View = MB->GetCurrentSnapshot().find(T.Thing))
					{
						Notes.Add(FString::Printf(TEXT("gunrange: machine %s: %s, health %.0f%%, shots ready in %d"),
							UTF8_TO_TCHAR(MB->GetDefs()->get(View->def).defName().c_str()), View->dead ? TEXT("destroyed") : View->downed ? TEXT("DOWNED (wrong)") : TEXT("fighting"),
							View->lowestPart * 100.0f, View->shotReadyIn));
						if (View->downed && !View->dead)
						{
							Fail(TEXT("gunrange: a machine was downed (machines are never downed)"));
						}
					}
				}
			}
		}
		Notes.Add(FString::Printf(TEXT("gunrange: largest elbow step during the hold tour %.1f cm"), State->WorstElbowStep));
		if (State->bExpectFixedGrip && State->FixedGripFrames == 0)
		{
			Notes.Add(TEXT("ASTRA CHECK (advisory): gunrange: no settled hands measured on the fixed grips"));
		}
		PhaseNumbers.Add(TEXT("fixed_grip_frames"), State->FixedGripFrames);
		PhaseNumbers.Add(TEXT("fixed_grip_misses"), State->FixedGripMisses);
		Notes.Add(FString::Printf(TEXT("gunrange: worst fixed grip gap %.1f cm in %d hands"), State->FixedGripWorst, State->FixedGripFrames));
		if (State->FixedGripMisses * 100 > State->FixedGripFrames)
		{
			Notes.Add(TEXT("ASTRA CHECK (advisory): gunrange: more than 1% of settled palms off a fixed grip"));
		}
		if (State->bOnlySpray)
		{
			PhaseNumbers.Add(TEXT("spray_fired"), State->SprayFired);
			PhaseNumbers.Add(TEXT("spray_landed"), State->SprayLanded);
			PhaseNumbers.Add(TEXT("spray_near"), State->SprayNear);
			if (!State->bSawLowering || !State->bBackAtReady)
			{
				Fail(TEXT("gunrange: the minigun skipped lowering or never returned to ready after refill"));
			}
			Notes.Add(FString::Printf(TEXT("gunrange: spray %d fired, %d landed, %d near aim, worst %.3f m, kick %.2f deg"),
				State->SprayFired, State->SprayLanded, State->SprayNear, State->SprayWorst, State->SprayLift));
			if (State->SprayFired != 12 || State->SprayLanded != 12 || State->SprayNear < 11 || State->SprayLift > 0.001f || State->SprayWorst < 0.001)
			{
				Fail(TEXT("gunrange: minigun spray missing, collapsed or off the crosshair"));
			}
		}
		PhaseNumbers.Add(TEXT("arm_limit_fails"), State->ArmFails);
		PhaseNumbers.Add(TEXT("arm_hand_short"), State->ArmShort);
		PhaseNumbers.Add(TEXT("arm_gun_frames"), State->ClipFrames);
		PhaseNumbers.Add(TEXT("arm_in_gun"), State->ClipBad);
		Notes.Add(FString::Printf(TEXT("gunrange: arms against the gun on %d hand-frames: %d with an arm over 2.5 cm in, worst %.1f cm (the natural elbow would have gone %.1f cm in)"),
			State->ClipFrames, State->ClipBad, State->ClipWorst, State->ClipNaturalWorst));
		{
			TArray<FString> Keys;
			State->ClipWorstBy.GetKeys(Keys);
			Keys.Sort();
			FString Line;
			for (const FString& K : Keys)
			{
				const int32* BadFrames = State->ClipBadBy.Find(K);
				Line += FString::Printf(TEXT("%s%s %.1f (%d)"), Line.IsEmpty() ? TEXT("") : TEXT(", "), *K, State->ClipWorstBy[K], BadFrames ? *BadFrames : 0);
			}
			Notes.Add(FString::Printf(TEXT("gunrange: worst arm-in-gun per gun (cm, and the hand-frames over 2.5): %s"), *Line));
			FString ShortLine;
			for (const TPair<FString, int32>& Pair : State->ShortBy)
			{
				ShortLine += FString::Printf(TEXT("%s%s %d"), ShortLine.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value);
			}
			Notes.Add(FString::Printf(TEXT("gunrange: hand-frames off the grip per gun: %s"), *ShortLine));
		}
		// The whole tour holds every gun in third person: no frame measured means the drawn gun or the solve was never read.
		if (State->ArmFrames > 0 && State->ClipFrames == 0 && !State->bOnlyBows && !State->bOnlyHit && !State->bOnlyPila && !State->bOnlyWreck)
		{
			Fail(TEXT("gunrange: no hand-frame was measured against the gun it holds"));
		}
		// A few frames at a switch or a blend are allowed (under 2%); more is a hold whose arm goes through the gun.
		if (State->ClipFrames > 0 && State->ClipBad * 50 > State->ClipFrames)
		{
			Fail(FString::Printf(TEXT("gunrange: %d of %d hand-frames with an arm through the gun (see the ARM IN GUN notes)"), State->ClipBad, State->ClipFrames));
		}
		Notes.Add(FString::Printf(TEXT("gunrange: arms checked on %d hand-frames: %d outside human limits, %d off the grip; worst twist %.0f, wrist %.0f, elbow %.0f deg, out of reach %.1f cm, drawn off the goal %.1f cm"),
			State->ArmFrames, State->ArmFails, State->ArmShort, State->ArmWorstTwist, State->ArmWorstWrist, State->ArmWorstElbow, State->ArmWorstShort, State->ArmWorstGap));
		// A few frames off at a switch or a clip's blend are allowed (under 1%); more is a hold that doesn't fit the body.
		if (State->ArmFrames > 0 && State->ArmShort * 100 > State->ArmFrames)
		{
			Fail(FString::Printf(TEXT("gunrange: %d of %d hand-frames with a hand off its grip (see the HAND OFF ITS GRIP notes)"), State->ArmShort, State->ArmFrames));
		}
		if (State->ArmFrames > 0 && State->ArmFails > 0)
		{
			Fail(FString::Printf(TEXT("gunrange: %d hand-frames with an arm outside human joint limits (see the ARM OUT OF RANGE notes)"), State->ArmFails));
		}
		Notes.Add(FString::Printf(TEXT("gunrange: %d targets ran, %d sprinted, %d charged you, %d punches thrown at you, %d lock-on flicks"), State->Fled, State->Sprinted, State->Charged, State->FistSwings, Prot() ? Prot()->GetFlicksSent() : 0));
		if (const UFightSubsystem* Marks = GetWorld()->GetSubsystem<UFightSubsystem>())
		{
			Notes.Add(FString::Printf(TEXT("gunrange: %d guards set unaware, %d alert events, %d alert marks drawn"), State->GuardsSet, Marks->GetAlertEventsSeen(), Marks->GetAlertMarksDrawn()));
		}
		if (UKillFeedSubsystem* Feed = GetWorld()->GetSubsystem<UKillFeedSubsystem>())
		{
			PhaseNumbers.Add(TEXT("killfeed_lines"), Feed->GetLinesShown());
			PhaseNumbers.Add(TEXT("killfeed_mine"), Feed->GetPersonalKills());
			PhaseNumbers.Add(TEXT("killfeed_frames"), Feed->GetFramesDrawn());
		}
		if (USoundSubsystem* S = GetWorld()->GetSubsystem<USoundSubsystem>())
		{
			PhaseNumbers.Add(TEXT("voice_femhit"), S->GetPlayCount(TEXT("Voice_FemHit")));
			PhaseNumbers.Add(TEXT("voice_femscream"), S->GetPlayCount(TEXT("Voice_FemScream")));
			PhaseNumbers.Add(TEXT("voices_cut"), S->GetVoicesCut());
			PhaseNumbers.Add(TEXT("voices_skipped"), S->GetVoicesSkipped());
			// sneed 2026-11-22: "there's still no gun sounds". Every shot must be heard, and from a recording.
			const int32 ShotsHeard = S->GetVoicedWithPrefix(TEXT("Shot_"), false);
			const int32 ShotsRecorded = S->GetVoicedWithPrefix(TEXT("Shot_"), true);
			const int32 Fired = GetWorld()->GetSubsystem<UFightSubsystem>() ? GetWorld()->GetSubsystem<UFightSubsystem>()->GetShotsSeen() : 0;
			PhaseNumbers.Add(TEXT("shots_fired"), Fired);
			PhaseNumbers.Add(TEXT("shots_heard"), ShotsHeard);
			PhaseNumbers.Add(TEXT("shots_heard_recorded"), ShotsRecorded);
			Notes.Add(FString::Printf(TEXT("gunrange: %d shots fired, %d gunshot sounds started on a voice, %d of them recordings (%d cues have files)"),
				Fired, ShotsHeard, ShotsRecorded, S->GetCuesWithFiles()));
			// A thrown pila is no gunshot (its sound is Throw_Pila).
			const int32 Thrown = GetWorld()->GetSubsystem<UFightSubsystem>() ? GetWorld()->GetSubsystem<UFightSubsystem>()->GetPilasFromHand() : 0;
			if (bScript && Fired > Thrown && ShotsRecorded == 0)
			{
				Fail(FString::Printf(TEXT("gunrange: %d shots fired but no gunshot recording was played"), Fired));
			}
		}
		if (const UFightSubsystem* Casings = GetWorld()->GetSubsystem<UFightSubsystem>())
		{
			PhaseNumbers.Add(TEXT("casings"), Casings->GetCasingsEjected());
			PhaseNumbers.Add(TEXT("severed_pushed"), Casings->GetSeveredPiecesPushed());
			if (bScript && Casings->GetShotsSeen() > Casings->GetArrowsFromBow() + Casings->GetPilasFromHand() && Casings->GetCasingsEjected() == 0)  // bows and pilas throw no case
			{
				Fail(TEXT("gunrange: shots fired but no spent case was thrown out"));
			}
		}
		if (const UWeaponDrawSubsystem* Draw = GetWorld()->GetSubsystem<UWeaponDrawSubsystem>())
		{
			Notes.Add(FString::Printf(TEXT("gunrange: a long gun slid forward at most %.0f cm to keep its stock out of the head and in the shoulder"), Draw->GetStockSlideCm()));
			Notes.Add(FString::Printf(TEXT("gunrange: weapon float fixes %d (each lets the hands go for 0.6 s, the old two-handed hold)"), Draw->GetFloatFixes()));
			Notes.Add(FString::Printf(TEXT("gunrange: a long gun at the low ready slid back at most %.0f cm to bring its grip within a bent arm's reach"), Draw->GetReadySlideCm()));
			Notes.Add(FString::Printf(TEXT("gunrange: a short gun at the low ready slid forward at most %.0f cm to keep the grip hand out of the chest"), Draw->GetReadyForwardCm()));
			Notes.Add(FString::Printf(TEXT("gunrange: support hands seated onto the gun's model in %d frames, moved at most %.0f cm"), Draw->GetOffSeatFrames(), Draw->GetOffSeatCm()));
			Notes.Add(FString::Printf(TEXT("gunrange: you were healed whole %d times to stay on your feet"), State->Heals));
		}
	};
	Phases.Add(MoveTemp(Play));
}
