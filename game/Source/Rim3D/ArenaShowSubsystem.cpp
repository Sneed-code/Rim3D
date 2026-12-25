#include "ArenaShowSubsystem.h"

#include "CreatorPeople.h"
#include "DistrictSubsystem.h"
#include "FrameCost.h"
#include "MakeHumanArt.h"
#include "PawnActor.h"
#include "PawnAnimInstance.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "TextureResource.h"

#include "ColonySim/Arena.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	// The screens' picture: a pixel per lamp, the layout of venue_broadcast.py (WIDE, TALL, CARD).
	constexpr int32 ArenaShowRows = 512;
	const FVector2D ArenaShowWide(0.0, 0.0);
	const FVector2D ArenaShowTall(0.0, 224.0);
	const FVector2D ArenaShowCard(348.0, 224.0);
	constexpr float ArenaShowSheetSeconds = 0.25f;
	constexpr float ArenaShowPitSeconds = 0.125f;
	constexpr float ArenaShowSeeCm = 14000.0f;  // further off nobody can read them
	// The moving picture, and its place on the wide screen.
	constexpr int32 ArenaShowPitWide = 644;
	constexpr int32 ArenaShowPitHigh = 280;
	constexpr int32 ArenaShowFacePixels = 256;
	constexpr float ArenaShowFaceFov = 24.0f;
	constexpr float ArenaShowFaceCm = 96.0f;

	// Colours as the screen's numbers are (0..255), not linear: the screen's material turns them into light.
	const FColor ArenaShowAmber(255, 168, 54);
	const FColor ArenaShowPale(232, 222, 200);
	const FColor ArenaShowDim(130, 116, 92);
	const FColor ArenaShowRed(232, 52, 28);
	const FColor ArenaShowGreen(110, 200, 90);
	const FColor ArenaShowInk(9, 9, 11);

	FColor ArenaShowFaction(const std::string& From)
	{
		static const TPair<const char*, FColor> Known[] = {
			{"ClanFierce", FColor(226, 70, 38)}, {"Pirate", FColor(232, 176, 52)}, {"Concord", FColor(214, 206, 186)},
			{"ClanSavage", FColor(150, 190, 70)}, {"FreeHold", FColor(90, 190, 200)}, {"OldCrews", FColor(120, 150, 230)}};
		for (const TPair<const char*, FColor>& Row : Known)
		{
			if (From == Row.Key)
			{
				return Row.Value;
			}
		}
		return ArenaShowPale;
	}

	FColor ArenaShowShade(const FColor& C, float Share)
	{
		return FColor(static_cast<uint8>(C.R * Share), static_cast<uint8>(C.G * Share), static_cast<uint8>(C.B * Share));
	}

	FString ArenaShowText(const std::string& S)
	{
		return FString(UTF8_TO_TCHAR(S.c_str()));
	}

	/** Draws one view of the sheet; places and sizes in lamps from the view's corner. */
	struct FArenaShowPen
	{
		UCanvas& Canvas;
		FVector2D Corner;

		void Box(float X, float Y, float W, float H, const FColor& Colour) const
		{
			FCanvasTileItem Item(Corner + FVector2D(X, Y), FVector2D(W, H), FLinearColor(Colour.R / 255.0f, Colour.G / 255.0f, Colour.B / 255.0f));
			Item.BlendMode = SE_BLEND_Opaque;
			Canvas.DrawItem(Item);
		}
		/** A picture, the part From .. To (0..1) of it. */
		void Picture(const UTextureRenderTarget2D* Target, float X, float Y, float W, float H, const FVector2D& From, const FVector2D& To) const
		{
			const FTexture* const Resource = Target ? Target->GetResource() : nullptr;
			if (Resource)
			{
				FCanvasTileItem Item(Corner + FVector2D(X, Y), Resource, FVector2D(W, H), From, To, FLinearColor::White);
				Item.BlendMode = SE_BLEND_Opaque;
				Canvas.DrawItem(Item);
			}
		}
		/** Letters Size lamps high. Side: 0 from X on, 0.5 centred on it, 1 ending there; narrowed by size to fit MaxW. */
		void Say(float X, float Y, const FString& Text, float Size, const FColor& Colour, float Side = 0.0f, float MaxW = 0.0f, bool bWide = false) const
		{
			if (Text.IsEmpty() || !FSlateApplication::IsInitialized())
			{
				return;
			}
			const FName Face = bWide ? FName(TEXT("Bold")) : FName(TEXT("BoldCondensed"));
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Face, FMath::Max(5, FMath::RoundToInt32(Size * 0.75f)));
			FVector2D Wide(Measure->Measure(Text, Font));
			if (MaxW > 0.0f && Wide.X > MaxW)
			{
				Font = FCoreStyle::GetDefaultFontStyle(Face, FMath::Max(5, FMath::FloorToInt32(Size * 0.75f * MaxW / static_cast<float>(Wide.X))));
				Wide = FVector2D(Measure->Measure(Text, Font));
			}
			FCanvasTextItem Item(Corner + FVector2D(X - Side * Wide.X, Y), FText::FromString(Text), Font, FLinearColor(Colour.R / 255.0f, Colour.G / 255.0f, Colour.B / 255.0f));
			Canvas.DrawItem(Item);
		}
		void Bar(float X, float Y, float W, float H, float Share, const FColor& Colour, int32 Cells) const
		{
			Box(X, Y, W, H, FColor(44, 38, 32));
			for (int32 I = 0; I < Cells; ++I)
			{
				if ((I + 0.5f) / Cells <= Share)
				{
					Box(X + W * I / Cells, Y, W * 0.8f / Cells, H, Colour);
				}
			}
		}
	};

	/** The twelve figures of the stands as pawns: who they are and what they wear (venue_crowd.py: DYES, LOW, SKIN by its own draw). */
	struct FArenaShowFigure
	{
		bool bFemale;
		const TCHAR* Clip;
		const TCHAR* Top;
		const TCHAR* Bottom;
		FLinearColor TopColour;
		FLinearColor BottomColour;
		FLinearColor Skin;
	};

	const FArenaShowFigure ArenaShowFigures[] = {
		{true, TEXT("SittingTalking"), TEXT("Tank"), TEXT("PantsCargo"), {0.50f, 0.45f, 0.34f}, {0.09f, 0.09f, 0.10f}, {0.42f, 0.25f, 0.16f}},
		{true, TEXT("SittingClap"), TEXT("TeeTucked"), TEXT("PantsWool"), {0.24f, 0.055f, 0.05f}, {0.16f, 0.12f, 0.08f}, {0.30f, 0.17f, 0.10f}},
		{true, TEXT("CheeringWhileSitting"), TEXT("Blouse"), TEXT("PantsWool"), {0.52f, 0.50f, 0.44f}, {0.12f, 0.14f, 0.17f}, {0.20f, 0.11f, 0.065f}},
		{true, TEXT("SittingLaughing"), TEXT("Tank"), TEXT("PantsCargo"), {0.09f, 0.17f, 0.19f}, {0.12f, 0.14f, 0.17f}, {0.13f, 0.07f, 0.045f}},
		{true, TEXT("SittingClap"), TEXT("Tank"), TEXT("PantsWool"), {0.36f, 0.20f, 0.08f}, {0.16f, 0.12f, 0.08f}, {0.36f, 0.21f, 0.13f}},
		{true, TEXT("CheeringWhileSitting"), TEXT("TeeTucked"), TEXT("PantsCargo"), {0.17f, 0.19f, 0.11f}, {0.12f, 0.14f, 0.17f}, {0.42f, 0.25f, 0.16f}},
		{false, TEXT("SittingTalking"), TEXT("ShirtUntucked"), TEXT("PantsWool"), {0.44f, 0.40f, 0.32f}, {0.24f, 0.19f, 0.13f}, {0.30f, 0.17f, 0.10f}},
		{false, TEXT("SittingClap"), TEXT("TeeCrude"), TEXT("PantsCargo"), {0.10f, 0.09f, 0.10f}, {0.24f, 0.19f, 0.13f}, {0.20f, 0.11f, 0.065f}},
		{true, TEXT("CheeringWhileSitting"), TEXT("Tank"), TEXT("PantsWool"), {0.13f, 0.16f, 0.24f}, {0.09f, 0.09f, 0.10f}, {0.13f, 0.07f, 0.045f}},
		{false, TEXT("SittingLaughing"), TEXT("ShirtUntucked"), TEXT("PantsCargo"), {0.40f, 0.34f, 0.22f}, {0.16f, 0.12f, 0.08f}, {0.36f, 0.21f, 0.13f}},
		{false, TEXT("SittingClap"), TEXT("Tank"), TEXT("PantsWool"), {0.50f, 0.45f, 0.34f}, {0.24f, 0.19f, 0.13f}, {0.42f, 0.25f, 0.16f}},
		{false, TEXT("CheeringWhileSitting"), TEXT("TeeCrude"), TEXT("PantsCargo"), {0.24f, 0.055f, 0.05f}, {0.24f, 0.19f, 0.13f}, {0.30f, 0.17f, 0.10f}},
	};
	constexpr int32 ArenaShowFigureCount = UE_ARRAY_COUNT(ArenaShowFigures);
	constexpr int32 ArenaShowFanBudget[] = {0, 5, 10, 16};  // by the graphics setting
	constexpr int32 ArenaShowFansFull = 4;                  // the nearest: every frame, with their hair in strands
	constexpr double ArenaShowNearCm = 900.0;
	constexpr double ArenaShowKeepCm = 1150.0;
	constexpr uint32 ArenaShowBottomItem = 0x7FFD0001u;
	constexpr uint32 ArenaShowTopItem = 0x7FFD0002u;

	UAnimSequence* ArenaShowClip(const TCHAR* Name)
	{
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Animations/Mixamo/Social/A_%s.A_%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	bool ArenaShowSit(ASimPawnActor& Pawn, const TCHAR* Name)
	{
		USimPawnAnimInstance* const Anim = Pawn.GetAnim();
		UAnimSequence* const Clip = Anim ? ArenaShowClip(Name) : nullptr;
		if (!Clip || Clip->GetPlayLength() < 0.5f)
		{
			return false;
		}
		// Everyone somewhere else in the clip, or a row would clap as one.
		const float From = FMath::FRand() * Clip->GetPlayLength() * 0.9f;
		return Anim->PlaySlotAnimationAsDynamicMontage(Clip, FAnimSlotGroup::DefaultSlotName, 0.3f, 0.3f, FMath::FRandRange(0.9f, 1.1f), 100000, -1.0f, From) != nullptr;
	}
}

