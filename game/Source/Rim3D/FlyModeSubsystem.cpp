#include "FlyModeSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ColonyHudSubsystem.h"
#include "CrashIntroSubsystem.h"
#include "FilmSubsystem.h"
#include "HorizonSubsystem.h"
#include "KeyBindings.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

DEFINE_LOG_CATEGORY_STATIC(LogFlyMode, Log, All);

namespace
{
	constexpr float FlyModeFov = 75.0f;
	constexpr double FlyModeNotch = 1.5;            // one wheel notch
	constexpr double FlyModeEaseSeconds = 0.08;     // to full speed and to a stop: soft, never floaty
	constexpr double FlyModeHintSeconds = 9.0;
	constexpr double FlyModeSpeedSeconds = 2.5;
	constexpr double FlyModeHurtSeconds = 5.0;
	// The land round the map is known this far out (OuterLand: three world tiles of 60 km each way), and there is nothing to
	// see past it. On a map with no such land, a few kilometres.
	constexpr double FlyModeReachM = 175000.0;
	constexpr double FlyModeBareReachM = 5000.0;
	constexpr double FlyModeTopM = 100000.0;
	constexpr double FlyModeBottomM = -500.0;

	FAutoConsoleCommandWithWorld GFlyModeToggleCommand(
		TEXT("Fly.Toggle"), TEXT("Fly mode on or off (F4): the camera flies anywhere, through everything."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UFlyModeSubsystem* Fly = World ? World->GetSubsystem<UFlyModeSubsystem>() : nullptr)
			{
				Fly->SetOn(!Fly->IsOn());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GFlyModeSpeedCommand(
		TEXT("Fly.Speed"), TEXT("Fly mode's speed in metres a second (1.5 to 10000)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UFlyModeSubsystem* Fly = World ? World->GetSubsystem<UFlyModeSubsystem>() : nullptr;
			if (Fly && Args.Num() > 0)
			{
				Fly->SetSpeed(FCString::Atod(*Args[0]));
			}
		}));

	/** The mouse turns the view and shows no cursor. */
	void FlyModeTakeMouse(APlayerController& PC)
	{
		PC.bShowMouseCursor = false;
		PC.SetInputMode(FInputModeGameOnly());
	}
}

AFlyModePawn::AFlyModePawn()
{
	PrimaryActorTick.bCanEverTick = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->SetFieldOfView(FlyModeFov);
	Camera->bUsePawnControlRotation = false;
	// At these speeds motion blur would smear the whole picture.
	Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	Camera->PostProcessSettings.MotionBlurAmount = 0.0f;
}

bool UFlyModeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFlyModeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFlyModeSubsystem, STATGROUP_Tickables);
}

void UFlyModeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USimSubsystem* Bridge = Collection.InitializeDependency<USimSubsystem>())
	{
		BridgeSource = Bridge;
		EventHandle = Bridge->OnSimEvent.AddUObject(this, &UFlyModeSubsystem::OnSimEvent);
	}
}

void UFlyModeSubsystem::Deinitialize()
{
	if (USimSubsystem* Bridge = BridgeSource.Get())
	{
		Bridge->OnSimEvent.Remove(EventHandle);
	}
	bOn = false;
	Rim3DKeys::SetFlying(false);  // the keys belong to the next world
	Pawn = nullptr;
	Super::Deinitialize();
}

bool UFlyModeSubsystem::IsFlying(const UWorld* World)
{
	const UFlyModeSubsystem* Fly = World ? World->GetSubsystem<UFlyModeSubsystem>() : nullptr;
	return Fly && Fly->bOn;
}

FVector UFlyModeSubsystem::GetCameraLocation() const
{
	return IsValid(Pawn.Get()) ? Pawn->GetActorLocation() : FVector::ZeroVector;
}

void UFlyModeSubsystem::SetSpeed(double MetresPerSecond)
{
	Speed = FMath::Clamp(MetresPerSecond, kMinSpeed, kMaxSpeed);
	SpeedUntil = FPlatformTime::Seconds() + FlyModeSpeedSeconds;
}

void UFlyModeSubsystem::ResumeSoon()
{
	ResumeFrames = 4;  // the travel's new map, body and camera are in place by then
}

