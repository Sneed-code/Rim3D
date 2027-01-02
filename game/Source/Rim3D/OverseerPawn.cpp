#include "OverseerPawn.h"

#include "FrameCost.h"
#include "KeyBindings.h"

#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

#include "ColonyHudSubsystem.h"
#include "LevelsSubsystem.h"
#include "OrdersSubsystem.h"
#include "OverseerSubsystem.h"
#include "PartyPanelSubsystem.h"
#include "PowersPanelSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainDraw.h"

#include "ColonySim/Map.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"

DEFINE_LOG_CATEGORY_STATIC(LogOverseerInput, Log, All);

namespace
{
	constexpr float OverseerDefaultDistance = 4500.0f;
	constexpr float OverseerDefaultTilt = 55.0f;
	// One wheel notch scales the distance by this much.
	constexpr float OverseerZoomPerNotch = 0.85f;
	// Q and E turn at this many degrees a second; the middle button turns this many degrees a pixel.
	constexpr float OverseerKeyTurnSpeed = 90.0f;
	constexpr float OverseerMouseTurn = 0.25f;
	constexpr float OverseerZoomEase = 10.0f;
	constexpr float OverseerCameraReachM = 10000.0f;
}

AOverseerPawn::AOverseerPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetFieldOfView(60.0f);
	Camera->bUsePawnControlRotation = false;
}

USimSubsystem* AOverseerPawn::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

APlayerController* AOverseerPawn::GetPlayerController() const
{
	return Cast<APlayerController>(GetController());
}

void AOverseerPawn::LookAtLevel(int32 Level)
{
	if (ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr)
	{
		if (bRaised)
		{
			GoToGround();  // down from the floating rocks
		}
		TakeRoofsOff();
		Levels->SetViewLevel(Level);
		KeepFocusOnMap();
	}
}

void AOverseerPawn::TakeRoofsOff()
{
	// With the roofs on every storey is there: take them off to look at one.
	UOverseerSubsystem* RoofsOver = GetWorld() ? GetWorld()->GetSubsystem<UOverseerSubsystem>() : nullptr;
	if (RoofsOver && RoofsOver->AreRoofsShown())
	{
		RoofsOver->ToggleRoofs();
	}
}

void AOverseerPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AOverseerPawn::OnSelectPressed);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AOverseerPawn::OnSelectReleased);
	PlayerInputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AOverseerPawn::OnOrderPressed);
	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &AOverseerPawn::OnRotateOrDraftPressed);
	PlayerInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AOverseerPawn::OnClearPressed);
	PlayerInputComponent->BindKey(EKeys::F, IE_Pressed, this, &AOverseerPawn::OnFocusPressed);
	PlayerInputComponent->BindKey(EKeys::Home, IE_Pressed, this, &AOverseerPawn::OnResetPressed);
	// Taking control of the selected colonist is the rebindable SwitchMode key (KeyBindings.h), read in Tick.
	PlayerInputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AOverseerPawn::OnZoomIn);
	PlayerInputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AOverseerPawn::OnZoomOut);
	PlayerInputComponent->BindKey(EKeys::PageUp, IE_Pressed, this, &AOverseerPawn::OnLevelUp);
	PlayerInputComponent->BindKey(EKeys::PageDown, IE_Pressed, this, &AOverseerPawn::OnLevelDown);
}

void AOverseerPawn::StepLevel(int32 Delta)
{
	if (ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr)
	{
		if (const USimSubsystem* Bridge = GetBridge(); Delta > 0 && Levels->GetViewLevel() != colony::Map::kDeepLevel && Bridge && Bridge->GetSim() && Bridge->GetSim()->map().hasSkyLevel())
		{
			// (From the insect lair one step up is the ground, StepViewLevel.) Over the highest storey anybody has built, and the empty one above it that may be built next: the floating rocks.
			int32 Highest = 0;
			for (const colony::CellPos& Floor : Bridge->GetSim()->map().upperFloorCells())
			{
				Highest = Floor.level < colony::Map::kLevels ? FMath::Max(Highest, Floor.level) : Highest;  // not those laid on a floating rock
			}
			if (Levels->GetViewLevel() >= FMath::Min(Highest + 1, colony::Map::kLevels - 1))
			{
				GoToTops();
				return;
			}
		}
		if (Delta < 0 && bRaised)
		{
			GoToGround();
			return;
		}
		TakeRoofsOff();
		Levels->StepViewLevel(Delta);
		KeepFocusOnMap();
	}
}

