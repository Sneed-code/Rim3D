#include "ProtagonistSubsystem.h"
#include "FrameCost.h"
#include "GunRangeSubsystem.h"
#include "InventoryPanelSubsystem.h"
#include "LettersSubsystem.h"
#include "KeyBindings.h"
#include "SlowTime.h"
#include "WeaponDrawSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Engine/Scene.h"
#include "Engine/World.h"
#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "HAL/PlatformTime.h"
#include "Misc/Parse.h"

#include <imgui.h>

#include "ColonyHudStyle.h"

#include "ColonyHudSubsystem.h"
#include "ConvoySubsystem.h"
#include "DebugScenes.h"
#include "AircraftSubsystem.h"
#include "FightSubsystem.h"
#include "FilmSubsystem.h"
#include "FlyModeSubsystem.h"
#include "MartialSubsystem.h"
#include "OverseerPawn.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "SimPicking.h"
#include "PartyPanelSubsystem.h"
#include "PowersPanelSubsystem.h"
#include "RideDraw.h"
#include "ShieldBeltText.h"
#include "SimSubsystem.h"
#include "StarshipSubsystem.h"
#include "SkySubsystem.h"
#include "SoundSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

DEFINE_LOG_CATEGORY_STATIC(LogProtagonist, Log, All);

namespace
{
	FAutoConsoleCommandWithWorld GProtagonistEnterCommand(
		TEXT("Protagonist.Enter"), TEXT("Switches to direct control of the protagonist (or the colonist selected in the overseer view)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr)
			{
				Protagonist->EnterDirectMode();
			}
		}));

	FAutoConsoleCommandWithWorld GProtagonistExitCommand(
		TEXT("Protagonist.Exit"), TEXT("Returns from direct control to the overseer view."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr)
			{
				Protagonist->ExitDirectMode();
			}
		}));

	// The death screen (docs/design/protagonist.md "Death"): all in real seconds, since the world runs slowed.
	constexpr float kProtagonistDeathTimeDilation = 0.2f;  // 80% slower: the world and, because the sim ticks on world time, the sim
	constexpr double kProtagonistDeathGreySeconds = 1.5;   // colour drains to grey over this
	constexpr double kProtagonistDeathTextSeconds = 1.0;   // the words and the band fade in over this
	constexpr double kProtagonistDeathPromptAt = 2.0;      // the "Space" prompt appears this long after the death
	const TCHAR* const kProtagonistDeathCue = TEXT("Player_Died");

	/** Colour drained from the view through the camera's own post process (0 full colour, 1 black and white). */
	void ProtagonistSetGrey(UCameraComponent* Camera, float Grey)
	{
		if (!Camera)
		{
			return;
		}
		FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
		PostProcess.bOverride_ColorSaturation = Grey > 0.0f;
		const double Saturation = 1.0 - static_cast<double>(FMath::Clamp(Grey, 0.0f, 1.0f));
		PostProcess.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.0);
		if (Grey > 0.0f)
		{
			Camera->PostProcessBlendWeight = 1.0f;
		}
	}

	void ProtagonistText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}

	bool ProtagonistSpeedButton(const char* Label, int32 Speed, USimSubsystem& Bridge)
	{
		const bool bActive = Bridge.GetSpeed() == Speed;
		if (bActive)
		{
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.75f, 1.0f));
		}
		const bool bClicked = ImGui::Button(Label);
		if (bActive)
		{
			ImGui::PopStyleColor();
		}
		if (bClicked)
		{
			Bridge.SetSpeed(Speed);
		}
		return bClicked;
	}

	bool ProtagonistIsColonistOnMap(const USimSubsystem& Bridge, colony::Entity Pawn)
	{
		const colony::ThingView* View = Pawn != colony::kNoEntity && Bridge.GetSim() ? Bridge.GetCurrentSnapshot().find(Pawn) : nullptr;
		return View != nullptr && !View->downed && !View->dead && !View->inPod && Bridge.GetSim()->colonistOf(Pawn) != nullptr;
	}
}

bool UProtagonistSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UProtagonistSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UProtagonistSubsystem, STATGROUP_Tickables);
}

void UProtagonistSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		BeforeStepHandle = Bridge->OnBeforeStep.AddUObject(this, &UProtagonistSubsystem::OnBeforeStep);
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UProtagonistSubsystem::OnSimEvent);
		CrossedHandle = Bridge->OnCrossed.AddUObject(this, &UProtagonistSubsystem::OnCrossed);
	}
	Collection.InitializeDependency<UOverseerSubsystem>();
	Collection.InitializeDependency<USimPawnSubsystem>();
	// Tab is the lock-on key (sneed 2026-11-20: "when I use Tab it stops me, and pressing Tab again doesn't change
	// targets"). Unreal's menus move keyboard focus to the next widget on Tab (and the arrow keys): Tab took the focus off
	// the game view, which lets go of every held key (W, sprint) and sends the next Tab to that widget instead of the
	// game. The game's screens are drawn with ImGui and need none of it, so it is turned off while the game runs.
	if (FSlateApplication::IsInitialized())
	{
		PreviousNavigation = FSlateApplication::Get().GetNavigationConfig();
		TSharedRef<FNavigationConfig> Navigation = MakeShared<FNavigationConfig>();
		Navigation->bTabNavigation = false;
		Navigation->bKeyNavigation = false;
		Navigation->bAnalogNavigation = false;
		FSlateApplication::Get().SetNavigationConfig(Navigation);
	}
}

void UProtagonistSubsystem::Deinitialize()
{
	if (bDead)
	{
		EndDeathScreen();  // the slowed world must not outlive the screen
	}
	bBuildUi = false;
	Rim3DKeys::SetGameKeysBlocked(false);  // the keys belong to the next world
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnBeforeStep.Remove(BeforeStepHandle);
		Bridge->OnSimEvent.Remove(EventHandle);
		Bridge->OnCrossed.Remove(CrossedHandle);
	}
	Body = nullptr;
	LastSim = nullptr;
	if (FSlateApplication::IsInitialized() && PreviousNavigation.IsValid())
	{
		FSlateApplication::Get().SetNavigationConfig(PreviousNavigation.ToSharedRef());
		PreviousNavigation.Reset();
	}
	Super::Deinitialize();
}

void UProtagonistSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (FParse::Param(FCommandLine::Get(), TEXT("Direct")))
	{
		EnterDirectMode();
	}
}

AProtagonistPawn* UProtagonistSubsystem::GetBody() const
{
	return Body;
}

bool UProtagonistSubsystem::IsDirectMode() const
{
	return HasBodyInHand() && !UFlyModeSubsystem::IsFlying(GetWorld()) && !UFilmSubsystem::IsFilming(GetWorld());
}

bool UProtagonistSubsystem::HasBodyInHand() const
{
	return bDirect && IsValid(Body.Get());
}

colony::Entity UProtagonistSubsystem::FindProtagonist() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return colony::kNoEntity;
	}
	colony::Entity First = colony::kNoEntity;
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		if (View.category != colony::ThingCategory::Pawn)
		{
			continue;
		}
		if (const colony::Colonist* Colonist = Bridge->GetSim()->colonistOf(View.id))
		{
			if (Colonist->protagonist)
			{
				return View.id;
			}
			if (First == colony::kNoEntity)
			{
				First = View.id;
			}
		}
	}
	return First;
}

FString UProtagonistSubsystem::ColonistLabel(const colony::Sim& Sim, colony::Entity Pawn)
{
	const colony::Colonist* Colonist = Sim.colonistOf(Pawn);
	if (!Colonist)
	{
		return FString();
	}
	return UTF8_TO_TCHAR(!Colonist->nickName.empty() ? Colonist->nickName.c_str() : Colonist->firstName.c_str());
}

bool UProtagonistSubsystem::EnterDirectMode(colony::Entity Pawn)
{
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = BridgeSource.Get();
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!Bridge || !Bridge->GetSim() || !PC)
	{
		UE_LOG(LogProtagonist, Warning, TEXT("Direct mode needs a running sim and a player controller"));
		return false;
	}
	CloseBuildUi();  // taking over someone else (or coming back from a load) starts with walking
	UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	if (Pawn == colony::kNoEntity && Overseer && Overseer->GetSelection().Kind == ESimPickKind::Thing &&
		ProtagonistIsColonistOnMap(*Bridge, Overseer->GetSelection().Thing))
	{
		Pawn = Overseer->GetSelection().Thing;
	}
	if (Pawn == colony::kNoEntity)
	{
		Pawn = FindProtagonist();
	}
	if (!ProtagonistIsColonistOnMap(*Bridge, Pawn))
	{
		UE_LOG(LogProtagonist, Warning, TEXT("No colonist to control (start with -SimScenario=Crashlanded)"));
		return false;
	}

	const colony::Snapshot& Snapshot = Bridge->GetCurrentSnapshot();
	const colony::ThingView* View = Snapshot.find(Pawn);
	const colony::DefDatabase* Defs = Bridge->GetDefs().get();
	const double MetresPerStep = Defs && View->def.valid() ? Defs->get(View->def).number("stats.moveSpeed", 0.0) : 0.0;
	const float Cruise = static_cast<float>(MetresPerStep * colony::kStepsPerRealSecondAt1x);

	// The view looks the way the colonist faces, or the way the overseer camera looked.
	float Yaw = 0.0f;
	if (const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>(); Pawns && Pawns->FindPawn(Pawn))
	{
		Yaw = Pawns->FindPawn(Pawn)->GetActorRotation().Yaw;
	}
	if (Overseer && Overseer->GetOverseerPawn() && Overseer->IsOverseerCamera())
	{
		Yaw = Overseer->GetOverseerPawn()->GetYaw();
	}

	if (!IsValid(Body.Get()))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Body = World->SpawnActor<AProtagonistPawn>(AProtagonistPawn::StaticClass(), FTransform::Identity, Params);
		if (!Body)
		{
			return false;
		}
	}
	if (Controlled != colony::kNoEntity && Controlled != Pawn)
	{
		if (const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>(); Pawns && Pawns->FindPawn(Controlled))
		{
			Pawns->FindPawn(Controlled)->SetBodyHidden(false);
		}
	}
	Body->Begin(Pawn, FVector2D(View->x, View->y), Cruise, Yaw, View->level);
	Controlled = Pawn;
	LastSim = Bridge->GetSim();
	if (!bDirect)
	{
		SpeedBeforeDirect = Bridge->GetSpeed();
	}
	bDirect = true;
	Bridge->SetMaxSpeed(1);  // the body moves in real time
	Bridge->Submit(colony::ControlPawnCommand{Pawn});

	if (Overseer)
	{
		Overseer->LeaveOverseerMode();
	}
	PC->Possess(Body);
	PC->SetViewTarget(Body);
	PC->bShowMouseCursor = false;
	PC->SetInputMode(FInputModeGameOnly());
	Body->SnapCamera();
	ApplyBodyVisibility();
	UE_LOG(LogProtagonist, Log, TEXT("Direct control of %s (#%u)"), *ColonistLabel(*Bridge->GetSim(), Pawn), static_cast<uint32>(entt::to_integral(Pawn)));
	return true;
}