bool UArenaShowSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UArenaShowSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UArenaShowSubsystem, STATGROUP_Tickables);
}

void UArenaShowSubsystem::Deinitialize()
{
	Fans.Reset();
	Super::Deinitialize();
}

void UArenaShowSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("arena show");
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	const UDistrictSubsystem* const District = World->GetSubsystem<UDistrictSubsystem>();
	const USimSubsystem* const Bridge = World->GetSubsystem<USimSubsystem>();
	const APlayerController* const Player = World->GetFirstPlayerController();
	if (!District || !Bridge || !Player || !Player->PlayerCameraManager)
	{
		return;
	}
	Clock += DeltaTime;
	if (District->GetGeneration() != SeenGeneration)
	{
		// The old figures are gone with their components; nothing to put back.
		SeenGeneration = District->GetGeneration();
		DropFans();
		SinceSheet = SincePit = SinceFans = 1.0f;
	}
	if (District->GetScreens().IsEmpty() && District->GetSeats().IsEmpty())
	{
		bScreenInSight = false;
		return;
	}
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	const FVector Look = Player->PlayerCameraManager->GetCameraRotation().Vector();
	const double Half = FMath::DegreesToRadians(FMath::Min(80.0, Player->PlayerCameraManager->GetFOVAngle() * 0.5 + 8.0));
	bScreenInSight = false;
	for (const FBox& Screen : District->GetScreens())
	{
		const FVector To = Screen.GetCenter() - Eye;
		const double Far = To.Size();
		const double Radius = Screen.GetExtent().Size();
		if (Far < ArenaShowSeeCm + Radius)
		{
			// The box's own size opens the angle: close up, only its edge may be in the picture.
			const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Look, To / FMath::Max(Far, 1.0)), -1.0, 1.0));
			bScreenInSight = bScreenInSight || Far < Radius || Angle - FMath::Asin(FMath::Clamp(Radius / Far, 0.0, 1.0)) < Half;
		}
	}
	const colony::ArenaView& Arena = Bridge->GetCurrentSnapshot().arena;
	UpdateScreens(*District, *Bridge, Arena, DeltaTime);

	const USkySubsystem* const Sky = World->GetSubsystem<USkySubsystem>();
	const int32 Quality = FMath::Clamp(Sky ? Sky->GetQualityLevel() : 2, 0, 3);
	const bool bLoud = Arena.open && Arena.phase == static_cast<uint8_t>(colony::ArenaPhase::Result);
	if (bLoud != bCheering)
	{
		// The end of a bout brings the stand up.
		bCheering = bLoud;
		for (const FFan& Fan : Fans)
		{
			if (ASimPawnActor* const Pawn = Fan.Pawn.Get(); Pawn && Fan.bSeated)
			{
				ArenaShowSit(*Pawn, bLoud ? TEXT("CheeringWhileSitting") : ArenaShowFigures[Fan.Figure].Clip);
			}
		}
	}
	UpdateFans(*District, Eye, Quality);
}