bool UFlyModeSubsystem::CanStart() const
{
	const UWorld* World = GetWorld();
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!World || !Bridge || !Bridge->GetSim() || Bridge->IsTitleBackdrop())
	{
		return false;
	}
	const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const UCrashIntroSubsystem* Intro = World->GetSubsystem<UCrashIntroSubsystem>();
	if ((Hud && (Hud->IsMainMenuOpen() || Hud->IsPregameColony())) || (Intro && Intro->IsPlaying()) || UFilmSubsystem::IsFilming(World))
	{
		return false;
	}
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	const UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	return (Protagonist && Protagonist->HasBodyInHand() && !Protagonist->IsDeathScreenUp()) || (Overseer && Overseer->IsOverseerCamera());
}

bool UFlyModeSubsystem::SetOn(bool bWant)
{
	ResumeFrames = 0;
	if (bWant == bOn)
	{
		return true;
	}
	if (!bWant)
	{
		End(true);
		return true;
	}
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC && CanStart() && Begin(*PC);
}

bool UFlyModeSubsystem::Begin(APlayerController& PC)
{
	UWorld* World = GetWorld();
	UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	bFromBody = Protagonist && Protagonist->HasBodyInHand();
	// Tools and windows go first: they belong to the view that is left.
	if (Protagonist && Protagonist->IsBuildUiOpen())
	{
		Protagonist->CloseBuildUi();
	}
	if (UOrdersSubsystem* Orders = World->GetSubsystem<UOrdersSubsystem>())
	{
		Orders->CancelTool();
	}
	if (UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>())
	{
		Hud->CloseTabs();
	}
	FVector Eye;
	FRotator Look;
	PC.GetPlayerViewPoint(Eye, Look);
	Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -89.0, 89.0);
	Look.Roll = 0.0;
	if (!IsValid(Pawn.Get()))
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Pawn = World->SpawnActor<AFlyModePawn>(AFlyModePawn::StaticClass(), FTransform(Look, Eye), Params);
		if (!Pawn)
		{
			return false;
		}
	}
	Pawn->SetActorLocationAndRotation(Eye, Look);
	// Seen from outside now, also if the view was through its eyes (a scope, free hand).
	if (bFromBody)
	{
		const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>();
		if (ASimPawnActor* Drawn = Pawns ? Pawns->FindPawn(Protagonist->GetControlled()) : nullptr)
		{
			Drawn->SetBodyHidden(false);
		}
	}
	bOn = true;
	Velocity = FVector::ZeroVector;
	SpeedNow = 0.0;
	HurtUntil = 0.0;
	Generation = BridgeSource->GetSimGeneration();
	HintsUntil = FPlatformTime::Seconds() + FlyModeHintSeconds;
	SpeedUntil = HintsUntil;
	Rim3DKeys::SetFlying(true);
	PC.Possess(Pawn);
	PC.SetViewTarget(Pawn);
	FlyModeTakeMouse(PC);
	UE_LOG(LogFlyMode, Log, TEXT("Flying free, from the %s view"), bFromBody ? TEXT("walking") : TEXT("overseer"));
	return true;
}

void UFlyModeSubsystem::End(bool bGiveBack)
{
	bOn = false;
	Rim3DKeys::SetFlying(false);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (bGiveBack && PC)
	{
		const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
		if (Protagonist && Protagonist->HasBodyInHand())
		{
			// The colonist never left: its own camera again.
			AProtagonistPawn* Body = Protagonist->GetBody();
			PC->Possess(Body);
			PC->SetViewTarget(Body);
			Body->SnapCamera();
			// Under an open menu the mouse stays the menu's; it gives it to the colonist when it closes.
			if (const UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>(); !Hud || !Hud->IsGameMenuBusy())
			{
				FlyModeTakeMouse(*PC);
			}
		}
		else if (UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>())
		{
			Overseer->EnterOverseerMode();
		}
	}
	if (IsValid(Pawn.Get()))
	{
		Pawn->Destroy();
	}
	Pawn = nullptr;
	UE_LOG(LogFlyMode, Log, TEXT("Flight over"));
}