void UProtagonistSubsystem::ExitDirectMode()
{
	if (!bDirect)
	{
		return;
	}
	WakeUp();  // a sleeper gets up before it is let go
	CloseBuildUi();
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Entity Released = Controlled;
	bDirect = false;
	Controlled = colony::kNoEntity;
	if (!Bridge || !World)
	{
		return;
	}
	if (const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>(); Pawns && Pawns->FindPawn(Released))
	{
		Pawns->FindPawn(Released)->SetBodyHidden(false);
	}
	if (Bridge->GetSim())
	{
		Bridge->Submit(colony::ControlPawnCommand{colony::kNoEntity});
	}
	Bridge->SetMaxSpeed(3);

	if (UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>())
	{
		Overseer->EnterOverseerMode();
		FVector Location;
		if (Bridge->GetBlendedLocation(Released, Location) && Overseer->GetOverseerPawn())
		{
			Overseer->GetOverseerPawn()->FocusOn(Location);
			Overseer->GetOverseerPawn()->SnapCamera();
			FSimPick Pick;
			Pick.Kind = ESimPickKind::Thing;
			Pick.Thing = Released;
			Pick.Location = Location;
			Overseer->Select(Pick);
		}
	}
	UE_LOG(LogProtagonist, Log, TEXT("Back to the overseer view; #%u is on its own again"), static_cast<uint32>(entt::to_integral(Released)));
}

bool UProtagonistSubsystem::IsAsleep() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	return bDirect && Bridge && Bridge->GetSim() && Bridge->GetSim()->jobs().sleepingByHand(Controlled);
}

void UProtagonistSubsystem::SleepHere()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (bDirect && Bridge && Bridge->GetSim() && !IsAsleep())
	{
		Bridge->Submit(colony::SleepCommand{Controlled, colony::kNoEntity, false});
	}
}

void UProtagonistSubsystem::WakeUp()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (Bridge && IsAsleep())
	{
		Bridge->Submit(colony::SleepCommand{Controlled, colony::kNoEntity, true});
	}
}

void UProtagonistSubsystem::ToggleMode()
{
	if (bDirect)
	{
		ExitDirectMode();
	}
	else
	{
		EnterDirectMode();
	}
}

bool UProtagonistSubsystem::TakeOver(colony::Entity Pawn)
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!bDirect || !Bridge || Pawn == Controlled || !ProtagonistIsColonistOnMap(*Bridge, Pawn))
	{
		return false;
	}
	return EnterDirectMode(Pawn);
}

colony::Entity UProtagonistSubsystem::GetLookedAtColonist(float MaxDistanceCm) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!bDirect || !IsValid(Body.Get()) || !Bridge || !Bridge->GetSim())
	{
		return colony::kNoEntity;
	}
	const FVector Origin = Body->GetViewLocation();
	const FVector Reach = Body->GetViewDirection() * MaxDistanceCm;  // the ray as a vector, as LineBoxIntersection wants it
	colony::Entity Best = colony::kNoEntity;
	double BestDistance = TNumericLimits<double>::Max();
	for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
	{
		FBox Box;
		if (View.category != colony::ThingCategory::Pawn || View.id == Controlled || !Bridge->GetSim()->colonistOf(View.id) ||
			!SimPicking::ThingBox(*Bridge, View, Box))
		{
			continue;
		}
		const double Distance = FVector::Dist(Origin, Box.GetCenter());
		if (Distance < BestDistance && FMath::LineBoxIntersection(Box, Origin, Origin + Reach, Reach))
		{
			Best = View.id;
			BestDistance = Distance;
		}
	}
	return Best;
}

void UProtagonistSubsystem::OnBeforeStep()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!bDirect || bDead || !IsValid(Body.Get()) || !Bridge || !Bridge->GetSim())
	{
		return;
	}
	// A talk has the body (docs/design/scenes.md "Talks"): it stands where the sim put it, or walks up to its mark.
	if (UFilmSubsystem* Films = GetWorld()->GetSubsystem<UFilmSubsystem>(); Films && Films->HasBody())
	{
		FVector2D To;
		if (Films->WalkStep(To))
		{
			Bridge->Submit(colony::DirectMoveCommand{Controlled, static_cast<float>(To.X), static_cast<float>(To.Y)});
		}
		return;
	}
	// Walked into stairs or a ladder: the sim climbs them (U17). Its DirectMove after this is ignored until the climb is over.
	FVector2D ClimbDirection;
	if (Body->TakeClimbRequest(ClimbDirection))
	{
		Bridge->Submit(colony::ClimbCommand{Controlled, static_cast<float>(ClimbDirection.X), static_cast<float>(ClimbDirection.Y)});
		++ClimbsSent;
	}
	if (Bridge->GetSim()->jobs().sleepingByHand(Controlled))
	{
		return;  // lying still till morning: the sim ignores moves meanwhile
	}
	if (UnstuckSkipMoves > 0)
	{
		--UnstuckSkipMoves;
		return;
	}
	// Under a glider, or held up by the flight spell: the keys steer it (UGliderSubsystem and ULevitateSubsystem send that), nothing
	// here moves the body.
	if (const colony::ThingView* Flyer = Bridge->GetCurrentSnapshot().find(Controlled); Flyer && (Flyer->gliding.on || Flyer->levitation.on))
	{
		(void)Body->TakeJumpRequest();
		(void)Body->TakePushIntent();
		return;
	}
	// A jump pack burst asked for in the air (T again, docs/design/aircraft.md).
	FVector2D JetTo;
	if (Body->TakeJetRequest(JetTo))
	{
		Bridge->Submit(colony::JetJumpCommand{Controlled, static_cast<float>(JetTo.X), static_cast<float>(JetTo.Y)});
	}
	// Riding a drone (sneed 2026-12-03): W/S/A/D move the drone along its own nose, not the rider; Z up, X down; the
	// sprint key boosts; the mouse only looks round until right mouse is held, which steers the nose to the view and
	// tips it up or down with it (that is the aim); let go, it levels out and keeps the heading. Left mouse: its minigun
	// along the nose (the crosshair is drawn on that line).
	if (const colony::ThingView* Rider = Bridge->GetCurrentSnapshot().find(Controlled); Rider && RideDraw::Rides(*Rider))
	{
		// No jump or push kept for when it gets off. On a horse W is the way the view looks and the horse comes round to it;
		// in a machine it is along the nose.
		(void)Body->TakeJumpRequest();
		float RiderCharge = 0.0f;
		FVector2D RiderWay = FVector2D::ZeroVector;
		float RiderSpeed = 0.0f;
		(void)Body->TakeLeapRequest(RiderCharge, RiderWay, RiderSpeed);
		(void)Body->TakePushIntent();
		if (Rider->riding != 0 && Rider->rideSeat > 0)
		{
			return;  // riding along: someone else drives (riding.md)
		}
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		colony::PilotCommand Pilot;
		Pilot.pawn = Controlled;
		float NoseYaw = FMath::DegreesToRadians(Body->GetYaw());
		for (const colony::AircraftView& Air : Bridge->GetCurrentSnapshot().aircraft)
		{
			if (Air.id == Rider->riding)
			{
				NoseYaw = Air.yaw;
			}
		}
		if (PC && !Rim3DKeys::AreGameKeysBlocked())
		{
			using Rim3DKeys::IsDown;
			const float Forward = (IsDown(PC, ERim3DAction::MoveForward) ? 1.0f : 0.0f) - (IsDown(PC, ERim3DAction::MoveBack) ? 1.0f : 0.0f);
			const float Right = (IsDown(PC, ERim3DAction::MoveRight) ? 1.0f : 0.0f) - (IsDown(PC, ERim3DAction::MoveLeft) ? 1.0f : 0.0f);
			// Along the nose and to its right ((-sin, cos): Unreal's and the sim's map axes are the same).
			FVector2D Way = FVector2D(FMath::Cos(NoseYaw), FMath::Sin(NoseYaw)) * Forward + FVector2D(-FMath::Sin(NoseYaw), FMath::Cos(NoseYaw)) * Right;
			if (Way.SizeSquared() > 1.0)
			{
				Way.Normalize();
			}
			Pilot.fx = static_cast<float>(Way.X);
			Pilot.fy = static_cast<float>(Way.Y);
			Pilot.up = (IsDown(PC, ERim3DAction::FlyUp) ? 1.0f : 0.0f) - (IsDown(PC, ERim3DAction::FlyDown) ? 1.0f : 0.0f);
			Pilot.boost = IsDown(PC, ERim3DAction::Sprint);
			Pilot.fire = IsDown(PC, ERim3DAction::Attack);
			// Where the rider shoots its own gun, right mouse aims that instead.
			Pilot.steer = IsDown(PC, ERim3DAction::AimBlock) && !RideDraw::HasGunUp(*GetWorld(), *Bridge, *Rider);
			Pilot.steerYaw = FMath::DegreesToRadians(Body->GetYaw());
			Pilot.steerPitch = Body->GetPitch();
			// The starship's pilot guns fire at what the crosshair is on (docs/design/starship.md).
			if (const UStarshipSubsystem* Starship = GetWorld()->GetSubsystem<UStarshipSubsystem>())
			{
				FVector Middle;
				FVector Aim;
				if (Starship->GetPilotView(Controlled, Middle) && Starship->GetPilotAim(Body->GetViewLocation(), Body->GetViewDirection(), Aim))
				{
					Pilot.hasAim = true;
					Pilot.aimX = static_cast<float>(Aim.X);
					Pilot.aimY = static_cast<float>(Aim.Y);
					Pilot.aimZ = static_cast<float>(Aim.Z);
				}
			}
		}
		Bridge->Submit(Pilot);
		++MovesSent;
		return;
	}
	// Walk, run or sprint (sneed 2026-11-29, docs/design/gait.md): the sim drains stamina while the player sprints and
	// holds it back for a breather after. Sent when the keys change it, and again if the sim's differs for half a second.
	{
		const colony::Gait Wanted = Body->GetGait();
		const colony::ThingView* GaitMe = Bridge->GetCurrentSnapshot().find(Controlled);
		GaitMismatchSteps = GaitMe && GaitMe->gait != Wanted ? GaitMismatchSteps + 1 : 0;
		if (GaitSentFor != Controlled || GaitSent != static_cast<uint8>(Wanted) || GaitMismatchSteps > 15)
		{
			Bridge->Submit(colony::SetGaitCommand{Controlled, Wanted});
			GaitSent = static_cast<uint8>(Wanted);
			GaitSentFor = Controlled;
			GaitMismatchSteps = 0;
		}
	}
	// Space played a jump: the sim spends its stamina (docs/design/parkour.md).
	if (Body->TakeJumpRequest())
	{
		Bridge->Submit(colony::JumpCommand{Controlled});
	}
	// The jump key held and let go with the high jump talent: the sim moves the leap itself.
	float JumpCharge = 0.0f;
	FVector2D JumpWay = FVector2D::ZeroVector;
	float JumpSpeed = 0.0f;
	if (Body->TakeLeapRequest(JumpCharge, JumpWay, JumpSpeed))
	{
		Bridge->Submit(colony::JumpCommand{Controlled, JumpCharge, static_cast<float>(JumpWay.X), static_cast<float>(JumpWay.Y), JumpSpeed});
	}
	// Pushed into a face or off an edge: the place pushed for, so the sim sees the push (a climb, a mantle or a drop).
	const FVector2D Push = Body->TakePushIntent();
	FVector2D Position = Body->GetSimPosition() + Push;
	// Carried by a clip (a lunge, a blow) with no key held: the sim's own place, so the sim sees no walk. The local body
	// follows the sim drawn between steps, a few centimetres behind where the sim has it, and that gap read as a walk:
	// every attack was cut at its cancel point (75% of the recovery) and blended to the stance (PC recording 2026-12-10;
	// sneed: "they reset at the end").
	if (Push.IsNearlyZero() && Body->GetTargetSpeed() < 0.1f)
	{
		if (const colony::ThingView* Held = Bridge->GetCurrentSnapshot().find(Controlled);
			Held && ((Held->motionClip.valid() && !Held->motionFreeFeet) || Held->meleeFinisher != 0 || Held->executing != colony::kNoEntity))
		{
			Position = FVector2D(Held->x, Held->y);
		}
	}
	// Walking under an attack ("Move while attacking", sneed 2026-12-27): from the sim's own newest place, a step the way the
	// keys say, each step of a long frame too.
	if (const colony::ThingView* Swinging = Bridge->GetCurrentSnapshot().find(Controlled); Swinging && (Swinging->meleeWalks || UMartialSubsystem::Moves(Bridge->GetCurrentSnapshot(), Controlled)))
	{
		if (const colony::Position* At = Bridge->GetSim()->things().registry().try_get<colony::Position>(Controlled))
		{
			Position = FVector2D(At->x, At->y) + Body->GetWantedStep();
		}
	}
	Bridge->Submit(colony::DirectMoveCommand{Controlled, static_cast<float>(Position.X), static_cast<float>(Position.Y)});
	++MovesSent;
}