// ---------------------------------------------------------------- the screens

UTextureRenderTarget2D* UArenaShowSubsystem::MakeTarget(int32 Width, int32 Height, bool bMips)
{
	UTextureRenderTarget2D* const Target = NewObject<UTextureRenderTarget2D>(this);
	Target->RenderTargetFormat = RTF_RGBA8;
	Target->ClearColor = FLinearColor::Black;
	Target->bAutoGenerateMips = bMips;
	Target->Filter = bMips ? TF_Nearest : TF_Bilinear;
	Target->MipsSamplerFilter = TF_Bilinear;
	// The sheet keeps the numbers it is given; the cameras' pictures are written as numbers for a display, like the sheet's.
	Target->TargetGamma = bMips ? 1.0f : 2.2f;
	Target->InitAutoFormat(Width, Height);
	Target->UpdateResourceImmediate(true);
	return Target;
}

void UArenaShowSubsystem::MakeCamera()
{
	if (CameraActor)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	CameraActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!CameraActor)
	{
		return;
	}
	Camera = NewObject<USceneCaptureComponent2D>(CameraActor);
	CameraActor->SetRootComponent(Camera);
	Camera->RegisterComponent();
	Camera->bCaptureEveryFrame = false;
	Camera->bCaptureOnMovement = false;
	Camera->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	// A small picture on coarse lamps: none of the costly light, nothing far off.
	Camera->ShowFlags.SetMotionBlur(false);
	Camera->ShowFlags.SetFog(false);
	Camera->ShowFlags.SetVolumetricFog(false);
	Camera->ShowFlags.SetLumenGlobalIllumination(false);
	Camera->ShowFlags.SetLumenReflections(false);
	Camera->ShowFlags.SetScreenSpaceReflections(false);
	Camera->ShowFlags.SetAmbientOcclusion(false);
	Camera->ShowFlags.SetBloom(false);
	Camera->bAlwaysPersistRenderingState = true;  // it keeps its exposure from picture to picture: without that the night is black
	Camera->MaxViewDistanceOverride = 9000.0f;
}

void UArenaShowSubsystem::UpdateScreens(const UDistrictSubsystem& District, const USimSubsystem& Bridge, const colony::ArenaView& Arena, float DeltaTime)
{
	UMaterialInstanceDynamic* const Material = District.GetScreenMaterial();
	if (!Material)
	{
		return;
	}
	if (!Arena.open)
	{
		Material->SetScalarParameterValue(TEXT("LiveOn"), 0.0f);
		return;
	}
	SinceSheet += DeltaTime;
	SincePit += DeltaTime;
	ShotLeft -= DeltaTime;
	if (!bScreenInSight)
	{
		return;  // the last picture stays on them
	}
	if (!Sheet)
	{
		Sheet = MakeTarget(ArenaShowRows, ArenaShowRows, true);
		Pit = MakeTarget(ArenaShowPitWide, ArenaShowPitHigh, false);
		Faces = {MakeTarget(ArenaShowFacePixels, ArenaShowFacePixels, false), MakeTarget(ArenaShowFacePixels, ArenaShowFacePixels, false)};
	}
	MakeCamera();
	if (Arena.bout != FacesBout)
	{
		FacesBout = Arena.bout;
		bFace[0] = bFace[1] = false;
	}
	// At most one camera picture a frame: a face that is still wanted first, then the pit's turn.
	bool bTaken = false;
	const USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	for (int32 Side = 0; Side < 2 && !bTaken; ++Side)
	{
		const ASimPawnActor* const Fighter = Pawns && !bFace[Side] ? Pawns->FindPawn(Arena.fighters[Side].pawn) : nullptr;
		if (Fighter && SinceSheet >= ArenaShowSheetSeconds)
		{
			bTaken = bFace[Side] = TakePortrait(Side, *Fighter);
		}
	}
	const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
	const bool bMoving = !Sky || Sky->GetQualityLevel() >= 1;
	if (bMoving && !bTaken && SincePit >= ArenaShowPitSeconds)
	{
		SincePit = 0.0f;
		TakePit(Bridge, Arena);
	}
	bPitTaken = bPitTaken && bMoving;
	if (SinceSheet >= (bPitTaken ? ArenaShowPitSeconds : ArenaShowSheetSeconds))
	{
		SinceSheet = 0.0f;
		DrawSheet(Arena);
		Material->SetTextureParameterValue(TEXT("Live"), Sheet);
		Material->SetScalarParameterValue(TEXT("LiveOn"), 1.0f);
	}
}

