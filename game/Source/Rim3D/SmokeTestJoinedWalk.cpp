// Smoke test `joinedwalk` (docs/design/joined-world.md): the player's own colonist runs over the line onto the next tile of one
// connected world and back, then takes the train out of Thalassa over the next line. Nothing may jump or stop: it notes the longest
// frame round each crossing beside the usual one, and the log names what took it ("stat dumphitches").
#include "SmokeTest.h"

#include "AnimalSubsystem.h"
#include "BuildingSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "HorizonSubsystem.h"
#include "JoinedPictures.h"
#include "PawnSubsystem.h"
#include "ProcDressSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "RailwaySubsystem.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trains.h"
#include "ColonySim/Water.h"
#include "ColonySim/World.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"

#include <string>

namespace
{
	const FVector JoinedWalkOrigin(-2900000.0, 1500000.0, 0.0);
	constexpr int32 JoinedWalkMapSize = 1000;
	/** Metres before and behind the line that have to be free to run. */
	constexpr float JoinedWalkBefore = 34.0f;
	constexpr float JoinedWalkBehind = 30.0f;
	/** Frames looked at on each side of a crossing. */
	constexpr double JoinedWalkAround = 1.5;
	/** Worse than this is a fault; how much less it should be is for the eye (the notes give the number). */
	constexpr double JoinedWalkWorstMs = 400.0;
	constexpr double JoinedWalkLongestStep = 0.4;  // the engine moves the world at most this many seconds in one frame

	struct FJoinedWalkFrame
	{
		double At = 0.0;
		double Ms = 0.0;
		/** How far the camera went in it, cm, past what the running explains. */
		double Jump = 0.0;
	};

	struct FJoinedWalkState
	{
		int32 Tile = -1;
		int32 DX = 0;
		int32 DY = 0;
		float X = 0.0f;
		float Y = 0.0f;
		float Yaw = 0.0f;
		int32 LandGeneration = 0;
		int32 HorizonBuilds = 0;
		const ASimPawnActor* Body = nullptr;
		/** Somebody who stays behind on the colony's land, by the line, and the body they were drawn with. */
		colony::Entity Friend = colony::kNoEntity;
		const ASimPawnActor* FriendBody = nullptr;
		TArray<FJoinedWalkFrame> Frames;
		/** When the picture stood by the line, with the colonist in hand: what takes long before that is the start of the game. */
		double ReadyAt = 0.0;
		double Last = 0.0;
		/** Seconds between the two frames before. */
		double LastTook = 0.0;
		FVector LastCamera = FVector::ZeroVector;
		double CrossedAt = 0.0;
		int32 SeenTile = -1;
		/** How fast the camera may go, cm a second. */
		double Pace = 1000.0;
		int32 TrainTo = -1;
		/** How many crossings had a picture that stood still. */
		int32 Stalls = 0;
	};

	/** Which neighbour a place of the colony's land belongs to, -1 for none. */
	int32 JoinedWalkTileAt(const colony::Sim& Sim, float X, float Y)
	{
		for (int32 Dir = 0; Dir < 8; ++Dir)
		{
			const int32 Tile = Sim.world()->neighbour(Sim.world()->startTile(), Dir);
			int OX = 0;
			int OY = 0;
			int Size = 0;
			if (Tile >= 0 && Sim.world()->canVisit(Tile) && Sim.tilePlace(Tile, OX, OY, Size) && X >= OX && Y >= OY && X < OX + Size && Y < OY + Size)
			{
				return Tile;
			}
		}
		return -1;
	}