colony::Entity UProtagonistSubsystem::GetControlled() const
{
	const USimSubsystem* const Bridge = BridgeSource.Get();
	return Bridge && Bridge->IsLookingBeyond() ? colony::kNoEntity : Controlled;
}

void UProtagonistSubsystem::OnCrossed(const FSimCrossing& Crossing)
{
	const USimSubsystem* const Bridge = BridgeSource.Get();
	const colony::Entity Now = Crossing.NowOf(Controlled);
	if (!bDirect || bDead || !Bridge || Now == colony::kNoEntity || !IsValid(Body.Get()))
	{
		return;  // the next Tick sees another sim and takes over whoever the player has there
	}
	// In stride: no new body, no new camera, no key let go (docs/design/joined-world.md).
	Controlled = Now;
	GaitSentFor = Now;
	LastSim = Bridge->GetSim();
	Body->CarryOver(Now, Crossing.ShiftM);
}

void UProtagonistSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (const USimSubsystem* const Teller = BridgeSource.Get(); Teller && !Teller->IsEventOfViewedMap())
	{
		return;  // the colony's, while another map is drawn: its thing numbers are other things here
	}
	// Its own gun or bow went off (not a grenade, a spell, or the guns of what it rides): "Shooting slows you down".
	if (bDirect && !bDead && Event.type == colony::EventType::ShotFired && Event.thing == Controlled && IsValid(Body.Get()))
	{
		const USimSubsystem* const ShotBridge = BridgeSource.Get();
		const colony::ThingView* const Shooter = ShotBridge ? ShotBridge->GetCurrentSnapshot().find(Controlled) : nullptr;
		if (Shooter && Shooter->weapon == Event.def && !RideDraw::Rides(*Shooter))
		{
			Body->NoteOwnShot();
		}
	}
	// Downed or dead: the sim lets the colonist go in the same step, so the player goes back to the
	// overseer view (next frame, not in the middle of the sim's step).
	// The protagonist dying is the death screen instead (docs/design/protagonist.md "Death"): the view stays on the body.
	if (bDirect && !bDead && Event.thing == Controlled && Event.type == colony::EventType::PawnDied)
	{
		const USimSubsystem* Source = BridgeSource.Get();
		const colony::Colonist* Who = Source && Source->GetSim() ? Source->GetSim()->colonistOf(Event.thing) : nullptr;
		if (!Who || Who->protagonist)
		{
			bDeathRequested = true;
			return;
		}
	}
	if (bDirect && !bDead && Event.thing == Controlled && (Event.type == colony::EventType::PawnDowned || Event.type == colony::EventType::PawnDied))
	{
		bExitRequested = true;
	}
	// The controlled colonist stops existing (a later task's death): back to the overseer view. (Not on the death screen:
	// the camera stays where it was.)
	if (bDirect && !bDead && Event.type == colony::EventType::ThingDestroyed && Event.thing == Controlled)
	{
		UE_LOG(LogProtagonist, Log, TEXT("The controlled colonist is gone"));
		Controlled = colony::kNoEntity;
		RequestedControl = colony::kNoEntity;
		bDirect = false;
		if (USimSubsystem* Bridge = BridgeSource.Get())
		{
			Bridge->SetMaxSpeed(3);
		}
		if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
		{
			Overseer->EnterOverseerMode();
		}
	}
}

void UProtagonistSubsystem::ApplyBodyVisibility()
{
	if (!bDirect || !IsValid(Body.Get()))
	{
		return;
	}
	const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(Controlled) : nullptr;
	// Hidden when the view is at its eyes: first person, or aimed in with the first person aim view (U21).
	if (Actor && Actor->IsBodyHidden() != Body->IsBodyHiddenInView())
	{
		Actor->SetBodyHidden(Body->IsBodyHiddenInView());
	}
}

void UProtagonistSubsystem::StartUnstuck()
{
	if (Controlled != colony::kNoEntity && UnstuckSecondsLeft <= 0.0f)
	{
		UnstuckSecondsLeft = 5.0f;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The build screen (sneed 2026-11-25: "When I hit B it shows me my UI (like overseer mode) with build open by default.
// When I click and drag i.e. walls, I don't move. B just toggles the overseer interface without the view"). The overseer's
// panels and order tools run over the walking camera (UOverseerSubsystem::SetUiOverDirectView); the order tools pick the
// ground under the cursor through this camera, so plans go where the cursor points. docs/design/handson.md.

bool UProtagonistSubsystem::OpenBuildUi()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (bBuildUi)
	{
		return true;
	}
	if (!IsDirectMode() || bDead || IsAsleep() || !PC || !Overseer || !Overseer->SetUiOverDirectView(true))
	{
		return false;
	}
	bBuildUi = true;
	Rim3DKeys::SetGameKeysBlocked(true);
	PC->bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(InputMode);
	// The cursor comes up where the crosshair was, on what the player was looking at.
	int32 ViewWide = 0;
	int32 ViewHigh = 0;
	PC->GetViewportSize(ViewWide, ViewHigh);
	if (ViewWide > 0 && ViewHigh > 0)
	{
		PC->SetMouseLocation(ViewWide / 2, ViewHigh / 2);
	}
	if (UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>())
	{
		Hud->OpenTab(EHudTab::Build);
	}
	UE_LOG(LogProtagonist, Log, TEXT("Build screen open over the walking view"));
	return true;
}

void UProtagonistSubsystem::CloseBuildUi()
{
	if (!bBuildUi)
	{
		return;
	}
	bBuildUi = false;
	Rim3DKeys::SetGameKeysBlocked(false);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>())
	{
		Orders->CancelTool();
	}
	UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	if (Hud)
	{
		Hud->OpenTab(EHudTab::None);
	}
	if (UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>())
	{
		Overseer->SetUiOverDirectView(false);
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (PC && bDirect && !(Hud && Hud->IsMainMenuOpen()))
	{
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
	UE_LOG(LogProtagonist, Log, TEXT("Build screen closed: walking again"));
}

void UProtagonistSubsystem::ToggleBuildUi()
{
	if (bBuildUi)
	{
		CloseBuildUi();
	}
	else
	{
		OpenBuildUi();
	}
}

void UProtagonistSubsystem::UpdateBuildUi(APlayerController& PC)
{
	UWorld* World = GetWorld();
	UOverseerSubsystem* Overseer = World ? World->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (!Overseer || !Overseer->IsUiOverDirectView())
	{
		CloseBuildUi();  // the overseer view took over, or its camera pawn went
		return;
	}
	UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	if (Hud && Hud->IsMainMenuOpen())
	{
		return;  // the menu has the mouse; it gives it back as walking wants it, put right below once it closes
	}
	++BuildUiFrames;
	if (!PC.bShowMouseCursor)
	{
		PC.bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC.SetInputMode(InputMode);
	}
	if (PC.WasInputKeyJustPressed(EKeys::Escape))
	{
		CloseBuildUi();
		return;
	}
	// The overseer camera's own clicks (AOverseerPawn), here because the walking body keeps the player controller: a tool
	// in hand takes the left button (the order tools' own input processor takes it first when it can), else it selects.
	UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>();
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!PC.GetMousePosition(MouseX, MouseY))
	{
		return;
	}
	const FVector2D Mouse(MouseX, MouseY);
	Overseer->UpdateSelectPress(Mouse);
	if (PC.WasInputKeyJustPressed(EKeys::LeftMouseButton) && !(Orders && Orders->HandleLeftPressed(Mouse)))
	{
		Overseer->BeginSelectPress(Mouse);
	}
	if (PC.WasInputKeyJustReleased(EKeys::LeftMouseButton) && !(Orders && Orders->HandleLeftReleased(Mouse)))
	{
		Overseer->EndSelectPress(Mouse, PC.IsInputKeyDown(EKeys::LeftShift) || PC.IsInputKeyDown(EKeys::RightShift));
	}
	if (Orders && PC.WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		Orders->HandleRightClick(Mouse);
	}
	if (Orders && PC.WasInputKeyJustPressed(EKeys::R))
	{
		Orders->HandleRotateOrDraftKey();
	}
}

void UProtagonistSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("protagonist");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}

	if (UnstuckSecondsLeft > 0.0f)
	{
		UnstuckSecondsLeft -= DeltaTime;
		if (UnstuckSecondsLeft <= 0.0f)
		{
			UnstuckSecondsLeft = 0.0f;
			if (Controlled != colony::kNoEntity)
			{
				Bridge->Submit(colony::UnstuckCommand{Controlled});
				UnstuckSkipMoves = 3;  // no DirectMove from the old spot until the body has been pulled to the new one
				UE_LOG(LogProtagonist, Log, TEXT("Unstuck: moved to the nearest clear spot"));
			}
		}
	}
	if (bExitRequested)
	{
		bExitRequested = false;
		UE_LOG(LogProtagonist, Log, TEXT("The controlled colonist went down"));
		ExitDirectMode();
	}
	if (RequestedControl != colony::kNoEntity)
	{
		const colony::Entity Pawn = RequestedControl;
		RequestedControl = colony::kNoEntity;
		EnterDirectMode(Pawn);
	}

	// A game loaded from the main menu (or a new one) ends the death screen.
	if (bDead && Bridge->GetSim() != LastSim)
	{
		EndDeathScreen();
	}
	// A loaded game replaces the sim: keep the mode the save was made in.
	if (Bridge->GetSim() != LastSim)
	{
		LastSim = Bridge->GetSim();
		const colony::Entity Saved = Bridge->GetSim()->controlledPawn();
		if (Saved != colony::kNoEntity)
		{
			EnterDirectMode(Saved);
		}
		else if (bDirect)
		{
			if (ProtagonistIsColonistOnMap(*Bridge, Controlled))
			{
				EnterDirectMode(Controlled);
			}
			else
			{
				ExitDirectMode();
			}
		}
	}
	if (bBuildUi && (!bDirect || bDead || bDeathRequested || !IsValid(Body.Get())))
	{
		CloseBuildUi();
	}
	if (bDeathRequested)
	{
		bDeathRequested = false;
		if (bDirect && !bDead && IsValid(Body.Get()))
		{
			BeginDeathScreen(*Bridge);
		}
		else if (bDirect && !bDead)
		{
			ExitDirectMode();
		}
	}
	if (bDead)
	{
		TickDeathScreen();
		return;
	}
	if (!bDirect || !IsValid(Body.Get()))
	{
		return;
	}

	const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Controlled);
	if (!View)
	{
		ExitDirectMode();
		return;
	}
	// The sim has the last word: once it has taken control, the local position follows it, up and down stairs too.
	if (Bridge->GetSim()->controlledPawn() == Controlled)
	{
		Body->PassDoors();  // before anything compares the two places
		// A parkour move (a vault, a climb, a drop, a roll: docs/design/parkour.md) carries the body like a climb does.
		const bool bBareHanded = UMartialSubsystem::Moves(Bridge->GetCurrentSnapshot(), Controlled);  // a flurry or a guard: the sim has the body
		Body->FollowSim(FVector2D(View->x, View->y), View->level, View->climb > 0.0f || View->onPole || View->traverse.kind != colony::TraverseKind::None || RideDraw::Rides(*View),
			View->hang.on || View->cover.on || View->gliding.on || View->levitation.on || View->meleeWalks || bBareHanded);
		Body->SetPerched(View->perched);
		// The player's own swing from standing carries the whole body (MeleeRules playerStepIn); a walking key during it lets
		// the local body walk on, and the sim hands the swing to the upper body when that move comes in (freeFeetToWalk).
		const bool bStepInSwing = View->motionClip.valid() && !View->motionFreeFeet && View->meleeFinisher == 0 && !View->meleeLow &&
			(View->meleePhase == colony::MeleePhase::Windup || View->meleePhase == colony::MeleePhase::Recovery);
		// Not an Elden Ring style attack (souls-combat.md): the sim ends it when you walk past its cancel point, and until
		// then the body stays in its clip. A local body walking on meanwhile drifted off and snapped back when the next clip
		// began (sneed 2026-11-27: "the player jars suddenly").
		const bool bSoulsSwing = View->meleeKind != 255;
		const bool bWalksOutOfSwing = bStepInSwing && !bSoulsSwing && Body->GetTargetSpeed() > 0.5f;
		const bool bMartialGoes = UMartialSubsystem::Carries(Bridge->GetCurrentSnapshot(), Controlled);  // a dash, a steel wind strike
		const UFilmSubsystem* Films = GetWorld()->GetSubsystem<UFilmSubsystem>();
		const bool bFilmGoes = Films && Films->HasBody();
		if (!Body->IsClimbing() && !bWalksOutOfSwing && (bMartialGoes || bFilmGoes || ((View->motionClip.valid() || View->motionPush) && !View->motionFreeFeet) || View->meleeFinisher != 0 || View->executing != colony::kNoEntity || View->rollPhase != 0))
		{
			// A roll too (sneed 2026-11-23: "at the last bit of a roll it resets my character"): the local body used to stay
			// behind during the roll and was only pulled along a metre at a time, so where the roll ended the drawn body
			// jumped back to it and the hair reset with the jump. Now it is carried along with the sim's roll.
			// A stagger or a knockdown carries the colonist: the keys wait and the body is where the sim's clip takes it,
			// so nothing snaps back a metre when it ends. (The player's own swings leave the feet to the keys.)
			// Between the last two steps, as the body is drawn: the newest step alone moved it 30 times a second.
			FVector2D SimAt(View->x, View->y);
			if (const colony::ThingView* Prev = Bridge->GetPreviousSnapshot().find(Controlled); Prev && Prev->level == View->level)
			{
				const float A = FMath::Clamp(Bridge->GetBlendAlpha(), 0.0f, 1.0f);
				const FVector2D From(Prev->x, Prev->y);
				if (FVector2D::Distance(From, SimAt) < (bMartialGoes ? 4.0 : 1.0))
				{
					SimAt = FMath::Lerp(From, SimAt, static_cast<double>(A));
				}
			}
			Body->SetSimPosition(SimAt);
		}
		else if (!Body->IsClimbing() && Body->Reconcile(FVector2D(View->x, View->y)))
		{
			++ReconcileCount;
		}
	}
	// The camera flies free (docs/design/fly-mode.md): the colonist stands where it is, its keys and its HUD wait.
	// So it does while a scene is played (docs/design/scenes.md).
	if (UFlyModeSubsystem::IsFlying(GetWorld()) || UFilmSubsystem::IsFilming(GetWorld()))
	{
		return;
	}
	// Sleep (docs/design/needs.md "The protagonist sleeps the night away"): N lies down where you stand, F on a bed is
	// the hands-on layer's; the movement keys, N or Esc get up again.
	const bool bAsleep = IsAsleep();
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		if (bAsleep)
		{
			for (const FKey& Key : {Rim3DKeys::Get(ERim3DAction::MoveForward), Rim3DKeys::Get(ERim3DAction::MoveBack), Rim3DKeys::Get(ERim3DAction::MoveLeft),
					 Rim3DKeys::Get(ERim3DAction::MoveRight), Rim3DKeys::Get(ERim3DAction::SleepHere), FKey(EKeys::Escape)})
			{
				if (PC->WasInputKeyJustPressed(Key))
				{
					WakeUp();
					break;
				}
			}
		}
		else if (Rim3DKeys::WasPressed(PC, ERim3DAction::SleepHere))
		{
			SleepHere();
		}
		if (bBuildUi)
		{
			UpdateBuildUi(*PC);
		}
		else if (!bAsleep && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			// Esc brings up the menu (settings, load, quit, back to the game) while walking, the duel scene's too (sneed
			// 2026-11-27); with a building in hand it puts that down instead (UHandsOnSubsystem).
			const UOrdersSubsystem* EscOrders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
			UColonyHudSubsystem* EscHud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
			const UInventoryPanelSubsystem* EscInventory = GetWorld()->GetSubsystem<UInventoryPanelSubsystem>();
			const ULettersSubsystem* EscLetters = GetWorld()->GetSubsystem<ULettersSubsystem>();
			const UPowersPanelSubsystem* EscPowers = GetWorld()->GetSubsystem<UPowersPanelSubsystem>();
			const UPartyPanelSubsystem* EscParty = GetWorld()->GetSubsystem<UPartyPanelSubsystem>();
			const UConvoySubsystem* EscConvoys = GetWorld()->GetSubsystem<UConvoySubsystem>();
			const UGunRangeSubsystem* EscRange = GetWorld()->GetSubsystem<UGunRangeSubsystem>();
			if (EscHud && !EscHud->IsMainMenuOpen() && !EscHud->IsGameMenuBusy() && !(EscOrders && EscOrders->IsDirectBuilding()) &&
				!(EscInventory && EscInventory->TakesEscape()) && !(EscLetters && EscLetters->TakesEscape()) &&
				!(EscRange && EscRange->TakesEscape()) && !(EscPowers && EscPowers->TakesEscape()) &&
				!(EscConvoys && EscConvoys->TakesEscape()) && !(EscParty && EscParty->TakesEscape()))
			{
				// The game menu (the same one F10 opens, sneed 2026-12-03), in the middle of the screen, the game paused.
				EscHud->SetGameMenuOpen(true);
			}
		}
		if (!bAsleep)
		{
			UpdateFocus(*PC, *Bridge);
		}
	}
	SleepFade = FMath::Clamp(SleepFade + (bAsleep ? DeltaTime : -DeltaTime) * 1.5f, 0.0f, 1.0f);
	ApplyBodyVisibility();
	DrawHud(*Bridge);
}