void UArenaShowSubsystem::TakePit(const USimSubsystem& Bridge, const colony::ArenaView& Arena)
{
	if (!Camera || !Pit)
	{
		return;
	}
	const FVector Middle = Bridge.SimToWorld(Arena.x, Arena.y, 0);
	FVector A = Middle + FVector(-200.0, 0.0, 0.0);
	FVector B = Middle + FVector(200.0, 0.0, 0.0);
	Bridge.GetBlendedLocation(Arena.fighters[0].pawn, A);
	Bridge.GetBlendedLocation(Arena.fighters[1].pawn, B);
	const bool bFighting = Arena.phase == static_cast<uint8_t>(colony::ArenaPhase::Round);
	const bool bBoth = FVector::Dist2D(A, Middle) < 2200.0 && FVector::Dist2D(B, Middle) < 2200.0;
	if (ShotLeft <= 0.0f)
	{
		// Never the same place twice running; short cuts while they fight, long looks between.
		Shot = (Shot + 1 + FMath::RandRange(0, 2)) % 5;
		ShotLeft = bFighting ? FMath::FRandRange(3.0f, 6.0f) : FMath::FRandRange(6.0f, 9.0f);
		++Stats.Cuts;
	}
	const FVector Aim = (bBoth ? (A + B) * 0.5 : Middle) + FVector(0.0, 0.0, 95.0);
	FVector Line = B - A;
	Line.Z = 0.0;
	Line = Line.GetSafeNormal(1.0, FVector::ForwardVector);
	const FVector Across(-Line.Y, Line.X, 0.0);
	const double Apart = FMath::Clamp(FVector::Dist2D(A, B), 150.0, 1200.0);
	FVector Eye;
	FVector At = Aim;
	float Fov = 40.0f;
	switch (Shot)
	{
	case 0:  // from the side, at their own height
		Eye = Aim + Across * (380.0 + Apart * 0.9) + FVector(0.0, 0.0, 35.0);
		break;
	case 1:  // over one's shoulder
		Eye = A - Line * 210.0 + Across * 75.0 + FVector(0.0, 0.0, 185.0);
		At = B + FVector(0.0, 0.0, 120.0);
		Fov = 48.0f;
		break;
	case 2:  // the long lens from the other side, a little above
		Eye = Aim - Across * 1150.0 + FVector(0.0, 0.0, 260.0);
		Fov = 20.0f;
		break;
	case 3:  // from under the screens, straight down on the sand
		Eye = Middle + FVector(120.0, 0.0, 1050.0);
		Fov = 46.0f;
		break;
	default:  // low on the sand, the stands and their people behind them
		Eye = Aim + (Across * 0.8 + Line * 0.6).GetSafeNormal() * (420.0 + Apart * 0.6) - FVector(0.0, 0.0, 55.0);
		At = Aim + FVector(0.0, 0.0, 60.0);
		Fov = 62.0f;
		break;
	}
	Camera->FOVAngle = Fov;
	Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
	Camera->ShowFlags.SetLighting(true);
	Camera->ShowFlags.SetEyeAdaptation(true);
	Camera->ShowFlags.SetAtmosphere(true);
	Camera->TextureTarget = Pit;
	CameraActor->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	Camera->CaptureScene();
	bPitTaken = true;
	++Stats.PitShots;
}

bool UArenaShowSubsystem::TakePortrait(int32 Side, const ASimPawnActor& Fighter)
{
	const USkeletalMeshComponent* const Mesh = Fighter.GetMakeHumanMesh();
	if (!Camera || !Faces.IsValidIndex(Side) || !Mesh || Mesh->GetBoneIndex(TEXT("head")) == INDEX_NONE)
	{
		return false;  // not on yet: asked again
	}
	const float Size = Fighter.GetBodyScale();
	const FVector Head = Mesh->GetBoneLocation(TEXT("head")) + FVector(0.0, 0.0, -2.0 * Size);
	// A little from the side, each looking in towards the other.
	const FVector Ahead = Fighter.GetActorForwardVector().RotateAngleAxis(Side == 0 ? -24.0 : 24.0, FVector::UpVector);
	const FVector Eye = Head + Ahead * (ArenaShowFaceCm * Size) + FVector(0.0, 0.0, -6.0);
	CameraActor->SetActorLocationAndRotation(Eye, (Head - Eye).Rotation());
	Camera->FOVAngle = ArenaShowFaceFov;
	// Lit by the world such one-off pictures come out nearly black (ColonyHudSubsystem's portraits): unlit.
	Camera->ShowFlags.SetLighting(false);
	Camera->ShowFlags.SetEyeAdaptation(false);
	Camera->ShowFlags.SetAtmosphere(false);
	Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Camera->ShowOnlyActors.Reset();
	Camera->ShowOnlyActors.Add(const_cast<ASimPawnActor*>(&Fighter));
	TArray<AActor*> Attached;
	Fighter.GetAttachedActors(Attached, true, true);
	for (AActor* const Child : Attached)
	{
		Camera->ShowOnlyActors.Add(Child);
	}
	Camera->TextureTarget = Faces[Side];
	Camera->CaptureScene();
	++Stats.Portraits;
	return true;
}

