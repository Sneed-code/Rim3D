#include "InventoryPanelSubsystem.h"
#include "FrameCost.h"
#include "KeyBindings.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"

#include <imgui.h>

#include "ColonyHudStyle.h"
#include "ItemTooltip.h"

#include "BuildingSubsystem.h"
#include "CharacterProfileSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "GunRangeSubsystem.h"
#include "WeaponDrawSubsystem.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	TAutoConsoleVariable<int32> GInventoryShowUi(
		TEXT("Inventory.UI"), 1, TEXT("1 lets I open a pawn's inventory window, 0 hides it."), ECVF_Default);

	FAutoConsoleCommandWithWorld GInventoryOpenCommand(
		TEXT("Inventory.Open"), TEXT("Opens or closes the inventory window of the steered or selected pawn."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UInventoryPanelSubsystem* Panel = World ? World->GetSubsystem<UInventoryPanelSubsystem>() : nullptr)
			{
				Panel->SetOpen(!Panel->IsOpen());
			}
		}));

	TAutoConsoleVariable<int32> GInventoryIcons(
		TEXT("Inventory.Icons"), 1, TEXT("1: bag and outfit boxes show a picture of each thing (its model); 0: its name."), ECVF_Default);

	/** Where the item pictures are taken: far under the map, away from the build menu's own stage. */
	const FVector InvIconStageAt(0.0, 0.0, -420000.0);
	// The studio lights' strength. At full strength (2400 and 900 candelas) every picture came out a flat white shape
	// (2026-12-03): with eye adaptation off the capture keeps a fixed exposure and the lights blew it out.
	TAutoConsoleVariable<float> GInventoryIconLight(
		TEXT("Inventory.IconLight"), 0.06f, TEXT("Strength of the item picture studio's lights (1 = 2400 and 900 candelas); read when the studio is made."), ECVF_Default);
	TAutoConsoleVariable<float> GInventoryIconExposure(
		TEXT("Inventory.IconExposure"), 0.0f, TEXT("Exposure bias (stops) of the item picture studio's own fixed exposure; read when the studio is made."), ECVF_Default);
	constexpr int32 InvIconPixels = 128;
	constexpr int32 InvGridSide = 10;

	const ImVec4 InvGrey(0.7f, 0.7f, 0.7f, 1.0f);
	const ImVec4 InvGood(0.55f, 0.85f, 0.55f, 1.0f);
	const ImVec4 InvWarm(0.95f, 0.65f, 0.30f, 1.0f);
	const ImVec4 InvBad(0.95f, 0.45f, 0.35f, 1.0f);

	/** Within this many metres a lying item shows under Nearby (the sim's reach for Take is 2 m). */
	constexpr float InvReachMetres = 2.0f;

	void InvText(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		ImGui::TextUnformatted(Utf8.Get(), Utf8.Get() + Utf8.Length());
	}

	void InvTextColored(const ImVec4& Color, const FString& Text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		InvText(Text);
		ImGui::PopStyleColor();
	}

	FString InvLabel(const colony::Sim& Sim, colony::DefId Def)
	{
		if (!Def.valid())
		{
			return FString(TEXT("nothing"));
		}
		FString Out = UTF8_TO_TCHAR(Sim.defs().get(Def).label().c_str());
		if (Out.Len() > 0)
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	bool InvHas(const std::vector<std::string>& List, const char* Name)
	{
		return std::find(List.begin(), List.end(), Name) != List.end();
	}

	/** The body slot a piece of apparel shows under, from its body part groups and layers (RimWorld's names). */
	const TCHAR* InvSlotOf(const colony::Sim& Sim, colony::DefId Def)
	{
		const colony::ApparelStats& Stats = Sim.apparel().stats();
		const std::vector<std::string>& Groups = Stats.groups(Def);
		const std::vector<std::string>& Layers = Stats.layers(Def);
		if (InvHas(Layers, "Belt") || InvHas(Groups, "Neck") || InvHas(Groups, "Waist"))
		{
			return TEXT("Accessories");
		}
		if (InvHas(Groups, "FullHead") || InvHas(Groups, "UpperHead") || InvHas(Groups, "Eyes") || InvHas(Layers, "Overhead"))
		{
			return TEXT("Head");
		}
		if (InvHas(Groups, "Torso") || InvHas(Groups, "Shoulders") || InvHas(Groups, "Arms"))
		{
			return TEXT("Torso");
		}
		if (InvHas(Groups, "Legs"))
		{
			return TEXT("Legs");
		}
		if (InvHas(Groups, "Feet"))
		{
			return TEXT("Feet");
		}
		if (InvHas(Groups, "Hands"))
		{
			return TEXT("Hands");
		}
		return TEXT("Accessories");
	}
}

const TCHAR* UInventoryPanelSubsystem::SlotOf(const colony::Sim& Sim, colony::DefId Def)
{
	return InvSlotOf(Sim, Def);
}

// ---- Setup -------------------------------------------------------------------------------------

bool UInventoryPanelSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UInventoryPanelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UInventoryPanelSubsystem, STATGROUP_Tickables);
}

USimSubsystem* UInventoryPanelSubsystem::GetBridge() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<USimSubsystem>() : nullptr;
}