// ---------------------------------------------------------------------------------------------------------------------
// The death screen (sneed, 2026-11-23, Elden Ring style; docs/design/protagonist.md "Death"). The camera stays on the
// body, the world runs at a fifth of its speed (global time dilation; the sim ticks on world time, so it slows too),
// the picture drains to black and white, YOU DIED fades in over a dark band, a piano sting plays once, and after 2 real
// seconds Space loads the newest save. Every timer here is real time (FPlatformTime), because the world's is slowed.

float UProtagonistSubsystem::GetDeathSeconds() const
{
	return bDead ? static_cast<float>(FPlatformTime::Seconds() - DeathStartedAt) : 0.0f;
}

void UProtagonistSubsystem::BeginDeathScreen(USimSubsystem& Bridge)
{
	UWorld* World = GetWorld();
	if (bDead || !World)
	{
		return;
	}
	bDead = true;
	DeathStartedAt = FPlatformTime::Seconds();
	DeathSaveSlot = USimSubsystem::FindNewestSaveSlot();
	Bridge.SetSavingBlocked(true);  // no autosave or F5 of the dead state: "load last save" must find a living one
	if (IsValid(Body.Get()))
	{
		Body->SetFrozen(true);
	}
	UGameplayStatics::SetGlobalTimeDilation(World, kProtagonistDeathTimeDilation);
	if (USoundSubsystem* Sound = World->GetSubsystem<USoundSubsystem>())
	{
		Sound->PlayCue(kProtagonistDeathCue, FVector::ZeroVector, true);  // heard everywhere, not spatial
	}
	UE_LOG(LogProtagonist, Log, TEXT("The protagonist died: death screen (newest save: %s)"), DeathSaveSlot.IsEmpty() ? TEXT("none") : *DeathSaveSlot);
}

void UProtagonistSubsystem::EndDeathScreen()
{
	if (!bDead)
	{
		return;
	}
	bDead = false;
	bDeathRequested = false;
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
	if (IsValid(Body.Get()))
	{
		Body->SetFrozen(false);
		ProtagonistSetGrey(Body->GetCamera(), 0.0f);
	}
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->SetSavingBlocked(false);
	}
}

bool UProtagonistSubsystem::LeaveDeathScreen()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	UWorld* World = GetWorld();
	if (!bDead || !Bridge || !World)
	{
		return false;
	}
	UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	// The gun range (sneed 2026-12-07): Space after dying starts the range again from the beginning, never a colony save.
	if (DebugScenes::IsGunRangeScene())
	{
		EndDeathScreen();
		UE_LOG(LogProtagonist, Log, TEXT("Death screen: the gun range starts again"));
		return DebugScenes::RestartScene(World);
	}
	const FString Slot = USimSubsystem::FindNewestSaveSlot();
	if (!Slot.IsEmpty())
	{
		if (!Bridge->LoadGame(Slot))
		{
			return false;  // the reason is on screen and in the log; the death screen stays
		}
		EndDeathScreen();
		if (Hud)
		{
			Hud->SetMainMenuOpen(false);
		}
		UE_LOG(LogProtagonist, Log, TEXT("Death screen: loaded %s"), *Slot);
		return true;
	}
	// No save at all: back to the title.
	EndDeathScreen();
	if (DebugScenes::IsDebugScene())
	{
		DebugScenes::ReturnToTitle(World);
	}
	else
	{
		ExitDirectMode();
		if (Hud)
		{
			Hud->SetMainMenuOpen(true);
		}
	}
	UE_LOG(LogProtagonist, Log, TEXT("Death screen: no save, back to the title"));
	return true;
}

bool UProtagonistSubsystem::ReturnToCheckpoint()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	UWorld* World = GetWorld();
	if (!bDead || !Bridge || !World || DebugScenes::IsGunRangeScene())
	{
		return false;
	}
	const FString Slot = Bridge->GetLastCheckpoint();
	if (Slot.IsEmpty() || !Bridge->LoadGame(Slot))
	{
		return false;
	}
	EndDeathScreen();
	if (UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>())
	{
		Hud->SetMainMenuOpen(false);
	}
	UE_LOG(LogProtagonist, Log, TEXT("Death screen: back to %s"), *Slot);
	return true;
}

void UProtagonistSubsystem::TickDeathScreen()
{
	UWorld* World = GetWorld();
	const double Seconds = FPlatformTime::Seconds() - DeathStartedAt;
	const float Grey = FMath::SmoothStep(0.0f, 1.0f, static_cast<float>(FMath::Clamp(Seconds / kProtagonistDeathGreySeconds, 0.0, 1.0)));
	if (IsValid(Body.Get()))
	{
		ProtagonistSetGrey(Body->GetCamera(), Grey);
	}
	UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	if (Hud && Hud->IsMainMenuOpen())
	{
		return;  // the main menu is drawn over the dead world; its own buttons decide
	}
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		if (PC->WasInputKeyJustPressed(EKeys::Escape) && Hud)
		{
			Hud->SetMainMenuOpen(true);  // the menu (settings, load, quit) works while dead
			return;
		}
		if (Seconds >= kProtagonistDeathPromptAt && PC->WasInputKeyJustPressed(EKeys::SpaceBar))
		{
			LeaveDeathScreen();
			return;
		}
		if (Seconds >= kProtagonistDeathPromptAt && PC->WasInputKeyJustPressed(EKeys::C) && ReturnToCheckpoint())
		{
			return;
		}
	}
	DrawDeathScreen(static_cast<float>(Seconds), !DeathSaveSlot.IsEmpty());
}