void UArenaShowSubsystem::DrawSheet(const colony::ArenaView& Arena)
{
	const double Start = FPlatformTime::Seconds();
	UCanvas* Canvas = nullptr;
	FVector2D Size = FVector2D::ZeroVector;
	FDrawToRenderTargetContext Context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Sheet, Canvas, Size, Context);
	if (Canvas)
	{
		const FArenaShowPen Whole{*Canvas, FVector2D::ZeroVector};
		Whole.Box(0.0f, 0.0f, ArenaShowRows, ArenaShowRows, ArenaShowInk);
		DrawWide(*Canvas, Arena);
		DrawTall(*Canvas, Arena);
		DrawCard(*Canvas, Arena);
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
	Sheet->UpdateResourceImmediate(false);  // its smaller versions, for screens far off
	++Stats.Sheets;
	Stats.SheetMs = (FPlatformTime::Seconds() - Start) * 1000.0;
}

namespace
{
	FString ArenaShowClock(const colony::ArenaView& Arena)
	{
		return FString::Printf(TEXT("%d:%02d"), Arena.secondsLeft / 60, Arena.secondsLeft % 60);
	}

	FString ArenaShowRound(const colony::ArenaView& Arena)
	{
		switch (static_cast<colony::ArenaPhase>(Arena.phase))
		{
		case colony::ArenaPhase::Rest:
			return TEXT("NEXT BOUT IN");
		case colony::ArenaPhase::Walk:
			return TEXT("COMING OUT");
		case colony::ArenaPhase::Break:
			return FString::Printf(TEXT("END OF ROUND %d"), Arena.round);
		case colony::ArenaPhase::Result:
			return Arena.winner == 2 ? FString(TEXT("A DRAW")) : ArenaShowText(Arena.how);
		default:
			return FString::Printf(TEXT("ROUND %d OF %d"), Arena.round, Arena.rounds);
		}
	}

	FColor ArenaShowLife(float Life)
	{
		return Life > 0.75f ? ArenaShowGreen : Life > 0.55f ? ArenaShowAmber : ArenaShowRed;
	}

	FString ArenaShowLines(const colony::ArenaView& Arena, int32 Most)
	{
		FString Out;
		const int32 Count = static_cast<int32>(Arena.lines.size());
		for (int32 I = Count - 1; I >= FMath::Max(0, Count - Most); --I)
		{
			Out += (Out.IsEmpty() ? TEXT("") : TEXT("  +++  ")) + ArenaShowText(Arena.lines[static_cast<std::size_t>(I)]);
		}
		return Out;
	}
}

void UArenaShowSubsystem::DrawWide(UCanvas& Canvas, const colony::ArenaView& Arena)
{
	const FArenaShowPen Pen{Canvas, ArenaShowWide};
	const float W = 512.0f;
	Pen.Box(0.0f, 0.0f, W, 17.0f, FColor(24, 20, 17));
	Pen.Box(0.0f, 17.0f, W, 1.0f, ArenaShowAmber);
	if (FMath::Fmod(Clock, 1.6f) < 1.1f)
	{
		Pen.Box(4.0f, 4.0f, 27.0f, 10.0f, ArenaShowRed);
		Pen.Say(17.5f, 2.0f, TEXT("LIVE"), 9.0f, ArenaShowPale, 0.5f);
	}
	Pen.Say(36.0f, 2.0f, TEXT("HARBOUR BOWL"), 10.0f, ArenaShowDim);
	Pen.Say(W - 5.0f, 2.0f, FString::Printf(TEXT("BOUT %d"), Arena.bout + 1), 10.0f, ArenaShowAmber, 1.0f);

	// The pit's own camera; on the Low setting the two faces.
	if (bPitTaken)
	{
		Pen.Picture(Pit, 0.0f, 18.0f, 322.0f, 140.0f, FVector2D(0.0, 0.0), FVector2D(1.0, 1.0));
	}
	else
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Pen.Box(161.0f * Side, 18.0f, 161.0f, 140.0f, ArenaShowShade(ArenaShowFaction(Arena.fighters[Side].from), 0.22f));
			if (bFace[Side])
			{
				Pen.Picture(Faces[Side], 161.0f * Side, 18.0f, 161.0f, 140.0f, FVector2D(0.0, 0.05), FVector2D(1.0, 0.92));
			}
		}
	}
	Pen.Box(322.0f, 18.0f, 1.0f, 140.0f, ArenaShowAmber);
	Pen.Box(323.0f, 18.0f, W - 323.0f, 140.0f, FColor(15, 13, 13));
	const float Mid = 418.0f;
	Pen.Say(Mid, 20.0f, ArenaShowRound(Arena), 14.0f, ArenaShowPale, 0.5f, 180.0f);
	for (int32 I = 0; I < Arena.rounds; ++I)
	{
		Pen.Box(Mid - 6.0f * Arena.rounds + 12.0f * I, 40.0f, 10.0f, 3.0f, I < Arena.round ? ArenaShowAmber : FColor(60, 48, 34));
	}
	Pen.Say(Mid, 44.0f, ArenaShowClock(Arena), 34.0f, ArenaShowAmber, 0.5f, 0.0f, true);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::ArenaFighterView& Who = Arena.fighters[Side];
		const float X = Mid + (Side == 0 ? -48.0f : 48.0f);
		Pen.Say(X, 88.0f, FString::FromInt(Who.points), 32.0f, ArenaShowFaction(Who.from), 0.5f, 0.0f, true);
		Pen.Say(X, 134.0f, FString::Printf(TEXT("PAYS %.1f"), Who.odds), 12.0f, ArenaShowPale, 0.5f);
	}
	Pen.Say(Mid, 104.0f, TEXT("PTS"), 10.0f, ArenaShowDim, 0.5f);

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::ArenaFighterView& Who = Arena.fighters[Side];
		const FColor Colour = ArenaShowFaction(Who.from);
		const float X = Side == 0 ? 0.0f : W - 254.0f;
		const bool bWon = Arena.winner == Side;
		Pen.Box(X, 158.0f, 254.0f, 48.0f, ArenaShowShade(Colour, bWon && FMath::Fmod(Clock, 0.8f) < 0.4f ? 0.45f : 0.17f));
		Pen.Box(X, 158.0f, 254.0f, 2.0f, Colour);
		Pen.Say(X + 6.0f, 159.0f, ArenaShowText(Who.name).ToUpper(), 18.0f, ArenaShowPale, 0.0f, 152.0f);
		Pen.Say(X + 6.0f, 180.0f, TEXT("\"") + ArenaShowText(Who.called) + TEXT("\""), 10.0f, Colour, 0.0f, 152.0f);
		Pen.Say(X + 6.0f, 192.0f, FString::Printf(TEXT("%s   %d-%d"), *ArenaShowText(Who.fromLabel).ToUpper(), Who.won, Who.lost), 10.0f, ArenaShowPale, 0.0f, 152.0f);
		Pen.Say(X + 166.0f, 160.0f, TEXT("BODY"), 8.0f, ArenaShowDim);
		Pen.Bar(X + 166.0f, 172.0f, 80.0f, 8.0f, Who.life, ArenaShowLife(Who.life), 16);
		Pen.Say(X + 166.0f, 181.0f, TEXT("BLOOD LOST"), 8.0f, ArenaShowDim);
		Pen.Bar(X + 166.0f, 194.0f, 80.0f, 6.0f, FMath::Clamp(Who.blood * 2.0f, 0.0f, 1.0f), ArenaShowRed, 16);
	}
	Pen.Box(0.0f, 206.0f, W, 14.0f, FColor(30, 10, 8));
	Pen.Say(5.0f, 206.0f, ArenaShowLines(Arena, 4), 10.0f, ArenaShowAmber);
}

