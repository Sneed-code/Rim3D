// Smoke test `spells` (docs/design/abilities.md; sneed 2026-12-24): the main character on a flat map is given Fireball and
// Thunderbolt by the developer's ticks, swells a ball of fire to its full size, lobs it, and calls lightning down on another
// spot. Seen: the fire in the hand and in the air, the burst and what burns after it, the arcs before the bolt, and the bolt.
// Then Cone of cold: two people and a stack of crates stand downwind of it. Seen: the wind worked out live, ice on the people and on what stands
// there, bodies held stiff; one is struck and its ice comes apart, the other thaws by itself, and neither body jumps on the way.
// Then the four of 2026-12-26: a knell knocks somebody away, a frostbolt shuts them in ice, a starless maw opens and closes, and a blink puts the
// main character somewhere else at once, with the body that is drawn there in the same frame and no other jump.
// Last a void rift (docs/design/void-rift.md) opens by the developer menu's event in front of them, and something climbs out of it. Seen: its miasma
// worked out live, the hands on the edge, and a body that comes up and stands without a jump.
// Each phase waits for what must have happened, never for a number of frames.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "AnimalActor.h"
#include "AnimalSubsystem.h"
#include "ArcaneFxSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "FrostSubsystem.h"
#include "GravitySubsystem.h"
#include "MeteorSubsystem.h"
#include "LevitateSubsystem.h"
#include "LightningBoltSubsystem.h"
#include "MartialSubsystem.h"
#include "PawnActor.h"
#include "BlizzardSubsystem.h"
#include "WaveSubsystem.h"
#include "RootsSubsystem.h"
#include "ProtagonistPawn.h"
#include "RiftFxSubsystem.h"
#include "PortalSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SpellGasSubsystem.h"
#include "SpellSightSubsystem.h"
#include "SpellSubsystem.h"
#include "TimeStopSubsystem.h"
#include "SurgeSubsystem.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Commands.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Map.h"
#include "ColonySim/PortalWay.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <vector>

namespace
{
	const FVector SpellsSmokeOrigin(-2150000.0, 0.0, 0.0);

	struct FSpellsSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		FVector Fire = FVector::ZeroVector;  // metres
		FVector Bolt = FVector::ZeroVector;
		int32 BurstsBefore = 0;
		int32 BoltsBefore = 0;
		int32 FramesBefore = 0;
		bool bPutOut = false;

		// Cone of cold: [0] is struck, [1] is left to thaw.
		colony::Entity Cold[2] = {colony::kNoEntity, colony::kNoEntity};
		FVector2D ColdAt[2] = {FVector2D::ZeroVector, FVector2D::ZeroVector};
		FVector LastHead[2] = {FVector::ZeroVector, FVector::ZeroVector};
		bool bHaveHead[2] = {false, false};
		float LastFrame = 0.0f;       // seconds of the frame before: a pose seen now was made with its length
		float WorstJump = 0.0f;       // cm of a head in one frame, past what a running body does in that time
		float WorstStiffDrift = 0.0f; // cm of a head while the body is shut in ice
		bool bWasStiff[2] = {false, false};
		FFrostStats FrostBefore;
		int32 ColdBefore = 0;
		bool bStruck = false;

		// The four of 2026-12-26.
		FArcaneStats ArcaneBefore;
		FTimeStopStats StopBefore;
		TMap<colony::Entity, FVector2D> StoodAt;  // where everybody was as time stopped
		float StirredMost = 0.0f;                 // metres anybody but the caster got from there meanwhile
		colony::Entity Target = colony::kNoEntity;
		FVector2D TargetAt = FVector2D::ZeroVector;
		FVector2D BlinkFrom = FVector2D::ZeroVector;
		int32 MawBefore = 0;
		int32 FrozenSeen = 0;

		// The rift: the first that climbs out, and how its drawn body went.
		int32 RiftFramesBefore = 0;
		colony::Entity Climber = colony::kNoEntity;
		FVector ClimberAt = FVector::ZeroVector;
		int64 ClimberStep = -1;
		int64 ClimberSpan = 0;      // the sim's steps between the last two looks at it
		float ClimberFrom = 0.0f;   // cm over the edge of the hole where it was first and last seen
		float ClimberTo = 0.0f;
		float ClimberJump = 0.0f;   // cm in one step of the sim, at worst
		bool bClimberOut = false;
		float Behind = 0.0f;  // metres between the drawn body and the sim's after the blink, at worst
		bool bAway = false;

		// Chain lightning and flight (2026-12-27).
		FLightningBoltStats ChainBefore;
		// The psychic scream (2026-12-27).
		FArcaneStats ScreamBefore;
		colony::Entity Afraid[3] = {colony::kNoEntity, colony::kNoEntity, colony::kNoEntity};
		int32 MostAfraid = 0;
		int32 MostCower = 0;
		FLevitateStats FloatBefore;
		colony::Entity Struck[3] = {colony::kNoEntity, colony::kNoEntity, colony::kNoEntity};
		FVector2D RoseFrom = FVector2D::ZeroVector;
		float FloatBehind = 0.0f;  // metres between the drawn feet and the sim's in the air, at worst
		bool bWasAloft = false;
		bool bTouchedDown = false;

		// The singularity (2026-12-27).
		FGravityStats WellBefore;
		FVector WellAt = FVector::ZeroVector;
		int32 MostFlying = 0;

		// Shockwave, blast wave and dragon's breath (2026-12-28).
		FSurgeStats SurgeBefore;
		FMartialStats MartialBefore;
		int32 MartialSeen = 0;
		colony::Entity Blown = colony::kNoEntity;
		FVector2D BlownFrom = FVector2D::ZeroVector;
		float BlownFar = 0.0f;  // metres it was thrown, at most
		// Entangling roots (2026-12-28).
		FRootsStats RootsBefore;
		FBlizzardStats BlizzardBefore;
		FFrostStats FrostFeetBefore;
		FArcaneStats GloomBefore;
		FVector2D FeetAt = FVector2D::ZeroVector;
		FWaveStats WaveBefore;
		colony::Entity Held = colony::kNoEntity;
		FVector2D HeldAt = FVector2D::ZeroVector;
		float HeldMoved = 0.0f;  // metres it was drawn away from where they caught it, at worst
		// The meteor (2026-12-28).
		FMeteorStats MeteorBefore;
		// The dimensional door (2026-12-30): a man of the colony goes through it.
		FPortalStats DoorBefore;
		colony::Entity Walker = colony::kNoEntity;
		bool bDoorSent = false;
		bool bDoorCast = false;
		int64 DoorWaitFrom = 0;
	};

	/** The head of the body that is drawn. */
	bool SpellsSmokeHead(const ASimPawnActor& Pawn, FVector& Out)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes;
		Pawn.GetComponents(Meshes);
		for (const USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh && Mesh->IsVisible() && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
			{
				Out = Mesh->GetSocketLocation(TEXT("head"));
				return true;
			}
		}
		return false;
	}

	/** Whoever a spell is cast at stands still until it reaches them: a raider steps out of the way of one they see coming. */
	void SpellSmokeHold(const USimSubsystem* Source, colony::Entity Whom, int32 Steps = 36)
	{
		colony::Sim* Sim = Source ? const_cast<colony::Sim*>(Source->GetSim()) : nullptr;
		if (Sim && Whom != colony::kNoEntity && Sim->things().exists(Whom))
		{
			Sim->things().registry().emplace_or_replace<colony::Stunned>(Whom, colony::Stunned{Steps});
		}
	}
}

