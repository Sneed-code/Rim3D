// Smoke test `newgame` (docs/design/new-game.md): the title screen, the scenario page, then a Crash Landed start on a
// random tropical site straight into "You" (the creator's default woman, naked), the same with clothes on and spinning,
// "Your companions" (traits and skills, after random traits), its Looks tab after a reroll, and the landing; one
// screenshot each, at 1080p, UI included.
#include "SmokeTest.h"

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"
#include "RHI.h"

#include "ColonyHudSubsystem.h"
#include "CrashIntroSubsystem.h"
#include "HorizonSubsystem.h"
#include "CreatorPeople.h"
#include "LifelikePeople.h"
#include "MetaHumanEyes.h"
#include "RaceArt.h"
#include "PawnActor.h"
#include "PawnLipSync.h"
#include "PawnFaceMocap.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "SkinDetailSubsystem.h"
#include "SoundSubsystem.h"
#include "TerrainSubsystem.h"
#include "TitleStage.h"
#include "UnrealClient.h"

#include "ColonySim/BodyLife.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>
#include <vector>

namespace
{
	const FVector NewGameSmokeOrigin(-820000.0, 0.0, 0.0);

	struct FNewGameSmokeState
	{
		int32 FramesBefore = 0;
		std::string RerolledName;
		std::string YourLook;  // your creator text before the first stranger's hair style changed
		// Lip sync phases: what the speaker's mouth did over the line.
		int32 LipFrames = 0;
		int32 LipSpeaking = 0;
		int32 LipClosed = 0;
		float LipJawMin = 1.0f;
		float LipJawMax = 0.0f;
	};

	FString NewGameSmokeName(const colony::Sim& Sim, colony::Entity Pawn)
	{
		const colony::Colonist* C = Sim.colonistOf(Pawn);
		return C ? FString(UTF8_TO_TCHAR((C->firstName + " " + C->lastName).c_str())) : FString(TEXT("?"));
	}
}