void UArenaShowSubsystem::DrawTall(UCanvas& Canvas, const colony::ArenaView& Arena)
{
	const FArenaShowPen Pen{Canvas, ArenaShowTall};
	const float W = 344.0f;
	Pen.Box(0.0f, 0.0f, W, 220.0f, ArenaShowInk);
	Pen.Box(0.0f, 0.0f, W, 26.0f, FColor(24, 20, 17));
	Pen.Say(8.0f, 2.0f, ArenaShowRound(Arena), 18.0f, ArenaShowPale, 0.0f, 250.0f);
	Pen.Say(W - 8.0f, 2.0f, ArenaShowClock(Arena), 18.0f, ArenaShowAmber, 1.0f, 0.0f, true);
	Pen.Box(0.0f, 26.0f, W, 1.5f, ArenaShowAmber);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::ArenaFighterView& Who = Arena.fighters[Side];
		const FColor Colour = ArenaShowFaction(Who.from);
		const float Y = 31.0f + 62.0f * Side;
		Pen.Box(4.0f, Y, W - 8.0f, 58.0f, ArenaShowShade(Colour, 0.15f));
		if (bFace[Side])
		{
			Pen.Picture(Faces[Side], 4.0f, Y, 70.0f, 58.0f, FVector2D(0.0, 0.08), FVector2D(1.0, 0.91));
		}
		Pen.Box(74.0f, Y, 2.0f, 58.0f, Colour);
		Pen.Say(82.0f, Y + 1.0f, ArenaShowText(Who.name).ToUpper(), 20.0f, ArenaShowPale, 0.0f, 176.0f);
		Pen.Say(82.0f, Y + 26.0f, FString::Printf(TEXT("%s  %d-%d"), *ArenaShowText(Who.fromLabel).ToUpper(), Who.won, Who.lost), 11.0f, Colour, 0.0f, 170.0f);
		Pen.Bar(82.0f, Y + 43.0f, 150.0f, 8.0f, Who.life, ArenaShowLife(Who.life), 26);
		Pen.Say(W - 12.0f, Y - 2.0f, FString::FromInt(Who.points), 32.0f, Colour, 1.0f, 0.0f, true);
		Pen.Say(W - 12.0f, Y + 39.0f, FString::Printf(TEXT("PAYS %.1f"), Who.odds), 12.0f, ArenaShowPale, 1.0f);
	}
	Pen.Say(8.0f, 156.0f, TEXT("AFTER THIS"), 11.0f, ArenaShowDim);
	Pen.Say(8.0f, 170.0f, ArenaShowText(Arena.next).ToUpper(), 15.0f, ArenaShowPale, 0.0f, W - 16.0f);
	Pen.Box(0.0f, 204.0f, W, 16.0f, FColor(30, 10, 8));
	Pen.Say(6.0f, 205.0f, ArenaShowLines(Arena, 1), 11.0f, ArenaShowAmber, 0.0f, W - 12.0f);
}

void UArenaShowSubsystem::DrawCard(UCanvas& Canvas, const colony::ArenaView& Arena)
{
	const FArenaShowPen Pen{Canvas, ArenaShowCard};
	const float W = 164.0f;
	Pen.Box(0.0f, 0.0f, W, 220.0f, ArenaShowInk);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const colony::ArenaFighterView& Who = Arena.fighters[Side];
		const FColor Colour = ArenaShowFaction(Who.from);
		const float Y = 108.0f * Side;
		Pen.Box(0.0f, Y, W, 104.0f, ArenaShowShade(Colour, 0.22f));
		if (bFace[Side])
		{
			Pen.Picture(Faces[Side], 0.0f, Y, W, 104.0f, FVector2D(0.0, 0.18), FVector2D(1.0, 0.82));
		}
		Pen.Box(0.0f, Y + 82.0f, W, 24.0f, FColor(12, 11, 12));
		Pen.Box(0.0f, Y + 82.0f, 3.0f, 24.0f, Colour);
		Pen.Say(8.0f, Y + 81.0f, ArenaShowText(Who.name).ToUpper(), 19.0f, ArenaShowPale, 0.0f, W - 12.0f);
	}
}