void USmokeTestSubsystem::BuildSpellsPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FSpellsSmokeState> State = MakeShared<FSpellsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Spells = [this]() { return GetWorld()->GetSubsystem<USpellSubsystem>(); };
	const auto Lightning = [this]() { return GetWorld()->GetSubsystem<ULightningBoltSubsystem>(); };
	const auto Gas = [this]() { return GetWorld()->GetSubsystem<USpellGasSubsystem>(); };
	const auto Frost = [this]() { return GetWorld()->GetSubsystem<UFrostSubsystem>(); };
	const auto Arcane = [this]() { return GetWorld()->GetSubsystem<UArcaneFxSubsystem>(); };

	FPhase Setup;
	Setup.Name = TEXT("spells_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !P || !Spells() || !Lightning() || !Gas() || !Frost() || !Arcane())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem, USpellSubsystem, ULightningBoltSubsystem, USpellGasSubsystem, UFrostSubsystem or UArcaneFxSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(18.3f, ECVF_SetByCode);  // dusk: the fire and the lightning light the ground
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(SpellsSmokeOrigin);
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
		const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("the protagonist is not in the snapshot"));
			return;
		}
		State->Fire = FVector(Me->x + 15.0, Me->y, Me->z);
		State->Bolt = FVector(Me->x + 14.0, Me->y + 5.0, Me->z);
		for (const char* Key : {"ability:Fireball", "ability:Thunderbolt", "ability:ConeOfCold", "ability:Knell", "ability:Frostbolt", "ability:StarlessMaw", "ability:Twister", "ability:Blink", "ability:ChainLightning", "ability:Flight", "ability:Singularity", "ability:TimeStop", "ability:Shockwave", "ability:BlastWave", "ability:DragonsBreath", "ability:EntanglingRoots", "ability:Meteor", "ability:PsychicScream", "ability:DimensionalDoor", "ability:Blizzard", "ability:Shadowbolt", "ability:FrostNova", "ability:CrushingWave"})
		{
			colony::AbilityCommand Tick;
			Tick.action = colony::AbilityAction::Grant;
			Tick.pawn = State->Me;
			Tick.key = Key;
			B->Submit(Tick);
		}
		colony::AbilityCommand Free;
		Free.action = colony::AbilityAction::Options;
		Free.x = 1.0f;
		Free.y = 1.0f;
		B->Submit(Free);
		B->StepOnce();
	};
	Setup.Verify = [=, this]()
	{
		const colony::AbilitySystem& Abilities = Bridge()->GetSim()->abilities();
		if (!Abilities.knows(State->Me, "Fireball") || !Abilities.knows(State->Me, "Thunderbolt") || !Abilities.knows(State->Me, "ConeOfCold"))
		{
			Fail(TEXT("spells_setup: the developer's ticks did not give all three spells"));
		}
		if (!Lightning()->IsReady())
		{
			Fail(TEXT("spells_setup: the bolt's material is missing (art step spell-art)"));
		}
		if (!Gas()->IsReady())
		{
			Fail(TEXT("spells_setup: the simulated fire is missing (art step spell-art, assets/spells/*.gas)"));
		}
	};
	Phases.Add(MoveTemp(Setup));

	FPhase Swell;
	Swell.Name = TEXT("spells_fire_hand");
	Swell.WarmupSeconds = 0.1f;
	Swell.MeasureSeconds = 0.2f;
	Swell.ScreenshotAt = 0.0f;
	Swell.Setup = [=, this]()
	{
		State->BurstsBefore = Spells()->GetStats().Bursts;
		Spells()->CastForTest(8, State->Fire);
	};
	// Full, or already away if the machine hangs that long.
	Swell.Ready = [=]() { return Spells()->GetStats().HighestPower > 0.95f || Spells()->GetStats().Bursts > State->BurstsBefore; };
	Swell.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("castFrames"), Spells()->GetStats().CastFrames);
		PhaseNumbers.Add(TEXT("guideFrames"), Spells()->GetStats().GuideFrames);
		if (Spells()->GetStats().CastFrames == 0)
		{
			Fail(TEXT("spells_fire_hand: no fire was drawn in the hand"));
		}
	};
	Phases.Add(MoveTemp(Swell));

	FPhase Burst;
	Burst.Name = TEXT("spells_fire_burst");
	Burst.WarmupSeconds = 0.1f;
	Burst.MeasureSeconds = 2.0f;
	Burst.ScreenshotAt = 0.05f;
	Burst.Setup = [=]() { Spells()->ReleaseForTest(); };
	Burst.Ready = [=]() { return Spells()->GetStats().Bursts > State->BurstsBefore; };
	Burst.Verify = [=, this]()
	{
		const FSpellStats& Stats = Spells()->GetStats();
		const int32 Burning = static_cast<int32>(Bridge()->GetCurrentSnapshot().fires.size());
		PhaseNumbers.Add(TEXT("ballFrames"), Stats.BallFrames);
		PhaseNumbers.Add(TEXT("fires"), Burning);
		if (Stats.Bursts == State->BurstsBefore)
		{
			Fail(TEXT("spells_fire_burst: the ball never went off"));
		}
		const FSpellGasStats& Fire = Gas()->GetStats();
		PhaseNumbers.Add(TEXT("gasFlightFrames"), Fire.FlightFrames);
		PhaseNumbers.Add(TEXT("gasBurstFrames"), Fire.BurstFrames);
		PhaseNumbers.Add(TEXT("cinders"), Fire.Cinders);
		PhaseNumbers.Add(TEXT("liveFrames"), Fire.LiveFrames);
		PhaseNumbers.Add(TEXT("liveSteps"), Fire.LiveSteps);
		PhaseNumbers.Add(TEXT("liveSolids"), Fire.LiveSolids);
		if (Fire.LiveBursts == 0 || Fire.LiveSteps == 0 || Fire.LiveFrames == 0)
		{
			Fail(TEXT("spells_fire_burst: the burst was played, not worked out live (Plugins/LiveGas, M_SpellLive)"));
		}
		if (Fire.Bursts == 0 || Fire.BurstFrames == 0)
		{
			Fail(TEXT("spells_fire_burst: the burst of simulated fire was not drawn"));
		}
		else if (Fire.Cinders == 0)
		{
			Fail(TEXT("spells_fire_burst: no cinders flew"));
		}
	};
	Phases.Add(MoveTemp(Burst));

	FPhase Bolt;
	Bolt.Name = TEXT("spells_bolt");
	Bolt.WarmupSeconds = 0.1f;
	Bolt.MeasureSeconds = 1.5f;
	Bolt.ScreenshotAt = 0.0f;
	Bolt.Setup = [=]()
	{
		State->BoltsBefore = Lightning()->GetStats().Bolts;
		Spells()->CastForTest(9, State->Bolt);
	};
	Bolt.Ready = [=]() { return Lightning()->GetStats().Bolts > State->BoltsBefore; };
	Bolt.Verify = [=, this]()
	{
		const FLightningBoltStats& Stats = Lightning()->GetStats();
		PhaseNumbers.Add(TEXT("bolts"), Stats.Bolts);
		PhaseNumbers.Add(TEXT("litFrames"), Stats.LitFrames);
		PhaseNumbers.Add(TEXT("arcFrames"), Stats.ArcFrames);
		PhaseNumbers.Add(TEXT("feelers"), Stats.Feelers);
		if (Stats.Bolts == State->BoltsBefore)
		{
			Fail(TEXT("spells_bolt: the lightning never came down"));
		}
		else if (Stats.LitFrames == 0)
		{
			Fail(TEXT("spells_bolt: the channel was never lit"));
		}
		else if (Stats.Feelers == 0)
		{
			Fail(TEXT("spells_bolt: the cloud never flickered before the strike"));
		}
		if (Spells()->GetStats().BodyFrames == 0)
		{
			Fail(TEXT("spells_bolt: the body never moved for a cast"));
		}
	};
	Phases.Add(MoveTemp(Bolt));

	// Put out in the middle of it: the body lets go by itself, and nothing of the cast is left on it.
	FPhase Broken;
	Broken.Name = TEXT("spells_put_out");
	Broken.WarmupSeconds = 0.1f;
	Broken.MeasureSeconds = 0.2f;
	Broken.Setup = [=]()
	{
		Spells()->CastForTest(8, State->Fire);
		State->bPutOut = false;
		State->FramesBefore = Spells()->GetStats().BodyFrames;
	};
	Broken.Ready = [=]()
	{
		if (!State->bPutOut)
		{
			if (Spells()->IsBodyCasting(State->Me) && Spells()->GetStats().BodyFrames > State->FramesBefore + 10)
			{
				Spells()->PutOutForTest();
				State->bPutOut = true;
			}
			return false;
		}
		return !Spells()->IsBodyCasting(State->Me);
	};
	Broken.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("mostHandSpeed"), Spells()->GetStats().MostSwing);
		if (!State->bPutOut || Spells()->IsBodyCasting(State->Me))
		{
			Fail(TEXT("spells_put_out: the body never came back from a cast that was put out"));
		}
	};
	Phases.Add(MoveTemp(Broken));

	const auto WatchCold = [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const ASimPawnActor* Pawn = Pawns && State->Cold[Index] != colony::kNoEntity ? Pawns->FindPawn(State->Cold[Index]) : nullptr;
			FVector Head;
			if (!Pawn || !SpellsSmokeHead(*Pawn, Head))
			{
				State->bHaveHead[Index] = false;
				continue;
			}
			const bool bNowStiff = Frost()->IsStiff(State->Cold[Index]);
			if (State->bHaveHead[Index])
			{
				const float Moved = static_cast<float>(FVector::Distance(Head, State->LastHead[Index]));
				State->WorstJump = FMath::Max(State->WorstJump, Moved - 700.0f * FMath::Max(GetWorld()->GetDeltaSeconds(), State->LastFrame));
				if (bNowStiff && State->bWasStiff[Index])
				{
					State->WorstStiffDrift = FMath::Max(State->WorstStiffDrift, Moved);
				}
			}
			State->LastHead[Index] = Head;
			State->bHaveHead[Index] = true;
			State->bWasStiff[Index] = bNowStiff;
		}
		State->LastFrame = GetWorld()->GetDeltaSeconds();
	};
	const auto ColdBodies = [=, this](const TCHAR* Phase)
	{
		PhaseNumbers.Add(TEXT("worstHeadJumpCm"), State->WorstJump);
		PhaseNumbers.Add(TEXT("worstStiffDriftCm"), State->WorstStiffDrift);
		if (State->WorstJump > 6.0f)
		{
			Fail(FString::Printf(TEXT("%s: a body jumped %.1f cm in a frame"), Phase, State->WorstJump));
		}
		if (State->WorstStiffDrift > 1.0f)
		{
			Fail(FString::Printf(TEXT("%s: a body shut in ice moved %.1f cm"), Phase, State->WorstStiffDrift));
		}
	};

	FPhase Stand;
	Stand.Name = TEXT("spells_cold_ready");
	Stand.WarmupSeconds = 1.0f;
	Stand.MeasureSeconds = 0.2f;
	Stand.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("spells_cold_ready: the protagonist is gone"));
			return;
		}
		// Behind the caster, away from what the fire left.
		const int32 X = FMath::FloorToInt(Me->x);
		const int32 Y = FMath::FloorToInt(Me->y);
		const colony::CellPos At[2] = {colony::CellPos{X - 3, Y, Me->level}, colony::CellPos{X - 4, Y + 1, Me->level}};
		for (int32 Index = 0; Index < 2; ++Index)
		{
			State->ColdAt[Index] = FVector2D(At[Index].x + 0.5, At[Index].y + 0.5);
			Bridge()->Submit(colony::SpawnThingCommand{"Human", At[Index], 1});
		}
		Bridge()->Submit(colony::SpawnThingCommand{"StreetCratesMarket", colony::CellPos{X - 6, Y - 1, Me->level}, 1});
		Bridge()->StepOnce();
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && View.id != State->Cold[1 - Index] && State->Cold[Index] == colony::kNoEntity &&
					FVector2D::Distance(State->ColdAt[Index], FVector2D(View.x, View.y)) < 0.6)
				{
					State->Cold[Index] = View.id;
					Bridge()->Submit(colony::DraftCommand{View.id, true});  // they stay where they are
				}
			}
		}
	};
	// Ice is made on the skin one sees: their bodies have to be there before the wind comes.
	Stand.Ready = [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		for (const colony::Entity One : State->Cold)
		{
			const ASimPawnActor* Pawn = Pawns && One != colony::kNoEntity ? Pawns->FindPawn(One) : nullptr;
			FVector Head;
			if (!Pawn || !SpellsSmokeHead(*Pawn, Head))
			{
				return false;
			}
		}
		return true;
	};
	Stand.Verify = [=, this]()
	{
		if (State->Cold[0] == colony::kNoEntity || State->Cold[1] == colony::kNoEntity)
		{
			Fail(TEXT("spells_cold_ready: the two people were not made"));
		}
	};
	Phases.Add(MoveTemp(Stand));

	FPhase Cold;
	Cold.Name = TEXT("spells_cold_blast");
	Cold.WarmupSeconds = 0.1f;
	Cold.MeasureSeconds = 1.6f;  // the blast, and the ice closing after it
	Cold.ScreenshotAt = 0.15f;
	Cold.Setup = [=]()
	{
		State->FrostBefore = Frost()->GetStats();
		State->ColdBefore = Gas()->GetStats().ColdFrames;
		// They look away: who sees the wind coming jumps aside.
		entt::registry& Reg = const_cast<colony::Sim*>(Bridge()->GetSim())->things().registry();
		for (const colony::Entity One : State->Cold)
		{
			if (colony::Posture* Stance = Reg.valid(One) ? Reg.try_get<colony::Posture>(One) : nullptr)
			{
				Stance->facingX = -1.0f;
				Stance->facingY = 0.0f;
			}
		}
		const colony::ThingView* Whom = Bridge()->GetCurrentSnapshot().find(State->Cold[0]);
		const FVector At = Whom ? FVector(Whom->x, Whom->y, Whom->z + 1.1) : FVector(State->ColdAt[0].X, State->ColdAt[0].Y, 1.1);
		Spells()->CastForTest(7, At);
	};
	Cold.Ready = [=]() { return Frost()->GetStats().Blasts > State->FrostBefore.Blasts; };
	Cold.OnFrame = WatchCold;
	Cold.Verify = [=, this]()
	{
		const FFrostStats& Ice = Frost()->GetStats();
		PhaseNumbers.Add(TEXT("coldFrames"), Gas()->GetStats().ColdFrames - State->ColdBefore);
		PhaseNumbers.Add(TEXT("bodiesIced"), Ice.BodiesIced - State->FrostBefore.BodiesIced);
		PhaseNumbers.Add(TEXT("worldIce"), Ice.WorldIce - State->FrostBefore.WorldIce);
		PhaseNumbers.Add(TEXT("mostBits"), Ice.MostBits);
		PhaseNumbers.Add(TEXT("mostTriangles"), Ice.MostTriangles);
		PhaseNumbers.Add(TEXT("worstMakeMs"), Ice.WorstMakeMs);
		PhaseNumbers.Add(TEXT("worstShowMs"), Ice.WorstShowMs);
		PhaseNumbers.Add(TEXT("worstFrostFrameMs"), Ice.WorstFrameMs);
		if (Ice.Blasts == State->FrostBefore.Blasts)
		{
			Fail(TEXT("spells_cold_blast: the icy wind never came"));
		}
		else if (Gas()->GetStats().ColdFrames == State->ColdBefore)
		{
			Fail(TEXT("spells_cold_blast: the wind was not worked out and drawn live (Plugins/LiveGas, M_SpellCold)"));
		}
		if (Bridge()->GetCurrentSnapshot().frozen.empty())
		{
			Fail(TEXT("spells_cold_blast: nobody was shut in ice"));
		}
		ColdBodies(TEXT("spells_cold_blast"));
	};
	Phases.Add(MoveTemp(Cold));

	FPhase Shatter;
	Shatter.Name = TEXT("spells_cold_break");
	Shatter.WarmupSeconds = 0.1f;
	Shatter.MeasureSeconds = 1.0f;
	Shatter.ScreenshotAt = 0.1f;
	Shatter.Setup = [=]() { State->bStruck = false; };
	// The ice is made on another thread: one is struck once everybody the wind shut in wears it. That may be one of the two: the other
	// was missed by it, or thawed while the PC stood still.
	Shatter.Ready = [=]()
	{
		colony::Entity Wears = colony::kNoEntity;
		bool bWaits = false;
		for (const colony::Entity One : State->Cold)
		{
			const std::vector<colony::FrozenView>& Held = Bridge()->GetCurrentSnapshot().frozen;
			const bool bHeld = std::any_of(Held.begin(), Held.end(), [One](const colony::FrozenView& View) { return View.thing == One; });
			const bool bIce = bHeld && Frost()->HasIce(One);
			Wears = bIce && Wears == colony::kNoEntity ? One : Wears;
			bWaits |= bHeld && !bIce;
		}
		if (!State->bStruck && !bWaits && Wears != colony::kNoEntity)
		{
			colony::DamagePawnCommand Blow;
			Blow.pawn = Wears;
			Blow.damageType = "Blunt";
			Blow.amount = 4.0f;
			Bridge()->Submit(Blow);
			State->bStruck = true;
		}
		return State->bStruck && Frost()->GetStats().Pieces > State->FrostBefore.Pieces;
	};
	Shatter.OnFrame = WatchCold;
	Shatter.Verify = [=, this]()
	{
		const FFrostStats& Ice = Frost()->GetStats();
		PhaseNumbers.Add(TEXT("pieces"), Ice.Pieces - State->FrostBefore.Pieces);
		PhaseNumbers.Add(TEXT("worldIce"), Ice.WorldIce - State->FrostBefore.WorldIce);
		PhaseNumbers.Add(TEXT("stiffFrames"), Ice.StiffFrames);
		if (!State->bStruck)
		{
			Fail(TEXT("spells_cold_break: no real ice closed round either of the two bodies (M_SpellIce, art step spell-art)"));
		}
		else if (Ice.Pieces == State->FrostBefore.Pieces)
		{
			Fail(TEXT("spells_cold_break: the ice never came apart when the body was struck"));
		}
		if (Ice.WorldIce == State->FrostBefore.WorldIce)
		{
			Fail(TEXT("spells_cold_break: no ice grew on the ground and the crates"));
		}
		if (Ice.StiffFrames == State->FrostBefore.StiffFrames)
		{
			Fail(TEXT("spells_cold_break: no body was held stiff"));
		}
		ColdBodies(TEXT("spells_cold_break"));
	};
	Phases.Add(MoveTemp(Shatter));

	FPhase Thaw;
	Thaw.Name = TEXT("spells_cold_thaw");
	Thaw.WarmupSeconds = 0.1f;
	Thaw.MeasureSeconds = 1.0f;
	Thaw.Ready = [=]() { return Bridge()->GetCurrentSnapshot().frozen.empty() && !Frost()->IsStiff(State->Cold[1]); };
	Thaw.OnFrame = WatchCold;
	Thaw.Verify = [=, this]()
	{
		if (!Bridge()->GetCurrentSnapshot().frozen.empty() || Frost()->IsStiff(State->Cold[1]))
		{
			Fail(TEXT("spells_cold_thaw: the ice never let go"));
		}
		ColdBodies(TEXT("spells_cold_thaw"));
	};
	Phases.Add(MoveTemp(Thaw));

	FPhase Knell;
	Knell.Name = TEXT("spells_knell");
	Knell.WarmupSeconds = 0.1f;
	Knell.MeasureSeconds = 0.6f;
	Knell.ScreenshotAt = 0.05f;
	Knell.Setup = [=, this]()
	{
		State->ArcaneBefore = Arcane()->GetStats();
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("spells_knell: the protagonist is gone"));
			return;
		}
		// To the side, clear of what the other spells left.
		const colony::CellPos At{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y) - 8, Me->level};
		State->TargetAt = FVector2D(At.x + 0.5, At.y + 0.5);
		Bridge()->Submit(colony::SpawnThingCommand{"Human", At, 1});
		Bridge()->StepOnce();
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && FVector2D::Distance(State->TargetAt, FVector2D(View.x, View.y)) < 0.6)
			{
				State->Target = View.id;
			}
		}
		Spells()->CastForTest(10, FVector(State->TargetAt.X, State->TargetAt.Y, Me->z + 1.1));
		// All three for one: each has to find them where the last one threw them.
		for (int32 I = 0; I < 3; ++I)
		{
			Spells()->MarkForTest(State->Target);
		}
	};
	Knell.Ready = [=]() { return Arcane()->GetStats().Pulses >= State->ArcaneBefore.Pulses + 3; };
	Knell.Verify = [=, this]()
	{
		const colony::ThingView* Whom = Bridge()->GetCurrentSnapshot().find(State->Target);
		const double Moved = Whom ? FVector2D::Distance(State->TargetAt, FVector2D(Whom->x, Whom->y)) : 0.0;
		PhaseNumbers.Add(TEXT("pulses"), Arcane()->GetStats().Pulses - State->ArcaneBefore.Pulses);
		PhaseNumbers.Add(TEXT("streakFrames"), Arcane()->GetStats().StreakFrames - State->ArcaneBefore.StreakFrames);
		PhaseNumbers.Add(TEXT("targetMoved"), Moved);
		if (State->Target == colony::kNoEntity)
		{
			Fail(TEXT("spells_knell: nobody was made to knock down"));
		}
		else if (Arcane()->GetStats().Pulses < State->ArcaneBefore.Pulses + 3)
		{
			Fail(TEXT("spells_knell: three pulses never flew"));
		}
		else if (Arcane()->GetStats().StreakFrames == State->ArcaneBefore.StreakFrames)
		{
			Fail(TEXT("spells_knell: the pulses left nothing in the air (M_SpellStreak, art step spell-art)"));
		}
		else if (Arcane()->GetStats().Bursts == State->ArcaneBefore.Bursts || Arcane()->GetStats().Gathers == State->ArcaneBefore.Gathers)
		{
			Fail(TEXT("spells_knell: no black smoke about the caster, or no burst where a pulse struck"));
		}
		else if (Whom && Moved < 0.5)
		{
			Fail(TEXT("spells_knell: whoever was struck stayed where they were"));
		}
	};
	Phases.Add(MoveTemp(Knell));

	FPhase Shard;
	Shard.Name = TEXT("spells_frostbolt");
	Shard.WarmupSeconds = 1.5f;  // the knell's end
	Shard.MeasureSeconds = 1.0f;
	Shard.ScreenshotAt = 0.05f;
	Shard.Setup = [=]()
	{
		State->ArcaneBefore = Arcane()->GetStats();
		State->bAway = false;
		State->FrozenSeen = 0;
	};
	Shard.Ready = [=]()
	{
		if (!State->bAway)
		{
			const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
			const colony::ThingView* Whom = Bridge()->GetCurrentSnapshot().find(State->Target);
			if (Me && Spells()->GetStats().CommandsSent > 0 && !Spells()->IsBodyCasting(State->Me))
			{
				const FVector At = Whom ? FVector(Whom->x, Whom->y, Whom->z + (Whom->downed || Whom->knockedDown ? 0.25 : 1.1)) : FVector(State->TargetAt.X, State->TargetAt.Y, Me->z);
				Spells()->CastForTest(11, At);
				Spells()->ReleaseForTest();
				State->bAway = true;
			}
		}
		return Arcane()->GetStats().Bolts > State->ArcaneBefore.Bolts;
	};
	Shard.OnFrame = [=]() { State->FrozenSeen = FMath::Max(State->FrozenSeen, static_cast<int32>(Bridge()->GetCurrentSnapshot().coldBlasts.size())); };
	Shard.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("shardFrames"), Arcane()->GetStats().ShardFrames - State->ArcaneBefore.ShardFrames);
		PhaseNumbers.Add(TEXT("coldBursts"), State->FrozenSeen);
		if (Arcane()->GetStats().Bolts == State->ArcaneBefore.Bolts)
		{
			Fail(TEXT("spells_frostbolt: no splinter ever flew"));
		}
		else if (Arcane()->GetStats().ShardFrames == State->ArcaneBefore.ShardFrames)
		{
			Fail(TEXT("spells_frostbolt: the splinter was not drawn (M_SpellIce, art step spell-art)"));
		}
		if (State->FrozenSeen == 0)
		{
			Fail(TEXT("spells_frostbolt: no cold burst out of it where it struck"));
		}
	};
	Phases.Add(MoveTemp(Shard));

	FPhase Maw;
	Maw.Name = TEXT("spells_maw");
	Maw.WarmupSeconds = 1.0f;
	Maw.MeasureSeconds = 1.5f;
	Maw.ScreenshotAt = 1.2f;
	Maw.Setup = [=, this]()
	{
		State->ArcaneBefore = Arcane()->GetStats();
		State->MawBefore = Gas()->GetStats().MawFrames;
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("spells_maw: the protagonist is gone"));
			return;
		}
		Bridge()->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y) - 12, Me->level}, 1});
		Spells()->CastForTest(12, FVector(Me->x, Me->y - 12.0, Me->z));
	};
	Maw.Ready = [=]() { return Arcane()->GetStats().Maws > State->ArcaneBefore.Maws; };
	Maw.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("mawFrames"), Arcane()->GetStats().MawFrames - State->ArcaneBefore.MawFrames);
		const USpellSightSubsystem* Sight = GetWorld()->GetSubsystem<USpellSightSubsystem>();
		PhaseNumbers.Add(TEXT("mawPeople"), Sight ? Sight->GetPeople() : 0);
		PhaseNumbers.Add(TEXT("mawBuilt"), Sight ? Sight->GetBuilt() : 0);
		PhaseNumbers.Add(TEXT("mawLiveFrames"), Gas()->GetStats().MawFrames - State->MawBefore);
		if (Arcane()->GetStats().Maws == State->ArcaneBefore.Maws)
		{
			Fail(TEXT("spells_maw: the dark never opened"));
		}
		else if (!Sight || Sight->GetPeople() == 0)
		{
			Fail(TEXT("spells_maw: nobody in the dark was outlined for its caster (M_MawOutline, art step mind-art)"));
		}
		else if (Gas()->GetStats().MawFrames == State->MawBefore)
		{
			Fail(TEXT("spells_maw: the black was not worked out and drawn live (Plugins/LiveGas, M_SpellInk)"));
		}
	};
	Phases.Add(MoveTemp(Maw));

	FPhase Blink;
	Blink.Name = TEXT("spells_blink");
	Blink.WarmupSeconds = 0.1f;
	Blink.MeasureSeconds = 0.5f;
	Blink.ScreenshotAt = 0.02f;
	Blink.Setup = [=, this]()
	{
		State->ArcaneBefore = Arcane()->GetStats();
		State->Behind = 0.0f;
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("spells_blink: the protagonist is gone"));
			return;
		}
		State->BlinkFrom = FVector2D(Me->x, Me->y);
		Spells()->CastForTest(6, FVector(Me->x, Me->y + 12.0, Me->z));
	};
	Blink.Ready = [=]() { return Arcane()->GetStats().Blinks > State->ArcaneBefore.Blinks; };
	Blink.OnFrame = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		const UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const AProtagonistPawn* Body = P ? P->GetBody() : nullptr;
		if (Me && Body && Arcane()->GetStats().Blinks > State->ArcaneBefore.Blinks)
		{
			State->Behind = FMath::Max(State->Behind, static_cast<float>(FVector2D::Distance(Body->GetSimPosition(), FVector2D(Me->x, Me->y))));
		}
	};
	Blink.Verify = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		const double Went = Me ? FVector2D::Distance(State->BlinkFrom, FVector2D(Me->x, Me->y)) : 0.0;
		PhaseNumbers.Add(TEXT("blinkMetres"), Went);
		PhaseNumbers.Add(TEXT("bodyBehind"), State->Behind);
		if (Arcane()->GetStats().Blinks == State->ArcaneBefore.Blinks)
		{
			Fail(TEXT("spells_blink: nobody blinked"));
		}
		else if (Went < 6.0)
		{
			Fail(FString::Printf(TEXT("spells_blink: only %.1f m further"), Went));
		}
		else if (State->Behind > 1.0f)
		{
			Fail(FString::Printf(TEXT("spells_blink: the body that is drawn stayed %.1f m behind"), State->Behind));
		}
	};
	Phases.Add(MoveTemp(Blink));

	const auto Levitate = [this]() { return GetWorld()->GetSubsystem<ULevitateSubsystem>(); };
	FPhase Chain;
	Chain.Name = TEXT("spells_chain");
	Chain.WarmupSeconds = 0.8f;  // the blink's end
	Chain.MeasureSeconds = 0.6f;
	Chain.ScreenshotAt = 0.03f;
	Chain.Setup = [=, this]()
	{
		State->ChainBefore = Lightning()->GetStats();
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("spells_chain: the protagonist is gone"));
			return;
		}
		// Three raiders in a crooked row, each within ten metres of the last, away from what still burns.
		const FIntPoint Stands[3] = {FIntPoint(-6, 0), FIntPoint(-10, 4), FIntPoint(-15, 0)};
		const int32 X = FMath::FloorToInt32(Me->x);
		const int32 Y = FMath::FloorToInt32(Me->y);
		const FVector Aim(X + Stands[0].X + 0.5, Y + Stands[0].Y + 0.5, Me->z + 1.1);
		for (const FIntPoint& Stand : Stands)
		{
			Bridge()->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{X + Stand.X, Y + Stand.Y, Me->level}, 1});
		}
		Bridge()->StepOnce();
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			for (int32 I = 0; I < 3; ++I)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && State->Struck[I] == colony::kNoEntity
					&& FVector2D::Distance(FVector2D(X + Stands[I].X + 0.5, Y + Stands[I].Y + 0.5), FVector2D(View.x, View.y)) < 1.0)
				{
					State->Struck[I] = View.id;
					Bridge()->Submit(colony::SetFactionCommand{View.id, 2});
				}
			}
		}
		Bridge()->StepOnce();
		Spells()->CastForTest(14, Aim);
	};
	Chain.Ready = [=]() { return Lightning()->GetStats().Chains > State->ChainBefore.Chains && Lightning()->GetStats().BodyArcs > State->ChainBefore.BodyArcs; };
	Chain.Verify = [=, this]()
	{
		const FLightningBoltStats& Seen = Lightning()->GetStats();
		int32 Hurt = 0;
		for (const colony::Entity One : State->Struck)
		{
			const colony::ThingView* Whom = One != colony::kNoEntity ? Bridge()->GetCurrentSnapshot().find(One) : nullptr;
			Hurt += One != colony::kNoEntity && (!Whom || Whom->dead || Whom->pain > 0.0f || Whom->downed) ? 1 : 0;
		}
		PhaseNumbers.Add(TEXT("chains"), Seen.Chains - State->ChainBefore.Chains);
		PhaseNumbers.Add(TEXT("chainHops"), Seen.ChainHops - State->ChainBefore.ChainHops);
		PhaseNumbers.Add(TEXT("chainFrames"), Seen.ChainFrames - State->ChainBefore.ChainFrames);
		PhaseNumbers.Add(TEXT("bodyArcs"), Seen.BodyArcs - State->ChainBefore.BodyArcs);
		PhaseNumbers.Add(TEXT("chainHurt"), Hurt);
		// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
		if (Seen.Chains == State->ChainBefore.Chains)
		{
			Notes.Add(TEXT("CHAIN CHECK (record only): no chain lightning struck"));
		}
		else if (Seen.ChainHops - State->ChainBefore.ChainHops < 3)
		{
			Notes.Add(TEXT("CHAIN CHECK (record only): it didn't leap on to all three"));
		}
		else if (Seen.BodyArcs == State->ChainBefore.BodyArcs)
		{
			Notes.Add(TEXT("CHAIN CHECK (record only): nothing crawled over whoever was struck"));
		}
	};
	Phases.Add(MoveTemp(Chain));

	FPhase Scream;
	Scream.Name = TEXT("spells_scream");
	Scream.WarmupSeconds = 1.0f;  // the bolt's end
	Scream.MeasureSeconds = 1.6f;
	Scream.ScreenshotAt = 0.55f;
	Scream.Setup = [=, this]()
	{
		State->ScreamBefore = Arcane()->GetStats();
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me)
		{
			Fail(TEXT("spells_scream: the protagonist is gone"));
			return;
		}
		// Three raiders before them, the farthest nine metres off, and well inside of the cone.
		const FIntPoint Stands[3] = {FIntPoint(1, -4), FIntPoint(-2, -6), FIntPoint(2, -9)};
		const int32 X = FMath::FloorToInt32(Me->x);
		const int32 Y = FMath::FloorToInt32(Me->y);
		const FVector Aim(Me->x, Me->y - 8.0, Me->z + 1.1);
		for (const FIntPoint& Stand : Stands)
		{
			Bridge()->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{X + Stand.X, Y + Stand.Y, Me->level}, 1});
		}
		Bridge()->StepOnce();
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			for (int32 I = 0; I < 3; ++I)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && State->Afraid[I] == colony::kNoEntity
					&& FVector2D::Distance(FVector2D(X + Stands[I].X + 0.5, Y + Stands[I].Y + 0.5), FVector2D(View.x, View.y)) < 1.0)
				{
					State->Afraid[I] = View.id;
					Bridge()->Submit(colony::SetFactionCommand{View.id, 2});
				}
			}
		}
		Bridge()->StepOnce();
		for (const colony::Entity One : State->Afraid)
		{
			SpellSmokeHold(Bridge(), One);
		}
		Spells()->CastForTest(17, Aim);
	};
	Scream.OnFrame = [=]()
	{
		int32 Afraid = 0;
		int32 Cower = 0;
		for (const colony::Entity One : State->Afraid)
		{
			const colony::ThingView* Whom = One != colony::kNoEntity ? Bridge()->GetCurrentSnapshot().find(One) : nullptr;
			Afraid += Whom && Whom->terror.on ? 1 : 0;
			Cower += Whom && Whom->terror.cowers ? 1 : 0;
		}
		State->MostAfraid = FMath::Max(State->MostAfraid, Afraid);
		State->MostCower = FMath::Max(State->MostCower, Cower);
	};
	Scream.Ready = [=]() { return Arcane()->GetStats().Reels > State->ScreamBefore.Reels && State->MostAfraid > 0; };
	Scream.Verify = [=, this]()
	{
		const FArcaneStats& Seen = Arcane()->GetStats();
		PhaseNumbers.Add(TEXT("screams"), Seen.Screams - State->ScreamBefore.Screams);
		PhaseNumbers.Add(TEXT("screamFrames"), Seen.ScreamFrames - State->ScreamBefore.ScreamFrames);
		PhaseNumbers.Add(TEXT("screamReels"), Seen.Reels - State->ScreamBefore.Reels);
		PhaseNumbers.Add(TEXT("screamAfraid"), State->MostAfraid);
		PhaseNumbers.Add(TEXT("screamCower"), State->MostCower);
		// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
		if (Seen.Screams == State->ScreamBefore.Screams)
		{
			Notes.Add(TEXT("SCREAM CHECK (record only): no psychic scream was drawn"));
		}
		else if (State->MostAfraid < 3)
		{
			Notes.Add(FString::Printf(TEXT("SCREAM CHECK (record only): only %d of three raiders were afraid"), State->MostAfraid));
		}
	};
	Phases.Add(MoveTemp(Scream));

	FPhase Fly;
	Fly.Name = TEXT("spells_flight");
	Fly.WarmupSeconds = 1.0f;  // the bolt's end
	Fly.MeasureSeconds = 3.0f;
	Fly.ScreenshotAt = 2.4f;
	Fly.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Levitate())
		{
			Fail(TEXT("spells_flight: the protagonist is gone, or ULevitateSubsystem did not start"));
			return;
		}
		State->FloatBefore = Levitate()->GetStats();
		State->RoseFrom = FVector2D(Me->x, Me->y);
		Levitate()->SetScripted(FVector(0.0, 0.7, 0.25), false);
		Spells()->CastForTest(15, FVector(Me->x, Me->y, Me->z));
	};
	const auto WatchFloat = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		const UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		const AProtagonistPawn* Body = P ? P->GetBody() : nullptr;
		if (!Me || !Body)
		{
			return;
		}
		State->bTouchedDown |= State->bWasAloft && !Me->levitation.on;
		State->bWasAloft |= Me->levitation.on;
		if (Me->levitation.on)
		{
			State->FloatBehind = FMath::Max(State->FloatBehind, static_cast<float>(FVector2D::Distance(Body->GetSimPosition(), FVector2D(Me->x, Me->y))));
		}
	};
	Fly.OnFrame = WatchFloat;
	Fly.Ready = [=]()
	{
		const ULevitateSubsystem* Air = Levitate();
		return Air && Air->GetStats().Highest > 1.5f && Air->GetStats().MostTilt > 6.0f;
	};
	Fly.Verify = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Levitate())
		{
			return;
		}
		const FLevitateStats& Seen = Levitate()->GetStats();
		const double Went = Me ? FVector2D::Distance(State->RoseFrom, FVector2D(Me->x, Me->y)) : 0.0;
		PhaseNumbers.Add(TEXT("floatFrames"), Seen.BodyFrames - State->FloatBefore.BodyFrames);
		PhaseNumbers.Add(TEXT("floatBits"), Seen.BitFrames - State->FloatBefore.BitFrames);
		PhaseNumbers.Add(TEXT("floatHighest"), Seen.Highest);
		PhaseNumbers.Add(TEXT("floatTilt"), Seen.MostTilt);
		PhaseNumbers.Add(TEXT("floatMetres"), Went);
		if (!State->bWasAloft)
		{
			Notes.Add(TEXT("FLIGHT CHECK (record only): the spell never lifted its caster"));
		}
		else if (Seen.Highest < 1.0f || Went < 1.0)
		{
			Notes.Add(FString::Printf(TEXT("FLIGHT CHECK (record only): only %.1f m up and %.1f m along"), Seen.Highest, Went));
		}
		else if (Seen.BodyFrames == State->FloatBefore.BodyFrames)
		{
			Notes.Add(TEXT("FLIGHT CHECK (record only): the drawn body was not hung in the air"));
		}
	};
	Phases.Add(MoveTemp(Fly));

	FPhase Land;
	Land.Name = TEXT("spells_flight_land");
	Land.WarmupSeconds = 0.0f;
	Land.MeasureSeconds = 2.0f;
	Land.ScreenshotAt = 0.6f;
	Land.Setup = [=]()
	{
		if (ULevitateSubsystem* Air = Levitate())
		{
			Air->ClearScripted();
		}
		colony::AbilityCommand Down;
		Down.action = colony::AbilityAction::Land;
		Down.pawn = State->Me;
		Down.key = "Flight";
		Bridge()->Submit(Down);
	};
	Land.OnFrame = WatchFloat;
	Land.Ready = [=]() { return State->bTouchedDown; };
	Land.Verify = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		PhaseNumbers.Add(TEXT("floatBehind"), State->FloatBehind);
		PhaseNumbers.Add(TEXT("touchedDown"), State->bTouchedDown ? 1 : 0);
		if (!State->bTouchedDown)
		{
			Notes.Add(TEXT("FLIGHT CHECK (record only): they never came down again"));
		}
		else if (Me && (Me->downed || Me->knockedDown))
		{
			Notes.Add(TEXT("FLIGHT CHECK (record only): the end of the spell threw them down; it has to set them on their feet"));
		}
		if (State->FloatBehind > 1.0f)
		{
			Notes.Add(FString::Printf(TEXT("FLIGHT CHECK (record only): the body that is drawn was %.1f m behind"), State->FloatBehind));
		}
	};
	Phases.Add(MoveTemp(Land));

	const auto Rifts = [this]() { return GetWorld()->GetSubsystem<URiftFxSubsystem>(); };
	FPhase Rift;
	Rift.Name = TEXT("spells_rift");
	Rift.WarmupSeconds = 0.5f;
	Rift.MeasureSeconds = 1.0f;
	Rift.ScreenshotAt = 0.1f;
	Rift.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Rifts())
		{
			Fail(TEXT("spells_rift: the protagonist is gone, or URiftFxSubsystem did not start"));
			return;
		}
		State->RiftFramesBefore = Gas()->GetStats().RiftFrames;
		colony::DevEventCommand Call;
		Call.key = "incident:VoidRift";
		Call.points = 300.0f;
		Call.wish.hasCell = true;
		Call.wish.cell = colony::CellPos{FMath::FloorToInt32(Me->x) + 14, FMath::FloorToInt32(Me->y), 0};
		Bridge()->Submit(Call);
	};
	Rift.OnFrame = [=, this]()
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		if (State->Climber == colony::kNoEntity)
		{
			for (const colony::ThingView& View : Now.things)
			{
				if (View.rising.share >= 0.0f && View.rising.share < 0.5f && !View.rising.falls && !View.dead)
				{
					State->Climber = View.id;
					break;
				}
			}
		}
		const colony::ThingView* View = State->Climber != colony::kNoEntity ? Now.find(State->Climber) : nullptr;
		const USimAnimalSubsystem* Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
		const ASimAnimalActor* Body = View && Animals ? Animals->FindAnimal(State->Climber) : nullptr;
		if (!State->bClimberOut && State->Climber != colony::kNoEntity && (!View || View->dead))
		{
			// Killed on its way (a stray flame, a colonist's shot): the next one that climbs out is watched instead.
			State->Climber = colony::kNoEntity;
			State->ClimberStep = -1;
			State->ClimberSpan = 0;
			return;
		}
		if (!View || !Body || State->bClimberOut)
		{
			return;
		}
		const FVector At = Body->GetActorLocation();
		const int64 Steps = Now.steps;
		if (State->ClimberStep < 0)
		{
			State->ClimberFrom = static_cast<float>(At.Z - Bridge()->SimToWorld(View->rising.x, View->rising.y, View->level).Z);
		}
		else
		{
			// By the sim's steps, whatever the frame rate; the blend may be one step ahead of them. The body stands where the frame
			// before drew it, so after a long frame its way belongs to that frame's steps: the longer of the two counts.
			const int64 Span = Steps - State->ClimberStep;
			State->ClimberJump = FMath::Max(State->ClimberJump, static_cast<float>(FVector::Dist(At, State->ClimberAt)) / static_cast<float>(FMath::Max(Span, State->ClimberSpan) + 1));
			State->ClimberSpan = Span;
		}
		State->ClimberAt = At;
		State->ClimberStep = Steps;
		if (View->rising.share < 0.0f)
		{
			State->bClimberOut = true;
			State->ClimberTo = static_cast<float>(At.Z - Bridge()->SimToWorld(View->x, View->y, View->level).Z);
		}
	};
	Rift.Ready = [=]() { return State->bClimberOut; };
	Rift.Verify = [=, this]()
	{
		const FRiftStats& Seen = Rifts()->GetStats();
		const int32 Live = Gas()->GetStats().RiftFrames - State->RiftFramesBefore;
		PhaseNumbers.Add(TEXT("rifts"), Seen.Rifts);
		PhaseNumbers.Add(TEXT("riftClimbers"), Seen.Climbers);
		PhaseNumbers.Add(TEXT("riftGrips"), Seen.Grips);
		PhaseNumbers.Add(TEXT("riftLiveFrames"), Live);
		PhaseNumbers.Add(TEXT("climberFromCm"), State->ClimberFrom);
		PhaseNumbers.Add(TEXT("climberToCm"), State->ClimberTo);
		PhaseNumbers.Add(TEXT("climberCmAStep"), State->ClimberJump);
		if (Seen.Rifts == 0)
		{
			Fail(TEXT("spells_rift: no rift opened"));
		}
		else if (Live == 0)
		{
			Fail(TEXT("spells_rift: its miasma was not worked out and drawn live (Plugins/LiveGas, M_SpellMiasma, art step spell-art)"));
		}
		else if (!State->bClimberOut)
		{
			Fail(TEXT("spells_rift: nothing climbed out of it"));
		}
		else if (State->ClimberFrom > -40.0f || FMath::Abs(State->ClimberTo) > 15.0f)
		{
			Fail(FString::Printf(TEXT("spells_rift: the body came from %.0f cm and ended at %.0f cm; it has to come up out of the ground and stand on it"), State->ClimberFrom, State->ClimberTo));
		}
		else if (State->ClimberJump > 45.0f)
		{
			Fail(FString::Printf(TEXT("spells_rift: the body jumped %.0f cm in one step"), State->ClimberJump));
		}
	};
	Phases.Add(MoveTemp(Rift));

	const auto Surge = [this]() { return GetWorld()->GetSubsystem<USurgeSubsystem>(); };
	struct FSurgePart
	{
		const TCHAR* Name;
		int32 Slot;
	};
	const auto SurgeWent = [](const FSurgeStats& Seen, int32 Slot) { return Slot == 20 ? Seen.Shocks : Slot == 18 ? Seen.Rings : Seen.Breaths; };
	for (const FSurgePart& Part : {FSurgePart{TEXT("spells_shock"), 20}, FSurgePart{TEXT("spells_blast"), 18}, FSurgePart{TEXT("spells_breath"), 19}})
	{
		FPhase Rush;
		Rush.Name = Part.Name;
		Rush.WarmupSeconds = 1.2f;  // the last one's fire goes out
		Rush.MeasureSeconds = 1.6f;
		Rush.ScreenshotAt = Part.Slot == 20 ? 0.95f : 0.8f;
		Rush.Setup = [=, this]()
		{
			State->Blown = colony::kNoEntity;
			State->BlownFar = 0.0f;
			const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
			if (!Me || !Surge())
			{
				Fail(FString::Printf(TEXT("%s: the protagonist is gone, or USurgeSubsystem did not start"), Part.Name));
				return;
			}
			State->SurgeBefore = Surge()->GetStats();
			const int32 X = FMath::FloorToInt32(Me->x) + 3;
			const int32 Y = FMath::FloorToInt32(Me->y);
			const FVector Aim(X + 0.5, Y + 0.5, Me->z + 1.1);
			Bridge()->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{X, Y, Me->level}, 1});
			Bridge()->StepOnce();
			for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && FVector2D::Distance(FVector2D(Aim.X, Aim.Y), FVector2D(View.x, View.y)) < 1.0)
				{
					State->Blown = View.id;
					State->BlownFrom = FVector2D(View.x, View.y);
				}
			}
			if (State->Blown != colony::kNoEntity)
			{
				Bridge()->Submit(colony::SetFactionCommand{State->Blown, 2});
				Bridge()->StepOnce();
			}
			SpellSmokeHold(Bridge(), State->Blown);
			Spells()->CastForTest(Part.Slot, Aim);
		};
		Rush.OnFrame = [=, this]()
		{
			const colony::ThingView* Whom = State->Blown != colony::kNoEntity ? Bridge()->GetCurrentSnapshot().find(State->Blown) : nullptr;
			State->BlownFar = Whom ? FMath::Max(State->BlownFar, static_cast<float>(FVector2D::Distance(State->BlownFrom, FVector2D(Whom->x, Whom->y)))) : State->BlownFar;
		};
		Rush.Ready = [=]() { return Surge() && SurgeWent(Surge()->GetStats(), Part.Slot) > SurgeWent(State->SurgeBefore, Part.Slot); };
		Rush.Verify = [=, this]()
		{
			const FSurgeStats& Seen = Surge()->GetStats();
			PhaseNumbers.Add(TEXT("surgeFrames"), Seen.ShockFrames - State->SurgeBefore.ShockFrames);
			PhaseNumbers.Add(TEXT("surgeFront"), Seen.MostFront);
			PhaseNumbers.Add(TEXT("surgeLive"), Seen.LiveFires - State->SurgeBefore.LiveFires);
			PhaseNumbers.Add(TEXT("surgeThrownM"), State->BlownFar);
			// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
			if (SurgeWent(Seen, Part.Slot) == SurgeWent(State->SurgeBefore, Part.Slot))
			{
				Notes.Add(FString::Printf(TEXT("SURGE CHECK (record only): %s never went off"), Part.Name));
			}
			else if (Part.Slot == 20 && Seen.ShockFrames == State->SurgeBefore.ShockFrames)
			{
				Notes.Add(TEXT("SURGE CHECK (record only): the shockwave was not drawn (M_Surge, art step surge-art)"));
			}
			else if (Part.Slot != 20 && Seen.LiveFires == State->SurgeBefore.LiveFires)
			{
				Notes.Add(FString::Printf(TEXT("SURGE CHECK (record only): the fire of %s was not worked out live (Plugins/LiveGas)"), Part.Name));
			}
			else if (State->BlownFar < 1.0f)
			{
				Notes.Add(FString::Printf(TEXT("SURGE CHECK (record only): %s didn't throw the raider before it"), Part.Name));
			}
		};
		Phases.Add(MoveTemp(Rush));
	}

	// Roots round a man, and then round a muffalo, which are torn off it by a blast.
	const auto Roots = [this]() { return GetWorld()->GetSubsystem<URootsSubsystem>(); };
	for (const bool bBeast : {false, true})
	{
		FPhase Bind;
		Bind.Name = bBeast ? TEXT("spells_roots_beast") : TEXT("spells_roots");
		Bind.WarmupSeconds = bBeast ? 1.0f : 0.5f;
		Bind.MeasureSeconds = 2.4f;
		Bind.ScreenshotAt = bBeast ? 1.9f : 2.2f;
		Bind.Setup = [=, this]()
		{
			const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
			if (!Me || !Roots())
			{
				Fail(TEXT("spells_roots: the protagonist is gone, or URootsSubsystem did not start"));
				return;
			}
			State->RootsBefore = Roots()->GetStats();
			State->Held = colony::kNoEntity;
			State->HeldMoved = 0.0f;
			const colony::CellPos Stand{FMath::FloorToInt32(Me->x) + (bBeast ? 8 : 6), FMath::FloorToInt32(Me->y) + (bBeast ? 5 : 2), Me->level};
			State->HeldAt = FVector2D(Stand.x + 0.5, Stand.y + 0.5);
			Bridge()->Submit(colony::SpawnThingCommand{bBeast ? "Muffalo" : "Human", Stand, 1});
			Bridge()->StepOnce();
			for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && State->Held == colony::kNoEntity && FVector2D::Distance(State->HeldAt, FVector2D(View.x, View.y)) < 1.0)
				{
					State->Held = View.id;
					State->HeldAt = FVector2D(View.x, View.y);
				}
			}
			if (State->Held != colony::kNoEntity && !bBeast)
			{
				Bridge()->Submit(colony::SetFactionCommand{State->Held, 2});
				Bridge()->StepOnce();
			}
			SpellSmokeHold(Bridge(), State->Held);
			Spells()->CastForTest(22, FVector(State->HeldAt.X, State->HeldAt.Y, Me->z + 1.0));
		};
		Bind.OnFrame = [=, this]()
		{
			const colony::ThingView* View = State->Held != colony::kNoEntity ? Bridge()->GetCurrentSnapshot().find(State->Held) : nullptr;
			if (View && Roots()->IsBound(State->Held))
			{
				State->HeldMoved = FMath::Max(State->HeldMoved, static_cast<float>(FVector2D::Distance(State->HeldAt, FVector2D(View->x, View->y))));
			}
		};
		Bind.Ready = [=]() { return Roots() && Roots()->GetStats().Wrapped > State->RootsBefore.Wrapped && Roots()->GetStats().Frames > State->RootsBefore.Frames + 10; };
		Bind.Verify = [=, this]()
		{
			const FRootsStats& Seen = Roots()->GetStats();
			PhaseNumbers.Add(TEXT("rootsFrames"), Seen.Frames - State->RootsBefore.Frames);
			PhaseNumbers.Add(TEXT("rootsStrands"), Seen.Strands);
			PhaseNumbers.Add(TEXT("rootsTriangles"), Seen.MostTriangles);
			PhaseNumbers.Add(TEXT("rootsClods"), Seen.Clods - State->RootsBefore.Clods);
			PhaseNumbers.Add(TEXT("rootsLateSeconds"), Seen.LateSeconds);
			PhaseNumbers.Add(TEXT("rootsMakeMs"), Seen.WorstMakeMs);
			PhaseNumbers.Add(TEXT("rootsWorstMs"), Seen.WorstFrameMs);
			PhaseNumbers.Add(TEXT("rootsHeldMoved"), State->HeldMoved);
			// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
			if (Seen.Bound == State->RootsBefore.Bound)
			{
				Notes.Add(TEXT("ROOTS CHECK (record only): nobody was bound"));
			}
			else if (Seen.Wrapped == State->RootsBefore.Wrapped)
			{
				Notes.Add(TEXT("ROOTS CHECK (record only): they held but were not drawn (M_Root, art step roots-art)"));
			}
			else if (Seen.Clods == State->RootsBefore.Clods)
			{
				Notes.Add(TEXT("ROOTS CHECK (record only): the ground never broke"));
			}
			else if (State->HeldMoved > 1.0f)
			{
				Notes.Add(TEXT("ROOTS CHECK (record only): whoever they hold walked off"));
			}
			if (bBeast)
			{
				// Torn: the same blow the sim takes for a blast beside them.
				colony::Explosion Blow;
				Blow.x = static_cast<float>(State->HeldAt.X);
				Blow.y = static_cast<float>(State->HeldAt.Y);
				const colony::ThingView* Whom = Bridge()->GetCurrentSnapshot().find(State->Held);
				Blow.z = Whom ? static_cast<float>(Whom->z) + 0.5f : 0.0f;
				Blow.radius = 2.0f;
				Blow.damage = 5000.0f;
				const_cast<colony::Sim*>(Bridge()->GetSim())->roots().blast(Blow);
			}
		};
		Phases.Add(MoveTemp(Bind));
	}
	FPhase Tear;
	Tear.Name = TEXT("spells_roots_torn");
	Tear.WarmupSeconds = 0.1f;
	Tear.MeasureSeconds = 0.9f;
	Tear.ScreenshotAt = 0.4f;
	Tear.Verify = [=, this]()
	{
		const FRootsStats& Seen = Roots()->GetStats();
		PhaseNumbers.Add(TEXT("rootsPieces"), Seen.Pieces);
		PhaseNumbers.Add(TEXT("rootsSnapped"), Seen.Snapped);
		if (Seen.Snapped == 0 || Seen.Pieces == 0)
		{
			Notes.Add(TEXT("ROOTS CHECK (record only): torn roots did not come apart in pieces"));
		}
		else if (State->Held != colony::kNoEntity && Roots()->IsStiff(State->Held))
		{
			Notes.Add(TEXT("ROOTS CHECK (record only): freed, it still stands stiff"));
		}
	};
	Phases.Add(MoveTemp(Tear));

	// A blizzard over a raider, and the ground and the man after it (docs/design/abilities.md "Blizzard").
	const auto Blizzards = [this]() { return GetWorld()->GetSubsystem<UBlizzardSubsystem>(); };
	for (const bool bAfter : {false, true})
	{
		FPhase Freeze;
		Freeze.Name = bAfter ? TEXT("spells_blizzard_thaw") : TEXT("spells_blizzard");
		Freeze.WarmupSeconds = bAfter ? 0.1f : 0.5f;
		Freeze.MeasureSeconds = bAfter ? 6.0f : 7.0f;
		Freeze.ScreenshotAt = bAfter ? 4.5f : 5.0f;
		if (!bAfter)
		{
			Freeze.Setup = [=, this]()
			{
				const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
				if (!Me || !Blizzards())
				{
					Fail(TEXT("spells_blizzard: the protagonist is gone, or UBlizzardSubsystem did not start"));
					return;
				}
				State->BlizzardBefore = Blizzards()->GetStats();
				State->Held = colony::kNoEntity;
				const colony::CellPos Stand{FMath::FloorToInt32(Me->x) + 11, FMath::FloorToInt32(Me->y) + 2, Me->level};
				State->HeldAt = FVector2D(Stand.x + 0.5, Stand.y + 0.5);
				Bridge()->Submit(colony::SpawnThingCommand{"Human", Stand, 1});
				Bridge()->StepOnce();
				for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
				{
					if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && State->Held == colony::kNoEntity && FVector2D::Distance(State->HeldAt, FVector2D(View.x, View.y)) < 1.0)
					{
						State->Held = View.id;
					}
				}
				SpellSmokeHold(Bridge(), State->Held, 170);  // or they are out of it before they are white
				Spells()->CastForTest(29, FVector(State->HeldAt.X, State->HeldAt.Y, Me->z));
			};
			Freeze.Ready = [=]() { return Blizzards() && Blizzards()->GetStats().StormFrames > State->BlizzardBefore.StormFrames + 20; };
		}
		Freeze.Verify = [=, this]()
		{
			if (!Blizzards())
			{
				return;
			}
			const FBlizzardStats& Seen = Blizzards()->GetStats();
			PhaseNumbers.Add(TEXT("blizzardGatherFrames"), Seen.GatherFrames - State->BlizzardBefore.GatherFrames);
			PhaseNumbers.Add(TEXT("blizzardFrames"), Seen.StormFrames - State->BlizzardBefore.StormFrames);
			PhaseNumbers.Add(TEXT("blizzardHail"), Seen.MostHail);
			PhaseNumbers.Add(TEXT("blizzardBraced"), Seen.BracedFrames - State->BlizzardBefore.BracedFrames);
			PhaseNumbers.Add(TEXT("blizzardRime"), Seen.MostRime);
			PhaseNumbers.Add(TEXT("blizzardWorstMs"), Seen.WorstMs);
			// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
			if (Seen.Opened == State->BlizzardBefore.Opened)
			{
				Notes.Add(TEXT("BLIZZARD CHECK (record only): it never broke loose"));
			}
			else if (Seen.StormFrames == State->BlizzardBefore.StormFrames)
			{
				Notes.Add(TEXT("BLIZZARD CHECK (record only): it blew but was not drawn (M_BlizzardLook, art step blizzard-art)"));
			}
			else if (Seen.MostHail == 0 || Seen.MostRime <= 0.0f)
			{
				Notes.Add(TEXT("BLIZZARD CHECK (record only): no hail fell, or nobody in it got white"));
			}
		};
		Phases.Add(MoveTemp(Freeze));
	}

	// A shadowbolt at a raider ten metres off, then a frost nova with one beside: they only write down (docs/setup/record-only-checks.md).
	const auto Ice = [this]() { return GetWorld()->GetSubsystem<UFrostSubsystem>(); };
	const auto Ink = [this]() { return GetWorld()->GetSubsystem<UArcaneFxSubsystem>(); };
	for (const bool bNova : {false, true})
	{
		FPhase Dark;
		Dark.Name = bNova ? TEXT("spells_frostnova") : TEXT("spells_shadowbolt");
		Dark.WarmupSeconds = 0.3f;
		Dark.MeasureSeconds = bNova ? 6.0f : 3.5f;
		Dark.ScreenshotAt = bNova ? 2.2f : 0.95f;
		Dark.Setup = [=, this]()
		{
			const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
			if (!Me || !Ice() || !Ink())
			{
				Fail(TEXT("spells_shadowbolt: the protagonist is gone, or a drawing subsystem did not start"));
				return;
			}
			State->FrostFeetBefore = Ice()->GetStats();
			State->GloomBefore = Ink()->GetStats();
			State->Held = colony::kNoEntity;
			const colony::CellPos Stand{FMath::FloorToInt32(Me->x) + (bNova ? 3 : 10), FMath::FloorToInt32(Me->y) + 1, Me->level};
			State->FeetAt = FVector2D(Stand.x + 0.5, Stand.y + 0.5);
			Bridge()->Submit(colony::SpawnThingCommand{"Human", Stand, 1});
			Bridge()->StepOnce();
			for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && State->Held == colony::kNoEntity && FVector2D::Distance(State->FeetAt, FVector2D(View.x, View.y)) < 1.0)
				{
					State->Held = View.id;
				}
			}
			Bridge()->Submit(colony::SetFactionCommand{State->Held, 2});  // friends are spared
			SpellSmokeHold(Bridge(), State->Held, 60);
			Spells()->CastForTest(bNova ? 31 : 30, FVector(State->FeetAt.X, State->FeetAt.Y, Me->z + 1.2));
			if (!bNova)
			{
				Spells()->ReleaseForTest();
			}
		};
		Dark.Verify = [=, this]()
		{
			if (!Ice() || !Ink())
			{
				return;
			}
			const FFrostStats& Frost = Ice()->GetStats();
			const FArcaneStats& Arcane = Ink()->GetStats();
			PhaseNumbers.Add(TEXT("shadowbolts"), Arcane.Glooms - State->GloomBefore.Glooms);
			PhaseNumbers.Add(TEXT("shadowBursts"), Arcane.GloomBursts - State->GloomBefore.GloomBursts);
			PhaseNumbers.Add(TEXT("shadowHeldFrames"), Arcane.HeldFrames - State->GloomBefore.HeldFrames);
			PhaseNumbers.Add(TEXT("novas"), Frost.Novas - State->FrostFeetBefore.Novas);
			PhaseNumbers.Add(TEXT("novaFeetIced"), Frost.FeetIced - State->FrostFeetBefore.FeetIced);
			PhaseNumbers.Add(TEXT("novaFeetFrames"), Frost.FeetFrames - State->FrostFeetBefore.FeetFrames);
			PhaseNumbers.Add(TEXT("feetWorstMakeMs"), Frost.WorstMakeMs);
			if (!bNova && (Arcane.Glooms == State->GloomBefore.Glooms || Arcane.GloomBursts == State->GloomBefore.GloomBursts))
			{
				Notes.Add(TEXT("SHADOWBOLT CHECK (record only): it was not thrown, or it never broke"));
			}
			if (bNova && Frost.Novas == State->FrostFeetBefore.Novas)
			{
				Notes.Add(TEXT("FROST NOVA CHECK (record only): no ring ran out"));
			}
			else if (bNova && Frost.FeetIced == State->FrostFeetBefore.FeetIced)
			{
				Notes.Add(TEXT("FROST NOVA CHECK (record only): nobody's feet got ice (M_SpellIce, art step spell-art)"));
			}
		};
		Phases.Add(MoveTemp(Dark));
	}

	// A crushing wave at a raider, then the ground it left wet (docs/design/abilities.md "Crushing wave").
	const auto Waves = [this]() { return GetWorld()->GetSubsystem<UWaveSubsystem>(); };
	for (const bool bAfter : {false, true})
	{
		FPhase Flood;
		Flood.Name = bAfter ? TEXT("spells_wave_drains") : TEXT("spells_wave");
		Flood.WarmupSeconds = bAfter ? 0.1f : 0.5f;
		Flood.MeasureSeconds = bAfter ? 6.0f : 3.0f;
		Flood.ScreenshotAt = bAfter ? 5.0f : 1.2f;
		if (!bAfter)
		{
			Flood.Setup = [=, this]()
			{
				const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
				if (!Me || !Waves())
				{
					Fail(TEXT("spells_wave: the protagonist is gone, or UWaveSubsystem did not start"));
					return;
				}
				State->WaveBefore = Waves()->GetStats();
				Bridge()->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{FMath::FloorToInt32(Me->x) + 10, FMath::FloorToInt32(Me->y), Me->level}, 1});
				Bridge()->StepOnce();
				for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
				{
					if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && FVector2D::Distance(FVector2D(FMath::FloorToInt32(Me->x) + 10.5, FMath::FloorToInt32(Me->y) + 0.5), FVector2D(View.x, View.y)) < 1.0)
					{
						Bridge()->Submit(colony::SetFactionCommand{View.id, 2});  // friends are spared
						SpellSmokeHold(Bridge(), View.id, 90);  // or they run clear of it
					}
				}
				Spells()->CastForTest(34, FVector(Me->x + 14.0, Me->y, Me->z));
			};
			Flood.Ready = [=]() { return Waves() && Waves()->GetStats().Risen > State->WaveBefore.Risen; };
		}
		Flood.Verify = [=, this]()
		{
			if (!Waves())
			{
				return;
			}
			const FWaveStats& Seen = Waves()->GetStats();
			PhaseNumbers.Add(TEXT("waveFrames"), Seen.WaterFrames - State->WaveBefore.WaterFrames);
			PhaseNumbers.Add(TEXT("waveDrops"), Seen.MostDrops);
			PhaseNumbers.Add(TEXT("waveHighest"), Seen.Highest);
			PhaseNumbers.Add(TEXT("waveWetGrounds"), Seen.WetGrounds);
			PhaseNumbers.Add(TEXT("waveWorstMs"), Seen.WorstMs);
			// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
			if (Seen.Risen == State->WaveBefore.Risen)
			{
				Notes.Add(TEXT("WAVE CHECK (record only): it never rose"));
			}
			else if (Seen.WaterFrames == State->WaveBefore.WaterFrames)
			{
				Notes.Add(TEXT("WAVE CHECK (record only): it rose but was not drawn (M_WaveWater, art step wave-art)"));
			}
			else if (Seen.MostDrops == 0 || (bAfter && Seen.WetGrounds == 0))
			{
				Notes.Add(TEXT("WAVE CHECK (record only): no drop flew, or the ground was not wet after it"));
			}
		};
		Phases.Add(MoveTemp(Flood));
	}

	// Martial arts (docs/design/martial-arts.md), with a longsword at a raider who stands four metres off. New: they only write down.
	struct FMartialPart
	{
		const TCHAR* Name;
		int32 Slot;
		float Seconds;
		float Shot;
	};
	const auto Martial = [this]() { return GetWorld()->GetSubsystem<UMartialSubsystem>(); };
	for (const FMartialPart& Part : {FMartialPart{TEXT("spells_dash"), 24, 1.4f, 0.3f}, FMartialPart{TEXT("spells_leap"), 25, 2.2f, 0.8f}, FMartialPart{TEXT("spells_whirl"), 26, 4.2f, 1.6f},
			 FMartialPart{TEXT("spells_steelwind"), 27, 2.4f, 0.6f}, FMartialPart{TEXT("spells_flurry"), 32, 2.4f, 1.15f}, FMartialPart{TEXT("spells_guard"), 33, 3.0f, 0.9f}})
	{
		FPhase Move;
		Move.Name = Part.Name;
		Move.WarmupSeconds = 1.0f;
		Move.MeasureSeconds = Part.Seconds;
		Move.ScreenshotAt = Part.Shot;
		Move.Setup = [=, this]()
		{
			State->MartialSeen = 0;
			const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
			if (!Me || !Martial())
			{
				Fail(FString::Printf(TEXT("%s: the protagonist is gone, or UMartialSubsystem did not start"), Part.Name));
				return;
			}
			State->MartialBefore = Martial()->GetStats();
			colony::Sim& Sim = *const_cast<colony::Sim*>(Bridge()->GetSim());
			if (Part.Slot == 24)
			{
				Sim.combat().equip(State->Me, Sim.things().make(Sim.defs().idOf("Things", "Melee_Longsword")));
				for (const char* Key : {"Dash", "HeroicLeap", "Whirlwind", "SteelWindStrike", "Flurry", "Guard"})
				{
					colony::AbilityCommand Tick;
					Tick.action = colony::AbilityAction::Grant;
					Tick.pawn = State->Me;
					Tick.key = Key;
					Bridge()->Submit(Tick);
				}
			}
			const int32 X = FMath::FloorToInt32(Me->x) + (Part.Slot == 26 ? 1 : Part.Slot == 32 ? 2 : 4);  // the whirlwind reaches as far as the sword and stays where it is
			const int32 Y = FMath::FloorToInt32(Me->y);
			Bridge()->Submit(colony::SpawnThingCommand{"Human", colony::CellPos{X, Y, Me->level}, 1});
			Bridge()->StepOnce();
			for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
			{
				if (View.category == colony::ThingCategory::Pawn && View.id != State->Me && !View.dead && FVector2D::Distance(FVector2D(X + 0.5, Y + 0.5), FVector2D(View.x, View.y)) < 1.0)
				{
					Bridge()->Submit(colony::SetFactionCommand{View.id, 2});
					SpellSmokeHold(Bridge(), View.id);
				}
			}
			Bridge()->StepOnce();
			Martial()->UseForTest(Part.Slot, FVector(X + 0.5, Y + 0.5, Me->z + 1.0));
		};
		Move.OnFrame = [=, this]()
		{
			const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
			const colony::MartialView* Doing = UMartialSubsystem::Find(Now, State->Me);
			State->MartialSeen += Doing ? 1 : 0;
			if (Part.Slot == 33 && Doing && Doing->left >= 0.999f && Doing->phase == static_cast<uint8>(colony::MartialPhase::Go))
			{
				// Something for it to stop: a rifle bullet from eight metres before them, one a frame till the first has struck.
				colony::Sim& Sim = *const_cast<colony::Sim*>(Bridge()->GetSim());
				const colony::ThingView* Me = Now.find(State->Me);
				if (Me)
				{
					colony::Projectile Shot;
					Shot.def = Sim.defs().idOf("Projectiles", "Bullet_AssaultRifle");
					Shot.x = Me->x + 8.0f * Doing->dx;
					Shot.y = Me->y + 8.0f * Doing->dy;
					Shot.z = Me->z + 1.2f;
					Shot.vx = -1.5f * Doing->dx;
					Shot.vy = -1.5f * Doing->dy;
					Shot.startCell = colony::CellPos{FMath::FloorToInt32(Shot.x), FMath::FloorToInt32(Shot.y), Me->level};
					entt::registry& Reg = Sim.things().registry();
					Reg.emplace<colony::Projectile>(Reg.create(), Shot);
				}
			}
		};
		Move.Ready = [=]() { return State->MartialSeen > 0; };
		Move.Verify = [=, this]()
		{
			const FMartialStats& Seen = Martial()->GetStats();
			PhaseNumbers.Add(TEXT("moveFrames"), State->MartialSeen);
			PhaseNumbers.Add(TEXT("moveHits"), Seen.Hits - State->MartialBefore.Hits);
			PhaseNumbers.Add(TEXT("moveBlur"), Seen.MostBlur);
			PhaseNumbers.Add(TEXT("moveKickFrames"), Seen.KickFrames - State->MartialBefore.KickFrames);
			PhaseNumbers.Add(TEXT("moveWallFrames"), Seen.GuardFrames - State->MartialBefore.GuardFrames);
			if (State->MartialSeen == 0)
			{
				Notes.Add(FString::Printf(TEXT("MARTIAL CHECK (record only): %s never began"), Part.Name));
			}
			else if (Seen.Hits == State->MartialBefore.Hits)
			{
				Notes.Add(FString::Printf(TEXT("MARTIAL CHECK (record only): %s struck nobody"), Part.Name));
			}
		};
		Phases.Add(MoveTemp(Move));
	}

	// Late: it tears down what stands near.
	const auto Gravity = [this]() { return GetWorld()->GetSubsystem<UGravitySubsystem>(); };
	FPhase Well;
	Well.Name = TEXT("spells_singularity");
	Well.WarmupSeconds = 0.5f;
	Well.MeasureSeconds = 5.0f;
	Well.ScreenshotAt = 4.2f;
	Well.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Gravity())
		{
			Fail(TEXT("spells_singularity: the protagonist is gone, or UGravitySubsystem did not start"));
			return;
		}
		State->WellBefore = Gravity()->GetStats();
		State->WellAt = FVector(Me->x + 10.0, Me->y - 6.0, Me->z);
		// A stone wall five metres off it, which has to lean and stand, and something that lies loose.
		colony::Sim& Sim = *const_cast<colony::Sim*>(Bridge()->GetSim());
		for (int32 I = -2; I <= 2; ++I)
		{
			const colony::CellPos Cell{FMath::FloorToInt32(State->WellAt.X) + 5, FMath::FloorToInt32(State->WellAt.Y) + I, 0};
			const colony::Entity Wall = Sim.map().inBounds(Cell) && Sim.map().buildingAt(Cell) == colony::kNoEntity ? Sim.things().spawn("Wall", Cell) : colony::kNoEntity;
			if (Wall != colony::kNoEntity)
			{
				Sim.things().registry().emplace_or_replace<colony::BuiltOf>(Wall, colony::BuiltOf{Sim.defs().idOf("Things", "BlocksGranite")});
			}
			Sim.things().spawn("WoodLog", colony::CellPos{FMath::FloorToInt32(State->WellAt.X) + I, FMath::FloorToInt32(State->WellAt.Y) - 3, 0}, 5);
		}
		Spells()->CastForTest(16, State->WellAt);
	};
	Well.OnFrame = [=, this]() { State->MostFlying = FMath::Max(State->MostFlying, static_cast<int32>(Bridge()->GetSim()->flung().bodies().size())); };
	Well.Ready = [=]() { return Gravity() && Gravity()->GetStats().Shut > State->WellBefore.Shut && Gravity()->GetFlexStats().Pieces == 0; };
	Well.Verify = [=, this]()
	{
		const FGravityStats& Seen = Gravity()->GetStats();
		const FGravityFlexStats& Leant = Gravity()->GetFlexStats();
		PhaseNumbers.Add(TEXT("wellFrames"), Seen.WellFrames - State->WellBefore.WellFrames);
		PhaseNumbers.Add(TEXT("wellSeedFrames"), Seen.SeedFrames - State->WellBefore.SeedFrames);
		PhaseNumbers.Add(TEXT("wellFlying"), State->MostFlying);
		PhaseNumbers.Add(TEXT("wellLeant"), Leant.MostPieces);
		PhaseNumbers.Add(TEXT("wellLeantCm"), Leant.FarthestCm);
		PhaseNumbers.Add(TEXT("wellWorstMs"), Seen.WorstMs);
		// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
		if (Seen.Opened == State->WellBefore.Opened)
		{
			Notes.Add(TEXT("WELL CHECK (record only): no singularity opened"));
		}
		else if (Seen.WellFrames == State->WellBefore.WellFrames)
		{
			Notes.Add(TEXT("WELL CHECK (record only): it pulled but was not drawn (M_Singularity, art step singularity-art)"));
		}
		else if (State->MostFlying == 0)
		{
			Notes.Add(TEXT("WELL CHECK (record only): it took nothing that lay loose"));
		}
		else if (Leant.MostPieces == 0 || Leant.FarthestCm < 0.5f)
		{
			Notes.Add(TEXT("WELL CHECK (record only): the wall beside it did not lean"));
		}
		else if (Leant.Pieces != 0)
		{
			Notes.Add(TEXT("WELL CHECK (record only): what leant was not put back"));
		}
	};
	Phases.Add(MoveTemp(Well));

	// Time stops for all but the caster, and runs on.
	const auto Stop = [this]() { return GetWorld()->GetSubsystem<UTimeStopSubsystem>(); };
	FPhase Still;
	Still.Name = TEXT("spells_time_stop");
	Still.WarmupSeconds = 0.5f;
	Still.MeasureSeconds = 5.0f;
	Still.ScreenshotAt = 3.0f;
	Still.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Stop())
		{
			Fail(TEXT("spells_time_stop: the protagonist is gone, or UTimeStopSubsystem did not start"));
			return;
		}
		State->StopBefore = Stop()->GetStats();
		State->StoodAt.Reset();
		State->StirredMost = 0.0f;
		Spells()->CastForTest(21, FVector(Me->x, Me->y, Me->z));
	};
	Still.OnFrame = [=, this]()
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		if (!Now.timeStop.on)
		{
			return;
		}
		const USimPawnSubsystem* Drawn = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		for (const colony::ThingView& Thing : Now.things)
		{
			if (Thing.id == State->Me || !Drawn || !Drawn->FindPawn(Thing.id))
			{
				continue;
			}
			const FVector2D At(Thing.x, Thing.y);
			const FVector2D& Was = State->StoodAt.FindOrAdd(Thing.id, At);
			State->StirredMost = FMath::Max(State->StirredMost, static_cast<float>(FVector2D::Distance(At, Was)));
		}
	};
	Still.Ready = [=]() { return Stop() && Stop()->GetStats().Runs > State->StopBefore.Runs; };
	Still.Verify = [=, this]()
	{
		const FTimeStopStats& Seen = Stop()->GetStats();
		PhaseNumbers.Add(TEXT("stopFrames"), Seen.StillFrames - State->StopBefore.StillFrames);
		PhaseNumbers.Add(TEXT("stopPace"), Seen.SlowestPace);
		PhaseNumbers.Add(TEXT("stopMarked"), Seen.MarkedMost);
		PhaseNumbers.Add(TEXT("stopStirredM"), State->StirredMost);
		// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
		if (Seen.Stops == State->StopBefore.Stops)
		{
			Notes.Add(TEXT("STOP CHECK (record only): time did not stop"));
		}
		else if (Seen.SlowestPace > 0.01f)
		{
			Notes.Add(TEXT("STOP CHECK (record only): the world's clock went on"));
		}
		else if (Seen.MarkedMost == 0)
		{
			Notes.Add(TEXT("STOP CHECK (record only): whoever stopped time was not kept in their colours"));
		}
		else if (State->StirredMost > 0.02f)
		{
			Notes.Add(TEXT("STOP CHECK (record only): somebody else moved in stopped time"));
		}
	};
	Phases.Add(MoveTemp(Still));
	// A dimensional door on open ground 20 m off, and one of the colony sent through it; both ends are on the screen or behind it.
	const auto Doors = [this]() { return GetWorld()->GetSubsystem<UPortalSubsystem>(); };
	FPhase Door;
	Door.Name = TEXT("spells_door");
	Door.WarmupSeconds = 0.5f;
	Door.MeasureSeconds = 14.0f;
	Door.ScreenshotAt = 6.0f;
	Door.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::ThingView* Me = B->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Doors())
		{
			Fail(TEXT("spells_door: the protagonist is gone, or UPortalSubsystem did not start"));
			return;
		}
		State->DoorBefore = Doors()->GetStats();
		State->bDoorSent = false;
		State->bDoorCast = false;
		State->DoorWaitFrom = B->GetCurrentSnapshot().steps;
		State->Walker = colony::kNoEntity;
		for (const colony::ThingView& Thing : B->GetCurrentSnapshot().things)
		{
			if (State->Walker == colony::kNoEntity && Thing.id != State->Me && Thing.category == colony::ThingCategory::Pawn && B->GetSim()->things().registry().all_of<colony::Colonist>(Thing.id))
			{
				State->Walker = Thing.id;
			}
		}
		if (State->Walker != colony::kNoEntity)
		{
			B->Submit(colony::DraftCommand{State->Walker, true});
			B->Submit(colony::MoveOrderCommand{State->Walker, colony::CellPos{FMath::FloorToInt32(Me->x) + 1, FMath::FloorToInt32(Me->y) - 2, 0}});
		}
	};
	Door.OnFrame = [=, this]()
	{
		// Once it is open: walk to beyond the far end. On foot that is 20 m, through it 3.
		USimSubsystem* B = Bridge();
		const colony::Snapshot& Now = B->GetCurrentSnapshot();
		const colony::ThingView* Me = Now.find(State->Me);
		const colony::ThingView* Walker = Now.find(State->Walker);
		if (!State->bDoorCast && Me && ((Walker && FVector2D::Distance(FVector2D(Walker->x, Walker->y), FVector2D(Me->x, Me->y)) < 4.0) || Now.steps - State->DoorWaitFrom > 240))
		{
			State->bDoorCast = true;  // they are here, or not coming: eight seconds are enough
			Spells()->CastForTest(28, FVector(Me->x + 20.0, Me->y + 3.0, Me->z));
		}
		const std::vector<colony::PortalPair>& Pairs = Now.portals;
		if (State->bDoorSent || Pairs.empty() || !colony::portal::passable(Pairs.back()) || State->Walker == colony::kNoEntity)
		{
			return;
		}
		State->bDoorSent = true;
		const colony::PortalEnd& Far = Pairs.back().end[1];
		B->Submit(colony::DraftCommand{State->Walker, true});
		B->Submit(colony::MoveOrderCommand{State->Walker, colony::CellPos{FMath::FloorToInt32(Far.x) + 3, FMath::FloorToInt32(Far.y), 0}});
	};
	Door.Ready = [=]() { return Doors() && Doors()->GetStats().Shut > State->DoorBefore.Shut; };
	Door.Verify = [=, this]()
	{
		const FPortalStats& Seen = Doors()->GetStats();
		PhaseNumbers.Add(TEXT("doorFrames"), Seen.EndFrames - State->DoorBefore.EndFrames);
		PhaseNumbers.Add(TEXT("doorPictures"), Seen.Captures - State->DoorBefore.Captures);
		PhaseNumbers.Add(TEXT("doorThrough"), Seen.Through - State->DoorBefore.Through);
		PhaseNumbers.Add(TEXT("doorMarked"), Seen.MarkedMost);
		PhaseNumbers.Add(TEXT("doorWorstMs"), Seen.WorstMs);
		// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
		if (Seen.Opened == State->DoorBefore.Opened)
		{
			Notes.Add(TEXT("DOOR CHECK (record only): no door opened"));
		}
		else if (Seen.EndFrames == State->DoorBefore.EndFrames)
		{
			Notes.Add(TEXT("DOOR CHECK (record only): it opened but was not drawn (M_Door, art step door-art)"));
		}
		else if (Seen.Captures == State->DoorBefore.Captures)
		{
			Notes.Add(TEXT("DOOR CHECK (record only): nothing was seen through it"));
		}
		else if (Seen.Through == State->DoorBefore.Through)
		{
			Notes.Add(TEXT("DOOR CHECK (record only): nobody went through"));
		}
	};
	Phases.Add(MoveTemp(Door));
	// And last of all: it leaves a hole. Off to the other side, on open ground.
	const auto Meteor = [this]() { return GetWorld()->GetSubsystem<UMeteorSubsystem>(); };
	FPhase Rock;
	Rock.Name = TEXT("spells_meteor");
	Rock.WarmupSeconds = 0.5f;
	Rock.MeasureSeconds = 9.5f;
	Rock.ScreenshotAt = 7.6f;
	Rock.Setup = [=, this]()
	{
		const colony::ThingView* Me = Bridge()->GetCurrentSnapshot().find(State->Me);
		if (!Me || !Meteor())
		{
			Fail(TEXT("spells_meteor: the protagonist is gone, or UMeteorSubsystem did not start"));
			return;
		}
		State->MeteorBefore = Meteor()->GetStats();
		Spells()->CastForTest(23, FVector(Me->x - 24.0, Me->y + 12.0, Me->z));
	};
	Rock.Ready = [=]() { return Meteor() && Meteor()->GetStats().Struck > State->MeteorBefore.Struck && Meteor()->GetStats().EarthFrames > State->MeteorBefore.EarthFrames; };
	Rock.Verify = [=, this]()
	{
		const FMeteorStats& Seen = Meteor()->GetStats();
		PhaseNumbers.Add(TEXT("meteorFallFrames"), Seen.FallFrames - State->MeteorBefore.FallFrames);
		PhaseNumbers.Add(TEXT("meteorTrailFrames"), Seen.TrailFrames - State->MeteorBefore.TrailFrames);
		PhaseNumbers.Add(TEXT("meteorEarthFrames"), Seen.EarthFrames - State->MeteorBefore.EarthFrames);
		PhaseNumbers.Add(TEXT("meteorLumps"), Seen.MostLumps);
		PhaseNumbers.Add(TEXT("meteorGroundLaid"), Seen.Skins - State->MeteorBefore.Skins);
		PhaseNumbers.Add(TEXT("meteorGroundTriangles"), Seen.SkinTriangles);
		PhaseNumbers.Add(TEXT("meteorWorstMs"), Seen.WorstMs);
		// New, never run on the PC: these only write it down (docs/setup/record-only-checks.md).
		if (Seen.Struck == State->MeteorBefore.Struck)
		{
			Notes.Add(TEXT("METEOR CHECK (record only): no meteor struck"));
		}
		else if (Seen.FallFrames == State->MeteorBefore.FallFrames || Seen.EarthFrames == State->MeteorBefore.EarthFrames)
		{
			Notes.Add(TEXT("METEOR CHECK (record only): it struck but was not drawn (art step meteor-art)"));
		}
		else if (Seen.MostLumps == 0)
		{
			Notes.Add(TEXT("METEOR CHECK (record only): no burning lumps came off it"));
		}
	};
	Phases.Add(MoveTemp(Rock));
}