void USmokeTestSubsystem::BuildNewGamePhases()
{
	const TSharedRef<FNewGameSmokeState> State = MakeShared<FNewGameSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Pawns = [this]() { return GetWorld()->GetSubsystem<USimPawnSubsystem>(); };
	// The character screen shows only the one being shaped on the spot (sneed 2026-11-25): true if slot Shown is drawn
	// and every other starting colonist hidden. Logs each one.
	const auto ShownAlone = [=, this](const TCHAR* Phase, int32 Shown)
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		bool bAlone = !People.empty();
		for (int32 Slot = 0; Slot < static_cast<int32>(People.size()); ++Slot)
		{
			const ASimPawnActor* Actor = Pawns()->FindPawn(People[static_cast<size_t>(Slot)]);
			const bool bHidden = !Actor || Actor->IsBodyHidden();
			UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: slot %d %s"), Phase, Slot, bHidden ? TEXT("hidden") : TEXT("shown"));
			bAlone = bAlone && bHidden == (Slot != Shown);
		}
		return bAlone;
	};

	// 1. The title screen over its own backdrop: the starship stage (sneed 2026-11-23: the character at a window in orbit,
	// a planet and the galaxy behind her) over the wild rainforest tile the title runs.
	FPhase TitlePhase;
	TitlePhase.Name = TEXT("newgame_title");
	TitlePhase.WarmupSeconds = 12.0f;
	TitlePhase.MeasureSeconds = 0.5f;
	TitlePhase.Setup = [=, this]()
	{
		GEngine->Exec(GetWorld(), TEXT("r.SetRes 1920x1080w"));
		USimSubsystem* B = Bridge();
		if (!B || !Hud() || !Pawns())
		{
			Fail(TEXT("USimSubsystem, UColonyHudSubsystem or USimPawnSubsystem did not start"));
			return;
		}
		// As a plain launch starts it (USimSubsystem::Initialize).
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("TitleBackdrop");
		Options.bWorld = true;
		Options.WildAnimals = 100;
		Options.bTitle = true;
		B->SetWorldOrigin(NewGameSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		State->FramesBefore = Hud()->GetStats().MainMenuFrames;
		Hud()->SetMainMenuPageForTest(0);
		Hud()->SetMainMenuOpen(true);
	};
	TitlePhase.Verify = [=, this]()
	{
		if (Hud()->GetStats().MainMenuFrames == State->FramesBefore)
		{
			Fail(TEXT("newgame_title: the title screen was never drawn"));
		}
		// sneed 2026-11-22: the title's buttons could not be clicked (no cursor, the mouse captured by the level's pawn).
		const APlayerController* TitlePC = GetWorld()->GetFirstPlayerController();
		if (!TitlePC || !TitlePC->bShowMouseCursor)
		{
			Fail(TEXT("newgame_title: no mouse cursor on the title screen"));
		}
		Notes.Add(FString::Printf(TEXT("NEWGAME title mouse cursor %s"), TitlePC && TitlePC->bShowMouseCursor ? TEXT("shown") : TEXT("hidden")));
		// sneed 2026-11-22: no engine sample level or gun range behind the title; the game's own land, by day.
		const colony::Sim* TitleSim = Bridge()->GetSim();
		if (!Bridge()->IsTitleBackdrop() || !TitleSim || !TitleSim->startingColonistSlots().empty())
		{
			Fail(TEXT("newgame_title: the title's backdrop is not the empty rainforest map"));
		}
		if (!Hud()->HasTitleCamera() || !TitlePC || !TitlePC->GetViewTarget() || !TitlePC->GetViewTarget()->IsA<ACameraActor>())
		{
			Fail(TEXT("newgame_title: the title's camera is not on the backdrop"));
		}
		const USkySubsystem* TitleSky = GetWorld()->GetSubsystem<USkySubsystem>();
		// The starship stage: her body on show and dressed, the planet and the galaxy, the sky stepped aside.
		const ATitleStage* Stage = Hud()->GetTitleStage();
		if (!Stage)
		{
			Fail(TEXT("newgame_title: no starship stage behind the title (Title.Stage)"));
			return;
		}
		if (!Stage->GetDisplayPawn() || !Stage->HasBody())
		{
			Fail(TEXT("newgame_title: the character is missing from the title's starship stage"));
		}
		if (!Stage->HasPlanet() || !Stage->HasGalaxy())
		{
			Fail(TEXT("newgame_title: the planet or the galaxy is missing behind the window"));
		}
		if (Stage->HasBody() && (!Stage->IsDressed() || Stage->GetOutfit().IsEmpty()))
		{
			Fail(TEXT("newgame_title: the character on the title stands there undressed"));
		}
		if (!TitleSky || !TitleSky->IsStageMode() || (TitleSky->GetSun() && TitleSky->GetSun()->IsVisible()))
		{
			Fail(TEXT("newgame_title: the sky's own sun still shines on the starship stage"));
		}
		if (TitlePC && TitlePC->PlayerCameraManager && FVector::Dist(TitlePC->PlayerCameraManager->GetCameraLocation(), Stage->GetCameraTransform().GetLocation()) > 50.0)
		{
			Fail(TEXT("newgame_title: the camera is not in the starship cabin"));
		}
		if (Stage->HasBody() && Stage->GetIdleName().IsEmpty())
		{
			Fail(TEXT("newgame_title: the character on the title never started her relaxed idle"));
		}
		Notes.Add(FString::Printf(TEXT("NEWGAME title stage: look %s, outfit '%s', idle %s, lounge %d, wrecks %d, planet map %d (detail %d), galaxy map %d, measured exposure %.1f EV"),
			*Stage->GetLookSource(), *Stage->GetOutfit(), *Stage->GetIdleName(), Stage->HasInterior() ? 1 : 0, Stage->GetWreckCount(),
			Stage->HasPlanetMap() ? 1 : 0, Stage->HasPlanetDetail() ? 1 : 0, Stage->HasGalaxyMap() ? 1 : 0, TitleSky ? TitleSky->GetMeasuredExposure() : -99.0f));
	};
	Phases.Add(MoveTemp(TitlePhase));

	// 1b. The load page, in the same look.
	FPhase LoadPhase;
	LoadPhase.Name = TEXT("newgame_loadpage");
	LoadPhase.WarmupSeconds = 1.0f;
	LoadPhase.MeasureSeconds = 0.3f;
	LoadPhase.Setup = [=, this]() { Hud()->SetMainMenuPageForTest(2); };
	Phases.Add(MoveTemp(LoadPhase));

	// 2. The scenario page: Crash Landed with its kit.
	FPhase ScenarioPhase;
	ScenarioPhase.Name = TEXT("newgame_scenario");
	ScenarioPhase.WarmupSeconds = 1.5f;
	ScenarioPhase.MeasureSeconds = 0.5f;
	ScenarioPhase.Setup = [=, this]() { Hud()->SetMainMenuPageForTest(1); };
	Phases.Add(MoveTemp(ScenarioPhase));

	// 3. Land on a random site (no button for it any more; the test still starts that way): "You", with the three on their creator bodies.
	FPhase PeoplePhase;
	PeoplePhase.Name = TEXT("newgame_people");
	PeoplePhase.WarmupSeconds = 8.0f;
	PeoplePhase.MeasureSeconds = 1.0f;
	PeoplePhase.Setup = [=, this]()
	{
		Hud()->SetNewGameForTest(42, 256);
		if (!Hud()->StartNewColony(false))
		{
			Fail(TEXT("newgame_people: the colony did not start"));
		}
	};
	PeoplePhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		if (!Sim || Hud()->GetMainMenuPage() != 3 || !Hud()->IsMainMenuOpen())
		{
			Fail(TEXT("newgame_people: the You page is not open"));
			return;
		}
		if (Bridge()->IsTitleBackdrop() || Hud()->HasTitleCamera() || Hud()->GetTitleStage())
		{
			Fail(TEXT("newgame_people: the title's backdrop, camera or starship stage outlived the new colony"));
		}
		if (const USkySubsystem* PeopleSky = GetWorld()->GetSubsystem<USkySubsystem>(); PeopleSky && PeopleSky->IsStageMode())
		{
			Fail(TEXT("newgame_people: the sky is still put away for the title's starship stage"));
		}
		if (Sim->time().steps != 0)
		{
			Fail(FString::Printf(TEXT("newgame_people: the game ran %lld steps behind the people page"), static_cast<long long>(Sim->time().steps)));
		}
		const std::vector<colony::Entity> People = Sim->startingColonistSlots();
		if (People.size() != 3)
		{
			Fail(FString::Printf(TEXT("newgame_people: %d colonists, not 3"), static_cast<int32>(People.size())));
			return;
		}
		for (const colony::Entity Pawn : People)
		{
			const colony::PawnLooks* Looks = Sim->things().registry().try_get<colony::PawnLooks>(Pawn);
			const ASimPawnActor* Actor = Pawns()->FindPawn(Pawn);
			UE_LOG(LogTemp, Display, TEXT("NEWGAME person %s: creator '%s', MakeHuman %s"), *NewGameSmokeName(*Sim, Pawn),
				Looks ? UTF8_TO_TCHAR(Looks->creator.c_str()) : TEXT("-"), Actor && Actor->GetMakeHumanMesh() ? TEXT("on") : TEXT("off"));
			if (!Looks || Looks->creator.empty())
			{
				Fail(TEXT("newgame_people: a colonist has no creator look"));
			}
			if (!Actor || !Actor->GetMakeHumanMesh())
			{
				Fail(TEXT("newgame_people: a colonist is not drawn on its MakeHuman body"));
			}
			// Round 2 showed the animating mannequin through the MakeHuman body as a red and blue figure.
			else if (Actor->GetBody() && Actor->GetBody()->IsVisible())
			{
				Fail(TEXT("newgame_people: the hidden mannequin is drawn over a MakeHuman body"));
			}
			else
			{
				UE_LOG(LogTemp, Display, TEXT("NEWGAME person %s drawn as %s"), *NewGameSmokeName(*Sim, Pawn),
					Actor->GetMakeHumanMesh()->GetSkeletalMeshAsset() ? *Actor->GetMakeHumanMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("nothing"));
			}
		}
		// The screen is shown by day, whatever hour the landing is at.
		const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
		if (Sky && Sky->GetHourOverride() < 0.0f)
		{
			Fail(TEXT("newgame_people: the sky is not held at day on the character screen"));
		}
		else if (Sky)
		{
			UE_LOG(LogTemp, Display, TEXT("NEWGAME screen sky at %.2f h, exposure %.1f EV"), Sky->GetHourOverride(), Sky->GetExposure());
			if (Sky->GetExposure() > 12.5f)
			{
				Fail(TEXT("newgame_people: the screen's exposure is near the engine's clipping warning (12.5 EV of ours)"));
			}
		}
		const UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>();
		if (Terrain && Terrain->GetPlantClearingCount() != static_cast<int32>(People.size()))
		{
			Fail(TEXT("newgame_people: no clearing of plants round each person on show"));
		}
		// You are the creator's own woman, untouched (the gun range's), so hair and body updates show on you.
		const colony::PawnLooks* YourLooks = Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
		const colony::Colonist* You = Sim->colonistOf(People[0]);
		if (!You || !You->female || !YourLooks || YourLooks->creator.rfind("seed=-1;", 0) != 0)
		{
			Fail(TEXT("newgame_people: you are not the creator's default woman"));
		}
		if (You && !You->traits.empty())
		{
			Fail(TEXT("newgame_people: you have traits (who you are is cosmetic for now)"));
		}
		// sneed 2026-11-30: no jungle bed (the cicadas) behind the character screens.
		if (const USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>(); Sound && !Sound->GetBed().IsEmpty())
		{
			Fail(FString::Printf(TEXT("newgame_people: the ambience bed %s plays behind the character screen"), *Sound->GetBed()));
		}
		State->RerolledName = Sim->colonistOf(People[2]) ? Sim->colonistOf(People[2])->firstName : std::string();
	};
	Phases.Add(MoveTemp(PeoplePhase));

	// 3. The expression viewer (sneed 2026-11-30): every expression listed, one looping on your face while the game is
	// paused behind the screen.
	FPhase ExpressionPhase;
	ExpressionPhase.Name = TEXT("newgame_expressions");
	ExpressionPhase.WarmupSeconds = 6.0f;
	ExpressionPhase.MeasureSeconds = 0.3f;
	ExpressionPhase.Setup = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
		const int32 Count = CreatorPeople::ExpressionCount();
		FString Labels;
		for (int32 e = 0; e < Count; ++e)
		{
			Labels += (e > 0 ? TEXT(", ") : TEXT("")) + CreatorPeople::ExpressionLabel(e);
		}
		UE_LOG(LogTemp, Display, TEXT("NEWGAME expressions (%d): %s"), Count, *Labels);
		if (Count < 13 || !Actor)
		{
			Fail(FString::Printf(TEXT("newgame_expressions: %d expressions listed, or no body to show them on"), Count));
			return;
		}
		Hud()->SetPeopleExpressionForTest(0, true);  // Smile, ticked, as the player picks it (the HUD drives the face)
	};
	ExpressionPhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
		if (!Actor)
		{
			return;
		}
		const FPawnFacePreview& Preview = Actor->GetFacePreview();
		UE_LOG(LogTemp, Display, TEXT("NEWGAME expression viewer: on %d, loops %d, amount %.2f, live face %d"), Preview.IsOn() ? 1 : 0,
			Preview.GetLoops(), Preview.GetAmount(), Actor->IsLiveFaceActive() ? 1 : 0);
		if (!Preview.IsOn() || Preview.GetLoops() < 1)
		{
			Fail(TEXT("newgame_expressions: the smile did not loop on your face behind the paused game"));
		}
		Hud()->SetPeopleExpressionForTest(0, false);
		Actor->StopFacePreview();
	};
	Phases.Add(MoveTemp(ExpressionPhase));

	// 3x. MetaHuman eyes and expressions (sneed 2026-12-04, the tick boxes beside Eyes): your face close up with the old
	// eyes, then MetaHuman's (the eyeballs take MI_MH_EyeReal), then MetaHuman's angry loop playing on it in the viewer.
	const auto MhPhase = [=, this](const TCHAR* Name, bool bMh, int32 MhExpression)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = MhExpression >= 0 ? 4.0f : 3.0f;
		Phase.MeasureSeconds = 0.3f;
		Phase.Setup = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			const colony::PawnLooks* Looks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
			CreatorPeople::FLook Look;
			if (!Looks || !CreatorPeople::Decode(UTF8_TO_TCHAR(Looks->creator.c_str()), Look))
			{
				Fail(FString::Printf(TEXT("%s: your creator look did not read"), Name));
				return;
			}
			if (State->YourLook.empty())
			{
				State->YourLook = Looks->creator;
			}
			Look.Values.Add(TEXT("mhEyes"), bMh ? 1.0f : 0.0f);
			Look.Values.Add(TEXT("mhFace"), bMh ? 1.0f : 0.0f);
			Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
			Hud()->SetPeopleDistanceForTest(70.0f);
			const int32 Count = CreatorPeople::ExpressionCount();
			int32 Pick = INDEX_NONE;
			for (int32 e = 0; MhExpression >= 0 && e < Count; ++e)
			{
				Pick = CreatorPeople::ExpressionLabel(e).Contains(TEXT("Angry (MetaHuman)")) && Pick == INDEX_NONE ? e : Pick;
			}
			if (MhExpression >= 0 && Pick == INDEX_NONE)
			{
				Fail(FString::Printf(TEXT("%s: no MetaHuman expression in the viewer (assets/face_mocap/mh_clips.json)"), Name));
			}
			Hud()->SetPeopleExpressionForTest(FMath::Max(Pick, 0), Pick != INDEX_NONE);
		};
		Phase.Verify = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
			USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
			FString Eyes;
			bool bMhEyes = false;
			for (int32 i = 0; Mesh && i < Mesh->GetNumMaterials(); ++i)
			{
				const FString Slot = Mesh->GetMaterialSlotNames().IsValidIndex(i) ? Mesh->GetMaterialSlotNames()[i].ToString() : FString();
				if (Slot.Contains(TEXT("high_poly")) || Slot.Contains(TEXT("low_poly")))
				{
					const UMaterialInterface* Material = Mesh->GetMaterial(i);
					const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
					const FString Parent = Instance && Instance->Parent ? Instance->Parent->GetName() : FString();
					Eyes += FString::Printf(TEXT(" %s<-%s"), Material ? *Material->GetName() : TEXT("none"), *Parent);
					bMhEyes |= Parent.Contains(TEXT("EyeReal"));
				}
			}
			UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: eyes%s, MetaHuman face %d, viewer on %d"), Name, *Eyes, Actor && Actor->HasMetaHumanFace() ? 1 : 0,
				Actor && Actor->GetFacePreview().IsOn() ? 1 : 0);
			if (!Actor || bMhEyes != bMh || Actor->HasMetaHumanFace() != bMh)
			{
				Fail(FString::Printf(TEXT("%s: MetaHuman eyes/expressions are not %s on you"), Name, bMh ? TEXT("on") : TEXT("off")));
			}
			Hud()->SetPeopleExpressionForTest(0, false);
			if (Actor)
			{
				Actor->StopFacePreview();
			}
		};
		return Phase;
	};
	Phases.Add(MhPhase(TEXT("newgame_eyes_old"), false, -1));
	Phases.Add(MhPhase(TEXT("newgame_eyes_mh"), true, -1));
	Phases.Add(MhPhase(TEXT("newgame_face_mh_angry"), true, 0));

	// 3x2. sneed 2026-12-10 (hair streaks and ends did nothing, MetaHuman eyes black whatever the colour, pigtails, lips
	// joined on open-mouth faces): you close up with green MetaHuman eyes; then light brown pigtails with sun-lightened ends
	// and streaks from further off; then "In pain" on MetaHuman face shapes (the lips must part).
	// sneed 2026-12-10 evening (surprised showed a bald strip with either face shapes, pigtails' bangs and locks on the
	// face, holes through the tank top's back, strays above the pubic patch): Surprised close up on the MetaHuman and the
	// old face shapes and MetaHuman's new astonished face, pigtails from the front, the tank top from behind, and the
	// pubic patch close up.
	struct FLookShot
	{
		const TCHAR* Name;
		float DistanceCm;
		const TCHAR* Style;       // hair style label, or nullptr to keep yours
		const TCHAR* Expression;  // expression label to tick, or nullptr
		bool bTint;
		float MhShapes = 1.0f;    // "mhShapes"
		bool bMhFace = false;     // "mhFace" (the MetaHuman faces in the list)
		bool bClothes = false;
		float Orbit = 0.0f;       // degrees round the body (180: from behind)
		float Focus = -10.0f;     // aim height (SetPeopleFocusForTest), below -5 the usual
		float Pubic = -1.0f;      // "pubic" style, below 0 keeps yours
	};
	static const FLookShot LookShots[] = {
		{TEXT("newgame_eyes_mh_green"), 70.0f, nullptr, nullptr, false},
		{TEXT("newgame_hair_tint_pigtails"), 190.0f, TEXT("Pigtails"), nullptr, true},
		{TEXT("newgame_hair_plain_pigtails"), 190.0f, TEXT("Pigtails"), nullptr, false},
		{TEXT("newgame_mhshapes_pain"), 70.0f, nullptr, TEXT("In pain"), false},
		{TEXT("newgame_surprised_mh"), 70.0f, TEXT("Long"), TEXT("Surprised"), false, 1.0f},
		{TEXT("newgame_surprised_ak"), 70.0f, TEXT("Long"), TEXT("Surprised"), false, 0.0f},
		{TEXT("newgame_astonished_mh"), 70.0f, TEXT("Long"), TEXT("Astonished (MetaHuman)"), false, 1.0f, true},
		{TEXT("newgame_pigtails_face"), 90.0f, TEXT("Pigtails"), nullptr, false},
		{TEXT("newgame_tank_back"), 150.0f, TEXT("Buns"), nullptr, false, 1.0f, false, true, 180.0f},
		{TEXT("newgame_tank_back_side"), 150.0f, TEXT("Buns"), nullptr, false, 1.0f, false, true, 140.0f},
		{TEXT("newgame_pubic"), 70.0f, nullptr, nullptr, false, 1.0f, false, false, 0.0f, -0.08f, 1.0f},
	};
	for (const FLookShot& Shot : LookShots)
	{
		FPhase Phase;
		Phase.Name = Shot.Name;
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 0.3f;
		const FString PhaseName = Phase.Name;
		Phase.Setup = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			const colony::PawnLooks* Looks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
			CreatorPeople::FLook Look;
			if (!Looks || !CreatorPeople::Decode(UTF8_TO_TCHAR(Looks->creator.c_str()), Look))
			{
				Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
				return;
			}
			if (State->YourLook.empty())
			{
				State->YourLook = Looks->creator;
			}
			Look.bFemale = true;
			Look.Values.Add(TEXT("mhEyes"), 1.0f);
			Look.Values.Add(TEXT("mhFace"), Shot.bMhFace ? 1.0f : 0.0f);
			Look.Values.Add(TEXT("mhShapes"), Shot.MhShapes);
			if (Shot.Pubic >= 0.0f)
			{
				Look.Values.Add(TEXT("pubic"), Shot.Pubic);
			}
			Look.Values.Add(TEXT("irisR"), 0.25f);
			Look.Values.Add(TEXT("irisG"), 0.55f);
			Look.Values.Add(TEXT("irisB"), 0.2f);
			for (int32 h = 0; Shot.Style && h < CreatorPeople::HairStyleCount(); ++h)
			{
				if (CreatorPeople::HairStyleLabel(h) == Shot.Style)
				{
					Look.Values.Add(TEXT("hairStyle"), static_cast<float>(h));
				}
			}
			Look.Values.Add(TEXT("hairR"), 0.45f);
			Look.Values.Add(TEXT("hairG"), 0.3f);
			Look.Values.Add(TEXT("hairB"), 0.18f);
			Look.Values.Add(TEXT("hairOmbre"), Shot.bTint ? 1.0f : 0.0f);
			Look.Values.Add(TEXT("hairStreaks"), Shot.bTint ? 1.0f : 0.0f);
			Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
			Hud()->SetPeopleDistanceForTest(Shot.DistanceCm);
			Hud()->SetPeopleClothesForTest(Shot.bClothes);
			Hud()->SetPeopleOrbitForTest(Shot.Orbit);
			Hud()->SetPeopleFocusForTest(Shot.Focus);
			int32 Pick = INDEX_NONE;
			for (int32 e = 0; Shot.Expression && e < CreatorPeople::ExpressionCount(Shot.bMhFace); ++e)
			{
				Pick = Pick == INDEX_NONE && CreatorPeople::ExpressionLabel(e, Shot.bMhFace) == Shot.Expression ? e : Pick;
			}
			if (Shot.Expression && Pick == INDEX_NONE)
			{
				Fail(FString::Printf(TEXT("%s: no expression '%s' in the list"), *PhaseName, Shot.Expression));
			}
			Hud()->SetPeopleExpressionForTest(FMath::Max(Pick, 0), Pick != INDEX_NONE);
		};
		Phase.Verify = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
			UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: shown"), *PhaseName);
			Hud()->SetPeopleExpressionForTest(0, false);
			Hud()->SetPeopleClothesForTest(false);
			Hud()->SetPeopleOrbitForTest(0.0f);
			Hud()->SetPeopleFocusForTest(-10.0f);
			if (Actor)
			{
				Actor->StopFacePreview();
			}
		};
		Phases.Add(MoveTemp(Phase));
	}

	// 3y. MetaHuman face shapes proof (sneed 2026-12-04: "do the proof ... i will test it"): six far-apart faces, each close
	// up twice at the same moment of MetaHuman's first emotion loop in the viewer, first on today's faceunits shapes, then
	// with "MetaHuman face shapes" ticked (Face_MH_<curve>, tools/makehuman/mh_faceshapes.py). newgame_mhshapes_<face>_ak
	// and _mh side by side.
	struct FMhShapesFace
	{
		const TCHAR* Name;
		bool bFemale;
		float Height;    // NaN keeps the person's own
		float Weight;
		float Older;
		float Shapes;    // every face shape slider at this (-1 .. 1), 0 keeps the person's own face
		float Dark;      // 1: the darkest skin, African base shape
	};
	static const FMhShapesFace MhShapesFaces[] = {
		{TEXT("woman"), true, -1.0f, -9.0f, 0.0f, 0.0f, 0.0f},
		{TEXT("man"), false, -1.0f, -9.0f, 0.0f, 0.0f, 0.0f},
		{TEXT("tiny"), true, 0.86f, -0.8f, 0.0f, -1.0f, 0.0f},
		{TEXT("huge"), false, 1.12f, 0.9f, 0.0f, 1.0f, 0.0f},
		{TEXT("old"), false, -1.0f, -9.0f, 0.8f, 0.0f, 0.0f},
		{TEXT("dark"), true, -1.0f, -9.0f, 0.0f, 0.6f, 1.0f},
	};
	for (const FMhShapesFace& Face : MhShapesFaces)
	{
		// Mh: 0 the faceunits shapes, 1 MetaHuman's face shapes, 2 the full MetaHuman face rig (sneed 2026-12-14).
		for (int32 Mh = 0; Mh < 3; ++Mh)
		{
			FPhase Phase;
			Phase.Name = FString::Printf(TEXT("newgame_mhshapes_%s_%s"), Face.Name, Mh == 2 ? TEXT("rig") : (Mh ? TEXT("mh") : TEXT("ak")));
			Phase.WarmupSeconds = 4.0f;
			Phase.MeasureSeconds = 0.3f;
			const FString PhaseName = Phase.Name;
			Phase.Setup = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				const colony::PawnLooks* Looks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
				CreatorPeople::FLook Look;
				if (!Looks || !CreatorPeople::Decode(UTF8_TO_TCHAR(Looks->creator.c_str()), Look))
				{
					Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
					return;
				}
				if (State->YourLook.empty())
				{
					State->YourLook = Looks->creator;
				}
				Look.bFemale = Face.bFemale;
				Look.Values.Add(TEXT("mhEyes"), 1.0f);
				Look.Values.Add(TEXT("mhFace"), 1.0f);
				Look.Values.Add(TEXT("mhShapes"), Mh ? 1.0f : 0.0f);
				Look.Values.Add(TEXT("mhRig"), Mh == 2 ? 1.0f : 0.0f);
				if (Face.Height > 0.0f)
				{
					Look.Values.Add(TEXT("height"), Face.Height);
				}
				if (Face.Weight > -5.0f)
				{
					Look.Values.Add(TEXT("weight"), Face.Weight);
				}
				Look.Values.Add(TEXT("older"), Face.Older);
				for (int32 f = 0; Face.Shapes != 0.0f && f < CreatorPeople::FaceShapeCount(); ++f)
				{
					// Alternate signs so the face goes far from the base in every direction, not just bigger.
					Look.Values.Add(CreatorPeople::FaceShapeKey(f), (f % 2 ? -1.0f : 1.0f) * Face.Shapes);
				}
				if (Face.Dark > 0.0f)
				{
					Look.Values.Add(TEXT("ethAfrican"), 1.0f);
					Look.Values.Add(TEXT("skinR"), 0.30f);
					Look.Values.Add(TEXT("skinG"), 0.20f);
					Look.Values.Add(TEXT("skinB"), 0.15f);
				}
				Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
				Hud()->SetPeopleDistanceForTest(70.0f);
				int32 Pick = INDEX_NONE;
				for (int32 e = 0; e < CreatorPeople::ExpressionCount(); ++e)
				{
					Pick = CreatorPeople::ExpressionLabel(e).Contains(TEXT("Angry (MetaHuman)")) && Pick == INDEX_NONE ? e : Pick;
				}
				Hud()->SetPeopleExpressionForTest(FMath::Max(Pick, 0), true);
			};
			Phase.Verify = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
				USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
				const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
				const bool bHas = FPawnFaceMocapLibrary::HasMetaHumanShapes(Asset);
				// Which set moves now: the largest MetaHuman and faceunits shape weights on the mesh.
				float MhMax = 0.0f;
				float AkMax = 0.0f;
				const FPawnFaceMocapLibrary& Library = FPawnFaceMocapLibrary::Get();
				for (int32 c = 0; Mesh && c < FPawnFaceMocapLibrary::Channels; ++c)
				{
					MhMax = FMath::Max(MhMax, Mesh->GetMorphTarget(Library.DirectMh[c]));
					AkMax = FMath::Max(AkMax, Mesh->GetMorphTarget(Library.Direct[c]));
				}
				// The full rig's: the largest control shape, and how many correctives, in-betweens and cross shapes move.
				float RigMax = 0.0f;
				int32 Correctives = 0;
				for (const FPawnFaceMocapLibrary::FRigControl& Control : Library.RigControls)
				{
					RigMax = FMath::Max(RigMax, Mesh && !Control.Morph.IsNone() ? Mesh->GetMorphTarget(Control.Morph) : 0.0f);
					Correctives += Mesh && !Control.Between.IsNone() && Mesh->GetMorphTarget(Control.Between) > 0.01f ? 1 : 0;
				}
				for (const FPawnFaceMocapLibrary::FRigPsd& Psd : Library.RigPsds)
				{
					Correctives += Mesh && Mesh->GetMorphTarget(Psd.Morph) > 0.01f ? 1 : 0;
				}
				for (const FPawnFaceMocapLibrary::FRigCross& Cross : Library.RigCross)
				{
					Correctives += Mesh && Mesh->GetMorphTarget(Cross.Morph) > 0.01f ? 1 : 0;
				}
				const bool bHasRig = FPawnFaceMocapLibrary::HasMetaHumanRig(Asset);
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: body has MetaHuman shapes %d, rig %d (%d controls), ticked %d/%d, largest MetaHuman shape %.2f, faceunits shape %.2f, rig control %.2f, correctives moving %d"),
					*PhaseName, bHas ? 1 : 0, bHasRig ? 1 : 0, Library.RigControls.Num(), Actor && Actor->HasMetaHumanShapes() ? 1 : 0,
					Actor && Actor->HasMetaHumanRig() ? 1 : 0, MhMax, AkMax, RigMax, Correctives);
				if (!Actor || !bHas)
				{
					Fail(FString::Printf(TEXT("%s: the body has no MetaHuman face shapes (Face_MH_jawOpen; creator-bodies step)"), *PhaseName));
				}
				else if (Mh == 2)
				{
					if (!bHasRig || Library.RigControls.IsEmpty())
					{
						Fail(FString::Printf(TEXT("%s: no full MetaHuman face rig (Face_MR_jawOpen on the body, assets/face_mocap/mh_rig.json)"), *PhaseName));
					}
					else if (RigMax < 0.05f || Correctives < 3 || MhMax > 0.0f)
					{
						Fail(FString::Printf(TEXT("%s: the full face rig should move (control %.2f, %d correctives) and the face shapes stay still (%.2f)"), *PhaseName, RigMax, Correctives, MhMax));
					}
				}
				else if (Mh ? MhMax < 0.05f : MhMax > 0.0f)
				{
					Fail(FString::Printf(TEXT("%s: MetaHuman face shapes should be %s"), *PhaseName, Mh ? TEXT("moving") : TEXT("still")));
				}
				Hud()->SetPeopleExpressionForTest(0, false);
				if (Actor)
				{
					Actor->StopFacePreview();
				}
			};
			Phases.Add(MoveTemp(Phase));
		}
	}
	// 3z. MetaHuman mesh tick box (sneed 2026-12-16: "a new one metahuman mesh body so i can tick and compare"): a woman
	// and a man close up from the front, three-quarter and side, so the viewer's light falls three ways, each first with
	// our own head and then ticked: the same person both times (sneed 2026-12-25: ticked, it was another, eyeless face with
	// messed up hair). newgame_mhmesh_<woman|man>_<angle>_<ours|mh> side by side; every second one also proves the way back.
	struct FMhMeshShot
	{
		const TCHAR* Name;
		bool bFemale;
		float Orbit;
		const TCHAR* Face = nullptr;  // a face from the list, with every MetaHuman box ticked besides
	};
	static const FMhMeshShot MhMeshShots[] = {
		{TEXT("woman_front"), true, 0.0f},
		{TEXT("woman_three"), true, 40.0f},
		{TEXT("woman_side"), true, 80.0f},
		{TEXT("man_front"), false, 0.0f},
		{TEXT("man_three"), false, 40.0f},
		{TEXT("man_side"), false, 80.0f},
		// Every MetaHuman box at once with the mouth wide open (sneed 2026-12-25): the teeth stay in their jaws, no lining
		// comes through the lips, and the eyes and hair sit right, on our own mesh and on the MetaHuman's.
		{TEXT("woman_all"), true, 20.0f, TEXT("Astonished (MetaHuman)")},
		{TEXT("man_all"), false, 20.0f, TEXT("Astonished (MetaHuman)")},
	};
	for (const FMhMeshShot& Shot : MhMeshShots)
	{
		for (int32 Mh = 0; Mh < 2; ++Mh)
		{
			FPhase Phase;
			Phase.Name = FString::Printf(TEXT("newgame_mhmesh_%s_%s"), Shot.Name, Mh ? TEXT("mh") : TEXT("ours"));
			Phase.WarmupSeconds = 3.0f;
			Phase.MeasureSeconds = 0.3f;
			const FString PhaseName = Phase.Name;
			// What any frame of the phase saw, so a slow PC that swaps the body late in the phase still passes: the check
			// never depends on the frame rate. 1: the wanted mesh is on, 2: with the person's own head shape and own skin,
			// 4: the MetaHuman-layout mesh, 8 and 16: the body form and its weight.
			const TSharedRef<int32> MhMeshSeen = MakeShared<int32>(0);
			Phase.Setup = [=, this]()
			{
				*MhMeshSeen = 0;
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				const colony::PawnLooks* Looks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
				CreatorPeople::FLook Look;
				if (!Looks || !CreatorPeople::Decode(UTF8_TO_TCHAR(Looks->creator.c_str()), Look))
				{
					Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
					return;
				}
				if (State->YourLook.empty())
				{
					State->YourLook = Looks->creator;
				}
				Look.bFemale = Shot.bFemale;
				Look.Values.Add(TEXT("mhEyes"), 1.0f);
				Look.Values.Add(TEXT("mhMesh"), Mh ? 1.0f : 0.0f);
				int32 Pick = INDEX_NONE;
				if (Shot.Face)
				{
					Look.Values.Add(TEXT("mhFace"), 1.0f);
					Look.Values.Add(TEXT("mhShapes"), 1.0f);
					Look.Values.Add(TEXT("mhRig"), 1.0f);
					for (int32 e = 0; e < CreatorPeople::ExpressionCount() && Pick == INDEX_NONE; ++e)
					{
						Pick = CreatorPeople::ExpressionLabel(e).Contains(Shot.Face) ? e : INDEX_NONE;
					}
					if (Pick == INDEX_NONE)
					{
						Fail(FString::Printf(TEXT("%s: no face \"%s\" in the list"), *PhaseName, Shot.Face));
					}
				}
				Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
				Hud()->SetPeopleDistanceForTest(60.0f);
				Hud()->SetPeopleOrbitForTest(Shot.Orbit);
				Hud()->SetPeopleExpressionForTest(FMath::Max(Pick, 0), Pick != INDEX_NONE);
			};
			Phase.OnFrame = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
				USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
				const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
				if (Asset && Asset->GetName().EndsWith(TEXT("MH")) == (Mh != 0))
				{
					bool bOwnSkin = true;
					for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
					{
						const UMaterialInterface* Now = Mesh->GetMaterial(i);
						const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Now);
						const UMaterialInterface* Base = Dynamic ? Dynamic->Parent.Get() : Now;
						bOwnSkin &= !Base || !Base->GetName().EndsWith(TEXT("4KMH"));
					}
					*MhMeshSeen |= 1 | (bOwnSkin && Mesh->GetMorphTarget(TEXT("MetaHumanHead")) <= 0.01f ? 2 : 0);
				}
				// With the box ticked the pawn wears the MetaHuman-layout mesh (SK_MH_<base>MH, mh_headtopo.py); the
				// MetaHuman body form (mh_bodyform.py) is on with it and off without.
				if (Asset && Asset->GetName().EndsWith(TEXT("MH")))
				{
					*MhMeshSeen |= 4;
				}
				if (Asset && Asset->FindMorphTarget(TEXT("MetaHumanBody")) != nullptr)
				{
					const float BodyWeight = Mesh->GetMorphTarget(TEXT("MetaHumanBody"));
					*MhMeshSeen |= 8 | ((Mh ? BodyWeight >= 0.99f : BodyWeight <= 0.01f) ? 16 : 0);
				}
			};
			Phase.Verify = [=, this]()
			{
				const int32 Seen = *MhMeshSeen;
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: wanted head mesh on %d, own face and skin %d"), *PhaseName,
					(Seen & 1) ? 1 : 0, (Seen & 2) ? 1 : 0);
				if (!(Seen & 1))
				{
					Fail(FString::Printf(TEXT("%s: the wanted head mesh is not on (MetaHuman mesh: creator-bodies + makehuman-bodies steps)"), *PhaseName));
				}
				else if (!(Seen & 2))
				{
					Fail(FString::Printf(TEXT("%s: the head should keep the person's own shape and skin"), *PhaseName));
				}
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: MetaHuman layout mesh %d, body form %d, its weight as wanted %d"), *PhaseName,
					(Seen & 4) ? 1 : 0, (Seen & 8) ? 1 : 0, (Seen & 16) ? 1 : 0);
				if (!(Seen & 8))
				{
					Fail(FString::Printf(TEXT("%s: the body has no MetaHumanBody shape (creator-bodies step)"), *PhaseName));
				}
				else if (!(Seen & 16))
				{
					Fail(FString::Printf(TEXT("%s: the MetaHuman body form should be %s"), *PhaseName, Mh ? TEXT("on") : TEXT("off")));
				}
				Hud()->SetPeopleOrbitForTest(0.0f);
				Hud()->SetPeopleExpressionForTest(0, false);
			};
			Phases.Add(MoveTemp(Phase));
		}
	}
	// 3z. The "New skin detail" tick box (sneed 2026-12-23, docs/design/skin-rules.md): the same person in the same light,
	// close up, first the old skin, then the new: newgame_skin_<person>_<part>_old and _new side by side. The face is with
	// MetaHuman eyes. Pictures to look at; the checks are that the switch and the skin's own settings arrived.
	struct FSkinShot
	{
		const TCHAR* Name;
		bool bDark;
		const TCHAR* Bone;
		float Distance;
		float Orbit;
		float Pitch;
	};
	static const FSkinShot SkinShots[] = {
		{TEXT("fair_face"), false, TEXT("head"), 48.0f, 20.0f, 0.0f},
		{TEXT("fair_lips"), false, TEXT("head"), 26.0f, 5.0f, 5.0f},
		{TEXT("fair_hand"), false, TEXT("middle_01_l"), 34.0f, -70.0f, -15.0f},
		{TEXT("fair_foot"), false, TEXT("ball_l"), 40.0f, 0.0f, -50.0f},
		{TEXT("dark_face"), true, TEXT("head"), 48.0f, 20.0f, 0.0f},
		{TEXT("dark_hand"), true, TEXT("middle_01_l"), 34.0f, -70.0f, -15.0f},
	};
	for (const FSkinShot& Shot : SkinShots)
	{
		for (int32 New = 0; New < 2; ++New)
		{
			FPhase Phase;
			Phase.Name = FString::Printf(TEXT("newgame_skin_%s_%s"), Shot.Name, New ? TEXT("new") : TEXT("old"));
			Phase.WarmupSeconds = New ? 2.0f : 4.0f;
			Phase.MeasureSeconds = 0.3f;
			const FString PhaseName = Phase.Name;
			Phase.Setup = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				const colony::PawnLooks* Looks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
				CreatorPeople::FLook Look;
				if (!Looks || !CreatorPeople::Decode(UTF8_TO_TCHAR(Looks->creator.c_str()), Look))
				{
					Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
					return;
				}
				if (State->YourLook.empty())
				{
					State->YourLook = Looks->creator;
				}
				Look.bFemale = true;
				Look.Values.Add(TEXT("mhEyes"), 1.0f);
				Look.Values.Add(TEXT("skinR"), Shot.bDark ? 0.42f : 0.91f);
				Look.Values.Add(TEXT("skinG"), Shot.bDark ? 0.28f : 0.80f);
				Look.Values.Add(TEXT("skinB"), Shot.bDark ? 0.22f : 0.75f);
				Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
				if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(SkinDetailVariable))
				{
					Variable->Set(New, ECVF_SetByCode);
				}
				Hud()->SetPeopleClothesForTest(false);
				Hud()->SetPeopleExpressionForTest(0, false);
				Hud()->SetPeopleDistanceForTest(Shot.Distance);
				Hud()->SetPeopleOrbitForTest(Shot.Orbit);
				Hud()->SetPeopleBoneForTest(Shot.Bone, Shot.Pitch);
			};
			Phase.Verify = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
				USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
				bool bRules = false;
				for (int32 i = 0; Mesh && i < Mesh->GetNumMaterials(); ++i)
				{
					float Seed = 0.0f;
					const UMaterialInterface* Material = Mesh->GetMaterial(i);
					bRules |= Material && Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("SkinSeed")), Seed);
				}
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: skin rules in the skin %d, new skin detail %d"), *PhaseName, bRules ? 1 : 0, IsSkinDetailOn() ? 1 : 0);
				if (!bRules || IsSkinDetailOn() != (New == 1))
				{
					Fail(FString::Printf(TEXT("%s: the skin has no skin rules (skin-rules step), or the tick box did not take"), *PhaseName));
				}
				if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(SkinDetailVariable))
				{
					Variable->Set(1, ECVF_SetByCode);
				}
				Hud()->SetPeopleOrbitForTest(0.0f);
				Hud()->SetPeopleBoneForTest(NAME_None, -4.0f);
			};
			Phases.Add(MoveTemp(Phase));
		}
	}
	// 3z2. The "Lifelike people" tick box (sneed 2026-12-26, docs/design/photoreal-people.md): the same face preset, pose and
	// light without it and with it: newgame_lifelike_<person>_old and _new side by side. The checks are that the switch took
	// and that the real face's shapes are on the body only with it.
	struct FLifelikeShot
	{
		const TCHAR* Name;
		bool bFemale;
		float Distance;
		float Orbit;
		float Pitch;
		int32 Race;  // RaceArt.h's; 0 a human
	};
	static const FLifelikeShot LifelikeShots[] = {
		{TEXT("woman"), true, 48.0f, 20.0f, 0.0f, 0},
		{TEXT("woman_parting"), true, 48.0f, 0.0f, -35.0f, 0},
		{TEXT("man"), false, 48.0f, 20.0f, 0.0f, 0},
		{TEXT("drow"), true, 48.0f, 20.0f, 0.0f, RaceDrow},
		{TEXT("orcoid"), false, 48.0f, 20.0f, 0.0f, RaceOrc},
	};
	for (const FLifelikeShot& Shot : LifelikeShots)
	{
		for (int32 New = 0; New < 2; ++New)
		{
			FPhase Phase;
			Phase.Name = FString::Printf(TEXT("newgame_lifelike_%s_%s"), Shot.Name, New ? TEXT("new") : TEXT("old"));
			Phase.WarmupSeconds = New ? 2.0f : 4.0f;
			Phase.MeasureSeconds = 0.3f;
			const FString PhaseName = Phase.Name;
			Phase.Setup = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				CreatorPeople::FLook Look;
				if (People.empty() || State->YourLook.empty() || !CreatorPeople::Decode(UTF8_TO_TCHAR(State->YourLook.c_str()), Look))
				{
					Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
					return;
				}
				Look.bFemale = Shot.bFemale;
				Look.Values.Add(TEXT("mhEyes"), 1.0f);
				Look.Values.Add(TEXT("facePreset"), 1.0f);
				Look.Values.Add(CreatorPeople::MakeupKey, 0.0f);  // their own bare lips
				Look.Values.Add(TEXT("race"), static_cast<float>(Shot.Race));
				if (Shot.Race > 0)
				{
					// The race brings its own colours, as when the player picks it.
					for (const TCHAR* Key : {TEXT("skinR"), TEXT("skinG"), TEXT("skinB"), TEXT("hairR"), TEXT("hairG"), TEXT("hairB"), TEXT("irisR"), TEXT("irisG"), TEXT("irisB")})
					{
						Look.Values.Remove(Key);
					}
				}
				Look.Values.Add(CreatorPeople::SkinScanKey, 1.0f);
				Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
				SetLifelikeOn(New == 1);
				Hud()->SetPeopleClothesForTest(true);
				Hud()->SetPeopleExpressionForTest(0, false);
				Hud()->SetPeopleDistanceForTest(Shot.Distance);
				Hud()->SetPeopleOrbitForTest(Shot.Orbit);
				Hud()->SetPeopleBoneForTest(TEXT("head"), Shot.Pitch);
			};
			Phase.Verify = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
				USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
				float Most = 0.0f;
				for (int32 Way = 0; Mesh && Way < colony::kRealFaceWays; ++Way)
				{
					Most = FMath::Max(Most, FMath::Abs(Mesh->GetMorphTarget(LifelikePeople::RealMorph(Way))));
				}
				bool bOtherSkin = false;  // another person's scanned skin, only while the box is ticked
				for (int32 Slot = 0; Mesh && Slot < Mesh->GetNumMaterials(); ++Slot)
				{
					const UMaterialInstanceDynamic* Worn = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot));
					bOtherSkin |= Worn && Worn->Parent && Worn->Parent->GetName().Contains(LifelikeSkinSuffix(FString()));
				}
				if (bOtherSkin != (New == 1))
				{
					Fail(FString::Printf(TEXT("%s: another person's scanned skin %s (art steps scan-skin-bake, skin-rules)"), *PhaseName, bOtherSkin ? TEXT("still on") : TEXT("missing")));
				}
				const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
				const bool bHasShapes = Asset && Asset->FindMorphTarget(LifelikePeople::RealMorph(0)) != nullptr;
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: lifelike %d, real face shapes on the body %d, strongest %.2f"), *PhaseName, IsLifelikeOn() ? 1 : 0, bHasShapes ? 1 : 0, Most);
				if (!bHasShapes || IsLifelikeOn() != (New == 1) || (Most > 0.05f) != (New == 1))
				{
					Fail(FString::Printf(TEXT("%s: no real face shapes on the body (creator-bodies step), or the tick box did not take"), *PhaseName));
				}
				SetLifelikeOn(true);
				Hud()->SetPeopleClothesForTest(false);
				Hud()->SetPeopleOrbitForTest(0.0f);
				Hud()->SetPeopleBoneForTest(NAME_None, -4.0f);
			};
			Phases.Add(MoveTemp(Phase));
		}
	}
	// 3z3. Eyes and skin a hand's width away (sneed 2026-12-29: "skin still looks like a plastic doll", "eyes still look bad in game"; docs/design/
	// eyes.md "The lifelike eye"): one woman and one man, each the same face, pose and light as before the new eyes, lashes, lids and pores
	// (_old) and with them (_new): the whole face from the front and turned, and the eyes close. The person's own eyes, not MetaHuman's.
	struct FCloseShot
	{
		const TCHAR* Name;
		bool bFemale;
		float Distance;
		float Orbit;
		float Lift;
	};
	static const FCloseShot CloseShots[] = {
		{TEXT("woman_front"), true, 46.0f, 0.0f, 2.0f},
		{TEXT("woman_turned"), true, 46.0f, 38.0f, 2.0f},
		{TEXT("woman_eyes"), true, 27.0f, 14.0f, 3.2f},
		{TEXT("man_front"), false, 48.0f, 0.0f, 3.0f},
		{TEXT("man_turned"), false, 48.0f, 38.0f, 3.0f},
		{TEXT("man_eyes"), false, 28.0f, 14.0f, 4.2f},
	};
	for (const FCloseShot& Shot : CloseShots)
	{
		for (int32 New = 0; New < 2; ++New)
		{
			FPhase Phase;
			Phase.Name = FString::Printf(TEXT("newgame_close_%s_%s"), Shot.Name, New ? TEXT("new") : TEXT("old"));
			Phase.WarmupSeconds = New ? 2.0f : 4.0f;
			Phase.MeasureSeconds = 0.3f;
			const FString PhaseName = Phase.Name;
			Phase.Setup = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				const colony::PawnLooks* CloseLooks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
				if (CloseLooks && State->YourLook.empty())  // only these phases run (-SmokePhases)
				{
					State->YourLook = CloseLooks->creator;
				}
				CreatorPeople::FLook Look;
				if (People.empty() || State->YourLook.empty() || !CreatorPeople::Decode(UTF8_TO_TCHAR(State->YourLook.c_str()), Look))
				{
					Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
					return;
				}
				Look.bFemale = Shot.bFemale;
				Look.Values.Add(TEXT("mhEyes"), 0.0f);
				Look.Values.Add(TEXT("race"), 0.0f);
				Look.Values.Add(TEXT("hairStyle"), Shot.bFemale ? 3.0f : 5.0f);  // a ponytail, short hair: nothing over the eyes
				Look.Values.Add(TEXT("facePreset"), 1.0f);
				Look.Values.Add(CreatorPeople::MakeupKey, 0.0f);
				Look.Values.Add(CreatorPeople::SkinScanKey, 1.0f);
				SetLifelikeOn(true);
				SetLifelikeCloseOn(New == 1);
				Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
				Hud()->SetPeopleClothesForTest(true);
				Hud()->SetPeopleExpressionForTest(0, false);
				Hud()->SetPeopleDistanceForTest(Shot.Distance);
				Hud()->SetPeopleOrbitForTest(Shot.Orbit);
				Hud()->SetPeopleBoneForTest(TEXT("head"), 0.0f);
				Hud()->SetPeopleLiftForTest(Shot.Lift);
			};
			Phase.Verify = [=, this]()
			{
				const colony::Sim* Sim = Bridge()->GetSim();
				const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
				ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
				USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
				bool bLifeEyes = false;
				bool bLifeLashes = false;
				bool bPores = false;
				const TArray<FName> CloseSlots = Mesh ? Mesh->GetMaterialSlotNames() : TArray<FName>();
				for (int32 Slot = 0; Slot < CloseSlots.Num(); ++Slot)
				{
					UMaterialInterface* Worn = Mesh->GetMaterial(Slot);
					UMaterial* Base = Worn ? Worn->GetBaseMaterial() : nullptr;
					bLifeEyes |= Base && Base->GetName() == MakeHumanEyeLifeMaterial;
					if (Base && (Base->GetName() == MakeHumanEyeLifeMaterial || Base->GetName() == MakeHumanLashLifeMaterial))
					{
						// One that doesn't compile is drawn in the engine's plain grey, and every other check here still passes (2027-01-01).
						const FMaterialResource* Drawn = Base->GetMaterialResource(GMaxRHIShaderPlatform);
						if (!Drawn || !Drawn->GetGameThreadShaderMap())
						{
							Fail(FString::Printf(TEXT("%s: %s did not compile and is drawn grey (art step eye-life)"), *PhaseName, *Base->GetName()));
						}
					}
					bLifeLashes |= Base && Base->GetName() == MakeHumanLashLifeMaterial && Mesh->IsMaterialSectionShown(Slot, 0);
					float Close = 0.0f;
					bPores |= Worn && Worn->GetScalarParameterValue(FMaterialParameterInfo(TEXT("SkinClose")), Close) && Close > 0.5f;
				}
				// Up close the second level is drawn: what is hidden on the first must be hidden there too (2026-12-31: every wig, cat ear and ring at once).
				int32 WrongParts = 0;
				const bool bSecondLevel = Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetSkeletalMeshAsset()->GetLODNum() > 1;
				for (int32 Slot = 0; bSecondLevel && Slot < CloseSlots.Num(); ++Slot)
				{
					WrongParts += Mesh->IsMaterialSectionShown(Slot, 0) != Mesh->IsMaterialSectionShown(Slot, 1) ? 1 : 0;
				}
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: level drawn %d, %d slots, slot list of the second level %d, shown wrongly there %d"), *PhaseName, Mesh ? Mesh->GetForcedLOD() : 0,
					CloseSlots.Num(), bSecondLevel ? Mesh->GetSkeletalMeshAsset()->GetLODInfo(1)->LODMaterialMap.Num() : 0, WrongParts);
				if (Mesh && Mesh->GetForcedLOD() == 2 && WrongParts > 0)
				{
					Fail(FString::Printf(TEXT("%s: %d hidden parts (hair, ears, jewellery) show up close"), *PhaseName, WrongParts));
				}
				const float EyesSet = Mesh ? Mesh->GetMorphTarget(TEXT("EyesSet")) : 0.0f;
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: lifelike eyes %d, lashes %d, pores %d, eyes set right %.2f"), *PhaseName, bLifeEyes ? 1 : 0, bLifeLashes ? 1 : 0, bPores ? 1 : 0, EyesSet);
				if (bLifeEyes != (New == 1) || bLifeLashes != (New == 1) || bPores != (New == 1) || (EyesSet > 0.5f) != (New == 1))
				{
					Fail(FString::Printf(TEXT("%s: the new eyes, lashes, lids or pores are %s (art steps creator-bodies, makehuman-bodies, skin-rules, eye-life)"), *PhaseName, New ? TEXT("missing") : TEXT("still on")));
				}
				SetLifelikeCloseOn(true);
				Hud()->SetPeopleClothesForTest(false);
				Hud()->SetPeopleOrbitForTest(0.0f);
				Hud()->SetPeopleLiftForTest(0.0f);
				Hud()->SetPeopleBoneForTest(NAME_None, -4.0f);
			};
			Phases.Add(MoveTemp(Phase));
		}
	}
	// 3z4. Eye colours (sneed 2026-12-31: "i remember meta eyes al had the same colour"): a group of random people has several, each in many shades, and a picked one
	// reaches whichever eye is drawn (the lifelike one, the one before it, MetaHuman's), close up and from afar.
	struct FEyeColourShot
	{
		const TCHAR* Name;
		bool bLife;
		bool bMetaHuman;
		bool bFar;
		bool bDark;  // a dark-skinned woman with brown eyes instead of a fair one with blue
		int32 Lively;
	};
	static const FEyeColourShot EyeColourShots[] = {
		{TEXT("life_blue"), true, false, false, false, 0},
		{TEXT("life_brown"), true, false, false, true, 0},
		{TEXT("life_far"), true, false, true, false, 0},
		{TEXT("before_blue"), false, false, false, false, 0},
		{TEXT("before_far"), false, false, true, true, 0},
		{TEXT("metahuman_blue"), true, true, false, false, 0},
		{TEXT("metahuman_far"), true, true, true, true, 0},
	};
	for (const FEyeColourShot& Shot : EyeColourShots)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("newgame_eyecolour_%s"), Shot.Name);
		Phase.WarmupSeconds = 2.0f;
		Phase.MeasureSeconds = 0.2f;
		const FString PhaseName = Phase.Name;
		const float EyeR = Shot.bDark ? 0.32f : 0.30f;
		const float EyeG = Shot.bDark ? 0.19f : 0.46f;
		const float EyeB = Shot.bDark ? 0.09f : 0.68f;
		Phase.Setup = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			const colony::PawnLooks* EyeLooks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
			if (EyeLooks && State->YourLook.empty())
			{
				State->YourLook = EyeLooks->creator;
			}
			CreatorPeople::FLook Look;
			if (People.empty() || State->YourLook.empty() || !CreatorPeople::Decode(UTF8_TO_TCHAR(State->YourLook.c_str()), Look))
			{
				Fail(FString::Printf(TEXT("%s: your creator look did not read"), *PhaseName));
				return;
			}
			Look.bFemale = true;
			Look.Values.Add(TEXT("mhEyes"), Shot.bMetaHuman ? 1.0f : 0.0f);
			Look.Values.Add(TEXT("race"), 0.0f);
			Look.Values.Add(TEXT("irisR"), EyeR);
			Look.Values.Add(TEXT("irisG"), EyeG);
			Look.Values.Add(TEXT("irisB"), EyeB);
			if (Shot.bDark)
			{
				Look.Values.Remove(TEXT("skinTone"));
				Look.Values.Add(TEXT("skinR"), 0.40f);
				Look.Values.Add(TEXT("skinG"), 0.265f);
				Look.Values.Add(TEXT("skinB"), 0.205f);
			}
			SetLifelikeCloseOn(Shot.bLife);
			if (IConsoleVariable* Lively = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.SkinLively")))
			{
				Lively->Set(Shot.Lively, ECVF_SetByConsole);
			}
			Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
			Hud()->SetPeopleClothesForTest(true);
			Hud()->SetPeopleExpressionForTest(0, false);
			Hud()->SetPeopleDistanceForTest(Shot.bFar ? 400.0f : 46.0f);
			Hud()->SetPeopleOrbitForTest(20.0f);
			Hud()->SetPeopleBoneForTest(TEXT("head"), 0.0f);
			Hud()->SetPeopleLiftForTest(2.0f);
		};
		Phase.Verify = [=, this]()
		{
			TSet<int32> Colours;
			int32 Blue = 0;
			int32 Brown = 0;
			int32 Green = 0;
			int32 Without = 0;
			for (int32 Seed = 1; Seed <= 200; ++Seed)
			{
				CreatorPeople::FLook Random;
				Random.Seed = Seed;
				Random.bFemale = Seed % 2 == 0;
				const CreatorPeople::FLook Full = CreatorPeople::Expanded(Random);
				const float R = Full.Get(TEXT("irisR"), 0.0f);
				const float G = Full.Get(TEXT("irisG"), 0.0f);
				const float B = Full.Get(TEXT("irisB"), 0.0f);
				Without += Full.Values.Contains(TEXT("irisR")) ? 0 : 1;
				Blue += B > R * 1.15f ? 1 : 0;
				Brown += R > G * 1.25f ? 1 : 0;
				Green += G > R * 1.15f && G > B * 1.15f ? 1 : 0;
				Colours.Add(FMath::RoundToInt(R * 100.0f) * 10000 + FMath::RoundToInt(G * 100.0f) * 100 + FMath::RoundToInt(B * 100.0f));
			}
			if (Colours.Num() < 60 || Blue == 0 || Brown == 0 || Green == 0 || Without > 0)
			{
				Fail(FString::Printf(TEXT("%s: 200 random people have %d shades of eye (blue %d, brown %d, green %d), %d have no colour of their own"), *PhaseName, Colours.Num(), Blue, Brown, Green, Without));
			}
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
			USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
			const TArray<FName> EyeSlots = Mesh ? Mesh->GetMaterialSlotNames() : TArray<FName>();
			int32 Eyes = 0;
			for (int32 Slot = 0; Slot < EyeSlots.Num(); ++Slot)
			{
				UMaterialInterface* Worn = EyeSlots[Slot].ToString().Contains(TEXT("_poly")) ? Mesh->GetMaterial(Slot) : nullptr;
				if (!Worn)
				{
					continue;
				}
				const UMaterial* Base = Worn->GetBaseMaterial();
				const FString BaseName = Base ? Base->GetName() : FString();
				FLinearColor Drawn = FLinearColor::Black;
				float Amount = 1.0f;
				const bool bMhEye = Worn->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Iris Colour Primary")), Drawn);
				if (!bMhEye)
				{
					Worn->GetVectorParameterValue(FMaterialParameterInfo(TEXT("IrisColour")), Drawn);
					Worn->GetScalarParameterValue(FMaterialParameterInfo(TEXT("IrisAmount")), Amount);
				}
				const FLinearColor Wanted = FLinearColor::FromSRGBColor(FLinearColor(EyeR, EyeG, EyeB).ToFColor(false));
				const bool bRightEye = Shot.bMetaHuman ? bMhEye : (BaseName == MakeHumanEyeLifeMaterial) == Shot.bLife;
				UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: %d shades of eye among 200; eye %s, colour %s, wanted %s, amount %.2f"), *PhaseName, Colours.Num(), *BaseName, *Drawn.ToString(), *Wanted.ToString(), Amount);
				if (!bRightEye || !Drawn.Equals(Wanted, 0.03f) || Amount < 0.8f)
				{
					Fail(FString::Printf(TEXT("%s: the picked eye colour did not reach the eye (%s)"), *PhaseName, *BaseName));
				}
				++Eyes;
			}
			if (Eyes == 0)
			{
				Fail(FString::Printf(TEXT("%s: no eyes found"), *PhaseName));
			}
			const IConsoleVariable* Scatter = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SSS.Checkerboard"));
			if (Scatter && Scatter->GetInt() != 1)
			{
				Fail(FString::Printf(TEXT("%s: r.SSS.Checkerboard is %d; anything but 1 turns irises grey from the side (docs/design/eyes.md)"), *PhaseName, Scatter->GetInt()));
			}
			SetLifelikeCloseOn(true);
			if (IConsoleVariable* Lively = IConsoleManager::Get().FindConsoleVariable(TEXT("Pawns.SkinLively")))
			{
				Lively->Set(0, ECVF_SetByConsole);
			}
			Hud()->SetPeopleClothesForTest(false);
			Hud()->SetPeopleOrbitForTest(0.0f);
			Hud()->SetPeopleLiftForTest(0.0f);
			Hud()->SetPeopleBoneForTest(NAME_None, -4.0f);
		};
		Phases.Add(MoveTemp(Phase));
	}
	// 2e-film. -EyesFilm: the same woman's and man's eyes moving (docs/design/eyes.md): to the sides, down, up, a blink, narrowed over the sights, hit.
	// One picture every 1/15 s of the script, however slow the pictures are: Saved/Smoke/newgame/eyes_<woman|man>_<n>.png.
	for (int32 Who = 0; Who < 2 && FParse::Param(FCommandLine::Get(), TEXT("EyesFilm")); ++Who)
	{
		struct FEyesFilmKey
		{
			float At, Yaw, Pitch, Shut, Wide, Squint;
		};
		static const FEyesFilmKey EyesFilmKeys[] = {{0.0f, 0, 0, 0, 0, 0}, {0.6f, 24, 0, 0, 0, 0}, {1.3f, -24, 2, 0, 0, 0}, {2.0f, 0, -16, 0.40f, 0, 0}, {2.6f, 10, 12, 0, 0.33f, 0},
			{3.2f, 0, 0, 1, 0, 0}, {3.35f, 0, 0, 0, 0, 0}, {3.8f, 3, 0, 0, 0, 0.45f}, {4.8f, 0, 0, 1, 0, 0}, {4.95f, 0, 0, 0, 0.75f, 0}, {5.5f, 0, 0, 0, 0, 0}};
		constexpr int32 EyesFilmShots = 90;
		const TSharedRef<int32> Shot = MakeShared<int32>(0);
		const TCHAR* const Name = Who == 0 ? TEXT("woman") : TEXT("man");
		FPhase Film;
		Film.Name = FString::Printf(TEXT("newgame_close_%s_film"), Name);
		Film.WarmupSeconds = 4.0f;
		Film.MeasureSeconds = 45.0f;
		Film.Setup = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			const colony::PawnLooks* CloseLooks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
			if (CloseLooks && State->YourLook.empty())  // only these phases run (-SmokePhases)
			{
				State->YourLook = CloseLooks->creator;
			}
			CreatorPeople::FLook Look;
			if (People.empty() || State->YourLook.empty() || !CreatorPeople::Decode(UTF8_TO_TCHAR(State->YourLook.c_str()), Look))
			{
				Fail(FString::Printf(TEXT("newgame_close_%s_film: your creator look did not read"), Name));
				return;
			}
			Look.bFemale = Who == 0;
			Look.Values.Add(TEXT("mhEyes"), 0.0f);
			Look.Values.Add(TEXT("race"), 0.0f);
			Look.Values.Add(TEXT("hairStyle"), Who == 0 ? 3.0f : 5.0f);
			Look.Values.Add(TEXT("facePreset"), 1.0f);
			Look.Values.Add(CreatorPeople::MakeupKey, 0.0f);
			Look.Values.Add(CreatorPeople::SkinScanKey, 1.0f);
			SetLifelikeOn(true);
			SetLifelikeCloseOn(true);
			Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
			Hud()->SetPeopleClothesForTest(true);
			Hud()->SetPeopleExpressionForTest(0, false);
			Hud()->SetPeopleDistanceForTest(Who == 0 ? 27.0f : 28.0f);
			Hud()->SetPeopleOrbitForTest(8.0f);
			Hud()->SetPeopleBoneForTest(TEXT("head"), 0.0f);
			Hud()->SetPeopleLiftForTest(Who == 0 ? 3.2f : 4.2f);
		};
		Film.OnFrame = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
			if (!Actor || PhaseTime < 4.0f || *Shot > EyesFilmShots || FScreenshotRequest::IsScreenshotRequested())
			{
				return;
			}
			if (*Shot == EyesFilmShots)
			{
				Actor->SetEyesForTest(nullptr);
				++*Shot;
				return;
			}
			const float At = static_cast<float>(*Shot) / 15.0f;
			colony::BodyLifePose Pose;
			Pose.eyesOn = 1.0f;
			for (const FEyesFilmKey& Key : EyesFilmKeys)
			{
				// A jump of the eyes takes about 0.07 s.
				const float In = FMath::Clamp((At - Key.At) / 0.07f, 0.0f, 1.0f);
				Pose.eyeYaw = FMath::Lerp(Pose.eyeYaw, Key.Yaw, In);
				Pose.eyePitch = FMath::Lerp(Pose.eyePitch, Key.Pitch, In);
				Pose.lidShut = FMath::Lerp(Pose.lidShut, Key.Shut, In);
				Pose.lidWide = FMath::Lerp(Pose.lidWide, Key.Wide, In);
				Pose.lidSquint = FMath::Lerp(Pose.lidSquint, Key.Squint, In);
			}
			Actor->SetEyesForTest(&Pose);
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/newgame") / FString::Printf(TEXT("eyes_%s_%03d.png"), Name, *Shot), false, false);
			++*Shot;
		};
		Film.Verify = [=, this]()
		{
			if (*Shot < EyesFilmShots)
			{
				Fail(FString::Printf(TEXT("newgame_close_%s_film: only %d of %d pictures"), Name, *Shot, EyesFilmShots));
			}
			Hud()->SetPeopleClothesForTest(false);
			Hud()->SetPeopleOrbitForTest(0.0f);
			Hud()->SetPeopleLiftForTest(0.0f);
			Hud()->SetPeopleBoneForTest(NAME_None, -4.0f);
		};
		Phases.Add(MoveTemp(Film));
	}
	{
		// Back to your own look and the usual distance for the pages after.
		FPhase Back;
		Back.Name = TEXT("newgame_mh_back");
		Back.WarmupSeconds = 0.5f;
		Back.MeasureSeconds = 0.1f;
		Back.Setup = [=, this]()
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
			CreatorPeople::FLook Mine;
			if (!People.empty() && !State->YourLook.empty() && CreatorPeople::Decode(UTF8_TO_TCHAR(State->YourLook.c_str()), Mine))
			{
				Hud()->SubmitPeopleLookForTest(People[0], 0, Mine);
			}
			State->YourLook.clear();
			Hud()->SetPeopleDistanceForTest(280.0f);
		};
		Phases.Add(MoveTemp(Back));
	}

	// 3a. You with dark skin, seen from the lit side (sneed 2026-11-26: on this screen a Melanesian woman's lit skin washed
	// out to white; the Debug creator never showed it). -NewGameEthnicity=<label or number> picks another preset.
	FPhase DarkPhase;
	DarkPhase.Name = TEXT("newgame_you_dark");
	DarkPhase.WarmupSeconds = 3.0f;
	DarkPhase.MeasureSeconds = 0.3f;
	DarkPhase.Setup = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		const colony::PawnLooks* Looks = People.empty() ? nullptr : Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
		CreatorPeople::FLook Look;
		if (!Looks || !CreatorPeople::Decode(UTF8_TO_TCHAR(Looks->creator.c_str()), Look))
		{
			Fail(TEXT("newgame_you_dark: your creator look did not read"));
			return;
		}
		State->YourLook = Looks->creator;
		FString Wanted = TEXT("Melanesian and Aboriginal Australian");
		FParse::Value(FCommandLine::Get(), TEXT("NewGameEthnicity="), Wanted);
		int32 Picked = Wanted.IsNumeric() ? FCString::Atoi(*Wanted) : INDEX_NONE;
		for (int32 e = 0; Picked == INDEX_NONE && e < CreatorPeople::EthnicityCount(); ++e)
		{
			Picked = CreatorPeople::EthnicityLabel(e) == Wanted ? e : INDEX_NONE;
		}
		if (Picked == INDEX_NONE)
		{
			Fail(FString::Printf(TEXT("newgame_you_dark: no ethnicity '%s'"), *Wanted));
			return;
		}
		CreatorPeople::ApplyEthnicity(Look, Picked);
		Hud()->SubmitPeopleLookForTest(People[0], 0, Look);
		Hud()->SetPeopleOrbitForTest(35.0f);
		UE_LOG(LogTemp, Display, TEXT("NEWGAME dark skin: you as %s"), *CreatorPeople::EthnicityLabel(Picked));
	};
	DarkPhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		if (const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			UE_LOG(LogTemp, Display, TEXT("NEWGAME dark skin: sky at %.2f h, exposure %.1f EV"), Sky->GetHourOverride(), Sky->GetExposure());
		}
		Hud()->SetPeopleOrbitForTest(0.0f);
		CreatorPeople::FLook Back;
		if (!People.empty() && !State->YourLook.empty() && CreatorPeople::Decode(UTF8_TO_TCHAR(State->YourLook.c_str()), Back))
		{
			Hud()->SubmitPeopleLookForTest(People[0], 0, Back);  // the default woman again for the pages after
		}
		State->YourLook.clear();
	};
	Phases.Add(MoveTemp(DarkPhase));

	// 3b. Clothes on, spinning: the cargo pack's cotton shown on the body (cosmetic), the body turning on the turntable.
	FPhase ClothesPhase;
	ClothesPhase.Name = TEXT("newgame_you_clothes");
	ClothesPhase.WarmupSeconds = 2.5f;
	ClothesPhase.MeasureSeconds = 0.3f;
	ClothesPhase.Setup = [=, this]()
	{
		Hud()->SetPeopleClothesForTest(true);
		Hud()->SetPeopleSpinForTest(240.0f);
		Hud()->SetPeopleOrbitForTest(35.0f);  // the right-button orbit: the camera a little round to one side
	};
	ClothesPhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		const ASimPawnActor* Actor = People.empty() ? nullptr : Pawns()->FindPawn(People[0]);
		UE_LOG(LogTemp, Display, TEXT("NEWGAME clothes on: %d pieces, %d cut, %d garment meshes, spin %.0f degrees"), Actor ? Actor->GetApparel().Pieces.Num() : -1,
			Actor ? Actor->GetGarmentCuts().Num() : -1, Actor ? Actor->GetWornMeshes().Num() : -1, Actor ? Actor->GetPreviewSpin() : 0.0f);
		if (!Actor || People.empty() || !Pawns()->HasApparelPreview(People[0]))
		{
			Fail(TEXT("newgame_you_clothes: the clothes-on preview is not set on you"));
		}
		// The cargo pack's cotton shirt and trousers, drawn as MakeHuman garments (#425).
		else if (Actor->GetApparel().Pieces.Num() != 2 || Actor->GetGarmentCuts().Num() != 2 || Actor->GetWornMeshes().IsEmpty())
		{
			Fail(TEXT("newgame_you_clothes: the cotton shirt and trousers are not drawn on you"));
		}
		if (Actor && FMath::Abs(Actor->GetPreviewSpin()) < 1.0f)
		{
			Fail(TEXT("newgame_you_clothes: the turntable did not turn the body"));
		}
		if (!ShownAlone(TEXT("you_clothes"), 0))
		{
			Fail(TEXT("newgame_you_clothes: someone besides you stands on the spot"));
		}
		const colony::Gear* Worn = People.empty() ? nullptr : Sim->things().registry().try_get<colony::Gear>(People[0]);
		if (Worn && !Worn->apparel.empty())
		{
			Fail(TEXT("newgame_you_clothes: the preview put real clothes on in the sim"));
		}
		Hud()->SetPeopleClothesForTest(false);
		Hud()->SetPeopleOrbitForTest(0.0f);
	};
	Phases.Add(MoveTemp(ClothesPhase));

	// 3c. Your companions: random traits for the first stranger, the traits and skills shown.
	FPhase CompanionsPhase;
	CompanionsPhase.Name = TEXT("newgame_companions");
	CompanionsPhase.WarmupSeconds = 2.5f;
	CompanionsPhase.MeasureSeconds = 0.5f;
	CompanionsPhase.Setup = [=, this]()
	{
		Hud()->SetPeopleForTest(1, 0);
		colony::SetColonistTraitsCommand Dice;
		Dice.slot = 1;
		Dice.randomize = true;
		Dice.roll = 3;
		Bridge()->Submit(Dice);
	};
	CompanionsPhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		if (Hud()->GetMainMenuPage() != 4 || People.size() != 3 || Sim->time().steps != 0)
		{
			Fail(TEXT("newgame_companions: the companions page is not open, or the game started"));
			return;
		}
		for (size_t Slot = 1; Slot < People.size(); ++Slot)
		{
			const colony::Colonist* C = Sim->colonistOf(People[Slot]);
			const int32 Spent = C ? colony::traitPointsSpent(Sim->defs(), C->traits) : -1;
			UE_LOG(LogTemp, Display, TEXT("NEWGAME companion %s: age %d, %d traits, %d of 10 points"), *NewGameSmokeName(*Sim, People[Slot]), C ? C->age : -1,
				C ? static_cast<int32>(C->traits.size()) : -1, Spent);
			if (!C || C->age != 18 || Spent != 10)
			{
				Fail(TEXT("newgame_companions: a companion is not 18 with all 10 trait points spent"));
			}
		}
		if (!ShownAlone(TEXT("companions"), 1))
		{
			Fail(TEXT("newgame_companions: the stranger being shaped does not stand alone on the spot"));
		}
	};
	Phases.Add(MoveTemp(CompanionsPhase));

	// 4. The companions' Looks tab on the first stranger, after a reroll of the second.
	FPhase LooksPhase;
	LooksPhase.Name = TEXT("newgame_looks");
	LooksPhase.WarmupSeconds = 3.0f;
	LooksPhase.MeasureSeconds = 0.5f;
	LooksPhase.Setup = [=, this]()
	{
		Hud()->SetPeopleForTest(1, 1);
		Bridge()->Submit(colony::RerollColonistCommand{2});
		// A hair style for the first stranger alone (sneed 2026-11-25: "it picks for all characters"): Short (index 5 of
		// the creator's styles), on top of the look it has.
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		const colony::PawnLooks* First = People.size() == 3 ? Sim->things().registry().try_get<colony::PawnLooks>(People[1]) : nullptr;
		const colony::PawnLooks* Yours = People.size() == 3 ? Sim->things().registry().try_get<colony::PawnLooks>(People[0]) : nullptr;
		CreatorPeople::FLook Look;
		if (First && Yours && CreatorPeople::Decode(UTF8_TO_TCHAR(First->creator.c_str()), Look))
		{
			State->YourLook = Yours->creator;
			Look.Values.Add(TEXT("hairStyle"), 5.0f);
			colony::EditColonistCommand Edit;
			Edit.slot = 1;
			Edit.setCreator = true;
			Edit.creator = TCHAR_TO_UTF8(*CreatorPeople::Encode(Look));
			Bridge()->Submit(Edit);
		}
	};
	LooksPhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const std::vector<colony::Entity> People = Sim ? Sim->startingColonistSlots() : std::vector<colony::Entity>();
		if (People.size() != 3 || Sim->time().steps != 0)
		{
			Fail(TEXT("newgame_looks: the reroll lost a colonist or the game started"));
			return;
		}
		const colony::Colonist* Third = Sim->colonistOf(People[2]);
		UE_LOG(LogTemp, Display, TEXT("NEWGAME reroll: %s -> %s"), UTF8_TO_TCHAR(State->RerolledName.c_str()), *NewGameSmokeName(*Sim, People[2]));
		const colony::PawnLooks* ThirdLooks = Sim->things().registry().try_get<colony::PawnLooks>(People[2]);
		if (!Third || !ThirdLooks || ThirdLooks->creator.empty())
		{
			Fail(TEXT("newgame_looks: the rerolled colonist has no creator look"));
		}
		const colony::PawnLooks* FirstLooks = Sim->things().registry().try_get<colony::PawnLooks>(People[1]);
		const colony::PawnLooks* YourLooks = Sim->things().registry().try_get<colony::PawnLooks>(People[0]);
		UE_LOG(LogTemp, Display, TEXT("NEWGAME hair style: first stranger '%s', you '%s'"), FirstLooks ? UTF8_TO_TCHAR(FirstLooks->creator.c_str()) : TEXT("-"),
			YourLooks ? UTF8_TO_TCHAR(YourLooks->creator.c_str()) : TEXT("-"));
		if (!FirstLooks || FirstLooks->creator.find("hairStyle=5;") == std::string::npos)
		{
			Fail(TEXT("newgame_looks: the first stranger did not take the Short hair style"));
		}
		if (!YourLooks || YourLooks->creator != State->YourLook || (ThirdLooks && ThirdLooks->creator.find("hairStyle=5;") != std::string::npos &&
			ThirdLooks->creator == FirstLooks->creator))
		{
			Fail(TEXT("newgame_looks: a hair style for the first stranger reached someone else"));
		}
		if (!ShownAlone(TEXT("looks"), 1))
		{
			Fail(TEXT("newgame_looks: the stranger being shaped does not stand alone on the spot"));
		}
	};
	Phases.Add(MoveTemp(LooksPhase));

	// 5. Start: the pods come down in the opening shot (docs/design/crash-landing.md), the sim waiting.
	FPhase IntroPhase;
	IntroPhase.Name = TEXT("newgame_intro");
	IntroPhase.WarmupSeconds = 3.0f;  // the high shot, the plasma round the pods
	IntroPhase.MeasureSeconds = 0.5f;
	IntroPhase.Setup = [=, this]() { Hud()->LandColonyForTest(); };
	IntroPhase.Verify = [=, this]()
	{
		const UCrashIntroSubsystem* Intro = GetWorld()->GetSubsystem<UCrashIntroSubsystem>();
		const colony::Sim* Sim = Bridge()->GetSim();
		UE_LOG(LogTemp, Display, TEXT("NEWGAME intro: playing %d, %d fallers, %d impacts, %.1f s"), Intro && Intro->IsPlaying() ? 1 : 0,
			Intro ? Intro->GetFallers() : 0, Intro ? Intro->GetImpacts() : 0, Intro ? Intro->GetSeconds() : 0.0f);
		if (!Intro || !Intro->IsPlaying() || Intro->GetFallers() < 3)
		{
			Fail(TEXT("newgame_intro: the landing pods' opening shot is not playing"));
		}
		if (Sim && Sim->time().steps > 1)
		{
			Fail(TEXT("newgame_intro: the sim ran during the opening shot"));
		}
		if (Intro)
		{
			UE_LOG(LogTemp, Display, TEXT("NEWGAME intro: landing %s, %d live plasma sims"), *Intro->GetFilm().Name, Intro->GetPlasmaSims());
		}
	};
	Phases.Add(MoveTemp(IntroPhase));
	// Pictures of the low shot (the ground below must be there, no map edge) and of the pods landing one after another.
	for (const TPair<const TCHAR*, float>& Shot : {TPair<const TCHAR*, float>(TEXT("newgame_intro_low"), 4.0f), TPair<const TCHAR*, float>(TEXT("newgame_intro_down"), 5.5f)})
	{
		FPhase ShotPhase;
		ShotPhase.Name = Shot.Key;
		ShotPhase.WarmupSeconds = Shot.Value;
		ShotPhase.MeasureSeconds = 0.5f;
		const FString ShotName = Shot.Key;
		// Every frame of the film, and only while it plays: on a slow PC it is over before the second picture, and the line
		// rightly shows in the overseer view after it (PC 2026-12-28). One frame is let go: the film may start after the line's own tick.
		const TSharedRef<int32> EdgeSeen = MakeShared<int32>(0);
		ShotPhase.OnFrame = [=, this]()
		{
			const UCrashIntroSubsystem* Film = GetWorld()->GetSubsystem<UCrashIntroSubsystem>();
			const UHorizonSubsystem* Horizon = GetWorld()->GetSubsystem<UHorizonSubsystem>();
			*EdgeSeen += Film && Film->IsPlaying() && Horizon && Horizon->IsEdgeLineShown() ? 1 : 0;
		};
		ShotPhase.Verify = [=, this]()
		{
			const UCrashIntroSubsystem* Intro = GetWorld()->GetSubsystem<UCrashIntroSubsystem>();
			if (*EdgeSeen > 1)
			{
				Fail(FString::Printf(TEXT("%s: the map's edge line shows in the landing film (%d frames)"), *ShotName, *EdgeSeen));
			}
			UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: playing %d, %d impacts, %.1f s"), *ShotName, Intro && Intro->IsPlaying() ? 1 : 0,
				Intro ? Intro->GetImpacts() : 0, Intro ? Intro->GetSeconds() : 0.0f);
		};
		Phases.Add(MoveTemp(ShotPhase));
	}

	// 6. In on the overseer view: the game runs, the people keep their looks.
	FPhase LandedPhase;
	LandedPhase.Name = TEXT("newgame_landed");
	LandedPhase.WarmupSeconds = 11.0f;  // the film (with the shots before): 5 s high, 6.5 s low, the other pods up to ~6 s either side, 1.6 s watching, 3 s glide

	LandedPhase.MeasureSeconds = 0.5f;
	LandedPhase.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		if (const UCrashIntroSubsystem* Intro = GetWorld()->GetSubsystem<UCrashIntroSubsystem>(); !Intro || Intro->IsPlaying() || !Intro->HasFinished() ||
			Intro->GetImpacts() < 3)
		{
			Fail(TEXT("newgame_landed: the opening shot did not end with every pod down"));
		}
		else
		{
			// Staggered touchdowns (sneed 2026-12-10: "the shuttles landed at the same time"): no two pods within 0.5 s.
			// In film order (pods seen down in the same slow frame are listed in spawn order).
			TArray<float> Down = Intro->GetTouchdowns();
			Down.Sort();
			FString List;
			for (int32 I = 0; I < Down.Num(); ++I)
			{
				List += FString::Printf(TEXT("%.2f "), Down[I]);
				if (I > 0 && Down[I] - Down[I - 1] < 0.5f)
				{
					Fail(TEXT("newgame_landed: two pods touched down together"));
				}
			}
			UE_LOG(LogTemp, Display, TEXT("NEWGAME landed: touchdowns %s"), *List);
		}
		if (!Sim || Hud()->IsMainMenuOpen() || Sim->time().steps == 0)
		{
			Fail(TEXT("newgame_landed: the game did not start after Start"));
			return;
		}
		if (const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>(); Sky && Sky->GetHourOverride() >= 0.0f)
		{
			Fail(TEXT("newgame_landed: the sky is still held at the character screen's hour"));
		}
		if (const UTerrainSubsystem* Terrain = GetWorld()->GetSubsystem<UTerrainSubsystem>(); Terrain && Terrain->GetPlantClearingCount() > 0)
		{
			Fail(TEXT("newgame_landed: the character screen's clearings still hide plants"));
		}
		for (const colony::Entity Pawn : Sim->startingColonistSlots())
		{
			const colony::PawnLooks* PawnLooks = Sim->things().registry().try_get<colony::PawnLooks>(Pawn);
			if (!PawnLooks || PawnLooks->creator.empty())
			{
				Fail(TEXT("newgame_landed: a colonist lost its creator look"));
			}
			// Cut away (still sitting in its closed landing pod) is not the character screen's hiding.
			if (const ASimPawnActor* Actor = Pawns()->FindPawn(Pawn); Actor && Actor->IsBodyHidden() && !Actor->IsCutAway())
			{
				Fail(TEXT("newgame_landed: a colonist the character screen hid is still hidden"));
			}
		}
	};
	Phases.Add(MoveTemp(LandedPhase));

	// 7. Out of the pods, 1 to 3 s apart: everyone is out, on the colonist bar and can be taken over.
	FPhase OutPhase;
	OutPhase.Name = TEXT("newgame_pods_out");
	OutPhase.WarmupSeconds = 10.0f;
	OutPhase.MeasureSeconds = 0.5f;
	OutPhase.Verify = [=, this]()
	{
		int32 Inside = 0;
		int32 Open = 0;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			Inside += View.inPod ? 1 : 0;
			Open += View.opened ? 1 : 0;
		}
		UE_LOG(LogTemp, Display, TEXT("NEWGAME pods: %d still inside, %d hatches open"), Inside, Open);
		if (Inside > 0 || Open < 3)
		{
			Fail(TEXT("newgame_pods_out: not everyone stepped out of an open pod"));
		}
	};
	Phases.Add(MoveTemp(OutPhase));

	// 8. Lip sync (sneed 2026-12-14): your pawn reads a recorded line (Voice_TestSpeech, as Developer options' "Say a
	// test line") and its mouth follows the sound, in each face mode: our own ARKit shapes, MetaHuman's face shapes (the
	// default) and MetaHuman's full face rig. Close up on the mouth; the pictures are at 2.29 s into the line (an open
	// vowel) and, for the last, 2.44 s (the lips shut for a b). docs/design/faces-mocap.md "Lip sync".
	struct FLipShot
	{
		const TCHAR* Name;
		int32 Mode;  // 0 our ARKit shapes, 1 MetaHuman face shapes, 2 MetaHuman's full rig
		float At;    // seconds into the line
	};
	for (const FLipShot& Shot : {FLipShot{TEXT("newgame_lipsync_ak"), 0, 2.29f}, FLipShot{TEXT("newgame_lipsync_mh"), 1, 2.29f},
		FLipShot{TEXT("newgame_lipsync_rig"), 2, 2.29f}, FLipShot{TEXT("newgame_lipsync_closed"), 2, 2.44f}})
	{
		FPhase Phase;
		Phase.Name = Shot.Name;
		Phase.WarmupSeconds = 1.0f;
		Phase.MeasureSeconds = 7.2f;
		Phase.ScreenshotAt = Shot.At - Phase.WarmupSeconds;
		const FString PhaseName = Shot.Name;
		const int32 Mode = Shot.Mode;
		const auto Speaker = [=, this]() -> ASimPawnActor*
		{
			const colony::Sim* Sim = Bridge()->GetSim();
			if (!Sim)
			{
				return nullptr;
			}
			colony::Entity Pawn = Sim->controlledPawn();
			if (Pawn == colony::kNoEntity && !Sim->startingColonistSlots().empty())
			{
				Pawn = Sim->startingColonistSlots()[0];
			}
			return Pawn == colony::kNoEntity ? nullptr : Pawns()->FindPawn(Pawn);
		};
		const auto Frame = [this, Speaker]()
		{
			// The camera stays on the mouth as the pawn moves.
			ASimPawnActor* Actor = Speaker();
			const USkeletalMeshComponent* Mesh = Actor ? Actor->GetMakeHumanMesh() : nullptr;
			if (!Mesh)
			{
				return;
			}
			const FVector Forward = Actor->GetActorForwardVector().GetSafeNormal2D();
			const FVector Mouth = Mesh->GetBoneLocation(TEXT("head")) + Forward * 8.0f - FVector(0.0f, 0.0f, 2.0f);
			const FVector Eye = Mouth + Forward * 55.0f + FVector(0.0f, 0.0f, 4.0f);
			ViewFrom(Eye, (Mouth - Eye).Rotation());
		};
		Phase.Setup = [=, this]()
		{
			State->LipFrames = 0;
			State->LipSpeaking = 0;
			State->LipClosed = 0;
			State->LipJawMin = 1.0f;
			State->LipJawMax = 0.0f;
			ASimPawnActor* Actor = Speaker();
			USoundSubsystem* Sound = GetWorld()->GetSubsystem<USoundSubsystem>();
			if (!Actor || !Sound)
			{
				Fail(FString::Printf(TEXT("%s: no pawn to speak"), *PhaseName));
				return;
			}
			Actor->SetMetaHumanRig(Mode == 2);
			Actor->SetMetaHumanShapes(Mode >= 1);
			Frame();
			if (!Sound->PlayPawnLine(TEXT("Voice_TestSpeech"), Actor->GetThing()))
			{
				Fail(FString::Printf(TEXT("%s: the test line Voice_TestSpeech did not play"), *PhaseName));
			}
		};
		Phase.OnFrame = [=, this]()
		{
			Frame();
			const ASimPawnActor* Actor = Speaker();
			if (!Actor)
			{
				return;
			}
			++State->LipFrames;
			if (Actor->GetLipSyncShare() > 0.9f)
			{
				++State->LipSpeaking;
				State->LipJawMin = FMath::Min(State->LipJawMin, Actor->GetLipSyncJaw());
				State->LipJawMax = FMath::Max(State->LipJawMax, Actor->GetLipSyncJaw());
				State->LipClosed += Actor->GetLipSyncClose() > 0.03f ? 1 : 0;
			}
		};
		Phase.Verify = [=, this]()
		{
			ASimPawnActor* Actor = Speaker();
			UE_LOG(LogTemp, Display, TEXT("NEWGAME %s: live face %d, speaking %d of %d frames, jaw %.2f to %.2f, lips shut %d frames, %d clips read"),
				*PhaseName, Actor && Actor->IsLiveFaceActive() ? 1 : 0, State->LipSpeaking, State->LipFrames, State->LipJawMin, State->LipJawMax,
				State->LipClosed, FPawnLipSync::TracksRead());
			if (State->LipSpeaking < State->LipFrames / 2 || State->LipJawMax < 0.3f || State->LipJawMin > 0.15f || State->LipClosed < 1)
			{
				Fail(FString::Printf(TEXT("%s: the mouth did not follow the line (speaking %d of %d frames, jaw %.2f to %.2f, shut %d)"), *PhaseName,
					State->LipSpeaking, State->LipFrames, State->LipJawMin, State->LipJawMax, State->LipClosed));
			}
			if (Actor && Mode == 2 && !FPawnFaceMocapLibrary::HasMetaHumanRig(Actor->GetMakeHumanMesh() ? Actor->GetMakeHumanMesh()->GetSkeletalMeshAsset() : nullptr))
			{
				Fail(FString::Printf(TEXT("%s: the body has no MetaHuman rig shapes"), *PhaseName));
			}
			if (Actor)
			{
				Actor->SetMetaHumanRig(false);
				Actor->SetMetaHumanShapes(true);
			}
		};
		Phases.Add(MoveTemp(Phase));
	}
}
