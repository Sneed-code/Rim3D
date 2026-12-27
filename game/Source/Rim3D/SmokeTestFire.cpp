// Smoke test `fire` (task U14): the sim's lamps, torches, fires, burning pawns, burnt ground and ash, drawn as lights, flames,
// embers, smoke and ground skins, in the game, offscreen, at night.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

#include "BlastFxSubsystem.h"
#include "FireSubsystem.h"
#include "GameFireSubsystem.h"
#include "LiveFireSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	const FVector FireSmokeOrigin(-1500000.0, 0.0, 0.0);

	struct FFireSmokeState
	{
		colony::CellPos Middle = colony::CellPos{48, 48, 0};
		int64 StepsWanted = 0;
		int64 StepsRun = 0;
		int32 MaxFlames = 0;
		int32 MaxSmoke = 0;
		int32 MaxEmbers = 0;
		int32 MaxLights = 0;
		int32 MaxParticles = 0;
		int32 MaxFireCells = 0;
		colony::Entity Torch = colony::kNoEntity;
		colony::Entity Pawn = colony::kNoEntity;
		// Live 3D fire (live-fire.md): simulations at once by tier, cells, fires it took over, bodies.
		int32 MaxLive = 0;
		int32 MaxNear = 0;
		int32 MaxWildSpots = 0;  // the wild fire kit's
		int32 MaxWildFlames = 0;
		int32 MaxWildShapes = 0;
		int32 MaxWildEmbers = 0;
		float MaxWildNear = 0.0f;
		int32 WildNearSteps = 0;
		int32 WildStockSteps = 0;
		int32 WildSmokeSteps = 0;
		int32 MaxMid = 0;
		int32 MaxFar = 0;
		int32 MaxClaims = 0;
		int32 MaxBodies = 0;
		int64 MaxCells = 0;
		colony::CellPos TreeCell = colony::CellPos{62, 48, 0};
		int32 MaxTrees = 0;
		int32 MaxBurningTrees = 0;
		int32 FluidBefore = 0;

		void Reset()
		{
			MaxFlames = MaxSmoke = MaxEmbers = MaxLights = MaxParticles = MaxFireCells = 0;
			MaxLive = MaxNear = MaxMid = MaxFar = MaxClaims = MaxBodies = MaxTrees = MaxBurningTrees = 0;
			MaxCells = 0;
			MaxWildSpots = MaxWildFlames = MaxWildShapes = MaxWildEmbers = 0;
			MaxWildNear = 0.0f;
		}
	};

	void FireSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}
}