bool AOverseerPawn::GoToTops()
{
	const USimSubsystem* Bridge = GetBridge();
	ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
	if (!Bridge || !Bridge->GetSim() || !Levels || !Bridge->GetSim()->map().hasSkyLevel())
	{
		return false;
	}
	const colony::Map& Map = Bridge->GetSim()->map();
	const FVector Local = (Focus - Bridge->GetWorldOrigin()) / 100.0;
	const colony::CellPos Under{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), colony::Map::kSkyLevel};
	if (!Map.inBounds(Under) || Map.terrain(Under) == colony::Terrain::Air)
	{
		// None overhead: the nearest one with a top to stand on.
		double Nearest = 1.0e30;
		for (const colony::SkyRock& Rock : Map.skyRocks().rocks())
		{
			const double Off = FVector2D::Distance(FVector2D(Local), FVector2D(Rock.x, Rock.y)) - Rock.radiusM;
			const colony::CellPos Middle{FMath::FloorToInt32(Rock.x), FMath::FloorToInt32(Rock.y), colony::Map::kSkyLevel};
			if (Off < Nearest && Rock.kind != colony::SkyRockKind::Fragment && Map.inBounds(Middle) && Map.terrain(Middle) != colony::Terrain::Air)
			{
				Nearest = Off;
				Focus = Bridge->SimToWorld(Rock.x, Rock.y, colony::Map::kSkyLevel);
			}
		}
		if (Nearest > 1.0e29)
		{
			return false;
		}
	}
	Levels->SetViewLevel(colony::Map::kSkyLevel);
	bRaised = true;
	bRidesTop = true;
	RaisedCm = Focus.Z;
	KeepFocusOnMap();
	return true;
}

void AOverseerPawn::GoToGround()
{
	bRaised = false;
	bRidesTop = false;
	Tilt = FMath::Max(Tilt, kMinTilt);
	if (ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr; Levels && Levels->GetViewLevel() == colony::Map::kSkyLevel)
	{
		Levels->SetViewLevel(0);
	}
	KeepFocusOnMap();
}

void AOverseerPawn::Raise(double Metres)
{
	if (!bRaised)
	{
		if (Metres <= 0.0)
		{
			return;
		}
		bRaised = true;
		RaisedCm = Focus.Z;
	}
	bRidesTop = false;
	RaisedCm += Metres * 100.0;
	KeepFocusOnMap();
}