	bool JoinedWalkFindLane(const colony::Sim& Sim, FJoinedWalkState& State)
	{
		const float Half = static_cast<float>(Sim.map().width()) * 0.5f;
		static const int32 Ways[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		for (const int32(&Way)[2] : Ways)
		{
			for (int32 K = 0; K < 440; ++K)
			{
				const float Side = static_cast<float>(K % 2 == 0 ? K / 2 : -(K / 2)) * 2.0f + 0.5f;
				const auto At = [&](float Along) { return FVector2f(Half + Way[0] * Along + (Way[0] == 0 ? Side : 0.0f), Half + Way[1] * Along + (Way[1] == 0 ? Side : 0.0f)); };
				const FVector2f Far = At(Half + JoinedWalkBehind);
				const int32 Tile = JoinedWalkTileAt(Sim, Far.X, Far.Y);
				bool bClear = Tile >= 0;
				for (float A = Half - JoinedWalkBefore; A < Half + JoinedWalkBehind && bClear; A += 0.5f)
				{
					const FVector2f P = At(A);
					bClear = colony::swimmerFitsAt(Sim.map(), P.X, P.Y, 0.6f, 0);
				}
				if (bClear)
				{
					const FVector2f Start = At(Half - JoinedWalkBefore + 1.0f);
					State.Tile = Tile;
					State.DX = Way[0];
					State.DY = Way[1];
					State.X = Start.X;
					State.Y = Start.Y;
					State.Yaw = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Way[1]), static_cast<float>(Way[0])));
					return true;
				}
			}
		}
		return false;
	}
}