void UFlyModeSubsystem::OnSimEvent(const colony::Event& Event)
{
	if (!bOn || !bFromBody || (Event.type != colony::EventType::PawnInjured && Event.type != colony::EventType::PawnPartLost))
	{
		return;
	}
	const UProtagonistSubsystem* Protagonist = GetWorld() ? GetWorld()->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	if (Protagonist && Event.thing == Protagonist->GetControlled())
	{
		HurtUntil = FPlatformTime::Seconds() + FlyModeHurtSeconds;
	}
}

void UFlyModeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	USimSubsystem* Bridge = BridgeSource.Get();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!Bridge || !PC)
	{
		return;
	}
	UColonyHudSubsystem* Hud = World->GetSubsystem<UColonyHudSubsystem>();
	const bool bMenu = Hud && (Hud->IsMainMenuOpen() || Hud->IsGameMenuBusy());
	if (!bMenu && ResumeFrames > 0 && --ResumeFrames == 0)
	{
		SetOn(true);
	}
	if (!bMenu && Rim3DKeys::WasPressed(PC, ERim3DAction::FlyMode))
	{
		SetOn(!bOn);
		return;
	}
	if (!bOn)
	{
		return;
	}
	// Something else took the view: the colonist went down (the overseer view), a load, a film.
	if (!IsValid(Pawn.Get()) || PC->GetPawn() != Pawn.Get())
	{
		End(false);
		return;
	}
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	if (!Bridge->GetSim() || Bridge->GetSimGeneration() != Generation || (Protagonist && Protagonist->IsDeathScreenUp()))
	{
		End(true);
		return;
	}
	if (!bMenu)
	{
		if (PC->WasInputKeyJustPressed(EKeys::Escape) && Hud)
		{
			Hud->SetGameMenuOpen(true);
			return;
		}
		if (PC->bShowMouseCursor)
		{
			FlyModeTakeMouse(*PC);  // a menu that has closed left the cursor
		}
	}
	Fly(*PC, !bMenu);
	if (!bMenu)
	{
		DrawHints();
	}
}

void UFlyModeSubsystem::Fly(APlayerController& PC, bool bKeys)
{
	// Real time, whatever speed the game runs at; a long hitch doesn't throw the camera kilometres on.
	const double Seconds = FMath::Clamp(FApp::GetDeltaTime(), 0.0, 0.1);
	FRotator Look = Pawn->GetActorRotation();
	FVector Way = FVector::ZeroVector;
	bool bBoost = false;
	if (bScripted)
	{
		Way = ScriptedWay;
	}
	else if (bKeys)
	{
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		PC.GetInputMouseDelta(MouseX, MouseY);
		const float Turn = FMath::Max(0.01f, AProtagonistPawn::GetMouseTurn());
		Look.Yaw = FRotator::NormalizeAxis(Look.Yaw + MouseX * Turn);
		Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch) + MouseY * Turn, -89.0, 89.0);
		Look.Roll = 0.0;
		// The player's own keys, read past the block that keeps the body still.
		const auto Down = [&PC](ERim3DAction Action) { return PC.IsInputKeyDown(Rim3DKeys::Get(Action)); };
		const auto Axis = [](bool bPlus, bool bMinus) { return (bPlus ? 1.0 : 0.0) - (bMinus ? 1.0 : 0.0); };
		Way.X = Axis(Down(ERim3DAction::MoveForward), Down(ERim3DAction::MoveBack));
		Way.Y = Axis(Down(ERim3DAction::MoveRight), Down(ERim3DAction::MoveLeft));
		Way.Z = Axis(PC.IsInputKeyDown(EKeys::E) || Down(ERim3DAction::FlyUp), PC.IsInputKeyDown(EKeys::Q) || Down(ERim3DAction::FlyDown));
		bBoost = Down(ERim3DAction::Sprint);
		if (PC.WasInputKeyJustPressed(EKeys::MouseScrollUp))
		{
			SetSpeed(Speed * FlyModeNotch);
		}
		if (PC.WasInputKeyJustPressed(EKeys::MouseScrollDown))
		{
			SetSpeed(Speed / FlyModeNotch);
		}
	}
	SpeedNow = Speed * (bBoost ? kBoost : 1.0);
	const FRotationMatrix Axes(Look);
	const FVector Direction = (Axes.GetUnitAxis(EAxis::X) * Way.X + Axes.GetUnitAxis(EAxis::Y) * Way.Y + FVector::UpVector * Way.Z).GetClampedToMaxSize(1.0);
	Velocity = FMath::Lerp(Velocity, Direction * SpeedNow * 100.0, 1.0 - FMath::Exp(-Seconds / FlyModeEaseSeconds));
	if (Direction.IsNearlyZero() && Velocity.SizeSquared() < 1.0)
	{
		Velocity = FVector::ZeroVector;
	}
	FVector Location = Pawn->GetActorLocation() + Velocity * Seconds;
	KeepInWorld(Location);
	Pawn->SetActorLocationAndRotation(Location, Look);
}