void AOverseerPawn::Tick(float DeltaTime)
{
	RIM_FRAME_PART("overseer camera");
	Super::Tick(DeltaTime);

	if (APlayerController* PC = GetPlayerController())
	{
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::SwitchMode))
		{
			OnTakeControlPressed();
		}
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::ToggleResources))
		{
			if (UOverseerSubsystem* MarkOverseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
			{
				MarkOverseer->ToggleResources();
			}
		}
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::ToggleRoofs))
		{
			if (UOverseerSubsystem* RoofOverseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
			{
				RoofOverseer->ToggleRoofs();
			}
		}
		float BoxX = 0.0f;
		float BoxY = 0.0f;
		UOverseerSubsystem* BoxOverseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (BoxOverseer && PC->GetMousePosition(BoxX, BoxY))
		{
			BoxOverseer->UpdateSelectPress(FVector2D(BoxX, BoxY));
		}
		const auto Down = [PC](const FKey& A, const FKey& B) { return PC->IsInputKeyDown(A) || PC->IsInputKeyDown(B); };
		const double Right = (Down(EKeys::D, EKeys::Right) ? 1.0 : 0.0) - (Down(EKeys::A, EKeys::Left) ? 1.0 : 0.0);
		// Ctrl + W/S tilts instead (below).
		const double Forward = Down(EKeys::LeftControl, EKeys::RightControl) ? 0.0 : (Down(EKeys::W, EKeys::Up) ? 1.0 : 0.0) - (Down(EKeys::S, EKeys::Down) ? 1.0 : 0.0);
		if (Right != 0.0 || Forward != 0.0)
		{
			Pan(Right, Forward, DeltaTime, Down(EKeys::LeftShift, EKeys::RightShift));
		}
		// Z up, X down, faster from further off, as panning. Ctrl + Z is undo, and X belongs to a selected building (take it apart).
		if (!Down(EKeys::LeftControl, EKeys::RightControl))
		{
			const UOrdersSubsystem* Claims = GetWorld()->GetSubsystem<UOrdersSubsystem>();
			const double Rise = (PC->IsInputKeyDown(EKeys::Z) ? 1.0 : 0.0) - (PC->IsInputKeyDown(EKeys::X) && !(Claims && Claims->SelectionClaimsKey(EKeys::X)) ? 1.0 : 0.0);
			if (Rise != 0.0)
			{
				Raise(Rise * (static_cast<double>(Distance) * 0.006 + 6.0) * (Down(EKeys::LeftShift, EKeys::RightShift) ? 3.0 : 1.0) * DeltaTime);
			}
		}
		const float Turn = (PC->IsInputKeyDown(EKeys::E) ? 1.0f : 0.0f) - (PC->IsInputKeyDown(EKeys::Q) ? 1.0f : 0.0f);
		if (Turn != 0.0f)
		{
			Rotate(Turn * OverseerKeyTurnSpeed * DeltaTime, 0.0f);
		}

		// Middle button: turn and tilt by how far the cursor moved since the last frame (sneed 2026-12-07: "overseer camera
		// angle is locked"). Slate's own cursor and buttons: the player controller doesn't hear the button or see the
		// cursor move while the ImGui panels or a captured mouse hold them, which froze the orbit.
		FVector2D Mouse;
		bool bMouse = false;
		bool bMiddle = PC->IsInputKeyDown(EKeys::MiddleMouseButton);
		if (FSlateApplication::IsInitialized())
		{
			Mouse = FSlateApplication::Get().GetCursorPos();
			bMouse = true;
			bMiddle = bMiddle || FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::MiddleMouseButton);
		}
		else
		{
			float MouseX = 0.0f;
			float MouseY = 0.0f;
			bMouse = PC->GetMousePosition(MouseX, MouseY);
			Mouse = FVector2D(MouseX, MouseY);
		}
		if (bMouse)
		{
			if (bHadMouse && bMiddle)
			{
				const FVector2D Delta = Mouse - LastMouse;
				Rotate(static_cast<float>(Delta.X) * OverseerMouseTurn, static_cast<float>(Delta.Y) * OverseerMouseTurn);
			}
			LastMouse = Mouse;
			bHadMouse = true;
		}
		else
		{
			bHadMouse = false;
		}
		// Keys too: Q/E turn, Ctrl + W/S tilt (Home resets the view).
		const bool bCtrl = PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl);
		if (bCtrl)
		{
			const float TiltKeys = (PC->IsInputKeyDown(EKeys::W) ? 1.0f : 0.0f) - (PC->IsInputKeyDown(EKeys::S) ? 1.0f : 0.0f);
			if (TiltKeys != 0.0f)
			{
				Rotate(0.0f, TiltKeys * OverseerKeyTurnSpeed * 0.6f * DeltaTime);
			}
		}
	}

	Distance = FMath::FInterpTo(Distance, TargetDistance, DeltaTime, OverseerZoomEase);
	KeepFocusOnMap();
	PlaceBody();
}

void AOverseerPawn::Pan(double Right, double Forward, float DeltaTime, bool bFast)
{
	// Faster when zoomed out, so crossing the map takes about the same time from any height.
	const double Speed = (static_cast<double>(Distance) * 0.8 + 500.0) * (bFast ? 3.0 : 1.0);
	const FRotator Heading(0.0, Yaw, 0.0);
	const FVector Ahead = Heading.Vector();
	const FVector Side = FRotationMatrix(Heading).GetScaledAxis(EAxis::Y);
	Focus += (Ahead * Forward + Side * Right).GetSafeNormal() * Speed * DeltaTime;
	KeepFocusOnMap();
}

void AOverseerPawn::Rotate(float YawDegrees, float TiltDegrees)
{
	Yaw = FRotator::NormalizeAxis(Yaw + YawDegrees);
	Tilt = FMath::Clamp(Tilt + TiltDegrees, bRaised ? kMinRaisedTilt : kMinTilt, kMaxTilt);
}

void AOverseerPawn::Zoom(float Notches)
{
	TargetDistance = FMath::Clamp(TargetDistance * FMath::Pow(OverseerZoomPerNotch, Notches), kMinDistance, kMaxDistance);
}