void UProtagonistSubsystem::DrawDeathScreen(float Seconds, bool bHasSave)
{
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	// Font sizes go to PushFont before the frame's text scale (as the title screen does).
	const float BaseSize = ImGui::GetFontSize();
	const float ToFont = ImGui::GetStyle().FontSizeBase / FMath::Max(BaseSize, 1.0f);
	const float Wide = Viewport->Size.x;
	const float High = Viewport->Size.y;
	const float Left = Viewport->Pos.x;
	const float CentreX = Viewport->Pos.x + Wide * 0.5f;
	const float CentreY = Viewport->Pos.y + High * 0.5f;

	const float TextFade = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(Seconds / static_cast<float>(kProtagonistDeathTextSeconds), 0.0f, 1.0f));
	const float GreyFade = FMath::Clamp(Seconds / static_cast<float>(kProtagonistDeathGreySeconds), 0.0f, 1.0f);
	ImDrawList* Back = ImGui::GetBackgroundDrawList();
	ImDrawList* Front = ImGui::GetForegroundDrawList();
	Back->AddRectFilled(Viewport->Pos, ImVec2(Left + Wide, Viewport->Pos.y + High), IM_COL32(0, 0, 0, static_cast<int>(60.0f * GreyFade)));

	// The dark band: solid across the middle, fading out above and below.
	const float TextSize = FMath::Clamp(High * 0.12f, 80.0f * Scale, 200.0f * Scale);
	const float BandHalf = TextSize * 1.25f;
	const int32 BandAlpha = static_cast<int32>(210.0f * TextFade);
	Back->AddRectFilledMultiColor(ImVec2(Left, CentreY - BandHalf), ImVec2(Left + Wide, CentreY), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
		IM_COL32(0, 0, 0, BandAlpha), IM_COL32(0, 0, 0, BandAlpha));
	Back->AddRectFilledMultiColor(ImVec2(Left, CentreY), ImVec2(Left + Wide, CentreY + BandHalf), IM_COL32(0, 0, 0, BandAlpha), IM_COL32(0, 0, 0, BandAlpha),
		IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));

	// YOU DIED: big, widely spaced capitals in a dark red. The engine ships only the sans UI font, so the weight and a soft
	// glow come from drawing each letter a few times.
	const char* const Words = "YOU DIED";
	const float Spacing = TextSize * 0.14f;
	ImGui::PushFont(nullptr, TextSize * ToFont);
	float TotalWidth = -Spacing;
	for (const char* Letter = Words; *Letter; ++Letter)
	{
		const char Glyph[2] = {*Letter, 0};
		TotalWidth += ImGui::CalcTextSize(Glyph).x + Spacing;
	}
	const float LineHeight = ImGui::CalcTextSize("Y").y;
	float PenX = CentreX - TotalWidth * 0.5f;
	const float PenY = CentreY - LineHeight * 0.5f;
	const int32 RedAlpha = static_cast<int32>(255.0f * TextFade);
	const float Glow = TextSize * 0.03f;
	for (const char* Letter = Words; *Letter; ++Letter)
	{
		const char Glyph[2] = {*Letter, 0};
		Front->AddText(ImVec2(PenX - Glow, PenY), IM_COL32(120, 10, 10, RedAlpha / 4), Glyph);
		Front->AddText(ImVec2(PenX + Glow, PenY), IM_COL32(120, 10, 10, RedAlpha / 4), Glyph);
		Front->AddText(ImVec2(PenX, PenY - Glow), IM_COL32(120, 10, 10, RedAlpha / 4), Glyph);
		Front->AddText(ImVec2(PenX, PenY + Glow), IM_COL32(120, 10, 10, RedAlpha / 4), Glyph);
		Front->AddText(ImVec2(PenX, PenY), IM_COL32(168, 22, 22, RedAlpha), Glyph);
		Front->AddText(ImVec2(PenX + Scale, PenY), IM_COL32(168, 22, 22, RedAlpha), Glyph);  // a little weight
		PenX += ImGui::CalcTextSize(Glyph).x + Spacing;
	}
	ImGui::PopFont();

	// After 2 seconds, what Space does, small, under the band.
	const float PromptFade = FMath::Clamp((Seconds - static_cast<float>(kProtagonistDeathPromptAt)) / 0.6f, 0.0f, 1.0f);
	if (PromptFade > 0.0f)
	{
		const int32 PromptAlpha = static_cast<int32>(235.0f * PromptFade);
		const char* const Prompt = DebugScenes::IsGunRangeScene() ? "Space: start the range again" : bHasSave ? "Space: load last save" : "Space: back to the title";
		ImGui::PushFont(nullptr, TextSize * 0.2f * ToFont);
		const ImVec2 PromptSize = ImGui::CalcTextSize(Prompt);
		const float PromptY = CentreY + BandHalf + 14.0f * Scale;
		Front->AddText(ImVec2(CentreX - PromptSize.x * 0.5f, PromptY), IM_COL32(226, 220, 205, PromptAlpha), Prompt);
		ImGui::PopFont();
		// The checkpoint, where that isn't the last save anyway.
		const USimSubsystem* Bridge = BridgeSource.Get();
		const FString Checkpoint = Bridge && !DebugScenes::IsGunRangeScene() ? Bridge->GetLastCheckpoint() : FString();
		float HintY = PromptY + PromptSize.y + 6.0f * Scale;
		if (!Checkpoint.IsEmpty() && Checkpoint != DeathSaveSlot)
		{
			const FTCHARToUTF8 Back8(*(TEXT("C: back to the c") + USimSubsystem::GetSlotTitle(Checkpoint).Mid(1).Replace(TEXT(":"), TEXT(","))));
			ImGui::PushFont(nullptr, TextSize * 0.2f * ToFont);
			const ImVec2 BackSize = ImGui::CalcTextSize(Back8.Get());
			Front->AddText(ImVec2(CentreX - BackSize.x * 0.5f, HintY), IM_COL32(226, 220, 205, PromptAlpha), Back8.Get());
			ImGui::PopFont();
			HintY += BackSize.y + 6.0f * Scale;
		}
		ImGui::PushFont(nullptr, TextSize * 0.14f * ToFont);
		const char* const MenuHint = "Esc: menu";
		const ImVec2 HintSize = ImGui::CalcTextSize(MenuHint);
		Front->AddText(ImVec2(CentreX - HintSize.x * 0.5f, HintY), IM_COL32(150, 150, 142, PromptAlpha), MenuHint);
		ImGui::PopFont();
	}
}

namespace
{
	/** The kinds of crosshair (sneed 2026-12-03: "give them cross hairs that match the weapons"). */
	enum class EXhairKind : uint8 { Dot, Pistol, Rifle, Sniper, Shotgun, Spray, Launcher, Bow, Flame };

	EXhairKind XhairKindOf(const FString& DefName)
	{
		const auto Has = [&DefName](const TCHAR* Part) { return DefName.Contains(Part); };
		if (Has(TEXT("Bow")) || Has(TEXT("Pila")))
		{
			return EXhairKind::Bow;
		}
		if (Has(TEXT("Shotgun")))
		{
			return EXhairKind::Shotgun;
		}
		if (Has(TEXT("Minigun")) || Has(TEXT("LMG")) || Has(TEXT("HeavySMG")) || Has(TEXT("MachinePistol")) || Has(TEXT("ChargeBlaster")) || Has(TEXT("Turret")))
		{
			return EXhairKind::Spray;
		}
		if (Has(TEXT("Sniper")) || Has(TEXT("ChargeLance")) || Has(TEXT("NeedleGun")))
		{
			return EXhairKind::Sniper;
		}
		if (Has(TEXT("Launcher")) || Has(TEXT("Mortar")) || Has(TEXT("ThumpCannon")))
		{
			return EXhairKind::Launcher;
		}
		if (Has(TEXT("Flame")))
		{
			return EXhairKind::Flame;
		}
		if (Has(TEXT("Pistol")) || Has(TEXT("Revolver")))
		{
			return EXhairKind::Pistol;
		}
		return EXhairKind::Rifle;
	}

	/** One crosshair at `C`: `Gap` the open middle in pixels (how far a spray weapon's shots spread now). */
	void XhairDraw(ImDrawList* Draw, const ImVec2& C, EXhairKind Kind, float Gap, float Scale, ImU32 Color)
	{
		const ImU32 Shadow = IM_COL32(0, 0, 0, 120);
		const float W = 1.6f * Scale;
		const auto Tick = [&](float Dx, float Dy, float From, float Len)
		{
			const ImVec2 A(C.x + Dx * From, C.y + Dy * From);
			const ImVec2 B(C.x + Dx * (From + Len), C.y + Dy * (From + Len));
			Draw->AddLine(ImVec2(A.x + 1.0f, A.y + 1.0f), ImVec2(B.x + 1.0f, B.y + 1.0f), Shadow, W + 1.0f);
			Draw->AddLine(A, B, Color, W);
		};
		const auto Ring = [&](float R, int Segments)
		{
			Draw->AddCircle(ImVec2(C.x + 1.0f, C.y + 1.0f), R, Shadow, Segments, W + 1.0f);
			Draw->AddCircle(C, R, Color, Segments, W);
		};
		Draw->AddCircleFilled(C, 2.0f * Scale, Color);
		switch (Kind)
		{
			case EXhairKind::Dot:
				break;
			case EXhairKind::Pistol:
				Ring(7.0f * Scale + Gap, 20);
				break;
			case EXhairKind::Rifle:
				for (const ImVec2 D : {ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1)})
				{
					Tick(D.x, D.y, 6.0f * Scale + Gap, 8.0f * Scale);
				}
				break;
			case EXhairKind::Sniper:
				// Fine lines with a wide open middle: a still, exact aim.
				for (const ImVec2 D : {ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1)})
				{
					Tick(D.x, D.y, 10.0f * Scale, 22.0f * Scale);
				}
				break;
			case EXhairKind::Shotgun:
				Ring(18.0f * Scale + Gap, 32);
				for (const ImVec2 D : {ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1)})
				{
					Tick(D.x, D.y, 18.0f * Scale + Gap - 3.0f * Scale, 6.0f * Scale);
				}
				break;
			case EXhairKind::Spray:
				// Four brackets round a ring that opens as the barrels heat (the shots' spread).
				Ring(10.0f * Scale + Gap, 28);
				for (const ImVec2 D : {ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1)})
				{
					Tick(D.x, D.y, 13.0f * Scale + Gap, 7.0f * Scale);
				}
				break;
			case EXhairKind::Launcher:
				// A chevron with drop marks under it (the shell arcs).
				Tick(-0.7071f, 0.7071f, 0.0f, 12.0f * Scale);
				Tick(0.7071f, 0.7071f, 0.0f, 12.0f * Scale);
				for (int32 I = 1; I <= 3; ++I)
				{
					const float Y = C.y + (8.0f + 9.0f * I) * Scale;
					Draw->AddLine(ImVec2(C.x - (10.0f - 2.0f * I) * Scale, Y), ImVec2(C.x + (10.0f - 2.0f * I) * Scale, Y), Color, W);
				}
				break;
			case EXhairKind::Bow:
				// A post with the arrow's drop below it.
				Tick(0.0f, -1.0f, 5.0f * Scale, 10.0f * Scale);
				Tick(0.0f, 1.0f, 5.0f * Scale, 26.0f * Scale);
				for (int32 I = 1; I <= 3; ++I)
				{
					const float Y = C.y + (5.0f + 7.0f * I) * Scale;
					Draw->AddLine(ImVec2(C.x - 4.0f * Scale, Y), ImVec2(C.x + 4.0f * Scale, Y), Color, W);
				}
				break;
			case EXhairKind::Flame:
				Ring(22.0f * Scale + Gap, 32);
				break;
		}
	}
}