colony::Entity UInventoryPanelSubsystem::GetShownPawn() const
{
	UWorld* World = GetWorld();
	const USimSubsystem* Bridge = GetBridge();
	if (!World || !Bridge || !Bridge->GetSim())
	{
		return colony::kNoEntity;
	}
	const UProtagonistSubsystem* Protagonist = World->GetSubsystem<UProtagonistSubsystem>();
	if (Protagonist && Protagonist->IsDirectMode() && Protagonist->GetControlled() != colony::kNoEntity)
	{
		return Protagonist->GetControlled();
	}
	const UOverseerSubsystem* Overseer = World->GetSubsystem<UOverseerSubsystem>();
	if (Overseer && Overseer->IsOverseerActive() && Overseer->GetSelection().Kind == ESimPickKind::Thing)
	{
		const colony::ThingView* View = Bridge->GetCurrentSnapshot().find(Overseer->GetSelection().Thing);
		if (View && View->category == colony::ThingCategory::Pawn && !View->dead)
		{
			return View->id;
		}
	}
	return colony::kNoEntity;
}

void UInventoryPanelSubsystem::Submit(colony::Command Command)
{
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge)
	{
		return;
	}
	Bridge->Submit(std::move(Command));
	++Stats.CommandsSent;
	// Commands are applied by the next step; while the game is paused, one step makes the change show at once.
	if (Bridge->GetSpeed() == 0)
	{
		Bridge->StepOnce();
	}
}

bool UInventoryPanelSubsystem::Take(colony::Entity Item, int32 Count)
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, "Take", Item, Count});
	return true;
}

bool UInventoryPanelSubsystem::Drop(colony::Entity Item, int32 Count)
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, "Drop", Item, Count});
	return true;
}

bool UInventoryPanelSubsystem::DropAll()
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, "DropAll", colony::kNoEntity, 0});
	return true;
}

bool UInventoryPanelSubsystem::Wear(colony::Entity Item)
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, "Wear", Item, 0});
	return true;
}

bool UInventoryPanelSubsystem::Stow(colony::Entity Item)
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, "Stow", Item, 0});
	return true;
}

bool UInventoryPanelSubsystem::OffHand(colony::Entity Item)
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, Item == colony::kNoEntity ? "OffHandClear" : "OffHand", Item, 0});
	return true;
}

bool UInventoryPanelSubsystem::TakeOff(colony::Entity Item)
{
	const colony::Entity Pawn = GetShownPawn();
	if (Pawn == colony::kNoEntity)
	{
		return false;
	}
	Submit(colony::InventoryCommand{Pawn, "TakeOff", Item, 0});
	return true;
}

// ---- Item pictures -----------------------------------------------------------------------------

UTexture* UInventoryPanelSubsystem::GetItemIcon(colony::DefId Def)
{
	if (!Def.valid() || GInventoryIcons.GetValueOnGameThread() == 0)
	{
		return nullptr;
	}
	const int32 Key = static_cast<int32>(Def.value);
	if (IconsReady.Contains(Key))
	{
		const TObjectPtr<UTextureRenderTarget2D>* Found = ItemIcons.Find(Key);
		return Found ? Found->Get() : nullptr;
	}
	if (!NoIcon.Contains(Key))
	{
		WantedIcons.AddUnique(Key);
	}
	return nullptr;
}