void AOverseerPawn::FocusOn(const FVector& WorldLocation)
{
	Focus = WorldLocation;
	// On a floating rock: up there; anywhere else back to the ground.
	const USimSubsystem* Bridge = GetBridge();
	if (Bridge && Bridge->GetSim() && Bridge->GetSim()->map().hasSkyLevel())
	{
		const colony::Map& Map = Bridge->GetSim()->map();
		const FVector Local = (WorldLocation - Bridge->GetWorldOrigin()) / 100.0;
		const colony::CellPos Cell{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), colony::Map::kSkyLevel};
		if (Map.inBounds(Cell) && Map.terrain(Cell) != colony::Terrain::Air &&
			Local.Z > Map.heightAt(static_cast<float>(Local.X), static_cast<float>(Local.Y), colony::Map::kSkyLevel) - 5.0)
		{
			GoToTops();
			return;
		}
	}
	if (bRaised)
	{
		GoToGround();
		return;
	}
	KeepFocusOnMap();
}

void AOverseerPawn::ResetView()
{
	TargetDistance = OverseerDefaultDistance;
	Tilt = OverseerDefaultTilt;
	Yaw = 0.0f;
}

void AOverseerPawn::SnapCamera()
{
	Distance = TargetDistance;
	KeepFocusOnMap();
	PlaceBody();
}

// The focus stays on the map and rides the ground's height, 3 m a level up on the level looked at.
void AOverseerPawn::KeepFocusOnMap()
{
	const USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim())
	{
		return;
	}
	const colony::Map& Map = Bridge->GetSim()->map();
	const FVector Origin = Bridge->GetWorldOrigin();
	// With land past the edge (docs/design/outland.md) the view may go out over it, as far as people may go.
	// The camera goes out 10 km past the edge (sneed 2026-12-07), people as far as Map::outerReach.
	const float Reach = FMath::Max(Map.outerReach(), OverseerCameraReachM);
	const float XMetres = FMath::Clamp(static_cast<float>((Focus.X - Origin.X) / 100.0), -Reach, static_cast<float>(Map.width() - 1) + Reach);
	const float YMetres = FMath::Clamp(static_cast<float>((Focus.Y - Origin.Y) / 100.0), -Reach, static_cast<float>(Map.height() - 1) + Reach);
	ULevelsSubsystem* Levels = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
	const int32 ViewLevel = Levels ? Levels->GetViewLevel() : 0;
	if (bRaised && !Map.hasSkyLevel() && ViewLevel == colony::Map::kSkyLevel)
	{
		Levels->SetViewLevel(0);  // a map without them was loaded
	}
	Focus = Bridge->SimToWorld(XMetres, YMetres, ViewLevel == colony::Map::kSkyLevel ? 0 : ViewLevel);
	const bool bOff = XMetres < 0.0f || YMetres < 0.0f || XMetres >= Map.width() || YMetres >= Map.height();
	if (const colony::OuterLand* Far = Bridge->GetSim()->outerLand(); Far && bOff && !Map.inOuterReach(XMetres, YMetres))
	{
		const colony::OuterLandPoint Point = Far->at(XMetres, YMetres);
		Focus.Z = Origin.Z + (FMath::IsNaN(Point.waterLevel) ? Point.ground : FMath::Max(Point.ground, Point.waterLevel)) * 100.0;
	}
	if (bRaised)
	{
		const double GroundCm = Focus.Z;
		// The top under the focus: ridden after Page Up, passed freely with Z and X. Past the brow the height is kept.
		const colony::CellPos Cell{FMath::FloorToInt32(XMetres), FMath::FloorToInt32(YMetres), colony::Map::kSkyLevel};
		const bool bTop = Map.inBounds(Cell) && Map.terrain(Cell) != colony::Terrain::Air;
		const double TopCm = bTop ? Bridge->SimToWorld(XMetres, YMetres, colony::Map::kSkyLevel).Z : 0.0;
		if (bTop && bRidesTop)
		{
			RaisedCm = TopCm;
		}
		RaisedCm = FMath::Min(RaisedCm, GroundCm + kMaxRaiseM * 100.0);
		if (RaisedCm <= GroundCm)
		{
			bRaised = false;
			bRidesTop = false;
			Tilt = FMath::Max(Tilt, kMinTilt);
		}
		Focus.Z = FMath::Max(RaisedCm, GroundCm);
		// Clicks and tools go to the top from a little under it upward, to the ground from lower down.
		if (Levels && bTop && bRaised && RaisedCm > TopCm - 500.0)
		{
			Levels->SetViewLevel(colony::Map::kSkyLevel);
		}
		else if (Levels && ViewLevel == colony::Map::kSkyLevel && (!bRaised || (bTop && RaisedCm <= TopCm - 500.0)))
		{
			Levels->SetViewLevel(0);
		}
	}
}