void UProtagonistSubsystem::DrawHud(USimSubsystem& Bridge)
{
	const ImGui::FScopedContext ScopedContext;
	if (!ScopedContext)
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	if (Viewport->Size.x <= 0.0f || Viewport->Size.y <= 0.0f)
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	const float Scale = FMath::Clamp(Viewport->Size.y / 1080.0f, 1.0f, 2.0f);
	ColonyHud::ApplyFrameStyle(Scale);
	const float Margin = 12.0f * Scale;
	const ImGuiWindowFlags PanelFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

	// The build screen (B): the overseer's own panels are up, with its clock; the walking screen keeps out of their way.
	if (IsBuildUiOpen())
	{
		++HudFramesDrawn;
		return;
	}

	// The time, and pause or 1x (a faster game would outrun the body): flush in the top right corner, where the overseer
	// view has its clock too (sneed 2026-11-25).
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x, Viewport->Pos.y), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
	ImGui::SetNextWindowBgAlpha(0.6f);
	if (ImGui::Begin("##DirectTime", nullptr, PanelFlags))
	{
		const colony::GameTime& Time = Sim.time();
		ProtagonistText(FString::Printf(TEXT("Day %lld   %02d:%02d"), static_cast<long long>(Time.day() + 1), Time.hourOfDay(),
			static_cast<int32>((Time.seconds % colony::kSecondsPerHour) / colony::kSecondsPerMinute)));
		ImGui::SameLine(0.0f, 24.0f * Scale);
		ProtagonistSpeedButton("Pause", 0, Bridge);
		ImGui::SameLine();
		ProtagonistSpeedButton("1x", 1, Bridge);
		// The date, the temperature and the weather (U13).
		ProtagonistText(USkySubsystem::DescribeDate(Sim) + TEXT("   ") + USkySubsystem::DescribeClimate(Sim));
	}
	ImGui::End();

	// The enemy you are locked on to: its name and the health of its worst body part, top middle.
	DrawFocus(Bridge, Viewport->Pos.y + Margin, Scale);

	// Your health and stamina, top left (sneed 2026-11-27: "green under a health bar ... in the top left").
	DrawVitals(Bridge, Viewport->Pos.x + Margin, Viewport->Pos.y + Margin, Scale);

	// Who you are, bottom left.
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Margin, Viewport->Pos.y + Viewport->Size.y - Margin), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowBgAlpha(0.6f);
	if (ImGui::Begin("##DirectWho", nullptr, PanelFlags))
	{
		const colony::Colonist* Colonist = Sim.colonistOf(Controlled);
		ProtagonistText(FString::Printf(TEXT("You are %s"), *ColonistLabel(Sim, Controlled)));
		if (Colonist && Colonist->protagonist)
		{
			ImGui::TextUnformatted("the protagonist");
		}
		if (Bridge.GetSpeed() == 0)
		{
			ImGui::TextUnformatted("Paused: press Space to move");
		}
	}
	ImGui::End();

	// Asleep: the screen goes dark while the night runs on, with the clock.
	if (SleepFade > 0.0f)
	{
		ImDrawList* Dark = ImGui::GetBackgroundDrawList();
		Dark->AddRectFilled(Viewport->Pos, ImVec2(Viewport->Pos.x + Viewport->Size.x, Viewport->Pos.y + Viewport->Size.y),
			IM_COL32(0, 0, 0, static_cast<int>(235.0f * SleepFade)));
		if (IsAsleep())
		{
			const colony::GameTime& Time = Sim.time();
			ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowBgAlpha(0.0f);
			if (ImGui::Begin("##DirectSleep", nullptr, PanelFlags | ImGuiWindowFlags_NoInputs))
			{
				ProtagonistText(FString::Printf(TEXT("Sleeping...   %02d:%02d"), Time.hourOfDay(),
					static_cast<int32>((Time.seconds % colony::kSecondsPerHour) / colony::kSecondsPerMinute)));
				ImGui::TextUnformatted("WASD, N or Esc: get up");
			}
			ImGui::End();
			++HudFramesDrawn;
			return;  // no crosshair or hints over the dark
		}
	}

	// Crosshair, and who is under it.
	const ImVec2 Centre(Viewport->Pos.x + Viewport->Size.x * 0.5f, Viewport->Pos.y + Viewport->Size.y * 0.5f);
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	DrawCrosshair(Bridge, Draw, Centre, Scale);
	if (const float HeldJump = Body ? Body->GetJumpCharge() : -1.0f; HeldJump >= 0.0f)
	{
		// The high jump charging: a short bar under the crosshair, bright once it is full.
		const float HalfWide = 46.0f * Scale;
		const float BarTop = Centre.y + 64.0f * Scale;
		const ImVec2 BarA(Centre.x - HalfWide, BarTop);
		const ImVec2 BarB(Centre.x + HalfWide, BarTop + 6.0f * Scale);
		Draw->AddRectFilled(BarA, BarB, IM_COL32(8, 14, 12, 190));
		Draw->AddRectFilled(BarA, ImVec2(BarA.x + 2.0f * HalfWide * HeldJump, BarB.y),
			ImGui::GetColorU32(HeldJump >= 1.0f ? ColonyHud::Ember() : ColonyHud::Accent()));
	}
	// No "take over" over a colonist in the crosshair (sneed 2026-11-29: "remove the T take over from the game"); the
	// overseer view picks who you play.

	// The key list, bottom right, only while it is asked for (F1, or Menu > Settings > Key list); no "F1 keys" box
	// otherwise (sneed 2026-11-25).
	if (USimSubsystem::IsKeyHelpShown())
	{
		ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x - Margin, Viewport->Pos.y + Viewport->Size.y - Margin), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
		ImGui::SetNextWindowBgAlpha(0.6f);
		if (ImGui::Begin("##DirectHints", nullptr, PanelFlags | ImGuiWindowFlags_NoInputs))
		{
			// The keys as they are bound now (Settings > Controls changes them, KeyBindings.h).
			const auto KeyOf = [](ERim3DAction Action) { return Rim3DKeys::GetKeyLabel(Action); };
			const auto Line = [](const FString& Text) { ImGui::TextUnformatted(TCHAR_TO_UTF8(*Text)); };
			Line(FString::Printf(TEXT("F1 hide   F3 speed   WASD move   %s walk/run   %s sprint on/off   mouse look"), *KeyOf(ERim3DAction::WalkSlow), *KeyOf(ERim3DAction::Sprint)));
			Line(FString::Printf(TEXT("%s jump   %s dive   right mouse aim (a scoped rifle: its scope)   wheel zoom"), *KeyOf(ERim3DAction::Jump), *KeyOf(ERim3DAction::RollDash)));
			Line(FString::Printf(TEXT("%s hold: work, and on to the next of its kind / pick up / take weapon   %s put down, or carry a downed person"), *KeyOf(ERim3DAction::Interact), *KeyOf(ERim3DAction::PutDown)));
			Line(FString::Printf(TEXT("%s build screen (the bar over this view; %s or Esc back)   %s pick up a gun"), *KeyOf(ERim3DAction::BuildMode), *KeyOf(ERim3DAction::BuildMode), *KeyOf(ERim3DAction::EquipWeapon)));
			Line(FString::Printf(TEXT("%s overseer view   resources are picked up as you walk by"), *KeyOf(ERim3DAction::SwitchMode)));
			Line(FString::Printf(TEXT("%s sleep here (18:00 to 6:00)   %s on a bed: sleep   F5 quicksave"), *KeyOf(ERim3DAction::SleepHere), *KeyOf(ERim3DAction::Interact)));
			Line(FString::Printf(TEXT("%s at one of your people: into your party or out of it, at nobody: the party window   Shift+%s call the party to you"), *KeyOf(ERim3DAction::Party), *KeyOf(ERim3DAction::Party)));
			if (Rim3DKeys::IsLockOnFocusEnabled())
			{
				Line(FString::Printf(TEXT("%s lock on to the next enemy   %s let go"), *KeyOf(ERim3DAction::FocusNextTarget), *KeyOf(ERim3DAction::EndFocus)));
			}
		}
		ImGui::End();
	}

	++HudFramesDrawn;
}

// ---------------------------------------------------------------------------------------------------------------------
// Lock-on focus (docs/design/focus.md, sneed 2026-11-17): Tab locks on to the next nearest enemy, Dark Souls and WoW
// style; middle mouse locks on or lets go (sneed 2026-11-18); Settings > Controls turns it off. The sim keeps the focus (FocusCommand) and turns the body to face
// it; here are the keys, the HP bar top middle, the marker on the target and (AProtagonistPawn) the camera.

colony::Entity UProtagonistSubsystem::GetFocusTarget() const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!bDirect || !Bridge || !Bridge->GetSim() || Controlled == colony::kNoEntity)
	{
		return colony::kNoEntity;
	}
	const colony::ThingView* Me = Bridge->GetCurrentSnapshot().find(Controlled);
	return Me ? Me->focusTarget : colony::kNoEntity;
}

void UProtagonistSubsystem::SubmitFocus(USimSubsystem& Bridge, colony::FocusMode Mode)
{
	colony::FocusCommand Command;
	Command.pawn = Controlled;
	Command.mode = Mode;
	// Tab and flicks pick from where the camera looks (sneed 2026-11-19); the sim's x and y are the world's X and Y.
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		const double Yaw = FMath::DegreesToRadians(PC->GetControlRotation().Yaw);
		Command.viewX = static_cast<float>(FMath::Cos(Yaw));
		Command.viewY = static_cast<float>(FMath::Sin(Yaw));
	}
	Command.anySide = bFocusAnySide;
	Bridge.Submit(Command);
	++FocusCommandsSent;
}

void UProtagonistSubsystem::FocusNext()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (bDirect && Bridge && Bridge->GetSim() && Controlled != colony::kNoEntity && Rim3DKeys::IsLockOnFocusEnabled())
	{
		SubmitFocus(*Bridge, colony::FocusMode::Next);
	}
}

void UProtagonistSubsystem::EndFocus()
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (Bridge && GetFocusTarget() != colony::kNoEntity)
	{
		SubmitFocus(*Bridge, colony::FocusMode::Clear);
	}
}

void UProtagonistSubsystem::UpdateFocus(APlayerController& PC, USimSubsystem& Bridge)
{
	const colony::Entity Focus = GetFocusTarget();
	if (!Rim3DKeys::IsLockOnFocusEnabled())
	{
		// Turned off while locked on: let go once.
		if (Focus != colony::kNoEntity && FocusClearedFor != Focus)
		{
			SubmitFocus(Bridge, colony::FocusMode::Clear);
			FocusClearedFor = Focus;
		}
		return;
	}
	FocusClearedFor = colony::kNoEntity;
	if (Rim3DKeys::IsCapturing())
	{
		return;  // the Controls page is waiting for a new key
	}
	if (Rim3DKeys::WasPressed(&PC, ERim3DAction::FocusNextTarget))
	{
		FocusNext();
		FlickX = 0.0f;
	}
	else if (Rim3DKeys::WasPressed(&PC, ERim3DAction::EndFocus))
	{
		// Middle mouse (sneed 2026-11-18, like Elden Ring's lock-on button): locks on when free, lets go when locked on.
		if (Focus != colony::kNoEntity)
		{
			EndFocus();
		}
		else
		{
			FocusNext();
		}
	}
	UpdateFlick(PC, Bridge, Focus);
	// sneed 2026-11-28: the lock no longer lets go when you turn and move away (UpdateTurnAway is no longer called); like
	// Elden Ring it holds until the enemy is far off (MeleeRules focusBreakRange, 25 m) or out of sight a while (the sim's
	// own checks), or you let go.
	TurnAwaySeconds = 0.0f;
	UpdateAutoFocus(PC, Bridge, Focus);
}