void USmokeTestSubsystem::BuildFirePhases()
{
	const TSharedRef<FFireSmokeState> State = MakeShared<FFireSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Fire = [this]() { return GetWorld()->GetSubsystem<UFireSubsystem>(); };
	const auto SimOf = [=, this]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto At = [=](int32 DX, int32 DY) { return colony::CellPos{State->Middle.x + DX, State->Middle.y + DY, 0}; };
	const auto Spawn = [=, this](const char* Def, int32 DX, int32 DY, int32 Count = 1)
	{
		Bridge()->Submit(colony::SpawnThingCommand{Def, At(DX, DY), Count, colony::Rot4::North});
	};
	const auto Look = [=, this](int32 DX, int32 DY, float Distance, float Height, float Pitch, float Yaw)
	{
		USimSubsystem* B = Bridge();
		const FVector Target = B->SimToWorld(State->Middle.x + DX + 0.5f, State->Middle.y + DY + 0.5f, 0) + FVector(0.0, 0.0, Height);
		const FVector From = Target + FRotator(0.0f, Yaw, 0.0f).RotateVector(FVector(-Distance, 0.0, 60.0));
		ViewFrom(From, (Target - From).Rotation() + FRotator(Pitch, 0.0f, 0.0f));
	};
	const auto Advance = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim() || State->StepsRun >= State->StepsWanted)
		{
			return;
		}
		const double Start = FPlatformTime::Seconds();
		int32 Count = 0;
		while (State->StepsRun < State->StepsWanted && (FPlatformTime::Seconds() - Start) < 0.03 && Count < 300)
		{
			B->StepOnce();
			++State->StepsRun;
			++Count;
		}
	};
	const auto Watch = [=, this]()
	{
		UFireSubsystem* F = Fire();
		if (!F || !F->IsBuilt())
		{
			return;
		}
		// The flames and smoke are the blast art's flipbook when it is in (UBlastFxSubsystem::AddFlames), else the cones here.
		const UBlastFxSubsystem* Flipbook = GetWorld() ? GetWorld()->GetSubsystem<UBlastFxSubsystem>() : nullptr;
		const int32 Tongues = Flipbook ? Flipbook->GetFlameTongues() : 0;
		const int32 FlipSmoke = Flipbook ? Flipbook->GetFireSmoke() : 0;
		State->MaxFlames = FMath::Max(State->MaxFlames, F->GetParticles(EFireParticle::FlameCore) + F->GetParticles(EFireParticle::FlameMid) + F->GetParticles(EFireParticle::FlameTip) + Tongues);
		State->MaxSmoke = FMath::Max(State->MaxSmoke, F->GetParticles(EFireParticle::Smoke) + FlipSmoke);
		State->MaxEmbers = FMath::Max(State->MaxEmbers, F->GetParticles(EFireParticle::Ember));
		// The cap is on the lights held; one that lost its place still fades out for a third of a second.
		int32 HeldLights = 0;
		for (const FFireLightSlot& Light : F->GetLights())
		{
			HeldLights += Light.bLeaving ? 0 : 1;
		}
		State->MaxLights = FMath::Max(State->MaxLights, HeldLights);
		State->MaxParticles = FMath::Max(State->MaxParticles, F->GetParticleTotal());
		State->MaxFireCells = FMath::Max(State->MaxFireCells, F->GetFireCells());
		if (const UGameFireSubsystem* W = GetWorld()->GetSubsystem<UGameFireSubsystem>())
		{
			State->MaxWildSpots = FMath::Max(State->MaxWildSpots, W->GetSpots());
			State->MaxWildFlames = FMath::Max(State->MaxWildFlames, W->GetFlames());
			State->MaxWildShapes = FMath::Max(State->MaxWildShapes, W->GetShapes());
		}
		if (const UWildFireSubsystem* K = GetWorld()->GetSubsystem<UWildFireSubsystem>())
		{
			State->MaxWildEmbers = FMath::Max(State->MaxWildEmbers, K->GetEmbers());
			State->MaxWildNear = FMath::Max(State->MaxWildNear, K->GetNearShown());
			State->WildNearSteps = static_cast<int32>(K->GetNearSteps());
			State->WildStockSteps = static_cast<int32>(K->GetStockSteps());
			State->WildSmokeSteps = static_cast<int32>(K->GetSmokeSteps());
		}
		if (const ULiveFireSubsystem* L = GetWorld()->GetSubsystem<ULiveFireSubsystem>())
		{
			State->MaxLive = FMath::Max(State->MaxLive, L->GetSims());
			State->MaxNear = FMath::Max(State->MaxNear, L->GetSimsAt(ELiveFireTier::Near));
			State->MaxMid = FMath::Max(State->MaxMid, L->GetSimsAt(ELiveFireTier::Mid));
			State->MaxFar = FMath::Max(State->MaxFar, L->GetSimsAt(ELiveFireTier::Far));
			State->MaxClaims = FMath::Max(State->MaxClaims, L->GetClaims());
			State->MaxBodies = FMath::Max(State->MaxBodies, L->GetBodySims());
			State->MaxCells = FMath::Max(State->MaxCells, L->GetCells());
		}
	};
	// One line of live fire numbers for a phase (and into its result), and whether live fire is drawing (then the old
	// flames are not expected).
	const auto WildOn = [this]()
	{
		const UGameFireSubsystem* W = GetWorld()->GetSubsystem<UGameFireSubsystem>();
		return W && W->IsOn();
	};
	const auto LiveNote = [=, this](const TCHAR* Phase) -> bool
	{
		// The wild fire kit (docs/design/wild-fire.md) has the ground fire then. New (2026-12): these numbers are only written down.
		if (WildOn())
		{
			Notes.Add(FString::Printf(TEXT("%s: wild fire: %d burning spot(s), %d single flame(s), %d burning shape(s) and %d ember(s) at most; near fire shown %.2f; steps: near %d, stock %d, smoke %d"), Phase,
				State->MaxWildSpots, State->MaxWildFlames, State->MaxWildShapes, State->MaxWildEmbers, State->MaxWildNear, State->WildNearSteps, State->WildStockSteps, State->WildSmokeSteps));
			PhaseNumbers.Add(TEXT("wildSpots"), State->MaxWildSpots);
			PhaseNumbers.Add(TEXT("wildFlames"), State->MaxWildFlames);
			PhaseNumbers.Add(TEXT("wildShapes"), State->MaxWildShapes);
			PhaseNumbers.Add(TEXT("wildEmbers"), State->MaxWildEmbers);
			PhaseNumbers.Add(TEXT("wildNearShown"), State->MaxWildNear);
			PhaseNumbers.Add(TEXT("wildStockSteps"), State->WildStockSteps);
		}
		const ULiveFireSubsystem* L = GetWorld()->GetSubsystem<ULiveFireSubsystem>();
		const bool bOn = L && L->IsOn() && !L->IsArtMissing();
		Notes.Add(FString::Printf(TEXT("%s: live 3D fire %s: %d simulation(s) at most (near %d, mid %d, far %d, bodies %d), %.2f M cells, %d fire spot(s) taken over"),
			Phase, bOn ? TEXT("on") : TEXT("OFF"), State->MaxLive, State->MaxNear, State->MaxMid, State->MaxFar, State->MaxBodies, State->MaxCells / 1.0e6, State->MaxClaims));
		PhaseNumbers.Add(TEXT("liveSims"), State->MaxLive);
		PhaseNumbers.Add(TEXT("liveNear"), State->MaxNear);
		PhaseNumbers.Add(TEXT("liveMid"), State->MaxMid);
		PhaseNumbers.Add(TEXT("liveFar"), State->MaxFar);
		PhaseNumbers.Add(TEXT("liveCellsM"), State->MaxCells / 1.0e6);
		return (bOn && State->MaxClaims > 0) || WildOn();
	};

	// 1. A campfire and a torch (with fuel), a standing lamp on a generator's wire and one with no power, at night.
	FPhase Lamps;
	Lamps.Name = TEXT("fire_lamps");
	Lamps.WarmupSeconds = 7.0f;
	Lamps.MeasureSeconds = 3.0f;
	Lamps.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Fire())
		{
			Fail(TEXT("USimSubsystem or UFireSubsystem did not start"));
			return;
		}
		FireSmokeSet(TEXT("Sky.Hour"), 0.5f);
		FireSmokeSet(TEXT("Sky.DayOfYear"), 22.5f);
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		B->SetWorldOrigin(FireSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		State->Middle = colony::CellPos{48, 48, 0};
		State->Reset();
		B->SetSpeed(0);
		Spawn("Campfire", -6, 0);
		Spawn("TorchLamp", -3, 0);
		Spawn("WoodFiredGenerator", 3, -4);
		for (int32 X = 5; X <= 8; ++X)
		{
			Spawn("PowerConduit", X, -4);
		}
		Spawn("StandingLamp", 9, -4);
		Spawn("StandingLamp", 5, 4);  // no wire: dark
		B->StepOnce();
		colony::Sim* Sim = SimOf();
		for (const colony::CellPos Cell : {At(-6, 0), At(-3, 0), At(3, -4)})
		{
			const colony::Entity Building = Sim->map().buildingAt(Cell);
			if (Building == colony::kNoEntity)
			{
				Fail(FString::Printf(TEXT("fire_lamps: nothing was built at (%d, %d)"), Cell.x, Cell.y));
				continue;
			}
			if (Sim->things().registry().all_of<colony::Fuel>(Building))
			{
				Sim->jobs().fuel().add(Building, static_cast<int>(Sim->jobs().fuel().specOf(Building).capacity));
			}
			if (Cell.x == At(-3, 0).x)
			{
				State->Torch = Building;
			}
		}
		B->StepOnce();
		B->StepOnce();
		B->SetSpeed(1);
		Look(-1, -2, 760.0f, 60.0f, -3.0f, 0.0f);
	};
	Lamps.OnFrame = Watch;
	Lamps.Verify = [=, this]()
	{
		UFireSubsystem* F = Fire();
		const colony::Sim* Sim = SimOf();
		if (!F || !Sim)
		{
			return;
		}
		Notes.Add(FString::Printf(TEXT("fire_lamps: the sim lit %d lamps; %d lights, %d flames, %d embers, %d lamps with flames"), F->GetLampSources(), F->GetLights().Num(),
			State->MaxFlames, State->MaxEmbers, F->GetFlameLamps()));
		if (F->GetLampSources() != 3)
		{
			Fail(FString::Printf(TEXT("fire_lamps: %d lit lamps, wanted the campfire, the torch and the powered standing lamp (3)"), F->GetLampSources()));
		}
		if (F->GetLights().Num() < 3)
		{
			Fail(FString::Printf(TEXT("fire_lamps: %d real lights for 3 lit lamps"), F->GetLights().Num()));
		}
		int32 Warm = 0;
		for (const FFireLightSlot& Slot : F->GetLights())
		{
			if (Slot.Intensity <= 1.0f || Slot.RadiusCm < 500.0f)
			{
				Fail(FString::Printf(TEXT("fire_lamps: a light has intensity %.1f and radius %.0f cm"), Slot.Intensity, Slot.RadiusCm));
			}
			Warm += Slot.Color.R > Slot.Color.B ? 1 : 0;
		}
		if (Warm < 3)
		{
			Fail(TEXT("fire_lamps: the lamps' lights are not warm coloured"));
		}
		const bool bLiveLamps = LiveNote(TEXT("fire_lamps"));
		if (F->GetFlameLamps() != 2 || (State->MaxFlames < 8 && !bLiveLamps) || State->MaxEmbers < 1)
		{
			Fail(FString::Printf(TEXT("fire_lamps: %d lamps with flames, %d flames and %d embers at most (the campfire and the torch should burn)"), F->GetFlameLamps(), State->MaxFlames, State->MaxEmbers));
		}
		// The dark lamp (no wire) has no light near it.
		const FVector Dark = Bridge()->SimToWorld(State->Middle.x + 5.5f, State->Middle.y + 4.5f, 0);
		for (const FFireLightSlot& Slot : F->GetLights())
		{
			if (FVector::Dist2D(Slot.Position, Dark) < 60.0)
			{
				Fail(TEXT("fire_lamps: the standing lamp with no power has a light"));
			}
		}
	};
	Phases.Add(MoveTemp(Lamps));

	// 1b. The campfire close up: flames, embers and the light it throws.
	FPhase Close;
	Close.Name = TEXT("fire_campfire_close");
	Close.WarmupSeconds = 3.0f;
	Close.MeasureSeconds = 2.0f;
	Close.Setup = [=, this]() { State->Reset(); Look(-6, 0, 200.0f, 28.0f, 4.0f, 0.0f); };
	Close.OnFrame = Watch;
	Close.Verify = [=, this]()
	{
		const bool bLive = LiveNote(TEXT("fire_campfire_close"));
		if (State->MaxFlames < 6 && !bLive)
		{
			Fail(FString::Printf(TEXT("fire_campfire_close: %d flames at most at the campfire"), State->MaxFlames));
		}
	};
	Phases.Add(MoveTemp(Close));

	// 2. Wood piles set alight: flames, embers, smoke and orange light in proportion to the fire.
	FPhase Burning;
	Burning.Name = TEXT("fire_burning");
	Burning.WarmupSeconds = 14.0f;
	Burning.MeasureSeconds = 3.0f;
	Burning.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		State->Reset();
		for (int32 I = 0; I < 7; ++I)
		{
			Spawn("WoodLog", I - 3, 8, 75);
		}
		B->StepOnce();
		for (int32 I = 0; I < 7; I += 2)
		{
			B->Submit(colony::IgniteCommand{At(I - 3, 8), 0.9f, colony::kNoEntity, false});
		}
		B->StepOnce();
		B->SetSpeed(3);
		Look(0, 8, 620.0f, 50.0f, 4.0f, 0.0f);
	};
	Burning.OnFrame = Watch;
	Burning.Verify = [=, this]()
	{
		UFireSubsystem* F = Fire();
		const colony::Sim* Sim = SimOf();
		if (!F || !Sim)
		{
			return;
		}
		float SimSum = 0.0f;
		for (const auto& Pair : Sim->fire().all())
		{
			SimSum += Pair.second.size;
		}
		Notes.Add(FString::Printf(TEXT("fire_burning: the sim has %d fires (sum of sizes %.2f), drawn %d (%.2f); %d flames, %d embers, %d smoke puffs, %d lights, %d particles at most"),
			static_cast<int32>(Sim->fire().count()), SimSum, F->GetFireCells(), F->GetFireSizeSum(), State->MaxFlames, State->MaxEmbers, State->MaxSmoke, State->MaxLights, State->MaxParticles));
		if (Sim->fire().count() < 3)
		{
			Fail(FString::Printf(TEXT("fire_burning: the sim has only %d fires"), static_cast<int32>(Sim->fire().count())));
			return;
		}
		if (F->GetFireCells() < Sim->fire().count() / 2 || FMath::Abs(F->GetFireSizeSum() - SimSum) > SimSum * 0.35f + 0.3f)
		{
			Fail(FString::Printf(TEXT("fire_burning: %d cells drawn with sizes %.2f, the sim has %d with %.2f"), F->GetFireCells(), F->GetFireSizeSum(), static_cast<int32>(Sim->fire().count()), SimSum));
		}
		const bool bLive = LiveNote(TEXT("fire_burning"));
		if (WildOn() ? false : bLive ? State->MaxNear < 1 : (State->MaxFlames < 40 || State->MaxEmbers < 2 || State->MaxSmoke < 5))
		{
			Fail(FString::Printf(TEXT("fire_burning: %d flames, %d embers and %d smoke puffs at most, %d near live fires"), State->MaxFlames, State->MaxEmbers, State->MaxSmoke, State->MaxNear));
		}
		bool bFireLight = false;
		for (const FFireLightSlot& Slot : F->GetLights())
		{
			bFireLight = bFireLight || (Slot.Kind == EFireLightKind::Fire && Slot.Color.R > Slot.Color.G && Slot.Color.G > Slot.Color.B && Slot.Intensity > 8.0f);
		}
		if (!bFireLight)
		{
			Fail(TEXT("fire_burning: no orange light over the fire"));
		}
		if (State->MaxParticles > FMath::Max(1, F->GetParticleTotal()) * 40)
		{
			Fail(TEXT("fire_burning: the particle count jumped about"));
		}
	};
	Phases.Add(MoveTemp(Burning));

	// 3. A pawn on fire.
	FPhase PawnFire;
	PawnFire.Name = TEXT("fire_pawn");
	PawnFire.WarmupSeconds = 4.0f;
	PawnFire.MeasureSeconds = 3.0f;
	PawnFire.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		State->Reset();
		B->SetSpeed(0);
		Spawn("Human", -8, -6);
		B->StepOnce();
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && View.lifeStage < 0 && FMath::Abs(View.x - (State->Middle.x - 8 + 0.5f)) < 1.0f && FMath::Abs(View.y - (State->Middle.y - 6 + 0.5f)) < 1.0f)
			{
				State->Pawn = View.id;
			}
		}
		if (State->Pawn == colony::kNoEntity)
		{
			Fail(TEXT("fire_pawn: the pawn was not made"));
			return;
		}
		B->Submit(colony::IgniteCommand{colony::CellPos{State->Middle.x - 8, State->Middle.y - 6, 0}, 0.0f, State->Pawn, true});
		B->StepOnce();
		B->SetSpeed(1);
		Look(-8, -6, 330.0f, 100.0f, 0.0f, 0.0f);
	};
	PawnFire.OnFrame = [=, this]()
	{
		Watch();
		// Keep the burning pawn in the picture (it runs about; PC test 2026-12-11 had it at the edge of the frame).
		FVector Where;
		if (USimSubsystem* B = Bridge(); B && B->GetBlendedLocation(State->Pawn, Where))
		{
			const FVector Target = Where + FVector(0.0, 0.0, 100.0);
			const FVector From = Target + FVector(-330.0, -120.0, 60.0);
			ViewFrom(From, (Target - From).Rotation());
		}
	};
	PawnFire.Verify = [=, this]()
	{
		UFireSubsystem* F = Fire();
		if (!F)
		{
			return;
		}
		bool bPawnLight = false;
		for (const FFireLightSlot& Slot : F->GetLights())
		{
			bPawnLight = bPawnLight || Slot.Kind == EFireLightKind::Pawn;
		}
		Notes.Add(FString::Printf(TEXT("fire_pawn: %d burning pawn(s) drawn, a pawn light: %d, %d flames at most"), F->GetBurningPawns(), bPawnLight, State->MaxFlames));
		if (F->GetBurningPawns() < 1 || !bPawnLight)
		{
			Fail(FString::Printf(TEXT("fire_pawn: %d burning pawns drawn, pawn light %d"), F->GetBurningPawns(), bPawnLight));
		}
		if (LiveNote(TEXT("fire_pawn")) && State->MaxClaims > 0 && State->MaxBodies < 1)
		{
			Fail(TEXT("fire_pawn: live fire is on but the burning body has no simulation of its own"));
		}
	};
	Phases.Add(MoveTemp(PawnFire));

	// 4. The fires burn the wood to ash: burnt ground and ash skins, the same cells as the sim has.
	FPhase Burnt;
	Burnt.Name = TEXT("fire_burnt");
	Burnt.WarmupSeconds = 30.0f;
	Burnt.MeasureSeconds = 3.0f;
	Burnt.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		State->Reset();
		State->StepsWanted = 6 * colony::kSecondsPerHour;
		State->StepsRun = 0;
		B->SetSpeed(1);
		Look(0, 8, 560.0f, 20.0f, -10.0f, 0.0f);
	};
	Burnt.OnFrame = [=]() { Advance(); };
	Burnt.Verify = [=, this]()
	{
		UFireSubsystem* F = Fire();
		const colony::Sim* Sim = SimOf();
		if (!F || !Sim)
		{
			return;
		}
		F->SyncGround();
		const colony::Snapshot& Snapshot = Bridge()->GetCurrentSnapshot();
		const colony::DefId Ash = Sim->defs().idOf("Filth", "Ash");
		int32 AshCells = 0;
		for (const colony::FilthView& Filth : Snapshot.filth)
		{
			AshCells += Filth.def == Ash ? 1 : 0;
		}
		Notes.Add(FString::Printf(TEXT("fire_burnt: %lld of %lld steps run; the sim has %d burnt cells and %d ash piles, %d and %d drawn in %d chunk meshes (slowest %.1f ms); %d fires left"),
			State->StepsRun, State->StepsWanted, static_cast<int32>(Sim->fire().burntCells().size()), AshCells, F->GetBurntDrawn(), F->GetAshDrawn(), F->GetGroundChunks(),
			F->GetSlowestChunkMs(), static_cast<int32>(Sim->fire().count())));
		if (State->StepsRun < State->StepsWanted)
		{
			Fail(TEXT("fire_burnt: the sim did not run the six game hours in time"));
		}
		if (Sim->fire().burntCells().size() < 3 || AshCells < 2)
		{
			Fail(FString::Printf(TEXT("fire_burnt: the sim has %d burnt cells and %d ash piles after six hours"), static_cast<int32>(Sim->fire().burntCells().size()), AshCells));
		}
		if (F->GetBurntDrawn() != static_cast<int32>(Sim->fire().burntCells().size()) || F->GetAshDrawn() != AshCells)
		{
			Fail(FString::Printf(TEXT("fire_burnt: %d burnt and %d ash drawn, the sim has %d and %d"), F->GetBurntDrawn(), F->GetAshDrawn(),
				static_cast<int32>(Sim->fire().burntCells().size()), AshCells));
		}
		// Switch fireChunkTiming (12-19): the 50 ms is CPU time, so it grows by how busy the PC was (this phase's mean frame
		// over 50 ms, its 30 ms of sim steps a frame and the drawing); on an idle PC it stays 50. Off: a flat 50 ms.
		PhaseNumbers.Add(TEXT("busyFactor"), PhaseBusyFactor(50.0f));
		const double ChunkAllowed = SmokeSwitch(TEXT("fireChunkTiming")) ? 50.0 * PhaseBusyFactor(50.0f) : 50.0;
		if (F->GetSlowestChunkMs() > ChunkAllowed)
		{
			Fail(FString::Printf(TEXT("fire_burnt: a chunk of ground took %.1f ms (%.0f allowed)"), F->GetSlowestChunkMs(), ChunkAllowed));
		}
	};
	Phases.Add(MoveTemp(Burnt));

	// 4b. The same ground in daylight from above: black where it burnt, grey patches of ash.
	FPhase Day;
	Day.Name = TEXT("fire_burnt_day");
	Day.WarmupSeconds = 3.0f;
	Day.MeasureSeconds = 2.0f;
	Day.Setup = [=, this]()
	{
		FireSmokeSet(TEXT("Sky.Hour"), 11.0f);
		USimSubsystem* B = Bridge();
		B->SetSpeed(0);
		const FVector Target = B->SimToWorld(State->Middle.x + 0.5f, State->Middle.y + 8.5f, 0);
		const FVector From = Target + FVector(-1200.0, 0.0, 1800.0);
		ViewFrom(From, (Target - From).Rotation());
	};
	Phases.Add(MoveTemp(Day));

	// 5. The cost: a big fire (two hundred piles of wood alight at once), the nearest lights only, the particle cap held.
	FPhase Big;
	Big.Name = TEXT("fire_big");
	Big.WarmupSeconds = 12.0f;
	Big.MeasureSeconds = 6.0f;
	Big.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		State->Reset();
		// A fresh map: the last phases burnt the old one bare.
		FSimStartOptions Options;
		Options.Seed = 43;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		B->SetWorldOrigin(FireSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		for (int32 I = 0; I < 200; ++I)
		{
			Spawn("WoodLog", -20 + I % 20 * 2, -30 + I / 20 * 2, 75);
		}
		B->StepOnce();
		for (int32 I = 0; I < 200; ++I)
		{
			B->Submit(colony::IgniteCommand{At(-20 + I % 20 * 2, -30 + I / 20 * 2), 1.0f, colony::kNoEntity, false});
		}
		B->StepOnce();
		B->SetSpeed(1);
		Look(-1, -21, 1400.0f, 100.0f, -8.0f, 0.0f);
	};
	Big.OnFrame = Watch;
	Big.Verify = [=, this]()
	{
		UFireSubsystem* F = Fire();
		if (!F)
		{
			return;
		}
		Notes.Add(FString::Printf(TEXT("fire_big: %d fire cells drawn, %d lights, %d particles at most (cap %d)"), State->MaxFireCells, State->MaxLights, State->MaxParticles, 3500));
		if (LiveNote(TEXT("fire_big")))
		{
			static const IConsoleVariable* MaxSims = IConsoleManager::Get().FindConsoleVariable(TEXT("Fire.Live.MaxSims"));
			static const IConsoleVariable* Budget = IConsoleManager::Get().FindConsoleVariable(TEXT("Fire.Live.BudgetCells"));
			if ((MaxSims && State->MaxLive > MaxSims->GetInt() * 2 + 4) || (Budget && State->MaxCells > Budget->GetFloat() * 1.0e6 * 1.25))
			{
				Fail(FString::Printf(TEXT("fire_big: %d live simulations and %.2f M cells, over the budget"), State->MaxLive, State->MaxCells / 1.0e6));
			}
		}
		if (State->MaxFireCells < 100)
		{
			Fail(FString::Printf(TEXT("fire_big: only %d fire cells drawn"), State->MaxFireCells));
		}
		if (State->MaxParticles > 3500 + 200 || State->MaxLights > 24)
		{
			Fail(FString::Printf(TEXT("fire_big: %d particles and %d lights at once, over the caps"), State->MaxParticles, State->MaxLights));
		}
	};
	Phases.Add(MoveTemp(Big));

	// 8. The same blaze from its edge (near, mid and far fires in one view) and from 90 m off (live fire, sneed 2026-12-10:
	// "flipbooks look terrible i can tell even from a distance"), for the pictures and the GPU time of each.
	FPhase BigEdge;
	BigEdge.Name = TEXT("fire_big_edge");
	BigEdge.WarmupSeconds = 4.0f;
	BigEdge.MeasureSeconds = 5.0f;
	BigEdge.Setup = [=, this]() { State->Reset(); Look(-1, -12, 500.0f, 120.0f, -6.0f, 0.0f); };
	BigEdge.OnFrame = Watch;
	BigEdge.Verify = [=, this]() { LiveNote(TEXT("fire_big_edge")); };
	Phases.Add(MoveTemp(BigEdge));

	FPhase BigFar;
	BigFar.Name = TEXT("fire_big_far");
	BigFar.WarmupSeconds = 4.0f;
	BigFar.MeasureSeconds = 5.0f;
	BigFar.Setup = [=, this]() { State->Reset(); Look(-1, -21, 9000.0f, 300.0f, -2.0f, 0.0f); };
	BigFar.OnFrame = Watch;
	BigFar.Verify = [=, this]() { LiveNote(TEXT("fire_big_far")); };
	Phases.Add(MoveTemp(BigFar));

	// 9. Daylight, as sneed plays (sneed 2026-12-14: the fire burned out to flat white at noon, small flames were flat
	// cards, a burning tree was only a glow on its bark, the incendiary's burst a painted white blob). A grass fire, a
	// burning oak and an incendiary shell's burst, pictured at about the distances of sneed's screenshots.
	FPhase DayGrass;
	DayGrass.Name = TEXT("fire_day_grass");
	DayGrass.WarmupSeconds = 10.0f;
	DayGrass.MeasureSeconds = 3.0f;
	DayGrass.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		State->Reset();
		FSimStartOptions Options;
		Options.Seed = 44;
		Options.MapSize = 96;
		Options.bFlatMap = true;
		B->SetWorldOrigin(FireSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		FireSmokeSet(TEXT("Sky.Hour"), 13.0f);
		colony::Sim* Sim = SimOf();
		const colony::DefId Grass = Sim->defs().idOf("Things", "Plant_Grass");
		const colony::DefId Oak = Sim->defs().idOf("Things", "Plant_TreeOak");
		for (int32 DY = -5; DY <= 5; ++DY)
		{
			for (int32 DX = -5; DX <= 5; ++DX)
			{
				Sim->plants().place(At(DX, DY), Grass, 1.0f);
			}
		}
		State->TreeCell = At(14, 0);
		Sim->plants().place(State->TreeCell, Oak, 1.0f);
		B->StepOnce();
		for (const colony::CellPos& Cell : {At(0, 0), At(1, 0), At(0, 1), At(-1, -1)})
		{
			B->Submit(colony::IgniteCommand{Cell, 0.8f, colony::kNoEntity, true});
		}
		B->StepOnce();
		B->SetSpeed(1);
		Look(0, 0, 1400.0f, 120.0f, -6.0f, 0.0f);
	};
	DayGrass.OnFrame = Watch;
	DayGrass.Verify = [=, this]()
	{
		const colony::Sim* Sim = SimOf();
		Notes.Add(FString::Printf(TEXT("fire_day_grass: the sim has %d fires; look for orange and yellow flames (not white) under dark grey smoke, no flat cards"),
			Sim ? static_cast<int32>(Sim->fire().count()) : -1));
		const ULiveFireSubsystem* L = GetWorld()->GetSubsystem<ULiveFireSubsystem>();
		if (L)
		{
			PhaseNumbers.Add(TEXT("liveGain"), L->GetBrightness());
		}
		if (LiveNote(TEXT("fire_day_grass")) && State->MaxFlames > 0)
		{
			Fail(FString::Printf(TEXT("fire_day_grass: live fire is on but %d old flames (flipbook tongues or cones) were drawn"), State->MaxFlames));
		}
	};
	Phases.Add(MoveTemp(DayGrass));

	FPhase Tree;
	Tree.Name = TEXT("fire_tree");
	Tree.WarmupSeconds = 14.0f;
	Tree.MeasureSeconds = 3.0f;
	Tree.Setup = [=, this]()
	{
		State->Reset();
		Bridge()->Submit(colony::IgniteCommand{State->TreeCell, 1.0f, colony::kNoEntity, true});
		Look(14, 0, 1900.0f, 450.0f, -2.0f, 35.0f);
	};
	Tree.OnFrame = [=, this]()
	{
		Watch();
		// Keep the tree alight for the picture (the sim may burn it out or the grass fire may pass).
		if (colony::Sim* Sim = SimOf(); Sim && Sim->plants().has(State->TreeCell) && PhaseTime > 1.0f && Sim->fire().count() < 400)
		{
			Bridge()->Submit(colony::IgniteCommand{State->TreeCell, 1.0f, colony::kNoEntity, true});
		}
		if (const ULiveFireSubsystem* L = GetWorld()->GetSubsystem<ULiveFireSubsystem>())
		{
			State->MaxTrees = FMath::Max(State->MaxTrees, L->GetTreeSims());
		}
		if (const UFireSubsystem* F = Fire())
		{
			State->MaxBurningTrees = FMath::Max(State->MaxBurningTrees, F->GetBurningTrees());
		}
	};
	Tree.Verify = [=, this]()
	{
		const colony::Sim* Sim = SimOf();
		const bool bStanding = Sim && Sim->plants().has(State->TreeCell) && Sim->plants().isTree(State->TreeCell);
		Notes.Add(FString::Printf(TEXT("fire_tree: tree standing %d, %d burning tree(s) drawn, %d live tree simulation(s) at most; look for flames off the trunk and crown, smoke and black char"),
			bStanding ? 1 : 0, State->MaxBurningTrees, State->MaxTrees));
		PhaseNumbers.Add(TEXT("treeSims"), State->MaxTrees);
		if (State->MaxBurningTrees < 1)
		{
			Fail(TEXT("fire_tree: the burning oak was never drawn as a burning tree"));
		}
		const ULiveFireSubsystem* L = GetWorld()->GetSubsystem<ULiveFireSubsystem>();
		if (!WildOn() && L && L->IsOn() && !L->IsArtMissing() && State->MaxTrees < 1)
		{
			Fail(TEXT("fire_tree: live fire is on but the burning tree got no simulation of its own"));
		}
	};
	Phases.Add(MoveTemp(Tree));

	FPhase Burst;
	Burst.Name = TEXT("fire_incendiary");
	Burst.WarmupSeconds = 0.1f;
	Burst.MeasureSeconds = 1.2f;
	Burst.ScreenshotAt = 0.6f;
	Burst.Setup = [=, this]()
	{
		State->Reset();
		UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
		State->FluidBefore = Fx ? Fx->GetFluidBlasts() : 0;
		USimSubsystem* B = Bridge();
		const colony::CellPos Cell = At(-14, 6);
		Look(-14, 6, 1500.0f, 150.0f, -6.0f, 0.0f);
		B->Submit(colony::ExplodeCommand{Cell.x + 0.5f, Cell.y + 0.5f, 2.3f, 10.0f, "Burn", 0.0f, "Shell_Incendiary"});
	};
	Burst.OnFrame = Watch;
	Burst.Verify = [=, this]()
	{
		const UBlastFxSubsystem* Fx = GetWorld()->GetSubsystem<UBlastFxSubsystem>();
		const int32 Live = Fx ? Fx->GetFluidBlasts() - State->FluidBefore : 0;
		Notes.Add(FString::Printf(TEXT("fire_incendiary: %d live fireball(s), %d burning pools; look for a rolling orange fireball with black smoke, not a white blob"), Live,
			Fx ? Fx->GetFuelPools() : -1));
		const ULiveFireSubsystem* L = GetWorld()->GetSubsystem<ULiveFireSubsystem>();
		if (L && L->IsOn() && !L->IsArtMissing() && Live < 1)
		{
			Fail(TEXT("fire_incendiary: live fire is on but the incendiary's burst was not a live fireball"));
		}
	};
	Phases.Add(MoveTemp(Burst));

	FPhase BurstLate;
	BurstLate.Name = TEXT("fire_incendiary_burning");
	BurstLate.WarmupSeconds = 2.5f;
	BurstLate.MeasureSeconds = 2.0f;
	BurstLate.Setup = [=, this]() { State->Reset(); };
	BurstLate.OnFrame = Watch;
	BurstLate.Verify = [=, this]()
	{
		if (LiveNote(TEXT("fire_incendiary_burning")) && State->MaxFlames > 0)
		{
			Fail(FString::Printf(TEXT("fire_incendiary_burning: live fire is on but %d old flame cards were drawn"), State->MaxFlames));
		}
		FireSmokeSet(TEXT("Sky.Hour"), -1.0f);
		FireSmokeSet(TEXT("Sky.DayOfYear"), -1.0f);
	};
	Phases.Add(MoveTemp(BurstLate));
}