// ---------------------------------------------------------------- the spectators

void UArenaShowSubsystem::ShowFigure(const UDistrictSubsystem& District, int32 Seat, bool bShow) const
{
	if (!District.GetSeats().IsValidIndex(Seat))
	{
		return;
	}
	const FDistrictSeat& Place = District.GetSeats()[Seat];
	if (UInstancedStaticMeshComponent* const Figures = Place.Fans.Get())
	{
		FTransform Where = Place.Local;
		if (!bShow)
		{
			Where.SetScale3D(FVector(0.001));  // taking the instance out would renumber the others
		}
		Figures->UpdateInstanceTransform(Place.Index, Where, false, true, true);
	}
}

void UArenaShowSubsystem::DropFans()
{
	for (const FFan& Fan : Fans)
	{
		if (ASimPawnActor* const Pawn = Fan.Pawn.Get())
		{
			Pawn->Destroy();
		}
	}
	Fans.Reset();
	Stats.NearFans = 0;
}

void UArenaShowSubsystem::PrepareFan(FFan& Fan, USimPawnSubsystem& Pawns)
{
	ASimPawnActor* const Pawn = Fan.Pawn.Get();
	if (!Pawn)
	{
		return;
	}
	const FArenaShowFigure& Who = ArenaShowFigures[Fan.Figure];
	const FColor Skin = Who.Skin.ToFColor(true);
	const FString Look = FString::Printf(TEXT("seed=%d;female=%d;skinR=%.3f;skinG=%.3f;skinB=%.3f;"), 7100 + Fan.Figure * 13, Who.bFemale ? 1 : 0, Skin.R / 255.0f, Skin.G / 255.0f, Skin.B / 255.0f);
	if (!Fan.bLooks)
	{
		Fan.bLooks = true;
		CreatorPeople::FLook Made;
		CreatorPeople::Decode(Look, Made);
		FSimPawnLooks Base;
		Base.bFemale = Who.bFemale;
		Pawn->ApplyLooks(Pawns, CreatorPeople::LooksFor(Made, Base));
	}
	Pawn->ApplyCreatorLook(Look);
	if (!Fan.bDressed && Pawn->GetMakeHumanMesh())
	{
		Fan.bDressed = true;
		const FString Body = Pawn->GetLooks().MakeHuman;
		FSimPawnApparel Clothes;
		const auto Wear = [&](uint32 Item, uint32 Def, const TCHAR* Cut, const FLinearColor& Colour) -> FSimWornPiece*
		{
			if (!Pawns.GetGarmentMesh(Body, Cut))
			{
				return nullptr;
			}
			FSimWornPiece& Piece = Clothes.Pieces.AddDefaulted_GetRef();
			Piece.Item = Item;
			Piece.Def = Def;
			Piece.Cuts.Add(Cut);
			Piece.bHasTint = true;
			Piece.Tint = Colour;
			return &Piece;
		};
		if (FSimWornPiece* const Bottom = Wear(ArenaShowBottomItem, 1, Who.Bottom, Who.BottomColour))
		{
			Bottom->bCoversCrotch = true;
			Bottom->bLegwear = true;
		}
		if (FSimWornPiece* const Top = Wear(ArenaShowTopItem, 2, Who.Top, Who.TopColour))
		{
			Top->PuffWaist = 1.5f;
			Top->bTuckIn = FCString::Strcmp(Who.Top, TEXT("ShirtUntucked")) != 0;
		}
		Pawn->ApplyApparel(Pawns, Clothes, 0x4152454E41000000ULL + static_cast<uint64>(Fan.Figure));
		// The figure's own dyes, or everyone would change clothes at nine metres.
		const TArray<TObjectPtr<UMeshComponent>>& Worn = Pawn->GetWornMeshes();
		const TArray<uint32>& Items = Pawn->GetWornMeshItems();
		for (int32 I = 0; I < Worn.Num(); ++I)
		{
			if (UMeshComponent* const Mesh = Worn[I])
			{
				const FLinearColor& Dye = Items.IsValidIndex(I) && Items[I] == ArenaShowTopItem ? Who.TopColour : Who.BottomColour;
				Mesh->SetCustomPrimitiveDataVector3(MakeHumanGarmentTintIndex, FVector(Dye.R, Dye.G, Dye.B));
				Mesh->SetCustomPrimitiveDataFloat(MakeHumanGarmentTintAmountIndex, 1.0f);
			}
		}
	}
}