// sneed 2026-11-27: an enemy who swings at you in melee while you are locked on to nobody and face them gets locked on
// to by itself (Settings > Controls turns it off). Facing: within ProtagonistAutoFocusCos of the camera's look.
namespace
{
	constexpr float ProtagonistAutoFocusNearMetres = 5.0f;  // a melee enemy locked on to you this near (ours)
}

void UProtagonistSubsystem::UpdateAutoFocus(APlayerController& PC, USimSubsystem& Bridge, colony::Entity Focus)
{
	if (!Rim3DKeys::IsAutoFocusAttackerEnabled())
	{
		// Turned off while it holds somebody by itself: let go once. A lock the player set stays.
		if (Focus != colony::kNoEntity && Focus == AutoFocusSentFor)
		{
			SubmitFocus(Bridge, colony::FocusMode::Clear);
		}
		AutoFocusSentFor = colony::kNoEntity;
		return;
	}
	if (Focus != colony::kNoEntity || Controlled == colony::kNoEntity)
	{
		return;
	}
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const colony::ThingView* Me = Snapshot.find(Controlled);
	if (!Me || Me->dead || Me->downed)
	{
		return;
	}
	const double Yaw = FMath::DegreesToRadians(PC.GetControlRotation().Yaw);
	const FVector2D Look(FMath::Cos(Yaw), FMath::Sin(Yaw));
	colony::Entity Best = colony::kNoEntity;
	float BestDistance = 6.0f;  // metres: a swing from further is a leap that hasn't reached you yet
	// sneed 2026-11-28 ("for now"): with a melee weapon in hand, a melee enemy near you who is locked on to you gets locked
	// on to as well, whichever way you face.
	const colony::Sim* AutoSim = Bridge.GetSim();
	const auto MeleeHand = [AutoSim](const colony::ThingView& V) { return !V.weapon.valid() || !AutoSim || !AutoSim->combat().isGun(V.weapon); };
	if (Me->weapon.valid() && MeleeHand(*Me))
	{
		float Nearest = ProtagonistAutoFocusNearMetres;
		for (const colony::ThingView& View : Snapshot.things)
		{
			if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed || View.id == Controlled || View.focusTarget != Controlled ||
				!MeleeHand(View) || View.level != Me->level)
			{
				continue;
			}
			const float Distance = FVector2D(View.x - Me->x, View.y - Me->y).Size();
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Best = View.id;
			}
		}
	}
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (Best != colony::kNoEntity)
		{
			break;
		}
		if (View.category != colony::ThingCategory::Pawn || View.dead || View.downed || View.id == Controlled ||
			View.meleeTarget != Controlled || View.meleePhase != colony::MeleePhase::Windup)
		{
			continue;
		}
		const FVector2D To(View.x - Me->x, View.y - Me->y);
		const float Distance = static_cast<float>(To.Size());
		if (Distance < 0.05f || Distance > BestDistance || FVector2D::DotProduct(To / Distance, Look) < 0.5)
		{
			continue;  // too far, or behind you or off to the side (about 60 degrees either way of the view)
		}
		Best = View.id;
		BestDistance = Distance;
	}
	if (Best != colony::kNoEntity && Best != AutoFocusSentFor)
	{
		colony::FocusCommand Command;
		Command.pawn = Controlled;
		Command.target = Best;
		Command.mode = colony::FocusMode::Set;
		Command.anySide = bFocusAnySide;
		Bridge.Submit(Command);
		++FocusCommandsSent;
		++AutoFocusesSent;
		AutoFocusSentFor = Best;
	}
	else if (Best == colony::kNoEntity)
	{
		AutoFocusSentFor = colony::kNoEntity;
	}
}

namespace
{
	// docs/design/lock-on.md (sneed 2026-11-19): a quick sideways flick of the mouse while locked on with melee switches to
	// the nearest enemy on that side, Elden Ring style. Mouse units summed over the window; tune with LockOn.FlickMouse.
	TAutoConsoleVariable<float> CVarLockOnFlickMouse(TEXT("LockOn.FlickMouse"), 40.0f,
		TEXT("Mouse movement (summed over 0.15 s) that counts as a flick to switch lock-on target; 0 turns flicks off."));
	constexpr float LockFlickWindowSeconds = 0.15f;
	constexpr float LockFlickCooldownSeconds = 0.4f;
}

void UProtagonistSubsystem::FlickFocus(bool bRight)
{
	USimSubsystem* Bridge = BridgeSource.Get();
	if (bDirect && Bridge && Bridge->GetSim() && Controlled != colony::kNoEntity && GetFocusTarget() != colony::kNoEntity)
	{
		SubmitFocus(*Bridge, bRight ? colony::FocusMode::Right : colony::FocusMode::Left);
		++FlicksSent;
	}
}

void UProtagonistSubsystem::UpdateFlick(APlayerController& PC, USimSubsystem& Bridge, colony::Entity Focus)
{
	const UWorld* World = GetWorld();
	const AProtagonistPawn* Player = GetBody();
	const float Threshold = CVarLockOnFlickMouse.GetValueOnGameThread();
	if (!World || !Player || Focus == colony::kNoEntity || Player->HasGunDrawn() || Threshold <= 0.0f || bBuildUi)
	{
		FlickX = 0.0f;
		FlickAge = 0.0f;
		return;  // with a gun the mouse aims freely (sneed): no flicks
	}
	const float Dt = Rim3DSlowTime::PlayerSeconds(World, World->GetDeltaSeconds());
	FlickCooldown = FMath::Max(0.0f, FlickCooldown - Dt);
	float MouseX = 0.0f, MouseY = 0.0f;
	PC.GetInputMouseDelta(MouseX, MouseY);
	// A window of the last moments: the sum fades out over it, so slow drifts never add up to a flick.
	FlickAge += Dt;
	if (FlickAge > LockFlickWindowSeconds || MouseX * FlickX < 0.0f)
	{
		FlickX = 0.0f;
		FlickAge = 0.0f;
	}
	FlickX += MouseX;
	if (FlickCooldown <= 0.0f && FMath::Abs(FlickX) >= Threshold)
	{
		FlickFocus(FlickX > 0.0f);
		FlickX = 0.0f;
		FlickAge = 0.0f;
		FlickCooldown = LockFlickCooldownSeconds;
	}
}

namespace
{
	// docs/design/lock-on.md (ours): moving away faster than this, while turned away, for this long lets go.
	constexpr float LockTurnAwayMetresPerSecond = 1.5f;
	constexpr float LockTurnAwaySeconds = 0.75f;
	constexpr float LockTurnAwayDegrees = 100.0f;
}

// sneed 2026-11-18: turning away and moving away from the focus lets go. With a gun the view turns freely, so turned away
// is the view more than 100 degrees off the target; with melee the view and body keep facing it, so it is sprinting (the
// run turns the body, Elden Ring style). Backing off with S while facing it keeps the lock.
void UProtagonistSubsystem::UpdateTurnAway(USimSubsystem& Bridge)
{
	const colony::Entity Focus = GetFocusTarget();
	AProtagonistPawn* Player = GetBody();
	const colony::ThingView* Target = Focus != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Focus) : nullptr;
	if (!bDirect || !Player || !Target)
	{
		TurnAwaySeconds = 0.0f;
		return;
	}
	const FVector2D To(Target->x - Player->GetSimPosition().X, Target->y - Player->GetSimPosition().Y);
	const FVector2D Dir = To.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		TurnAwaySeconds = 0.0f;
		return;
	}
	const double Away = -FVector2D::DotProduct(Player->GetLocalVelocity(), Dir);
	const double YawRadians = FMath::DegreesToRadians(static_cast<double>(Player->GetYaw()));
	const FVector2D View(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	const bool bTurned = Player->HasGunDrawn()
		? FVector2D::DotProduct(View, Dir) < FMath::Cos(FMath::DegreesToRadians(LockTurnAwayDegrees))
		: Player->IsSprinting();
	const UWorld* World = GetWorld();
	TurnAwaySeconds = (Away > LockTurnAwayMetresPerSecond && bTurned && World) ? TurnAwaySeconds + Rim3DSlowTime::PlayerSeconds(World, World->GetDeltaSeconds()) : 0.0f;
	if (TurnAwaySeconds >= LockTurnAwaySeconds)
	{
		TurnAwaySeconds = 0.0f;
		EndFocus();
	}
}

bool UProtagonistSubsystem::GetFocusPoint(FVector& OutPoint) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	const colony::Entity Focus = GetFocusTarget();
	const colony::ThingView* Target = Bridge && Focus != colony::kNoEntity ? Bridge->GetCurrentSnapshot().find(Focus) : nullptr;
	if (!Target)
	{
		return false;
	}
	// The middle of the body, where the swing goes: the chest standing, low over a body on the ground.
	const bool bLow = Target->downed || Target->stance == colony::Stance::Prone;
	const float HeightM = FMath::Max(0.3f, Bridge->GetSim()->bodyHeightM(Focus));
	OutPoint = Bridge->SimToWorld(Target->x, Target->y, Target->level) + FVector(0.0, 0.0, bLow ? 25.0 : HeightM * 100.0 * 0.62);
	return true;
}