void AOverseerPawn::PlaceBody()
{
	const FRotator Look(-Tilt, Yaw, 0.0);
	FVector Location = Focus - Look.Vector() * Distance;
	// Never dip under the ground on a hillside.
	if (const USimSubsystem* Bridge = GetBridge(); Bridge && Bridge->GetSim())
	{
		const FVector Local = (Location - Bridge->GetWorldOrigin()) / 100.0;
		const colony::Map& Map = Bridge->GetSim()->map();
		const ULevelsSubsystem* Shown = GetWorld() ? GetWorld()->GetSubsystem<ULevelsSubsystem>() : nullptr;
		if (Shown && Shown->GetViewLevel() == colony::Map::kDeepLevel)
		{
			// Looking down into the insect lair: the earth over it is not drawn, the camera may be in it.
		}
		else if (Map.inOuterReach(static_cast<float>(Local.X), static_cast<float>(Local.Y)))
		{
			Location.Z = FMath::Max(Location.Z, Bridge->SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), 0).Z + 150.0);
		}
		else if (const colony::OuterLand* Far = Bridge->GetSim()->outerLand();
				 Far && (Local.X < 0.0 || Local.Y < 0.0 || Local.X >= Map.width() || Local.Y >= Map.height()))
		{
			// Out past people's reach (the camera goes 10 km out): the far land's own ground.
			const colony::OuterLandPoint Point = Far->at(Local.X, Local.Y);
			const double Top = FMath::IsNaN(Point.waterLevel) ? Point.ground : FMath::Max(Point.ground, Point.waterLevel);
			Location.Z = FMath::Max(Location.Z, Bridge->GetWorldOrigin().Z + Top * 100.0 + 150.0);
		}
		else if (Local.X >= 0.0 && Local.Y >= 0.0 && Local.X < Map.width() && Local.Y < Map.height())
		{
			const double GroundZ = Bridge->SimToWorld(static_cast<float>(Local.X), static_cast<float>(Local.Y), 0).Z;
			// Rock stands as a block on the ground, and a mined-out tunnel keeps the mountain's roof over it.
			const colony::CellPos Cell{FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y), 0};
			const double Block = TerrainDraw::MountainTopCm(Map, Cell);
			Location.Z = FMath::Max(Location.Z, GroundZ + Block + 150.0);
			// Nor into the floating rock looked at: up over its hills. (Another one in the way is hidden: USkyRocksSubsystem.)
			const double UpM = (Location.Z - Bridge->GetWorldOrigin().Z) / 100.0;
			if (bRaised && Map.hasSkyLevel() && Map.skyRocks().solidAt(static_cast<float>(Local.X), static_cast<float>(Local.Y), static_cast<float>(UpM)))
			{
				const float Top = Map.skyRocks().topAt(static_cast<float>(Local.X), static_cast<float>(Local.Y), 1.0e6f);
				if (FMath::IsFinite(Top) && Top - UpM < 60.0)
				{
					Location.Z = Bridge->GetWorldOrigin().Z + Top * 100.0 + 150.0;
				}
			}
		}
	}
	SetActorLocationAndRotation(Location, Look);
}

FSimPick AOverseerPawn::PickAtScreenPosition(const FVector2D& ScreenPosition) const
{
	const USimSubsystem* Bridge = GetBridge();
	const APlayerController* PC = GetPlayerController();
	FVector Origin;
	FVector Direction;
	if (!Bridge || !PC || !PC->DeprojectScreenPositionToWorld(static_cast<float>(ScreenPosition.X), static_cast<float>(ScreenPosition.Y), Origin, Direction))
	{
		return FSimPick();
	}
	return SimPicking::PickFromRay(*Bridge, Origin, Direction);
}

FSimPick AOverseerPawn::SelectAtScreenPosition(const FVector2D& ScreenPosition)
{
	const FSimPick Pick = PickAtScreenPosition(ScreenPosition);
	if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
	{
		Overseer->Select(Pick);
	}
	return Pick;
}