void UArenaShowSubsystem::UpdateFans(const UDistrictSubsystem& District, const FVector& Eye, int32 Quality)
{
	USimPawnSubsystem* const Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
	if (!Pawns || !Pawns->AreAssetsLoaded())
	{
		return;
	}
	const TArray<FDistrictSeat>& Seats = District.GetSeats();
	SinceFans += GetWorld()->GetDeltaSeconds();
	if (SinceFans >= 0.25f)
	{
		SinceFans = 0.0f;
		// Those left behind give their seat back to the cheap figure.
		for (FFan& Fan : Fans)
		{
			if (Fan.Seat >= 0 && FVector::DistSquared(Seats[Fan.Seat].At, Eye) > FMath::Square(ArenaShowKeepCm))
			{
				if (Fan.bHidesFigure)
				{
					ShowFigure(District, Fan.Seat, true);
				}
				Fan.Seat = -1;
				Fan.bHidesFigure = false;
				if (ASimPawnActor* const Pawn = Fan.Pawn.Get())
				{
					Pawn->SetActorHiddenInGame(true);
				}
			}
		}
		// The nearest seat without a pawn, one at a time: making a person takes a few milliseconds.
		int32 Wanted = -1;
		double Best = FMath::Square(ArenaShowNearCm);
		for (int32 I = 0; I < Seats.Num(); ++I)
		{
			const double Far = FVector::DistSquared(Seats[I].At, Eye);
			if (Far < Best && !Fans.ContainsByPredicate([I](const FFan& Fan) { return Fan.Seat == I; }))
			{
				Best = Far;
				Wanted = I;
			}
		}
		if (Wanted >= 0 && Seats[Wanted].Figure < ArenaShowFigureCount)
		{
			const FDistrictSeat& Seat = Seats[Wanted];
			FFan* Free = Fans.FindByPredicate([&Seat](const FFan& Fan) { return Fan.Seat < 0 && Fan.Figure == Seat.Figure && Fan.Pawn.IsValid(); });
			if (!Free && Fans.Num() >= ArenaShowFanBudget[Quality])
			{
				// Full: one who waits and is somebody else makes room.
				const int32 Out = Fans.IndexOfByPredicate([](const FFan& Fan) { return Fan.Seat < 0; });
				if (Out != INDEX_NONE)
				{
					if (ASimPawnActor* const Pawn = Fans[Out].Pawn.Get())
					{
						Pawn->Destroy();
					}
					Fans.RemoveAtSwap(Out);
				}
			}
			if (!Free && Fans.Num() < ArenaShowFanBudget[Quality])
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Params.ObjectFlags |= RF_Transient;
				if (ASimPawnActor* const Pawn = GetWorld()->SpawnActor<ASimPawnActor>(Seat.At, FRotator(0.0, Seat.Yaw, 0.0), Params))
				{
					Pawn->Setup(*Pawns, colony::kNoEntity, 400.0f, false);
					Pawn->SetActorEnableCollision(false);
					Free = &Fans.AddDefaulted_GetRef();
					Free->Pawn = Pawn;
					Free->Figure = Seat.Figure;
				}
			}
			if (Free)
			{
				Free->Seat = Wanted;
				Free->bSeated = false;
				Free->bNew = true;
				Free->SeatedFor = 0.0f;
				Free->Shift = FVector::ZeroVector;
			}
		}
		// The nearest few in full, the others on a slower clock.
		Fans.Sort([&](const FFan& A, const FFan& B)
		{
			const double FarA = A.Seat >= 0 ? FVector::DistSquared(Seats[A.Seat].At, Eye) : UE_DOUBLE_BIG_NUMBER;
			const double FarB = B.Seat >= 0 ? FVector::DistSquared(Seats[B.Seat].At, Eye) : UE_DOUBLE_BIG_NUMBER;
			return FarA < FarB;
		});
	}
	Stats.NearFans = 0;
	for (int32 I = 0; I < Fans.Num(); ++I)
	{
		FFan& Fan = Fans[I];
		ASimPawnActor* const Pawn = Fan.Pawn.Get();
		if (!Pawn || Fan.Seat < 0)
		{
			continue;
		}
		const FDistrictSeat& Seat = Seats[Fan.Seat];
		const bool bFull = I < ArenaShowFansFull;
		Pawn->SetDetail(bFull ? ESimPawnDetail::Full : ESimPawnDetail::Simple, bFull ? 0.0f : 1.0f / 20.0f);
		const FVector Spot = Seat.At + Fan.Shift;
		Pawn->SetActorLocationAndRotation(Spot, FRotator(0.0, Seat.Yaw, 0.0));
		PrepareFan(Fan, *Pawns);
		Pawn->SyncGarmentMorphs();
		Pawn->UpdateGarmentBends();
		if (USimPawnAnimInstance* const Anim = Pawn->GetAnim())
		{
			FSimPawnAnimInputs& In = Anim->Inputs;
			In.Location = Spot;
			In.Yaw = Seat.Yaw;
			In.Velocity = FVector::ZeroVector;
			In.CruiseSpeed = 400.0f;
			In.Detail = bFull ? ESimPawnDetail::Full : ESimPawnDetail::Simple;
			In.bTeleported = Fan.bNew;
			In.bHoldFacing = true;
			In.bStandTwist = false;
			In.bTurnFeet = false;
			In.bLegsFromClip = true;  // the seat holds them, not the feet
			In.bHitLayer = false;
			In.Route.Reset();
			Fan.bNew = false;
		}
		if (!Fan.bSeated && Fan.bDressed)
		{
			Fan.bSeated = ArenaShowSit(*Pawn, bCheering ? TEXT("CheeringWhileSitting") : ArenaShowFigures[Fan.Figure].Clip);
		}
		// The swap: only once the pawn sits there dressed, so that the seat is never empty and nobody stands in it. A body moves only
		// while it is drawn, so the two are there together for the half second until its hips are measured.
		const bool bReady = Fan.bSeated && Fan.bDressed;
		Pawn->SetActorHiddenInGame(!bReady);
		if (bReady && !Fan.bHidesFigure)
		{
			Fan.SeatedFor += GetWorld()->GetDeltaSeconds();
			const USkeletalMeshComponent* const Mesh = Pawn->GetMakeHumanMesh();
			if (Fan.SeatedFor > 0.5f && Mesh && Mesh->WasRecentlyRendered(0.2f))
			{
				Fan.Shift = Seat.At - Mesh->GetBoneLocation(TEXT("pelvis"));
				Fan.Shift.Z = 0.0;
				Fan.bHidesFigure = true;
				ShowFigure(District, Fan.Seat, false);
			}
		}
		Stats.NearFans += bReady ? 1 : 0;
	}
}