void UInventoryPanelSubsystem::UpdateIcons()
{
	UWorld* World = GetWorld();
	if (WantedIcons.IsEmpty() || !World)
	{
		return;
	}
	const int32 Key = WantedIcons[0];
	WantedIcons.RemoveAt(0);
	colony::DefId Def;
	Def.value = static_cast<uint32>(Key);
	UStaticMesh* Mesh = nullptr;
	TArray<UStaticMesh*> PartMeshes;
	bool bWeaponArt = false;
	// A weapon with a real model is photographed as that model (sneed 2026-12-13: "weapons all lack them, make sure icons
	// match"): a gun's body and its moving parts as guns.json puts them together, or a melee weapon's model. The item look
	// below is only the def's placeholder shapes for weapons.
	const USimSubsystem* IconBridge = World->GetSubsystem<USimSubsystem>();
	if (UGunRangeSubsystem* Range = World->GetSubsystem<UGunRangeSubsystem>(); Range && IconBridge && IconBridge->GetDefs())
	{
		const FString DefName = UTF8_TO_TCHAR(IconBridge->GetDefs()->get(Def).defName().c_str());
		if (const FGunRangeGun* Art = Range->FindGunByDef(DefName); Art && !Art->Parts.IsEmpty())
		{
			Mesh = Range->FindMesh(Art->ArtName, Art->Parts[0].Match);
			for (int32 Index = 1; Mesh && Index < Art->Parts.Num(); ++Index)
			{
				if (UStaticMesh* Part = Range->FindMesh(Art->ArtName, Art->Parts[Index].Match))
				{
					PartMeshes.Add(Part);
				}
			}
		}
		if (!Mesh)
		{
			Mesh = Range->FindMeleeMesh(DefName);
		}
		bWeaponArt = Mesh != nullptr;
	}
	if (!Mesh && IconBridge && IconBridge->GetDefs() && IconBridge->GetDefs()->get(Def).kind() == "QuestItems")
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(IconBridge->GetDefs()->get(Def).text("mesh").c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Mesh)
	{
		if (UBuildingSubsystem* Buildings = World->GetSubsystem<UBuildingSubsystem>())
		{
			Mesh = Buildings->GetItemMesh(Def);
		}
	}
	if (!Mesh)
	{
		if (UWeaponDrawSubsystem* Weapons = World->GetSubsystem<UWeaponDrawSubsystem>())
		{
			Mesh = Weapons->GetWeaponMesh(Def);
		}
	}
	if (!Mesh)
	{
		// The meshes may not be made yet: ask again a few times, then show the name.
		if (++IconTries.FindOrAdd(Key) > 30)
		{
			NoIcon.Add(Key);
		}
		return;
	}
	if (!IconStage)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		IconStage = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(InvIconStageAt), Params);
		if (!IconStage)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(IconStage);
		IconStage->SetRootComponent(Root);
		Root->RegisterComponent();
		IconStage->SetActorLocation(InvIconStageAt);
		IconMesh = NewObject<UStaticMeshComponent>(IconStage);
		IconMesh->SetupAttachment(Root);
		IconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		IconMesh->SetCastShadow(false);
		// Lit by the studio's lights alone (lighting channel 2): on the title screen the level's own lights reached it too
		// and blew every picture out white (2026-12-03).
		IconMesh->SetLightingChannels(false, false, true);
		IconMesh->RegisterComponent();
		// Its own studio light (a key from above front and a softer fill from the other side), so a picture looks the same
		// at noon and at midnight; far under the map nothing else is lit by it.
		const auto AddLight = [&](const FVector& Offset, float Intensity)
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(IconStage);
			Light->SetupAttachment(Root);
			Light->SetRelativeLocation(Offset);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(Intensity);
			Light->SetAttenuationRadius(2500.0f);
			Light->SetCastShadows(false);
			Light->LightingChannels.bChannel0 = false;
			Light->LightingChannels.bChannel2 = true;
			Light->RegisterComponent();
		};
		const float LightScale = FMath::Max(0.001f, GInventoryIconLight.GetValueOnGameThread());
		AddLight(FVector(-300.0, -260.0, 380.0), 2400.0f * LightScale);
		AddLight(FVector(260.0, 300.0, 120.0), 900.0f * LightScale);
		IconCapture = NewObject<USceneCaptureComponent2D>(IconStage);
		IconCapture->SetupAttachment(Root);
		IconCapture->RegisterComponent();
		IconCapture->bCaptureEveryFrame = false;
		IconCapture->bCaptureOnMovement = false;
		IconCapture->FOVAngle = 30.0f;
		IconCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		IconCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		IconCapture->ShowFlags.SetAtmosphere(false);
		IconCapture->ShowFlags.SetFog(false);
		IconCapture->ShowFlags.SetMotionBlur(false);
		IconCapture->ShowFlags.SetEyeAdaptation(false);
		IconCapture->ShowFlags.SetBloom(false);
		IconCapture->ShowOnlyComponents.Add(IconMesh);
		// Its own fixed exposure, whatever the level's post process volume says (the title's dark ship lounge brightens
		// everything by about a stop, and its pictures came out white).
		IconCapture->PostProcessBlendWeight = 1.0f;
		IconCapture->PostProcessSettings.bOverride_AutoExposureMethod = true;
		IconCapture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		IconCapture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		IconCapture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		IconCapture->PostProcessSettings.bOverride_AutoExposureBias = true;
		IconCapture->PostProcessSettings.AutoExposureBias = GInventoryIconExposure.GetValueOnGameThread();
		IconCapture->PostProcessSettings.bOverride_LocalExposureHighlightContrastScale = true;
		IconCapture->PostProcessSettings.LocalExposureHighlightContrastScale = 1.0f;
		IconCapture->PostProcessSettings.bOverride_LocalExposureShadowContrastScale = true;
		IconCapture->PostProcessSettings.LocalExposureShadowContrastScale = 1.0f;
	}
	IconMesh->SetStaticMesh(Mesh);
	IconMesh->SetWorldLocation(InvIconStageAt);
	// A gun's other parts (slide, magazine, bolt, string) ride on its body in the gun's own frame, as when held.
	while (IconParts.Num() < PartMeshes.Num())
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(IconStage);
		Part->SetupAttachment(IconMesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetLightingChannels(false, false, true);
		Part->RegisterComponent();
		IconCapture->ShowOnlyComponents.Add(Part);
		IconParts.Add(Part);
	}
	FBoxSphereBounds Bounds = IconMesh->CalcBounds(IconMesh->GetComponentTransform());
	for (int32 Index = 0; Index < IconParts.Num(); ++Index)
	{
		UStaticMeshComponent* Part = IconParts[Index];
		const bool bUsed = Index < PartMeshes.Num();
		Part->SetStaticMesh(bUsed ? PartMeshes[Index] : nullptr);
		Part->SetRelativeTransform(FTransform::Identity);
		Part->SetVisibility(bUsed);
		if (bUsed)
		{
			Bounds = Bounds + Part->CalcBounds(Part->GetComponentTransform());
		}
	}
	// From the front left, above at about 35 degrees, close enough that the thing fills the box.
	const float Radius = FMath::Max(2.0f, static_cast<float>(Bounds.SphereRadius));
	const float Distance = Radius / FMath::Tan(FMath::DegreesToRadians(IconCapture->FOVAngle * 0.5f)) * 0.95f;
	// A weapon from its side, a little from above, so a long gun or blade reads end to end.
	const FVector Look = (bWeaponArt ? FVector(0.18, 1.0, -0.38) : FVector(1.0, 0.8, -0.85)).GetSafeNormal();
	const FVector Eye = Bounds.Origin - Look * Distance;
	IconCapture->SetWorldLocationAndRotation(Eye, Look.Rotation());
	TObjectPtr<UTextureRenderTarget2D>& Target = ItemIcons.FindOrAdd(Key);
	if (!Target)
	{
		Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8;
		const ImVec4 Back = ColonyHud::FieldBg();
		Target->ClearColor = FLinearColor(Back.x, Back.y, Back.z, 1.0f);
		Target->InitAutoFormat(InvIconPixels, InvIconPixels);
		Target->UpdateResourceImmediate(true);
	}
	IconCapture->TextureTarget = Target;
	IconCapture->CaptureScene();
	IconsReady.Add(Key);
	++Stats.IconsMade;
}