void UFlyModeSubsystem::KeepInWorld(FVector& Location) const
{
	const USimSubsystem* Bridge = BridgeSource.Get();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::Map& Map = Bridge->GetSim()->map();
	const FVector Origin = Bridge->GetWorldOrigin();
	const UHorizonSubsystem* Horizon = GetWorld()->GetSubsystem<UHorizonSubsystem>();
	const double Reach = Horizon && Horizon->GetOuterLand() ? FlyModeReachM : FlyModeBareReachM;
	Location.X = FMath::Clamp(Location.X, Origin.X - Reach * 100.0, Origin.X + (Map.width() + Reach) * 100.0);
	Location.Y = FMath::Clamp(Location.Y, Origin.Y - Reach * 100.0, Origin.Y + (Map.height() + Reach) * 100.0);
	Location.Z = FMath::Clamp(Location.Z, Origin.Z + FlyModeBottomM * 100.0, Origin.Z + FlyModeTopM * 100.0);
}

// Small and gone in a moment, so the view is free: the keys when the flight begins, the speed when it changes.
void UFlyModeSubsystem::DrawHints() const
{
	const double Now = FPlatformTime::Seconds();
	if (Now >= HintsUntil && Now >= SpeedUntil && Now >= HurtUntil)
	{
		return;
	}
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
	const float Scale = ColonyHud::ViewScale(Viewport);
	const float Size = 18.0f * Scale;
	float Y = Viewport->Pos.y + 24.0f * Scale;
	const auto Line = [&](const FString& Text, ImU32 Color)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImDrawList* Draw = ImGui::GetForegroundDrawList();
		const float Wide = ImGui::GetFont()->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get()).x;
		const float X = Viewport->Pos.x + (Viewport->Size.x - Wide) * 0.5f;
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(X + 1.5f * Scale, Y + 1.5f * Scale), IM_COL32(0, 0, 0, 200), Utf8.Get());
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(X, Y), Color, Utf8.Get());
		Y += Size * 1.35f;
	};
	if (Now < SpeedUntil || Now < HintsUntil)
	{
		Line(FString::Printf(TEXT("Flying: %s km/h"), *FString::FormatAsNumber(FMath::RoundToInt32(SpeedNow * 3.6))), IM_COL32(255, 255, 255, 235));
	}
	if (Now < HintsUntil)
	{
		using Rim3DKeys::GetKeyLabel;
		Line(FString::Printf(TEXT("%s %s %s %s move   E up   Q down   wheel: speed   hold %s: ten times faster"), *GetKeyLabel(ERim3DAction::MoveForward),
			*GetKeyLabel(ERim3DAction::MoveLeft), *GetKeyLabel(ERim3DAction::MoveBack), *GetKeyLabel(ERim3DAction::MoveRight), *GetKeyLabel(ERim3DAction::Sprint)),
			IM_COL32(225, 225, 225, 215));
		Line(FString::Printf(TEXT("Space: pause   %s: back"), *GetKeyLabel(ERim3DAction::FlyMode)), IM_COL32(225, 225, 225, 215));
	}
	if (Now < HurtUntil)
	{
		Line(FString::Printf(TEXT("Your colonist is being hurt! %s: back"), *Rim3DKeys::GetKeyLabel(ERim3DAction::FlyMode)), IM_COL32(255, 110, 90, 255));
	}
}