void AOverseerPawn::OnSelectPressed()
{
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	const APlayerController* PC = GetPlayerController();
	if (!PC || !PC->GetMousePosition(MouseX, MouseY))
	{
		UE_LOG(LogOverseerInput, Warning, TEXT("Left press: %s"), PC ? TEXT("the viewport has no mouse position") : TEXT("no player controller"));
		return;
	}
	// A resonance power waiting for its target takes the click first.
	if (UPowersPanelSubsystem* Powers = GetWorld()->GetSubsystem<UPowersPanelSubsystem>(); Powers && Powers->IsAiming())
	{
		Powers->HandleAimClick(PickAtScreenPosition(FVector2D(MouseX, MouseY)));
		return;
	}
	// A tool of the architect menu in hand takes the click; else it selects.
	UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	UE_LOG(LogOverseerInput, Log, TEXT("Left press at (%.0f, %.0f)"), MouseX, MouseY);
	if (!Orders || !Orders->HandleLeftPressed(FVector2D(MouseX, MouseY)))
	{
		// A click selects on release; held and dragged it draws a box that selects everything in it (UOverseerSubsystem).
		if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
		{
			Overseer->BeginSelectPress(FVector2D(MouseX, MouseY));
		}
		else
		{
			SelectAtScreenPosition(FVector2D(MouseX, MouseY));
		}
	}
}

void AOverseerPawn::OnSelectReleased()
{
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	const APlayerController* PC = GetPlayerController();
	if (!PC || !PC->GetMousePosition(MouseX, MouseY))
	{
		UE_LOG(LogOverseerInput, Warning, TEXT("Left release: %s"), PC ? TEXT("the viewport has no mouse position") : TEXT("no player controller"));
		return;
	}
	UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>();
	if (Orders && Orders->HandleLeftReleased(FVector2D(MouseX, MouseY)))
	{
		return;
	}
	if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
	{
		Overseer->EndSelectPress(FVector2D(MouseX, MouseY), PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
	}
}

void AOverseerPawn::OnOrderPressed()
{
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (const APlayerController* PC = GetPlayerController(); PC && PC->GetMousePosition(MouseX, MouseY))
	{
		if (UPowersPanelSubsystem* Powers = GetWorld()->GetSubsystem<UPowersPanelSubsystem>(); Powers && Powers->IsAiming())
		{
			Powers->CancelAim();
			return;
		}
		if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>())
		{
			Orders->HandleRightClick(FVector2D(MouseX, MouseY));
		}
	}
}

void AOverseerPawn::OnRotateOrDraftPressed()
{
	if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>())
	{
		Orders->HandleRotateOrDraftKey();
	}
}

void AOverseerPawn::OnClearPressed()
{
	// Esc puts down a tool first; only with none in hand does it clear the selection, and with nothing selected it opens the
	// game menu (the one F10 opens). While that menu is open its own Esc goes back.
	UColonyHudSubsystem* Hud = GetWorld()->GetSubsystem<UColonyHudSubsystem>();
	if (Hud && (Hud->IsGameMenuBusy() || Hud->IsMainMenuOpen()))
	{
		return;
	}
	if (const UPartyPanelSubsystem* Party = GetWorld()->GetSubsystem<UPartyPanelSubsystem>(); Party && Party->TakesEscape())
	{
		return;  // the party window closes itself
	}
	if (UOrdersSubsystem* Orders = GetWorld()->GetSubsystem<UOrdersSubsystem>(); Orders && (Orders->EscJustHandled() || Orders->CloseDraftMenu() || Orders->EscapeMenus()))
	{
		return;  // an open right-click menu closes first, then the tool, the Build menu, bar windows and the picked zone together
	}
	// Then an open bar window (Build, Work, Schedule...) closes (sneed 2026-12-07), the selection kept.
	if (UOrdersSubsystem* TabOrders = GetWorld()->GetSubsystem<UOrdersSubsystem>(); Hud && (Hud->GetOpenTab() != EHudTab::None || (TabOrders && TabOrders->IsBuildMenuOpen())))
	{
		Hud->CloseTabs();
		return;
	}
	if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
	{
		if (Overseer->GetSelection().IsValid())
		{
			Overseer->ClearSelection();
		}
		else if (Hud && Hud->GetOpenTab() == EHudTab::None)
		{
			Hud->SetGameMenuOpen(true);
		}
	}
}

void AOverseerPawn::OnFocusPressed()
{
	if (UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>())
	{
		Overseer->FocusOnSelection();
	}
}

void AOverseerPawn::OnResetPressed()
{
	ResetView();
}

void AOverseerPawn::OnTakeControlPressed()
{
	if (UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>())
	{
		Protagonist->ToggleMode();
	}
}