void USmokeTestSubsystem::BuildJoinedWalkPhases()
{
	const TSharedRef<FJoinedWalkState> State = MakeShared<FJoinedWalkState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Terrain = [this]() { return GetWorld()->GetSubsystem<UTerrainSubsystem>(); };
	const auto Horizon = [this]() { return GetWorld()->GetSubsystem<UHorizonSubsystem>(); };

	const auto Forget = [=]()
	{
		State->Frames.Reset();
		State->Last = 0.0;
		State->LastTook = 0.0;
		State->CrossedAt = 0.0;
		State->SeenTile = Bridge()->GetViewedTile();
	};
	const auto Run = [=, this](float Yaw)
	{
		AProtagonistPawn* const Body = Prot()->GetBody();
		if (!Body)
		{
			Fail(TEXT("joinedwalk: nobody in hand"));
			return;
		}
		Body->Look(FMath::FindDeltaAngleDegrees(Body->GetYaw(), Yaw), 0.0f);
		Forget();
		const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		State->Body = Pawns ? Pawns->FindPawn(Prot()->GetControlled()) : nullptr;
		Body->SetScriptedInput(0.0, 1.0, false, false);
		if (GEngine)
		{
			GEngine->Exec(GetWorld(), TEXT("t.HitchFrameTimeThreshold 40"));
			GEngine->Exec(GetWorld(), TEXT("stat dumphitches -start"));
		}
	};
	// The longest frames of a whole phase, wherever they fell: the next tile is drawn before the line, the rest of it after.
	const auto NoteLongest = [=, this](const TCHAR* Name)
	{
		TArray<FJoinedWalkFrame> Longest = State->Frames;
		Longest.Sort([](const FJoinedWalkFrame& A, const FJoinedWalkFrame& B) { return A.Ms > B.Ms; });
		FString Text = FString::Printf(TEXT("%s: longest frames of all %d:"), Name, Longest.Num());
		for (int32 I = 0; I < FMath::Min(3, Longest.Num()); ++I)
		{
			Text += FString::Printf(TEXT(" %.0f ms"), Longest[I].Ms);
			if (State->CrossedAt > 0.0)
			{
				Text += FString::Printf(TEXT(" (%+.1f s from the line)"), Longest[I].At - State->CrossedAt);
			}
		}
		if (const UProcDressSubsystem* const Dress = GetWorld()->GetSubsystem<UProcDressSubsystem>())
		{
			const FProcDressStats& Land = Dress->GetStats();
			Text += FString::Printf(TEXT("; the land's dressing %s, %lld pieces, %.0f ms of work in %d frames, %.0f ms at most in one go"),
				Dress->IsCatchingUp() ? TEXT("still coming") : TEXT("stands"), Land.Instances, Land.FullBuildMs, Land.BuildFrames, Land.SlowestStepMs);
		}
		Notes.Add(Text);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Text);
	};
	const auto Watch = [=, this]()
	{
		const double Now = FPlatformTime::Seconds();
		const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
		const FVector Camera = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		if (State->Last > 0.0)
		{
			FJoinedWalkFrame Frame;
			Frame.At = Now;
			Frame.Ms = (Now - State->Last) * 1000.0;
			// Nobody runs faster than 10 m/s, no train than 40; the camera trails a little and catches up. The camera seen here was
			// placed in the frame before, by that frame's length: after one slow frame the way of it shows only now.
			const double Took = FMath::Max(Now - State->Last, State->LastTook);
			Frame.Jump = FMath::Max(0.0, FVector::Dist(Camera, State->LastCamera) - FMath::Min(Took, JoinedWalkLongestStep) * State->Pace);
			State->LastTook = Now - State->Last;
			State->Frames.Add(Frame);
		}
		State->Last = Now;
		State->LastCamera = Camera;
		if (State->CrossedAt == 0.0 && Bridge()->GetViewedTile() != State->SeenTile)
		{
			State->CrossedAt = Now;
		}
	};
	const auto Judge = [=, this](const TCHAR* Name, int32 WantTile)
	{
		if (AProtagonistPawn* const Body = Prot()->GetBody())
		{
			Body->ClearScriptedInput();
		}
		if (GEngine)
		{
			GEngine->Exec(GetWorld(), TEXT("stat dumphitches -stop"));
		}
		if (Bridge()->GetViewedTile() != WantTile || State->CrossedAt == 0.0)
		{
			Fail(FString::Printf(TEXT("%s: not over the line (tile %d drawn, %d wanted)"), Name, Bridge()->GetViewedTile(), WantTile));
			return;
		}
		TArray<double> Usual;
		double Worst = 0.0;
		double Jump = 0.0;
		int32 Over50 = 0;
		for (const FJoinedWalkFrame& Frame : State->Frames)
		{
			if (FMath::Abs(Frame.At - State->CrossedAt) > JoinedWalkAround)
			{
				Usual.Add(Frame.Ms);
				continue;
			}
			Worst = FMath::Max(Worst, Frame.Ms);
			Jump = FMath::Max(Jump, Frame.Jump);
			Over50 += Frame.Ms > 50.0 ? 1 : 0;
		}
		Usual.Sort();
		const double Median = Usual.IsEmpty() ? 0.0 : Usual[Usual.Num() / 2];
		const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const bool bSameBody = State->Body != nullptr && Pawns && Pawns->FindPawn(Prot()->GetControlled()) == State->Body;
		const FString Line = FString::Printf(
			TEXT("%s: longest frame at the line %.0f ms (usual %.0f ms), %d frames over 50 ms, camera jump %.0f cm, same body %s, ground swap %.1f ms, ground ahead at most %.1f ms a frame"),
			Name, Worst, Median, Over50, Jump, bSameBody ? TEXT("yes") : TEXT("no"), Terrain()->GetSlowestTakeOverMs(), Terrain()->GetSlowestAheadMs());
		Notes.Add(Line);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		NoteLongest(Name);
		if (const int32 Worn = static_cast<int32>(Bridge()->GetSim()->apparel().worn(Prot()->GetControlled()).size()); Worn != 2 && (WantTile == -1 || WantTile == State->Tile))
		{
			Fail(FString::Printf(TEXT("%s: the colonist has %d pieces of clothing on, 2 wanted"), Name, Worn));
		}
		if (!Prot()->IsDirectMode())
		{
			Fail(FString::Printf(TEXT("%s: the player lost hold of the colonist"), Name));
		}
		if (!bSameBody)
		{
			Fail(FString::Printf(TEXT("%s: the colonist's body was made again"), Name));
		}
		if (Jump > 150.0)
		{
			Fail(FString::Printf(TEXT("%s: the camera jumped %.0f cm"), Name, Jump));
		}
		// The PC itself can freeze once, just then. Our own work at the line is the same every time: it shows in the ground's own
		// clock, or as a second crossing that stands still.
		const double Ours = FMath::Max(Terrain()->GetSlowestTakeOverMs(), Terrain()->GetSlowestAheadMs());
		if (Worst > JoinedWalkWorstMs && (++State->Stalls >= 2 || Ours > JoinedWalkWorstMs))
		{
			// Only written down until it has been good once on the PC (docs/setup/record-only-checks.md): nobody has measured a line yet.
			FailFluid(FString::Printf(TEXT("%s: the picture stood still for %.0f ms (the ground's part %.0f ms, %d crossings so far)"), Name, Worst, Ours, State->Stalls));
		}
		if (Bridge()->GetLandGeneration() != State->LandGeneration || Horizon()->GetStats().Builds != State->HorizonBuilds)
		{
			Fail(FString::Printf(TEXT("%s: the land round the map was made again"), Name));
		}
	};

	// 1. A connected world, the colonist by the line, the next tile's ground drawn ahead.
	{
		FPhase Phase;
		Phase.Name = TEXT("joinedwalk_start");
		Phase.WarmupSeconds = 6.0f;
		Phase.MeasureSeconds = 3.0f;
		Phase.Setup = [=, this]()
		{
			USimSubsystem* const B = Bridge();
			if (!B || !Prot() || !Terrain() || !Horizon())
			{
				Fail(TEXT("joinedwalk: a subsystem did not start"));
				return;
			}
			FSimStartOptions Options;
			Options.Seed = 42;
			Options.MapSize = JoinedWalkMapSize;
			Options.Scenario = TEXT("Crashlanded");
			Options.bWorld = true;
			Options.bJoined = true;
			B->SetWorldOrigin(JoinedWalkOrigin);
			if (!B->StartSim(Options) || !B->IsJoined())
			{
				Fail(TEXT("joinedwalk: the connected world did not start"));
				return;
			}
			colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetColonySim());
			if (!JoinedWalkFindLane(*Sim, *State))
			{
				Fail(TEXT("joinedwalk: no clear way over any side of the map"));
				return;
			}
			const colony::Entity Me = Prot()->FindProtagonist();
			if (Me == colony::kNoEntity)
			{
				Fail(TEXT("joinedwalk: no main character"));
				return;
			}
			Sim->jobs().interrupt(Me, "test");
			colony::Position& At = Sim->things().registry().get<colony::Position>(Me);
			At.x = State->X;
			At.y = State->Y;
			// Seed 42's main character is a nudist and lands with nothing on. Dressed, the pictures show whether clothes come over the line.
			const colony::DefId Cloth = Sim->defs().idOf("Things", "Cloth");
			for (const char* const Name : {"Apparel_TShirt", "Apparel_Pants"})
			{
				std::string Why;
				const colony::Entity Piece = Sim->apparel().make(Sim->defs().idOf("Things", Name), Cloth, -1, colony::CellPos{FMath::FloorToInt32(At.x), FMath::FloorToInt32(At.y), 0}, &Why);
				if (Piece == colony::kNoEntity || !Sim->apparel().putOn(Me, Piece, Why))
				{
					Fail(FString::Printf(TEXT("joinedwalk: the main character can't be dressed: %s"), UTF8_TO_TCHAR(Why.c_str())));
				}
			}
			// Another colonist stands a few metres behind, to be seen from the other side.
			for (const auto [E, C] : Sim->things().registry().view<const colony::Colonist>().each())
			{
				if (E != Me && Sim->things().spawned(E) && State->Friend == colony::kNoEntity)
				{
					State->Friend = E;
				}
			}
			if (State->Friend != colony::kNoEntity)
			{
				Sim->jobs().interrupt(State->Friend, "test");
				colony::Position& FriendAt = Sim->things().registry().get<colony::Position>(State->Friend);
				FriendAt.x = State->X + 3.0f * State->DX + 1.5f * State->DY;
				FriendAt.y = State->Y + 3.0f * State->DY + 1.5f * State->DX;
				colony::DraftCommand Draft;
				Draft.pawn = State->Friend;
				Draft.drafted = true;
				B->Submit(Draft);
			}
			B->StepOnce();
			if (!Prot()->EnterDirectMode(Me))
			{
				Fail(TEXT("joinedwalk: could not take the colonist in hand"));
			}
			State->LandGeneration = B->GetLandGeneration();
		};
		Phase.OnFrame = [=]()
		{
			if (State->ReadyAt == 0.0 && Horizon()->IsBuilt() && !Horizon()->IsBusy())
			{
				State->ReadyAt = FPlatformTime::Seconds();
				Forget();
			}
			if (State->ReadyAt > 0.0)
			{
				Watch();
			}
		};
		Phase.Ready = [=]()
		{
			TArray<FTerrainPictureRect> Rects;
			Terrain()->GetJoinedPictures(Rects);
			return Rects.ContainsByPredicate([&](const FTerrainPictureRect& R) { return R.Tile == State->Tile; }) && Horizon()->IsBuilt() && !Horizon()->IsBusy();
		};
		Phase.Verify = [=, this]()
		{
			NoteLongest(TEXT("joinedwalk_start"));
			TArray<FTerrainPictureRect> Rects;
			Terrain()->GetJoinedPictures(Rects);
			State->HorizonBuilds = Horizon()->GetStats().Builds;
			Notes.Add(FString::Printf(TEXT("joinedwalk_start: tile %d lies ahead, %d tiles drawn ahead"), State->Tile, Rects.Num()));
			if (!Rects.ContainsByPredicate([&](const FTerrainPictureRect& R) { return R.Tile == State->Tile; }))
			{
				Fail(TEXT("joinedwalk_start: the next tile's ground was not drawn ahead"));
			}
			const UJoinedPictureSubsystem* const Stills = GetWorld()->GetSubsystem<UJoinedPictureSubsystem>();
			const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			State->FriendBody = Pawns ? Pawns->FindPawn(State->Friend) : nullptr;
			Notes.Add(FString::Printf(TEXT("joinedwalk_start: %d drawings of what is built on the next tile"), Stills ? Stills->GetAheadCount(State->Tile) : 0));
			if (!Stills || Stills->GetAheadCount(State->Tile) < 1)
			{
				Fail(TEXT("joinedwalk_start: what is built on the next tile was not drawn ahead"));
			}
			if (!State->FriendBody)
			{
				Fail(TEXT("joinedwalk_start: the friend is not drawn"));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}
	// 2. Over the line at a run.
	{
		FPhase Phase;
		Phase.Name = TEXT("joinedwalk_over");
		Phase.WarmupSeconds = 0.5f;
		Phase.MeasureSeconds = 10.0f;
		Phase.ScreenshotAt = 9.0f;
		Phase.Setup = [=]() { Run(State->Yaw); };
		Phase.OnFrame = Watch;
		Phase.Verify = [=]() { Judge(TEXT("joinedwalk_over"), State->Tile); };
		Phases.Add(MoveTemp(Phase));
	}
	// 3. Looking back at the colony's land from over there.
	{
		FPhase Phase;
		Phase.Name = TEXT("joinedwalk_back_view");
		Phase.WarmupSeconds = 2.0f;
		Phase.MeasureSeconds = 2.0f;
		Phase.Setup = [=]()
		{
			Forget();
			if (AProtagonistPawn* const Body = Prot()->GetBody())
			{
				Body->Look(FMath::FindDeltaAngleDegrees(Body->GetYaw(), State->Yaw + 180.0f), 0.0f);
			}
		};
		Phase.OnFrame = Watch;
		Phase.Verify = [=, this]()
		{
			NoteLongest(TEXT("joinedwalk_back_view"));
			const UJoinedPictureSubsystem* const Stills = GetWorld()->GetSubsystem<UJoinedPictureSubsystem>();
			Notes.Add(FString::Printf(TEXT("joinedwalk_back_view: %d still pictures of the colony kept, %d grounds"), Stills ? Stills->GetKeptCount() : 0, Terrain()->GetPictureCount()));
			if (!Stills || !Stills->HasPicture(-1) || Terrain()->GetPictureCount() < 1)
			{
				Fail(TEXT("joinedwalk_back_view: the colony is not to be seen from the next tile"));
			}
			const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			const USimAnimalSubsystem* const Animals = GetWorld()->GetSubsystem<USimAnimalSubsystem>();
			Notes.Add(FString::Printf(TEXT("joinedwalk_back_view: %d people and %d animals drawn over the line"), Pawns ? Pawns->GetBeyondCount() : 0, Animals ? Animals->GetBeyondCount() : 0));
			if (!State->FriendBody || !Pawns || Pawns->FindBeyond(-1, State->Friend) != State->FriendBody)
			{
				Fail(TEXT("joinedwalk_back_view: the friend who stayed behind is gone, or was made again"));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}
	// 4. And home again.
	{
		FPhase Phase;
		Phase.Name = TEXT("joinedwalk_home");
		Phase.WarmupSeconds = 0.5f;
		Phase.MeasureSeconds = 10.0f;
		Phase.ScreenshotAt = 9.0f;
		Phase.Setup = [=]() { Run(State->Yaw + 180.0f); };
		Phase.OnFrame = Watch;
		Phase.Verify = [=]() { Judge(TEXT("joinedwalk_home"), -1); };
		Phases.Add(MoveTemp(Phase));
	}
	// 5. On the train out of Thalassa, with the next line a few seconds ahead.
	{
		FPhase Phase;
		Phase.Name = TEXT("joinedwalk_train");
		Phase.WarmupSeconds = 15.0f;
		Phase.MeasureSeconds = 1.0f;
		Phase.Setup = [=, this]()
		{
			USimSubsystem* const B = Bridge();
			UColonyHudSubsystem* const Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
			const int32 City = colony::cityTile(*B->GetColonySim()->world(), B->GetColonySim()->defs());
			Hud->ToggleDevOption(true);
			Hud->ToggleDevOption(false);
			if (City < 0 || !Hud->DevTravelTo(City))
			{
				Fail(TEXT("joinedwalk_train: no city, or the travel was refused"));
				return;
			}
			B->StepOnce();
			// Wait for a train that leaves the city to stand at the platform.
			colony::TrainSeat Door;
			std::uint32_t Craft = 0;
			for (int32 I = 0; I < 20000 && Craft == 0; ++I)
			{
				B->StepOnce();
				const colony::TrainSystem* const Trains = B->GetSim()->trains();
				if (!Trains)
				{
					break;
				}
				for (const colony::TrainView& Train : Trains->trains())
				{
					if (Train.standing && Train.outward && Trains->seatAt(colony::TrainSystem::craftOf(Train), 14, Door))
					{
						Craft = colony::TrainSystem::craftOf(Train);
					}
				}
			}
			const colony::Entity Me = Prot()->FindProtagonist();
			if (Craft == 0 || Me == colony::kNoEntity)
			{
				Fail(TEXT("joinedwalk_train: no train came, or nobody is there to take it"));
				return;
			}
			colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
			Sim->jobs().interrupt(Me, "test");
			colony::Position& At = Sim->things().registry().get<colony::Position>(Me);
			At.x = Door.pose.x - Door.pose.dirY * 2.6f;
			At.y = Door.pose.y + Door.pose.dirX * 2.6f;
			At.level = 0;
			if (!Prot()->IsDirectMode() && !Prot()->EnterDirectMode(Me))
			{
				Fail(TEXT("joinedwalk_train: could not take the colonist in hand"));
				return;
			}
			colony::RideCommand Ride;
			Ride.pawn = Me;
			Ride.craft = Craft;
			B->Submit(Ride);
			B->StepOnce();
			if (!B->GetSim()->riding().of(Me))
			{
				Fail(TEXT("joinedwalk_train: the colonist did not get on"));
			}
			// The game waits while the city is loaded: in slow frames the train would be over the line before the next phase looks.
			B->SetSpeed(0);
		};
		Phase.Verify = []() {};
		Phases.Add(MoveTemp(Phase));
	}
	// 6. Over the line on the train.
	{
		FPhase Phase;
		Phase.Name = TEXT("joinedwalk_train_over");
		Phase.WarmupSeconds = 0.5f;
		Phase.MeasureSeconds = 14.0f;
		Phase.ScreenshotAt = 12.0f;
		Phase.Setup = [=, this]()
		{
			USimSubsystem* const B = Bridge();
			State->TrainTo = -1;
			for (int32 I = 0; I < 6000 && State->TrainTo < 0; ++I)
			{
				B->StepOnce();
				const colony::Rider* const On = B->GetSim()->riding().of(Prot()->GetControlled());
				colony::TrainSeat Seat;
				if (!On || !B->GetSim()->trains()->seatAt(On->craft, On->seat, Seat))
				{
					break;
				}
				const colony::RailRoute& Route = B->GetSim()->railway()->routes[static_cast<size_t>(Seat.route)];
				const float Left = Seat.speed < 0.0f ? Seat.s : Route.length() - Seat.s;
				const int32 Dir = Seat.speed < 0.0f ? Route.from : Route.to;
				if (!Seat.standing && Dir >= 0 && Left < 200.0f)
				{
					State->TrainTo = B->GetColonySim()->world()->neighbour(B->GetViewedTile(), Dir);
				}
			}
			if (State->TrainTo < 0)
			{
				Fail(TEXT("joinedwalk_train_over: the train never came near the line"));
				return;
			}
			B->SetSpeed(1);
			State->LandGeneration = B->GetLandGeneration();
			State->HorizonBuilds = Horizon()->GetStats().Builds;
			State->Pace = 4000.0;
			State->Frames.Reset();
			State->Last = 0.0;
			State->LastTook = 0.0;
			State->CrossedAt = 0.0;
			State->SeenTile = B->GetViewedTile();
			const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			State->Body = Pawns ? Pawns->FindPawn(Prot()->GetControlled()) : nullptr;
		};
		Phase.OnFrame = Watch;
		Phase.Verify = [=, this]()
		{
			Judge(TEXT("joinedwalk_train_over"), State->TrainTo);
			const colony::Rider* const Aboard = Bridge()->GetSim()->riding().of(Prot()->GetControlled());
			if (!Aboard)
			{
				Fail(TEXT("joinedwalk_train_over: the colonist is no longer on the train"));
				return;
			}
			// The carriage from the inside. Only written down until it has been good once on the PC (docs/setup/record-only-checks.md).
			int32 Strangers = 0;
			for (const auto [E, Folk] : Bridge()->GetSim()->things().registry().view<const colony::TrainFolk>().each())
			{
				Strangers += Folk.craft == Aboard->craft && E != colony::kNoEntity ? 1 : 0;
			}
			FTransform Carriage;
			const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
			const bool bCarriage = Player && Player->PlayerCameraManager && URailwaySubsystem::GetCarriage(*Bridge(), Aboard->craft, Aboard->seat, Carriage);
			const FVector Eye = bCarriage ? Carriage.InverseTransformPosition(Player->PlayerCameraManager->GetCameraLocation()) : FVector::ZeroVector;
			const URailwaySubsystem* const Rails = GetWorld()->GetSubsystem<URailwaySubsystem>();
			Notes.Add(FString::Printf(TEXT("joinedwalk_train_over: %d strangers aboard, %d open cars drawn, the camera at %.0f %.0f %.0f in the carriage, %s"), Strangers,
				Rails ? Rails->GetStats().OpenCars : -1, Eye.X, Eye.Y, Eye.Z, bCarriage && URailwaySubsystem::IsInCarriage(Eye, 2.0) ? TEXT("inside") : TEXT("OUTSIDE")));
		};
		Phases.Add(MoveTemp(Phase));
	}
}