bool UInventoryPanelSubsystem::TakesEscape() const
{
	// The main character's profile is the big form of this window: whoever asks about Esc asks for both.
	const UCharacterProfileSubsystem* Profile = GetWorld() ? GetWorld()->GetSubsystem<UCharacterProfileSubsystem>() : nullptr;
	return (bOpen && bCursorTaken) || EscFrame == GFrameCounter || (Profile && Profile->TakesEscape());
}

// ---- The mouse ---------------------------------------------------------------------------------

void UInventoryPanelSubsystem::UpdateCursor(bool bWant)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	UProtagonistSubsystem* Protagonist = World ? World->GetSubsystem<UProtagonistSubsystem>() : nullptr;
	const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr;
	// Only over the walking view, and never while the build screen or the main menu has the mouse (they set it themselves).
	const bool bWalking = Protagonist && Protagonist->IsDirectMode() && !Protagonist->IsBuildUiOpen() && !(Hud && Hud->IsMainMenuOpen());
	if (!PC)
	{
		bCursorTaken = false;
		return;
	}
	if (bWant && bWalking)
	{
		++Stats.CursorFrames;
		if (!bCursorTaken || !PC->bShowMouseCursor)
		{
			const bool bFirst = !bCursorTaken;
			bCursorTaken = true;
			Rim3DKeys::SetGameKeysBlocked(true);
			PC->bShowMouseCursor = true;
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
			if (bFirst)
			{
				int32 ViewWide = 0;
				int32 ViewHigh = 0;
				PC->GetViewportSize(ViewWide, ViewHigh);
				if (ViewWide > 0 && ViewHigh > 0)
				{
					PC->SetMouseLocation(ViewWide / 2, ViewHigh / 2);
				}
			}
		}
		return;
	}
	if (bCursorTaken)
	{
		bCursorTaken = false;
		if (!(Protagonist && Protagonist->IsBuildUiOpen()))
		{
			Rim3DKeys::SetGameKeysBlocked(false);  // (the build screen keeps them blocked for itself)
		}
		if (bWalking)
		{
			PC->bShowMouseCursor = false;
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

// ---- The tick and the window -------------------------------------------------------------------

void UInventoryPanelSubsystem::Tick(float DeltaTime)
{
	RIM_FRAME_PART("inventory panel");
	Super::Tick(DeltaTime);
	USimSubsystem* Bridge = GetBridge();
	if (!Bridge || !Bridge->GetSim() || GInventoryShowUi.GetValueOnGameThread() == 0)
	{
		bOpen = false;
		UpdateCursor(false);
		return;
	}
	// Pictures are made whoever asked for them (this window, the overseer's Inventory tab, the new colony's cargo pack).
	UpdateIcons();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (Rim3DKeys::WasPressed(PC, ERim3DAction::Inventory))
		{
			// Your own character's things are on its full-screen profile (sneed 2026-12-22); this window is for everyone else's.
			UCharacterProfileSubsystem* Profile = GetWorld()->GetSubsystem<UCharacterProfileSubsystem>();
			const colony::Entity Whose = GetShownPawn();
			if (Profile && Profile->IsOpen())
			{
				Profile->SetOpen(false);
			}
			else if (Profile && !bOpen && Whose != colony::kNoEntity && Whose == Profile->GetCharacter())
			{
				Profile->OpenPage(ECharacterPage::Gear);
			}
			else
			{
				bOpen = !bOpen;
			}
		}
		else if (bOpen && PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			bOpen = false;
			EscFrame = GFrameCounter;  // this Esc closed the window: it does not also bring up the menu
		}
	}
	const colony::Entity Pawn = bOpen ? GetShownPawn() : colony::kNoEntity;
	UpdateCursor(bOpen && Pawn != colony::kNoEntity);
	if (!bOpen || Pawn == colony::kNoEntity)
	{
		return;  // stays open, and shows again once a pawn is steered or selected
	}
	DrawWindow(*Bridge, Pawn);
}

void UInventoryPanelSubsystem::DrawWindow(USimSubsystem& Bridge, colony::Entity Pawn)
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

	const colony::Sim& Sim = *Bridge.GetSim();
	const colony::Snapshot& Snap = Bridge.GetCurrentSnapshot();
	const colony::ThingView* View = Snap.find(Pawn);
	if (!View)
	{
		return;
	}
	UWorld* World = GetWorld();
	const ImGuiIO& Io = ImGui::GetIO();
	const bool bShift = Io.KeyShift;
	const bool bCtrl = Io.KeyCtrl;

	// A fixed place that covers nothing else (docs/design/ui-layout.md): centred, its top under the clock box at the top
	// middle, its bottom above the bottom bar's line. The bag's boxes are sized to fit that height.
	const float ClockBottom = Viewport->Pos.y + 12.0f * Scale + 2.0f * ImGui::GetTextLineHeightWithSpacing() + 2.0f * ImGui::GetStyle().WindowPadding.y;
	const float Top = ClockBottom + 10.0f * Scale;
	const float Bottom = ColonyHud::AboveBar(Viewport, Scale);
	const float Line = ImGui::GetTextLineHeightWithSpacing();
	const float Gap = 4.0f * Scale;
	// Room for the title, the load bar, a heading and the hint under the grid.
	const float GridRoom = (Bottom - Top) - 6.0f * Line - 4.0f * ImGui::GetStyle().WindowPadding.y;
	const float Cell = FMath::Clamp((GridRoom - Gap * (InvGridSide - 1)) / InvGridSide, 34.0f * Scale, 64.0f * Scale);
	const float GridWide = Cell * InvGridSide + Gap * (InvGridSide - 1);
	const float DollWide = 4.0f * Cell + 6.0f * Gap;
	const float Width = DollWide + GridWide + 3.0f * ImGui::GetStyle().WindowPadding.x + 16.0f * Scale;
	ImGui::SetNextWindowPos(ImVec2(Viewport->Pos.x + Viewport->Size.x * 0.5f, Top), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, FMath::Max(200.0f * Scale, Bottom - Top)));
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar;
	if (!ImGui::Begin("##InventoryWindow", nullptr, Flags))
	{
		ImGui::End();
		return;
	}
	++Stats.WindowFrames;
	Stats.WornRows = 0;
	Stats.WeaponRows = 0;
	Stats.BagCells = 0;
	Stats.QuestItems = 0;

	// Title: whose inventory, and Close.
	FString Name = InvLabel(Sim, View->def);
	if (const colony::Colonist* Colonist = Sim.colonistOf(Pawn))
	{
		Name = UTF8_TO_TCHAR((Colonist->nickName.empty() ? Colonist->firstName : Colonist->nickName).c_str());
	}
	InvText(FString::Printf(TEXT("Inventory: %s"), *Name));
	ImGui::SameLine(Width - 110.0f * Scale);
	if (ImGui::SmallButton("Close (I / Esc)"))
	{
		bOpen = false;
		ImGui::End();
		return;
	}

	// The load bar.
	const float Capacity = FMath::Max(View->capacityKg, 0.001f);
	const float Share = View->loadKg / Capacity;
	const ImVec4 BarColor = Share > 1.0f ? InvBad : (Share > 0.2f ? InvWarm : InvGood);
	ImGui::PushStyleColor(ImGuiCol_PlotHistogram, BarColor);
	FString LoadLine = FString::Printf(TEXT("%.1f of %.0f kg"), View->loadKg, View->capacityKg);
	if (Share > 1.0f)
	{
		LoadLine += TEXT("  -  overloaded: walking much slower");
	}
	else if (Share > 0.2f)
	{
		LoadLine += FString::Printf(TEXT("  -  walking at %d%% speed"), FMath::RoundToInt(100.0f * (1.0f - 0.25f * (Share - 0.2f) / 0.8f)));
	}
	const FTCHARToUTF8 LoadText(*LoadLine);
	ImGui::ProgressBar(FMath::Clamp(Share, 0.0f, 1.0f), ImVec2(-1.0f, 0.0f), LoadText.Get());
	ImGui::PopStyleColor();

	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const ImU32 BoxBg = ImGui::GetColorU32(ColonyHud::FieldBg());
	const ImU32 BoxEdge = ImGui::GetColorU32(ColonyHud::ButtonBorder());
	const ImU32 BoxHot = ImGui::GetColorU32(ColonyHud::Accent());
	const ImU32 TextDim = ImGui::GetColorU32(ColonyHud::TextFaint());

	// One box: the thing's picture (or its name), a count in the corner, a condition bar along the bottom. Returns the
	// box's state: hovered, clicked left or right.
	struct FBoxClick
	{
		bool bHovered = false;
		bool bLeft = false;
		bool bRight = false;
	};
	const auto Box = [&](const char* Id, colony::DefId Def, int32 Count, float Condition, float Size, const TCHAR* EmptyLabel, int32 Quality = -1, int32 ShowFrom = 2) -> FBoxClick
	{
		FBoxClick Out;
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const ImVec2 Max(Min.x + Size, Min.y + Size);
		ImGui::InvisibleButton(Id, ImVec2(Size, Size), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		Out.bHovered = ImGui::IsItemHovered();
		Out.bLeft = ImGui::IsItemClicked(ImGuiMouseButton_Left);
		Out.bRight = ImGui::IsItemClicked(ImGuiMouseButton_Right);
		const float Round = 3.0f * Scale;
		Draw->AddRectFilled(Min, Max, BoxBg, Round);
		if (Def.valid())
		{
			if (UTexture* Icon = GetItemIcon(Def))
			{
				const float Pad = 2.0f * Scale;
				Draw->AddImage(ImTextureRef(Icon), ImVec2(Min.x + Pad, Min.y + Pad), ImVec2(Max.x - Pad, Max.y - Pad));
			}
			else
			{
				// No picture (yet): its name, wrapped in the box.
				const FTCHARToUTF8 Short(*InvLabel(Sim, Def).Left(14));
				ImGui::PushClipRect(Min, Max, true);
				Draw->AddText(nullptr, 0.0f, ImVec2(Min.x + 3.0f * Scale, Min.y + 2.0f * Scale), ImGui::GetColorU32(ColonyHud::TextMain()), Short.Get(), nullptr, Size - 6.0f * Scale);
				ImGui::PopClipRect();
			}
			if (Count >= ShowFrom)
			{
				const FTCHARToUTF8 N(*FString::Printf(TEXT("%d"), Count));
				const ImVec2 TextSize = ImGui::CalcTextSize(N.Get());
				const ImVec2 At(Max.x - TextSize.x - 3.0f * Scale, Max.y - TextSize.y - 1.0f * Scale);
				Draw->AddText(ImVec2(At.x + 1.0f, At.y + 1.0f), IM_COL32(0, 0, 0, 220), N.Get());
				Draw->AddText(At, ImGui::GetColorU32(ColonyHud::TextMain()), N.Get());
			}
			if (Condition >= 0.0f && Condition < 0.995f)
			{
				const ImU32 Bar = ImGui::GetColorU32(Condition <= 0.0f ? InvBad : (Condition < 0.5f ? InvWarm : InvGood));
				Draw->AddRectFilled(ImVec2(Min.x + 3.0f * Scale, Max.y - 4.0f * Scale), ImVec2(Min.x + 3.0f * Scale + (Size - 6.0f * Scale) * FMath::Clamp(Condition, 0.03f, 1.0f), Max.y - 2.0f * Scale), Bar);
			}
		}
		else if (EmptyLabel)
		{
			const FTCHARToUTF8 Label(EmptyLabel);
			const ImVec2 TextSize = ImGui::CalcTextSize(Label.Get());
			ImGui::PushClipRect(Min, Max, true);
			Draw->AddText(ImVec2(Min.x + (Size - TextSize.x) * 0.5f, Min.y + (Size - TextSize.y) * 0.5f), TextDim, Label.Get());
			ImGui::PopClipRect();
		}
		// A thing of good quality or better (or awful) is edged in its quality's colour, as its tooltip's name.
		const ImU32 QualityEdge = Def.valid() ? ItemTooltip::QualityEdge(Quality) : 0;
		Draw->AddRect(Min, Max, Out.bHovered ? BoxHot : (QualityEdge != 0 ? QualityEdge : BoxEdge), Round, Out.bHovered || QualityEdge != 0 ? 2.0f * Scale : 1.0f);
		return Out;
	};

	// Drag and drop between the bag and the outfit: the payload is the item's entity.
	const auto DragSource = [&](const char* Type, colony::Entity Item, colony::DefId Def)
	{
		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
		{
			const uint32 Raw = static_cast<uint32>(entt::to_integral(Item));
			ImGui::SetDragDropPayload(Type, &Raw, sizeof(Raw));
			if (UTexture* Icon = GetItemIcon(Def))
			{
				ImGui::Image(ImTextureRef(Icon), ImVec2(48.0f * Scale, 48.0f * Scale));
			}
			InvText(InvLabel(Sim, Def));
			ImGui::EndDragDropSource();
		}
	};
	const auto DropTarget = [&](const char* Type, colony::Entity& OutItem) -> bool
	{
		bool bDropped = false;
		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* Payload = ImGui::AcceptDragDropPayload(Type))
			{
				if (Payload->DataSize == sizeof(uint32))
				{
					uint32 Raw = 0;
					FMemory::Memcpy(&Raw, Payload->Data, sizeof(Raw));
					OutItem = static_cast<colony::Entity>(Raw);
					bDropped = true;
				}
			}
			ImGui::EndDragDropTarget();
		}
		return bDropped;
	};

	if (ImGui::BeginTable("##InvColumns", 2, ImGuiTableFlags_SizingFixedFit))
	{
		ImGui::TableSetupColumn("Outfit", ImGuiTableColumnFlags_WidthFixed, DollWide);
		ImGui::TableSetupColumn("Bag", ImGuiTableColumnFlags_WidthFixed, GridWide + 8.0f * Scale);
		ImGui::TableNextColumn();

		// ---- The outfit: slot boxes round the character's picture.
		ImGui::SeparatorText("Outfit");
		const ImVec2 DollOrigin = ImGui::GetCursorScreenPos();
		const float Big = 2.0f * Cell + Gap;
		// The picture in the middle (the colonist's mugshot), the slots in two columns either side.
		const ImVec2 PortraitMin(DollOrigin.x + Cell + 3.0f * Gap, DollOrigin.y);
		UTexture* Mugshot = nullptr;
		if (const UColonyHudSubsystem* Hud = World ? World->GetSubsystem<UColonyHudSubsystem>() : nullptr)
		{
			Mugshot = Hud->GetMugshot(Pawn);
		}
		Draw->AddRectFilled(PortraitMin, ImVec2(PortraitMin.x + Big, PortraitMin.y + Big), BoxBg, 4.0f * Scale);
		if (Mugshot)
		{
			Draw->AddImage(ImTextureRef(Mugshot), PortraitMin, ImVec2(PortraitMin.x + Big, PortraitMin.y + Big));
		}
		Draw->AddRect(PortraitMin, ImVec2(PortraitMin.x + Big, PortraitMin.y + Big), BoxEdge, 4.0f * Scale);
		// The worn pieces by slot.
		const TCHAR* Slots[] = {TEXT("Head"), TEXT("Torso"), TEXT("Legs"), TEXT("Feet"), TEXT("Hands"), TEXT("Accessories")};
		const TCHAR* SlotShort[] = {TEXT("Head"), TEXT("Torso"), TEXT("Legs"), TEXT("Feet"), TEXT("Hands"), TEXT("Extra")};
		// Where each slot's box goes: head, torso, legs and feet down the left of the picture, hands and accessories on its
		// right.
		const ImVec2 SlotAt[] = {
			ImVec2(DollOrigin.x, DollOrigin.y),
			ImVec2(DollOrigin.x, DollOrigin.y + Cell + Gap),
			ImVec2(DollOrigin.x, DollOrigin.y + 2.0f * (Cell + Gap)),
			ImVec2(DollOrigin.x, DollOrigin.y + 3.0f * (Cell + Gap)),
			ImVec2(PortraitMin.x + Big + Gap, DollOrigin.y),
			ImVec2(PortraitMin.x + Big + Gap, DollOrigin.y + Cell + Gap),
		};
		colony::Entity Dropped = colony::kNoEntity;
		// A worn piece's box: its picture, a tooltip, a click or a drag into the bag; a bag item dropped on it is put on (the
		// sim finds its real slot).
		const auto WornBox = [&](const colony::ApparelView* Piece, const ImVec2& At, float Size, const TCHAR* SlotName, const TCHAR* EmptyLabel, int32 Id)
		{
			ImGui::SetCursorScreenPos(At);
			ImGui::PushID(Id);
			const FBoxClick Click = Box("##slot", Piece ? Piece->def : colony::DefId(), 1, Piece ? Piece->durability : -1.0f, Size, EmptyLabel, Piece ? Piece->quality : -1);
			if (Piece)
			{
				++Stats.WornRows;
				DragSource("INV_WORN", Piece->item, Piece->def);
				if (Click.bHovered)
				{
					ItemTooltip::Show(World, Sim, Piece->item, TEXT("Click: into the bag   Shift+click: drop it"), FString::Printf(TEXT("Worn: %s"), SlotName));
				}
				if (Click.bLeft || Click.bRight)
				{
					if (bShift)
					{
						TakeOff(Piece->item);
					}
					else
					{
						Stow(Piece->item);
					}
				}
			}
			if (DropTarget("INV_BAG", Dropped))
			{
				Wear(Dropped);
			}
			ImGui::PopID();
		};
		// Several pieces in one slot (a shirt under a jacket): the first in the slot's box, the others in the layer boxes
		// under the picture.
		TArray<TPair<const colony::ApparelView*, const TCHAR*>> Layers;
		for (int32 SlotIndex = 0; SlotIndex < 6; ++SlotIndex)
		{
			const colony::ApparelView* First = nullptr;
			for (uint32 i = 0; i < View->apparelCount; ++i)
			{
				const colony::ApparelView& Piece = Snap.apparel[View->firstApparel + i];
				if (FCString::Strcmp(InvSlotOf(Sim, Piece.def), Slots[SlotIndex]) != 0)
				{
					continue;
				}
				if (!First)
				{
					First = &Piece;
				}
				else
				{
					Layers.Add(TPair<const colony::ApparelView*, const TCHAR*>(&Piece, Slots[SlotIndex]));
				}
			}
			WornBox(First, SlotAt[SlotIndex], Cell, Slots[SlotIndex], SlotShort[SlotIndex], SlotIndex);
		}
		// The layer boxes: under the picture and the right-hand slots, three a row, two rows.
		for (int32 k = 0; k < FMath::Min(Layers.Num(), 6); ++k)
		{
			const ImVec2 At(PortraitMin.x + (k % 3) * (Cell + Gap), DollOrigin.y + (2 + k / 3) * (Cell + Gap));
			WornBox(Layers[k].Key, At, Cell, Layers[k].Value, nullptr, 50 + k);
		}
		// The weapons under the picture: primary, sidearm, melee.
		const TCHAR* WeaponSlots[] = {TEXT("Primary"), TEXT("Sidearm"), TEXT("Melee")};
		const float WeaponTop = DollOrigin.y + 4.0f * (Cell + Gap) + Gap;
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			const colony::DefId Def = View->carried[Slot];
			ImGui::SetCursorScreenPos(ImVec2(DollOrigin.x + Slot * (Cell + Gap) * 1.33f, WeaponTop));
			ImGui::PushID(200 + Slot);
			const FBoxClick Click = Box("##weapon", Def, View->carriedAmmo[Slot], -1.0f, Cell * 1.25f, WeaponSlots[Slot], View->carriedQuality[Slot], 0);  // a launcher's ammo in the corner
			if (Def.valid())
			{
				++Stats.WeaponRows;
				const bool bInHands = Def == View->weapon;
				const bool bOneHand = !bInHands && Sim.combat().dualWieldAllowed() && Sim.combat().oneHandMelee(Def);
				if (Click.bHovered)
				{
					ItemTooltip::Show(World, Sim, View->carriedItem[Slot], bOneHand ? FString(TEXT("Ctrl+click: wield in the off hand (dual wield)")) : FString(),
						FString::Printf(TEXT("%s%s"), WeaponSlots[Slot], bInHands ? TEXT(", in the hands") : TEXT("")));
				}
				if (Click.bLeft && bCtrl && bOneHand)
				{
					OffHand(View->carriedItem[Slot]);
				}
				if (bInHands)
				{
					const ImVec2 Min = ImGui::GetItemRectMin();
					const ImVec2 Max = ImGui::GetItemRectMax();
					Draw->AddRect(ImVec2(Min.x - 1.0f, Min.y - 1.0f), ImVec2(Max.x + 1.0f, Max.y + 1.0f), BoxHot, 3.0f * Scale, 2.0f * Scale);
				}
			}
			if (DropTarget("INV_BAG", Dropped))
			{
				Wear(Dropped);  // a weapon from the bag into the hands
			}
			ImGui::PopID();
		}
		// Dual wielding (sneed 2026-12-08): the off hand's weapon; a one-handed weapon dragged here from the bag is wielded
		// in the left hand with the one in the right, a click lets go of it (back in the bag or on the belt). Hidden while
		// dual wielding is out of the game (sneed 2026-12-10, CombatSystem::dualWieldAllowed).
		if (Sim.combat().dualWieldAllowed())
		{
			ImGui::SetCursorScreenPos(ImVec2(DollOrigin.x + 3 * (Cell + Gap) * 1.33f, WeaponTop));
			ImGui::PushID(203);
			const FBoxClick Click = Box("##offhand", View->offhand, 1, -1.0f, Cell * 1.25f, TEXT("Off hand"));
			if (Click.bHovered)
			{
				if (View->offhand.valid())
				{
					ItemTooltip::Show(World, Sim, View->offhandItem, TEXT("Click: stop dual wielding"), TEXT("Off hand (dual wielding)"));
				}
				else
				{
					ImGui::SetTooltip("Off hand: drag a one-handed melee weapon here from the bag (or Ctrl+click it) to dual wield");
				}
			}
			if (Click.bLeft && View->offhand.valid())
			{
				OffHand(colony::kNoEntity);
			}
			if (DropTarget("INV_BAG", Dropped))
			{
				OffHand(Dropped);
			}
			ImGui::PopID();
		}
		ImGui::SetCursorScreenPos(ImVec2(DollOrigin.x, WeaponTop + Cell * 1.25f + Gap));
		ImGui::Dummy(ImVec2(DollWide, 0.0f));

		// ---- Nearby: pictures of what lies within reach; a click takes it.
		ImGui::SeparatorText("Within reach");
		int32 NearbyCount = 0;
		const float Small = Cell * 0.8f;
		const int32 PerRow = FMath::Max(1, FMath::FloorToInt32((DollWide + Gap) / (Small + Gap)));
		for (const colony::ThingView& Thing : Snap.things)
		{
			if (Thing.category != colony::ThingCategory::Item || Thing.level != View->level)
			{
				continue;
			}
			const float Dx = Thing.x - View->x;
			const float Dy = Thing.y - View->y;
			if (Dx * Dx + Dy * Dy > InvReachMetres * InvReachMetres)
			{
				continue;
			}
			if (NearbyCount % PerRow != 0)
			{
				ImGui::SameLine(0.0f, Gap);
			}
			ImGui::PushID(static_cast<int>(entt::to_integral(Thing.id)) + 100000);
			const int32 Count = FMath::Max(Thing.stackCount, 1);
			const FBoxClick Click = Box("##near", Thing.def, Count, -1.0f, Small, nullptr, Thing.quality);
			if (Click.bHovered)
			{
				ItemTooltip::Show(World, Sim, Thing.id, TEXT("Click: take it"));
			}
			if (Click.bLeft || Click.bRight)
			{
				Take(Thing.id, 0);
			}
			ImGui::PopID();
			if (++NearbyCount >= PerRow * 2)
			{
				break;
			}
		}
		if (NearbyCount == 0)
		{
			InvTextColored(InvGrey, TEXT("Nothing lying here."));
		}

		ImGui::TableNextColumn();
		// ---- The bag: 10 x 10 boxes.
		ImGui::SeparatorText("Bag");
		const ImVec2 GridOrigin = ImGui::GetCursorScreenPos();
		const int32 Filled = static_cast<int32>(View->inventoryCount);
		for (int32 i = 0; i < InvGridSide * InvGridSide; ++i)
		{
			ImGui::SetCursorScreenPos(ImVec2(GridOrigin.x + (i % InvGridSide) * (Cell + Gap), GridOrigin.y + (i / InvGridSide) * (Cell + Gap)));
			ImGui::PushID(i + 500);
			if (i < Filled)
			{
				const colony::InventoryItemView& Item = Snap.inventory[View->firstInventory + i];
				const FBoxClick Click = Box("##bag", Item.def, Item.count, -1.0f, Cell, nullptr, Item.quality);
				DragSource("INV_BAG", Item.item, Item.def);
				const bool bWearable = Sim.apparel().stats().isApparel(Item.def) || Item.def == View->carried[0] || Item.def == View->carried[1] ||
					Item.def == View->carried[2] || Sim.defs().get(Item.def).has("verbs") || Sim.defs().get(Item.def).has("tools");
				const bool bOffHandable = Sim.combat().dualWieldAllowed() && Sim.combat().oneHandMelee(Item.def);
				if (Click.bHovered)
				{
					ItemTooltip::Show(World, Sim, Item.item, FString::Printf(TEXT("Carried weight %.2f kg\n%s%sRight click: drop   Shift+right click: drop one"), Item.massKg,
						bWearable ? TEXT("Click: put on / take in hand\n") : TEXT(""), bOffHandable ? TEXT("Ctrl+click: wield in the off hand (dual wield)\n") : TEXT("")));
				}
				if (Click.bLeft && bCtrl && bOffHandable)
				{
					OffHand(Item.item);
				}
				else if (Click.bLeft && bWearable)
				{
					Wear(Item.item);
				}
				else if (Click.bRight)
				{
					Drop(Item.item, bShift && Item.count > 1 ? 1 : 0);
				}
				++Stats.BagCells;
			}
			else
			{
				Box("##empty", colony::DefId(), 0, -1.0f, Cell, nullptr);
			}
			// A worn piece dragged onto the bag goes in.
			if (DropTarget("INV_WORN", Dropped))
			{
				Stow(Dropped);
			}
			ImGui::PopID();
		}
		ImGui::SetCursorScreenPos(ImVec2(GridOrigin.x, GridOrigin.y + InvGridSide * (Cell + Gap)));
		if (Filled > InvGridSide * InvGridSide)
		{
			InvTextColored(InvWarm, FString::Printf(TEXT("%d more things than the bag shows"), Filled - InvGridSide * InvGridSide));
		}
		if (View->inventoryCount > 0)
		{
			if (ImGui::SmallButton("Drop all"))
			{
				DropAll();
			}
			ImGui::SameLine();
		}
		InvTextColored(InvGrey, TEXT("Drag things between the bag and the outfit."));
		// ---- Things of the story: hers for good, whatever happens (docs/design/story.md "Quest items").
		if (!Snap.questItems.empty())
		{
			ImGui::SeparatorText("Quest items");
			for (size_t Index = 0; Index < Snap.questItems.size(); ++Index)
			{
				const colony::DefId Its = Sim.defs().idOf("QuestItems", Snap.questItems[Index].name);
				if (!Its.valid())
				{
					continue;
				}
				if (Index % InvGridSide != 0)
				{
					ImGui::SameLine(0.0f, Gap);
				}
				ImGui::PushID(static_cast<int>(Index) + 200000);
				const colony::Def& What = Sim.defs().get(Its);
				if (Box("##quest", Its, 1, -1.0f, Cell, nullptr).bHovered)
				{
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
					ImGui::TextUnformatted(What.label().c_str());
					ImGui::TextUnformatted(What.text("text").c_str());
					InvTextColored(InvGrey, TEXT("Part of your story: it can't be dropped, sold or lost."));
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				ImGui::PopID();
				++Stats.QuestItems;
			}
		}
		ImGui::EndTable();
	}
	ImGui::End();
}