void UProtagonistSubsystem::DrawCrosshair(USimSubsystem& Bridge, ImDrawList* Draw, const ImVec2& Centre, float Scale)
{
	const float Dt = GetWorld() ? FMath::Min(Rim3DSlowTime::PlayerSeconds(GetWorld(), GetWorld()->GetDeltaSeconds()), 0.1f) : 0.016f;
	const colony::ThingView* Me = Bridge.GetCurrentSnapshot().find(Controlled);
	const colony::Sim* Sim = Bridge.GetSim();
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ImU32 White = IM_COL32(255, 255, 255, 220);
	// Riding a drone: its minigun's own line (along the nose at the steered pitch, AircraftSystem::riderAim), where it
	// meets the ground or 50 m out, with a ring as wide as its spread there (it opens as the barrels heat).
	const UAircraftSubsystem* Air = GetWorld() ? GetWorld()->GetSubsystem<UAircraftSubsystem>() : nullptr;
	FVector From;
	FVector Dir;
	float Spread = 0.0f;
	float SpinUp = 0.0f;
	bool bFiring = false;
	if (Me && Me->riding != 0 && Air && PC && Sim && Air->GetRiderGun(Controlled, From, Dir, Spread, SpinUp, bFiring))
	{
		const FVector Origin = Bridge.GetWorldOrigin();
		FVector Hit = From + Dir * 5000.0;
		for (double D = 200.0; D <= 5000.0; D += 100.0)
		{
			const FVector P = From + Dir * D;
			const FVector S = (P - Origin) / 100.0;
			if (Sim->map().inBounds(colony::CellPos{static_cast<int>(FMath::FloorToDouble(S.X)), static_cast<int>(FMath::FloorToDouble(S.Y)), 0}) &&
				S.Z <= Sim->map().heightAt(static_cast<float>(S.X), static_cast<float>(S.Y), 0))
			{
				Hit = P;
				break;
			}
		}
		FVector2D OnScreen;
		FVector2D Edge;
		const FVector Side = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
		const double Dist = FVector::Dist(From, Hit);
		if (PC->ProjectWorldLocationToScreen(Hit, OnScreen, true) && PC->ProjectWorldLocationToScreen(Hit + Side * (Spread * Dist), Edge, true))
		{
			const ImVec2 At(static_cast<float>(OnScreen.X), static_cast<float>(OnScreen.Y));
			const float Gap = FMath::Clamp(static_cast<float>(FVector2D::Distance(OnScreen, Edge)), 0.0f, 120.0f * Scale);
			const ImU32 Color = SpinUp >= 1.0f ? IM_COL32(255, 235, 120, 235) : IM_COL32(255, 255, 255, 200);
			XhairDraw(Draw, At, EXhairKind::Spray, FMath::Max(0.0f, Gap - 10.0f * Scale), Scale, Color);
			// Winding up: a short arc fills round it.
			if (SpinUp < 1.0f && SpinUp > 0.0f)
			{
				Draw->PathArcTo(At, 30.0f * Scale + Gap, -1.5707963f, -1.5707963f + 6.2831853f * SpinUp, 32);
				Draw->PathStroke(IM_COL32(255, 200, 80, 220), 2.5f * Scale);
			}
		}
		Draw->AddCircleFilled(Centre, 1.5f * Scale, IM_COL32(255, 255, 255, 90));  // where you look
		return;
	}
	// On foot: the weapon's own crosshair at the middle. Spray weapons open up while the trigger is held and close
	// again after; a shotgun's ring is its pellets' spread.
	EXhairKind Kind = EXhairKind::Dot;
	const bool bRanged = Me && Me->weapon.valid() && Bridge.GetDefs() && Bridge.GetDefs()->get(Me->weapon).has("verbs");
	if (bRanged)
	{
		Kind = XhairKindOf(UTF8_TO_TCHAR(Bridge.GetDefs()->get(Me->weapon).defName().c_str()));  // fists and melee: the dot
	}
	else if (!Rim3DKeys::IsAlwaysCrosshairEnabled())
	{
		// Fists or a melee weapon: no dot (sneed 2026-12-07), unless Settings > Controls puts it back.
		CrosshairBloom = 0.0f;
		return;
	}
	const bool bHeld = PC && Rim3DKeys::IsDown(PC, ERim3DAction::Attack) && !Rim3DKeys::AreGameKeysBlocked();
	if (Kind == EXhairKind::Spray || Kind == EXhairKind::Flame)
	{
		CrosshairBloom = bHeld ? FMath::Min(1.0f, CrosshairBloom + Dt * 0.7f) : FMath::Max(0.0f, CrosshairBloom - Dt * 1.5f);
	}
	else
	{
		CrosshairBloom = 0.0f;
	}
	// Along the gun's own sights in first person they say where it shoots (docs/design/first-person.md).
	if (const UWeaponDrawSubsystem* Weapons = GetWorld() ? GetWorld()->GetSubsystem<UWeaponDrawSubsystem>() : nullptr; Weapons && Weapons->HidesCrosshair())
	{
		// ...and a red dot sight's dot hangs over the very point, as its glass has it, however the gun moves.
		if (FLinearColor Lit; Weapons->GetSightDot(Lit))
		{
			const auto Glow = [&](float Radius, float Alpha) { Draw->AddCircleFilled(Centre, Radius * Scale, ImGui::GetColorU32(ImVec4(Lit.R, Lit.G, Lit.B, Alpha)), 24); };
			Glow(9.0f, 0.14f);
			Glow(6.0f, 0.3f);
			Glow(3.4f, 1.0f);
		}
		return;
	}
	XhairDraw(Draw, Centre, Kind, CrosshairBloom * 18.0f * Scale, Scale, White);
}

void UProtagonistSubsystem::DrawVitals(USimSubsystem& Bridge, float Left, float Top, float Scale)
{
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	const colony::ThingView* Me = Snap.souls ? Snap.find(Controlled) : nullptr;
	if (!Me)
	{
		return;
	}
	const float Health = FMath::Clamp(Me->dead ? 0.0f : Me->lowestPart, 0.0f, 1.0f);
	const float Stamina = FMath::Clamp(Me->stamina, 0.0f, 1.0f);
	ShownStamina = Stamina;
	// A trail holds a moment where the bar was, then runs down to it; going up it follows at once.
	const double Now = FPlatformTime::Seconds();
	const float Delta = FMath::Clamp(static_cast<float>(Now - VitalsLastDrawn), 0.0f, 0.1f);
	VitalsLastDrawn = Now;
	const auto Trail = [Now, Delta](float Value, float& Shown, double& HeldUntil)
	{
		if (Value >= Shown)
		{
			Shown = Value;
			HeldUntil = Now + 0.6;
		}
		else if (Now > HeldUntil)
		{
			Shown = FMath::Max(Value, Shown - 0.6f * Delta);
		}
	};
	Trail(Health, HealthTrail, HealthTrailHeldUntil);
	Trail(Stamina, StaminaTrail, StaminaTrailHeldUntil);

	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	const float Width = 320.0f * Scale;
	const auto Bar = [Draw, Left, Width, Scale](float Y, float Height, float Value, float TrailValue, ImU32 Fill, ImU32 TrailColour)
	{
		const ImVec2 A(Left, Y);
		const ImVec2 B(Left + Width, Y + Height);
		const float Edge = 1.5f * Scale;
		Draw->AddRectFilled(ImVec2(A.x - Edge, A.y - Edge), ImVec2(B.x + Edge, B.y + Edge), IM_COL32(0, 0, 0, 170));
		Draw->AddRectFilled(A, B, IM_COL32(25, 22, 18, 200));
		if (TrailValue > Value)
		{
			Draw->AddRectFilled(ImVec2(A.x + Width * Value, A.y), ImVec2(A.x + Width * TrailValue, B.y), TrailColour);
		}
		if (Value > 0.0f)
		{
			Draw->AddRectFilled(A, ImVec2(A.x + Width * Value, B.y), Fill);
		}
		Draw->AddRect(ImVec2(A.x - Edge, A.y - Edge), ImVec2(B.x + Edge, B.y + Edge), IM_COL32(150, 130, 95, 200), 0.0f, Edge);
	};
	const float HealthHeight = 12.0f * Scale;
	Bar(Top, HealthHeight, Health, HealthTrail, IM_COL32(170, 28, 24, 255), IM_COL32(230, 200, 120, 220));
	Bar(Top + HealthHeight + 6.0f * Scale, 9.0f * Scale, Stamina, StaminaTrail, IM_COL32(48, 150, 60, 255), IM_COL32(200, 230, 150, 200));
	float Next = Top + HealthHeight + 21.0f * Scale;
	// A worn shield belt: what it can still stop, or how long until it is back (docs/design/shield-belts.md).
	if (Me->beltHolds > 0.0f)
	{
		Bar(Next, 7.0f * Scale, FMath::Clamp(Me->beltFill, 0.0f, 1.0f), 0.0f, Me->beltUp ? IM_COL32(76, 168, 255, 255) : IM_COL32(74, 98, 122, 255), 0);
		const FString Charge = ShieldBeltText::Charge(*Me, true);
		Draw->AddText(ImVec2(Left + Width + 8.0f * Scale, Next - 5.0f * Scale), Me->beltBroken ? IM_COL32(255, 176, 120, 230) : IM_COL32(200, 228, 255, 230), TCHAR_TO_UTF8(*Charge));
		Next += 16.0f * Scale;
		++BeltBarFramesDrawn;
	}
	// The machine under you that burns chemfuel: its tank, red when it is nearly dry (docs/design/oil.md).
	for (const colony::AircraftView& Machine : Snap.aircraft)
	{
		if (Me->riding != 0 && Machine.id == Me->riding && Machine.fuel >= 0.0f)
		{
			const float Tank = FMath::Clamp(Machine.fuel, 0.0f, 1.0f);
			const float TankTop = Next;
			Next += 16.0f * Scale;
			Bar(TankTop, 9.0f * Scale, Tank, 0.0f, Tank < 0.15f ? IM_COL32(200, 40, 24, 255) : IM_COL32(205, 135, 40, 255), 0);
			Draw->AddText(ImVec2(Left + Width + 8.0f * Scale, TankTop - 4.0f * Scale), IM_COL32(255, 255, 255, 220), Tank > 0.0f ? "Fuel" : "Out of fuel");
			break;
		}
	}
	// By a train, or on one (docs/design/railway.md "Riding"): the key that gets on and off, and that it only opens at a stop.
	if (const UAircraftSubsystem* const Rides = GetWorld()->GetSubsystem<UAircraftSubsystem>(); Rides && Rides->IsByTrain())
	{
		const bool bAboard = Me->riding != 0;
		const FString Hint = FString::Printf(TEXT("%s: %s"), *Rim3DKeys::GetDisplayName(bAboard ? ERim3DAction::Dismount : ERim3DAction::Interact),
			bAboard ? TEXT("get off, at a stop") : TEXT("get on the train"));
		Draw->AddText(ImVec2(Left, Next), IM_COL32(255, 255, 255, 230), TCHAR_TO_UTF8(*Hint));
	}
	++VitalsFramesDrawn;
}

void UProtagonistSubsystem::DrawFocus(USimSubsystem& Bridge, float Top, float Scale)
{
	const colony::Entity Focus = GetFocusTarget();
	const colony::ThingView* Target = Focus != colony::kNoEntity ? Bridge.GetCurrentSnapshot().find(Focus) : nullptr;
	if (!Target)
	{
		return;
	}
	const colony::Sim& Sim = *Bridge.GetSim();
	// Its name: a colonist's or raider's, a named animal's, a spawned pawn's, else its kind (as the kill feed names it).
	const FString Name = UTF8_TO_TCHAR(Sim.feedName(Focus).c_str());
	const float Health = FMath::Clamp(Target->dead ? 0.0f : Target->lowestPart, 0.0f, 1.0f);
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();

	// Top middle: the name, and a bar for its worst body part (sneed: "lowest hp body part as %").
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Top), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowBgAlpha(0.6f);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
	if (ImGui::Begin("##FocusTarget", nullptr, Flags))
	{
		const float Width = 300.0f * Scale;
		const FTCHARToUTF8 NameUtf8(*Name);
		const float NameWidth = ImGui::CalcTextSize(NameUtf8.Get()).x;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + FMath::Max(0.0f, (Width - NameWidth) * 0.5f));
		ImGui::TextUnformatted(NameUtf8.Get());
		const FString Percent = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Health * 100.0f));
		const FTCHARToUTF8 PercentUtf8(*Percent);
		// Red, going darker as it empties.
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.55f + 0.3f * Health, 0.08f, 0.06f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.1f, 0.02f, 0.02f, 0.85f));
		ImGui::ProgressBar(Health, ImVec2(Width, 16.0f * Scale), PercentUtf8.Get());
		ImGui::PopStyleColor(2);
	}
	ImGui::End();
	++FocusBarFramesDrawn;

	// A small marker on the body you are locked on to.
	FVector Point;
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	FVector2D Screen;
	if (PC && GetFocusPoint(Point) && PC->ProjectWorldLocationToScreen(Point, Screen, true))
	{
		ImDrawList* Draw = ImGui::GetForegroundDrawList();
		const ImVec2 C(Viewport->Pos.x + static_cast<float>(Screen.X), Viewport->Pos.y + static_cast<float>(Screen.Y));
		const float R = 7.0f * Scale;
		Draw->AddCircleFilled(C, R + 2.0f * Scale, IM_COL32(0, 0, 0, 120), 20);
		Draw->AddCircleFilled(C, R, IM_COL32(255, 235, 200, 230), 20);
		Draw->AddCircleFilled(C, R * 0.45f, IM_COL32(200, 40, 30, 255), 12);
	}
}
